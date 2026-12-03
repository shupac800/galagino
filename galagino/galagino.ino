/*
 * Galagino.ino - Galaga arcade for ESP32 and Arduino IDE
 *
 * (c) 2023 Till Harbaum <till@harbaum.org>
 *
 * Published under GPLv3
 *
 */

#include "config.h"

#include "driver/i2s.h"
#include "video.h"
#include "leds.h"

#include "emulation.h"
#ifdef ENABLE_MAPPY
#include "mappy_port.h"
#endif

#include "tileaddr.h"

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(4, 4, 5)
// See https://github.com/espressif/arduino-esp32/issues/8467
#define WORKAROUND_I2S_APLL_PROBLEM
// as a workaround we run dkong audio also at 24khz (instead of 11765)
// and fill the buffer at half the rate resulting in 12khz effective
// sample rate
unsigned char dkong_obuf_toggle = 0;
#endif

#define IO_EMULATION

// the hardware supports 64 sprites
unsigned char active_sprites = 0;
struct sprite_S *sprite;

// buffer space for one row of 28 characters
unsigned short *frame_buffer;

#ifdef NUNCHUCK_INPUT
#include "Nunchuck.h"
#endif

#ifdef HEARTBEAT_RED_PIN
// alternate red/green on a common anode RGB LED (low = on) to show the MCU is alive
#include <Ticker.h>
Ticker heartbeat_ticker;
volatile bool heartbeat_phase = false;

void heartbeat_toggle() {
  heartbeat_phase = !heartbeat_phase;
  digitalWrite(HEARTBEAT_RED_PIN,   heartbeat_phase ? LOW : HIGH);
  digitalWrite(HEARTBEAT_GREEN_PIN, heartbeat_phase ? HIGH : LOW);
}
#endif

// include converted rom data
#ifdef ENABLE_PACMAN
#include "pacman.h"
#endif

#ifdef ENABLE_GALAGA
#include "galaga.h"
#endif

#ifdef ENABLE_DKONG
#include "dkong.h"
#endif

#ifdef ENABLE_FROGGER
#include "frogger.h"
#endif

#ifdef ENABLE_DIGDUG
#include "digdug.h"
#endif

#ifdef ENABLE_1942
#include "1942.h"
#endif

#ifndef SINGLE_MACHINE
signed char machine = MCH_MENU;   // start with menu
#endif

// instance of main tft driver
Video tft = Video();

TaskHandle_t emulationtask;
#ifdef E32R40T_DEMO_UI
static void demoRestartNow();
#include "touch_demo.h"
#endif

#ifdef ENABLE_GALAGA
// the ship explosion sound is stored as a digi sample.
// All other sounds are generated on the fly via the
// original wave tables
unsigned short snd_boom_cnt = 0;
const signed char *snd_boom_ptr = NULL;
#endif

#ifdef ENABLE_DKONG
unsigned short dkong_sample_cnt[3] = { 0,0,0 };
const signed char *dkong_sample_ptr[3];
#endif

#if defined(ENABLE_FROGGER) || defined(ENABLE_1942)
int ay_period[2][4] = {{0,0,0,0}, {0,0,0,0}};
int ay_volume[2][3] = {{0,0,0}, {0,0,0}};
int ay_enable[2][3] = {{0,0,0}, {0,0,0}};
int audio_cnt[2][4], audio_toggle[2][4] = {{1,1,1,1},{1,1,1,1}};
unsigned long ay_noise_rng[2] = { 1, 1 };
extern unsigned char soundregs[];
#endif

// one method to return to the main menu is to reset
// the entire machine. The main disadvantage is a
// short noise from the speaker during reset
extern "C" void hw_reset(void);
#ifdef E32R40T_DEMO_UI
static volatile bool demoRestartPending = false;
static void demoRestartNow() {
  Serial.println("E32R40T blanking for menu restart");
  tft.fillRect(0,0,TFT_WIDTH,TFT_HEIGHT,0);
  digitalWrite(TFT_BL, LOW);
  delay(25);
  ESP.restart();
}
#endif

void hw_reset(void) {
#ifdef E32R40T_DEMO_UI
  // The emulation task is on the other core. Only the video task owns SPI.
  demoRestartPending=true;
#else
  ESP.restart();
#endif
}

#ifndef SINGLE_MACHINE
// convert rgb565 big endian color to greyscale
unsigned short greyscale(unsigned short in) {
  unsigned short r = (in>>3) & 31;
  unsigned short g = ((in<<3) & 0x38) | ((in>>13)&0x07);
  unsigned short b = (in>>8)& 31;
  unsigned short avg = (2*r + g + 2*b)/4;

  return (((avg << 13) & 0xe000) |   // g2-g0
          ((avg <<  7) & 0x1f00) |   // b5-b0
          ((avg <<  2) & 0x00f8) |   // r5-r0
          ((avg >>  3) & 0x0007));   // g5-g3
}

// render one of three the menu logos. Only the active one is colorful
// render logo into current buffer starting with line "row" of the logo
void render_logo(short row, const unsigned short *logo, char active) {
#ifdef E32R40T_DEMO_UI
  active = 1;
#endif
  unsigned short marker = logo[0];
  const unsigned short *data = logo+1;

  // current pixel to be drawn
  unsigned short ipix = 0;

  // less than 8 rows in image left?
  unsigned short pix2draw = ((row <= 96-8)?(224*8):((96-row)*224));

  if(row >= 0) {
    // skip ahead to row
    unsigned short col = 0;
    unsigned short pix = 0;
    while(pix < 224*row) {
      if(data[0] != marker) {
        pix++;
        data++;
      } else {
        pix += data[1]+1;
        col = data[2];
        data += 3;
      }
    }

    // draw pixels remaining from previous run
    if(!active) col = greyscale(col);
    while(ipix < ((pix - 224*row < pix2draw)?(pix - 224*row):pix2draw))
      frame_buffer[ipix++] = col;
  } else
    // if row is negative, then skip target pixel
    ipix -= row * 224;

  while(ipix < pix2draw) {
    if(data[0] != marker)
      frame_buffer[ipix++] = active?*data++:greyscale(*data++);
    else {
      unsigned short color = data[2];
      if(!active) color = greyscale(color);
      for(unsigned short j=0;j<data[1]+1 && ipix < pix2draw;j++)
        frame_buffer[ipix++] = color;

      data += 3;
    }
  }
}
#endif

#ifndef SINGLE_MACHINE
// menu for more than three machines
const unsigned short *logos[] = {
#ifdef ENABLE_PACMAN
  pacman_logo,
#endif
#ifdef ENABLE_GALAGA
  galaga_logo,
#endif
#ifdef ENABLE_DKONG
  dkong_logo,
#endif
#ifdef ENABLE_FROGGER
  frogger_logo,
#endif
#ifdef ENABLE_DIGDUG
  digdug_logo,
#endif
#ifdef ENABLE_1942
  _1942_logo,
#endif
#ifdef ENABLE_MAPPY
  mappy_port_logo(),
#endif
};
#endif

// render one of 36 tile rows (8 x 224 pixel lines)
void render_line(short row) {
  // the upper screen half of frogger has a blue background
  // using 8 in fact adds a tiny fraction of red as well. But that does not hurt
  memset(frame_buffer,
#ifdef ENABLE_FROGGER
    (MACHINE_IS_FROGGER && row <= 17)?8:
#endif
    0, 2*224*8);

#ifndef SINGLE_MACHINE
  if(machine == MCH_MENU) {
#ifdef E32R40T_DEMO_UI
    if(demoCalibrating || demoSettings) {
      demoDrawMenuTile(row);
      return;
    }
#endif

#ifdef ENABLE_MAPPY
    if(MACHINES==4) {
      const unsigned i=row/9;
      render_logo(12+8*(row%9),logos[i],true);
    } else
#endif
    if(MACHINES <= 3) {
      // non-scrolling menu for 2 or 3 machines
      for(char i=0;i<sizeof(logos)/sizeof(unsigned short*);i++) {
      	char offset = i*12;
	      if(sizeof(logos)/sizeof(unsigned short*) == 2) offset += 6;

	      if(row >= offset && row < offset+12)
	        render_logo(8*(row-offset), logos[i], menu_sel == i+1);
      }
    } else {
      // scrolling menu for more than 3 machines

      // valid offset values range from 0 to MACHINE*96-1
      static int offset = 0;

      // check which logo would show up in this row. Actually
      // two may show up in the same character row when scrolling
      int logo_idx = ((row + offset/8) / 12)%MACHINES;
      if(logo_idx < 0) logo_idx += MACHINES;

      int logo_y = (row * 8 + offset)%96;  // logo line in this row

      // check if logo at logo_y shows up in current row
      render_logo(logo_y, logos[logo_idx], (menu_sel-1) == logo_idx);

      // check if a second logo may show up here
      if(logo_y > (96-8)) {
        logo_idx = (logo_idx + 1)%MACHINES;
        logo_y -= 96;
        render_logo(logo_y, logos[logo_idx], (menu_sel-1) == logo_idx);
      }

      if(row == 35) {
        // finally offset is bound to game, something like 96*game:
	      int new_offset = 96*((unsigned)(menu_sel-2)%MACHINES);
	      if(menu_sel == 1) new_offset = (MACHINES-1)*96;

	      // check if we need to scroll
	      if(new_offset != offset) {
	        int diff = (new_offset - offset) % (MACHINES*96);
	        if(diff < 0) diff += MACHINES*96;

	        if(diff < MACHINES*96/2) offset = (offset+8)%(MACHINES*96);
	        else                     offset = (offset-8)%(MACHINES*96);
	        if(offset < 0) offset += MACHINES*96;
      	}
      }
    }
#ifdef E32R40T_DEMO_UI
    demoDrawMenuTile(row);
#endif
  } else
#endif
#ifdef ENABLE_MAPPY
  if(machine==MCH_MAPPY) mappy_port_row(row,frame_buffer); else
#endif

#ifdef ENABLE_PACMAN
PACMAN_BEGIN
  pacman_render_row(row);
PACMAN_END
#endif

#ifdef ENABLE_GALAGA
GALAGA_BEGIN
  galaga_render_row(row);
GALAGA_END
#endif

#ifdef ENABLE_DKONG
DKONG_BEGIN
  dkong_render_row(row);
DKONG_END
#endif

#ifdef ENABLE_FROGGER
FROGGER_BEGIN
  frogger_render_row(row);
FROGGER_END
#endif

#ifdef ENABLE_DIGDUG
DIGDUG_BEGIN
  digdug_render_row(row);
DIGDUG_END
#endif

#ifdef ENABLE_1942
_1942_BEGIN
  _1942_render_row(row);
_1942_END
#endif
}

#ifdef ENABLE_GALAGA
void galaga_trigger_sound_explosion(void) {
  if(game_started) {
    snd_boom_cnt = 2*sizeof(galaga_sample_boom);
    snd_boom_ptr = (const signed char*)galaga_sample_boom;
  }
}
#endif

#ifdef USE_NAMCO_WAVETABLE
static unsigned long snd_cnt[3] = { 0,0,0 };
static unsigned long snd_freq[3];
static const signed char *snd_wave[3];
static unsigned char snd_volume[3];
#endif

#ifdef SND_DIFF
static unsigned short snd_buffer[128]; // buffer space for two channels
#else
static unsigned short snd_buffer[64];  // buffer space for a single channel
#endif

void snd_render_buffer(void) {
#ifdef E32R40T_DEMO_UI
  const int audioScale=demoAudioScale();
#else
  const int audioScale=MASTER_VOLUME;
#endif
#if defined(ENABLE_FROGGER) || defined(ENABLE_1942)
  #ifndef ENABLE_1942        // only frogger
    #define AY        1      // frogger has one AY
    #define AY_INC    9      // and it runs at 1.78 MHz -> 223718/24000 = 9,32
    #define AY_VOL   11      // min/max = -/+ 3*15*11 = -/+ 495
  #else
    #ifndef ENABLE_FROGGER   // only 1942
      #define AY      2      // 1942 has two AYs
      #define AY_INC  8      // and they runs at 1.5 MHz -> 187500/24000 = 7,81
      #define AY_VOL  4      // min/max = -/+ 6*15*4 = -/+ 360 (must fit in short after *64)
    #else
      // both enabled
      #define AY ((machine == MCH_FROGGER)?1:2)
      #define AY_INC ((machine == MCH_FROGGER)?9:8)
      #define AY_VOL ((machine == MCH_FROGGER)?11:4)
    #endif
  #endif

  if(
#ifdef ENABLE_FROGGER
     MACHINE_IS_FROGGER ||
#endif
#ifdef ENABLE_1942
     MACHINE_IS_1942 ||
#endif
     0) {

    // up to two AY's
    for(char ay=0;ay<AY;ay++) {
      int ay_off = 16*ay;

      // three tone channels
      for(char c=0;c<3;c++) {
	ay_period[ay][c] = soundregs[ay_off+2*c] + 256 * (soundregs[ay_off+2*c+1] & 15);
	ay_enable[ay][c] = (((soundregs[ay_off+7] >> c)&1) | ((soundregs[ay_off+7] >> (c+2))&2))^3;
	ay_volume[ay][c] = soundregs[ay_off+8+c] & 0x0f;
      }
      // noise channel
      ay_period[ay][3] = soundregs[ay_off+6] & 0x1f;
    }
  }
#endif

#ifdef ENABLE_MAPPY
  const bool mappySound=machine==MCH_MAPPY;
  static uint32_t phase15[8];
  uint32_t freq15[8];
  const int8_t *wave15[8];
  uint8_t vol15[8], regs15[64], enabled15;
  if(mappySound){
    mappy_port_audio(regs15,&enabled15);
    for(unsigned ch=0;ch<8;++ch){
      const uint8_t *r=regs15+8*ch;
      freq15[ch]=r[4] | (uint32_t(r[5])<<8) | (uint32_t(r[6]&15)<<16);
      wave15[ch]=mappy_port_wave(r[6]>>4);
      vol15[ch]=enabled15 ? r[3]&15 : 0;
    }
  }
#endif
  // render first buffer contents
  for(int i=0;i<64;i++) {
    short v = 0;

#if defined(ENABLE_PACMAN) || defined(ENABLE_GALAGA)
  #ifndef SINGLE_MACHINE
    if(0
    #ifdef ENABLE_PACMAN
        || (machine == MCH_PACMAN)
    #endif
    #ifdef ENABLE_GALAGA
        || (machine == MCH_GALAGA)
    #endif
    #ifdef ENABLE_DIGDUG
        || (machine == MCH_DIGDUG)
    #endif
    )
  #endif
    {
      // add up to three wave signals
      if(snd_volume[0]) v += snd_volume[0] * snd_wave[0][(snd_cnt[0]>>13) & 0x1f];
      if(snd_volume[1]) v += snd_volume[1] * snd_wave[1][(snd_cnt[1]>>13) & 0x1f];
      if(snd_volume[2]) v += snd_volume[2] * snd_wave[2][(snd_cnt[2]>>13) & 0x1f];

  #ifdef ENABLE_GALAGA
      if(snd_boom_cnt) {
        v += *snd_boom_ptr;
        if(snd_boom_cnt & 1) snd_boom_ptr++;
        snd_boom_cnt--;
      }
  #endif
    }
#endif

#ifdef ENABLE_DKONG
DKONG_BEGIN
    {
      v = 0;  // silence

      // no buffer available
      if(dkong_audio_rptr != dkong_audio_wptr)
        // copy data from dkong buffer into tx buffer
        // 8048 sounds gets 50% of the available volume range
#ifdef WORKAROUND_I2S_APLL_PROBLEM
        v = dkong_audio_transfer_buffer[dkong_audio_rptr][(dkong_obuf_toggle?32:0)+(i/2)];
#else
        v = dkong_audio_transfer_buffer[dkong_audio_rptr][i];
#endif
      // include sample sounds
      // walk is 6.25% volume, jump is at 12.5% volume and, stomp is at 25%
      for(char j=0;j<3;j++) {
        if(dkong_sample_cnt[j]) {
#ifdef WORKAROUND_I2S_APLL_PROBLEM
          v += *dkong_sample_ptr[j] >> (2-j);
          if(i & 1) { // advance read pointer every second sample
            dkong_sample_ptr[j]++;
            dkong_sample_cnt[j]--;
          }
#else
          v += *dkong_sample_ptr[j]++ >> (2-j);
          dkong_sample_cnt[j]--;
#endif
        }
      }
    }
DKONG_END
#endif

#if defined(ENABLE_FROGGER) || defined(ENABLE_1942)
    if(
#ifdef ENABLE_FROGGER
     MACHINE_IS_FROGGER ||
#endif
#ifdef ENABLE_1942
     MACHINE_IS_1942 ||
#endif
     0) {
    v = 0;  // silence

    for(char ay=0;ay<AY;ay++) {

      // frogger can acually skip the noise generator as
      // it doesn't use it
      if(ay_period[ay][3]) {
	      // process noise generator
	      audio_cnt[ay][3] += AY_INC; // for 24 khz
	      if(audio_cnt[ay][3] > ay_period[ay][3]) {
	        audio_cnt[ay][3] -=  ay_period[ay][3];
	        // progress rng
	        ay_noise_rng[ay] ^= (((ay_noise_rng[ay] & 1) ^ ((ay_noise_rng[ay] >> 3) & 1)) << 17);
	        ay_noise_rng[ay] >>= 1;
	      }
      }

      for(char c=0;c<3;c++) {
	      // a channel is on if period != 0, vol != 0 and tone bit == 0
	      if(ay_period[ay][c] && ay_volume[ay][c] && ay_enable[ay][c]) {
	        short bit = 1;
	        if(ay_enable[ay][c] & 1) bit &= (audio_toggle[ay][c]>0)?1:0;  // tone
	        if(ay_enable[ay][c] & 2) bit &= (ay_noise_rng[ay]&1)?1:0;     // noise

	        if(bit == 0) bit = -1;
	        v += AY_VOL * bit * ay_volume[ay][c];

	        audio_cnt[ay][c] += AY_INC; // for 24 khz
	        if(audio_cnt[ay][c] > ay_period[ay][c]) {
	          audio_cnt[ay][c] -= ay_period[ay][c];
	          audio_toggle[ay][c] = -audio_toggle[ay][c];
	        }
	      }
      }
    }
    }
#endif
#ifdef ENABLE_MAPPY
    if(mappySound){
      int mix=0;
      for(unsigned ch=0;ch<8;++ch){
        mix+=vol15[ch]*wave15[ch][(phase15[ch]>>15)&31];
        phase15[ch]+=freq15[ch];
      }
      v=mix/2;
    }
#endif
    // v is now in the range of +/- 512, so expand to +/- 15 bit
    v = v*audioScale;

#ifdef SND_DIFF
    // generate differential output
    snd_buffer[2*i]   = 0x8000 + v;    // positive signal on GPIO26
    snd_buffer[2*i+1] = 0x8000 - v;    // negatve signal on GPIO25
#else
    // work-around weird byte order bug, see
    // https://github.com/espressif/arduino-esp32/issues/8467#issuecomment-1656616015
    snd_buffer[i^1]   = 0x8000 + v;
#endif

#if defined(ENABLE_PACMAN) || defined(ENABLE_GALAGA)
    snd_cnt[0] += snd_freq[0];
    snd_cnt[1] += snd_freq[1];
    snd_cnt[2] += snd_freq[2];
#endif
  }

#ifdef ENABLE_DKONG
  #ifndef SINGLE_MACHINE
  if(machine == MCH_DKONG)
  #endif
  {
#ifdef WORKAROUND_I2S_APLL_PROBLEM
    if(dkong_obuf_toggle)
#endif
      // advance write pointer. The buffer is a ring
      dkong_audio_rptr = (dkong_audio_rptr+1)&DKONG_AUDIO_QUEUE_MASK;
#ifdef WORKAROUND_I2S_APLL_PROBLEM
    dkong_obuf_toggle = !dkong_obuf_toggle;
#endif
  }
#endif
}

#ifdef USE_NAMCO_WAVETABLE
void audio_namco_waveregs_parse(void) {
#ifndef SINGLE_MACHINE
  if(
#ifdef ENABLE_PACMAN
    MACHINE_IS_PACMAN ||
#endif
#ifdef ENABLE_GALAGA
    MACHINE_IS_GALAGA ||
#endif
#ifdef ENABLE_DIGDUG
    MACHINE_IS_DIGDUG ||
#endif
  0)
#endif
  {
    // parse all three wsg channels
    for(char ch=0;ch<3;ch++) {
      // channel volume
      snd_volume[ch] = soundregs[ch * 5 + 0x15];

      if(snd_volume[ch]) {
        // frequency
        snd_freq[ch] = (ch == 0) ? soundregs[0x10] : 0;
        snd_freq[ch] += soundregs[ch * 5 + 0x11] << 4;
        snd_freq[ch] += soundregs[ch * 5 + 0x12] << 8;
        snd_freq[ch] += soundregs[ch * 5 + 0x13] << 12;
        snd_freq[ch] += soundregs[ch * 5 + 0x14] << 16;

        // wavetable entry
#ifdef ENABLE_PACMAN
  #if defined(ENABLE_GALAGA) || defined(ENABLE_DIGDUG)  // there's at least a second machine
        if(machine == MCH_PACMAN)
  #endif
          snd_wave[ch] = pacman_wavetable[soundregs[ch * 5 + 0x05] & 0x0f];
  #if defined(ENABLE_GALAGA) || defined(ENABLE_DIGDUG)
        else
  #endif
#endif
#ifdef ENABLE_GALAGA
  #ifdef ENABLE_DIGDUG
        if(machine == MCH_GALAGA)
  #endif
          snd_wave[ch] = galaga_wavetable[soundregs[ch * 5 + 0x05] & 0x07];
#endif
#ifdef ENABLE_DIGDUG
          snd_wave[ch] = digdug_wavetable[soundregs[ch * 5 + 0x05] & 0x0f];
#endif
      }
    }
  }
}
#endif  // MCH_PACMAN || MCH_GALAGA

#ifdef ENABLE_DKONG
void dkong_trigger_sound(char snd) {
  static const struct {
    const signed char *data;
    const unsigned short length;
  } samples[] = {
    { (const signed char *)dkong_sample_walk0, sizeof(dkong_sample_walk0) },
    { (const signed char *)dkong_sample_walk1, sizeof(dkong_sample_walk1) },
    { (const signed char *)dkong_sample_walk2, sizeof(dkong_sample_walk2) },
    { (const signed char *)dkong_sample_jump,  sizeof(dkong_sample_jump)  },
    { (const signed char *)dkong_sample_stomp, sizeof(dkong_sample_stomp) }
  };

  // samples 0 = walk, 1 = jump, 2 = stomp

  if(!snd) {
    // walk0, walk1 and walk2 are variants
    char rnd = random() % 3;
    dkong_sample_cnt[0] = samples[rnd].length;
    dkong_sample_ptr[0] = samples[rnd].data;
  } else {
    dkong_sample_cnt[snd] = samples[snd+2].length;
    dkong_sample_ptr[snd] = samples[snd+2].data;
  }
}
#endif

void snd_transmit() {
  // (try to) transmit as much audio data as possible. Since we
  // write data in exact the size of the DMA buffers we can be sure
  // that either all or nothing is actually being written

  size_t bytesOut = 0;
  do {
    // copy data in i2s dma buffer if possible
    i2s_write(I2S_NUM_0, snd_buffer, sizeof(snd_buffer), &bytesOut, 0);

    // render the next audio chunk if data has actually been sent
    if(bytesOut) {
#if defined(ENABLE_PACMAN) || defined(ENABLE_GALAGA)
      audio_namco_waveregs_parse();
#endif
      snd_render_buffer();
    }
  } while(bytesOut);
}

void audio_dkong_bitrate(char is_dkong) {
  // The audio CPU of donkey kong runs at 6Mhz. A full bus
  // cycle needs 15 clocks which results in 400k cycles
  // per second. The sound CPU typically needs 34 instruction
  // cycles to write an updated audio value to the external
  // DAC connected to port 0.

  // The effective sample rate thus is 6M/15/34 = 11764.7 Hz
#ifndef WORKAROUND_I2S_APLL_PROBLEM
  i2s_set_sample_rates(I2S_NUM_0, is_dkong?11765:24000);
#endif
}

void audio_init(void) {
  // init audio
#if defined(ENABLE_PACMAN) || defined(ENABLE_GALAGA)
  audio_namco_waveregs_parse();
#endif
  snd_render_buffer();

  // 24 kHz @ 16 bit = 48000 bytes/sec = 800 bytes per 60hz game frame =
  // 1600 bytes per 30hz screen update = ~177 bytes every four tile rows
  static const i2s_config_t i2s_config = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX | I2S_MODE_DAC_BUILT_IN),
    .sample_rate = 24000,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
#ifdef SND_DIFF
    .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
#elif defined(SND_LEFT_CHANNEL) // For devices using the left channel (e.g. CYD)
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
#else
    .channel_format = I2S_CHANNEL_FMT_ONLY_RIGHT,
#endif
    .intr_alloc_flags = 0,
    .dma_buf_count = 4,
    .dma_buf_len = 64,   // 64 samples
#ifndef WORKAROUND_I2S_APLL_PROBLEM
    .use_apll = true
#else
    // APLL usage is broken in ESP-IDF 4.4.5
    .use_apll = false
#endif
  };

  i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);

#if defined(SINGLE_MACHINE) && defined(ENABLE_DKONG)
  // only dkong installed? Then setup rate immediately
  audio_dkong_bitrate(true);
#endif

#ifdef SND_DIFF
  i2s_set_dac_mode(I2S_DAC_CHANNEL_BOTH_EN);
#elif defined(SND_LEFT_CHANNEL) // For devices using the left channel (e.g. CYD)
  i2s_set_dac_mode(I2S_DAC_CHANNEL_LEFT_EN);
#else
  i2s_set_dac_mode(I2S_DAC_CHANNEL_RIGHT_EN);
#endif
}

#ifdef E32R40T_DEMO_UI
static uint32_t emulatedFrames=0;
#ifdef ENABLE_GALAGA
static uint8_t galagaPublished[sizeof(galagaVideo)];
static portMUX_TYPE galagaVideoLock=portMUX_INITIALIZER_UNLOCKED;
static uint32_t galagaVideoSequence=0;
static uint32_t galagaSpriteChanges=0;
static void publishGalagaVideo() {
  portENTER_CRITICAL(&galagaVideoLock);
  const bool same=!memcmp(galagaPublished+0x0b80,memory+0x0b80,128) &&
                  !memcmp(galagaPublished+0x1380,memory+0x1380,128) &&
                  !memcmp(galagaPublished+0x1b80,memory+0x1b80,128);
  memcpy(galagaPublished,memory,0x800);
  memcpy(galagaPublished+0x0b80,memory+0x0b80,128);
  memcpy(galagaPublished+0x1380,memory+0x1380,128);
  memcpy(galagaPublished+0x1b80,memory+0x1b80,128);
  if(!same) ++galagaSpriteChanges;
  ++galagaVideoSequence;
  portEXIT_CRITICAL(&galagaVideoLock);
}
static uint32_t takeGalagaVideo(uint32_t last, bool native, uint32_t &spriteChanges) {
  const uint32_t until=micros()+2000;
  while(true) {
    portENTER_CRITICAL(&galagaVideoLock);
    const uint32_t seq=galagaVideoSequence;
    if(!native || seq!=last || (int32_t)(until-micros())<=0) {
      memcpy(galagaVideo,galagaPublished,0x800);
      memcpy(galagaVideo+0x0b80,galagaPublished+0x0b80,128);
      memcpy(galagaVideo+0x1380,galagaPublished+0x1380,128);
      memcpy(galagaVideo+0x1b80,galagaPublished+0x1b80,128);
      spriteChanges=galagaSpriteChanges;
      portEXIT_CRITICAL(&galagaVideoLock);
      return seq;
    }
    portEXIT_CRITICAL(&galagaVideoLock);
    vTaskDelay(1);
  }
}
#endif
static void audio_service(void *) {
  while(true) {
    snd_transmit();
    vTaskDelay(2);  // Stay below the 64-sample DMA refill interval at 24 kHz.
  }
}
#endif

void update_screen(void) {
#ifdef E32R40T_DEMO_UI
  if (demoRestartPending) demoRestartNow();
  const bool inMenu=(machine==MCH_MENU);
  demoPoll(inMenu);
  const bool wide=!inMenu && demoWide;
#if defined(E32R40T_PERF_BENCH)
  if(Serial.available()) {
    switch(Serial.read()) {
      case 'n': demoWide=false; break;
      case 'w': demoWide=true; break;
      case 'g': if(inMenu) demoLaunch=MCH_GALAGA; break;
      case 'p': if(inMenu) demoLaunch=MCH_PACMAN; break;
      case 'd': if(inMenu) demoLaunch=MCH_DIGDUG; break;
#ifdef ENABLE_MAPPY
      case 'm': if(inMenu) demoLaunch=MCH_MAPPY; break;
      case 's': if(machine==MCH_MAPPY){cancel_attract_cycle();demoStartTime=millis();} break;
      case 'l': if(machine==MCH_MAPPY){demoMovePressMs=millis(); demoTapDirection=BUTTON_LEFT;} break;
      case 'r': if(machine==MCH_MAPPY){demoMovePressMs=millis(); demoTapDirection=BUTTON_RIGHT;} break;
      case 'f': if(machine==MCH_MAPPY) demoFireTime=millis(); break;
#endif
    }
  }
#endif
  static int lastView=-1;
  const int view=inMenu?0:(wide?2:1);
  const bool viewChanged=view!=lastView;
  if(viewChanged) Serial.printf("E32R40T rendering view %d\n",view);
  if(viewChanged && !inMenu) demoFooter();
  // The footer occupies only the bottom 30 pixels, outside either game rectangle.
  tft.beginFrame(wide,viewChanged && inMenu && lastView>=0);
  if(viewChanged && !inMenu) {
    // Clear any menu or stale image from the portions outside the new game view.
    const int top=wide?34:TFT_Y_OFFSET;
    const int bottom=wide?445:TFT_Y_OFFSET+288;
    tft.fillRect(0,0,320,top,0);
    tft.fillRect(0,bottom,320,450-bottom,0);
    if(!wide) {
      tft.fillRect(0,top,48,288,0);
      tft.fillRect(272,top,48,288,0);
    }
    tft.beginFrame(wide,false);
  }
  lastView=view;
#endif
  uint32_t t0 = micros();
#if defined(E32R40T_DEMO_UI) && defined(ENABLE_GALAGA)
  static uint32_t videoSeq=0, spriteSeq=0, sampled=0, repeated=0, skipped=0;
  if(MACHINE_IS_GALAGA) {
    const bool native=!wide && TFT_SPICLK>=80000000;
    const uint32_t seq=takeGalagaVideo(videoSeq,native,spriteSeq);
    if(!viewChanged && native && videoSeq) {
      if(seq==videoSeq) ++repeated;
      else if(seq-videoSeq>1) skipped+=seq-videoSeq-1;
    }
    videoSeq=seq;
    ++sampled;
  }
#endif

#ifdef ENABLE_MAPPY
  if(machine==MCH_MAPPY) mappy_port_prepare(); else
#endif
#ifdef ENABLE_PACMAN
PACMAN_BEGIN
  pacman_prepare_frame();
PACMAN_END
#endif

#ifdef ENABLE_GALAGA
GALAGA_BEGIN
  galaga_prepare_frame();
GALAGA_END
#endif

#ifdef ENABLE_DKONG
DKONG_BEGIN
  dkong_prepare_frame();
DKONG_END
#endif

#ifdef ENABLE_FROGGER
FROGGER_BEGIN
  frogger_prepare_frame();
FROGGER_END
#endif

#ifdef ENABLE_DIGDUG
DIGDUG_BEGIN
  digdug_prepare_frame();
DIGDUG_END
#endif

#ifdef ENABLE_1942
_1942_BEGIN
  _1942_prepare_frame();
_1942_END
#endif

  // max possible video rate:
  // 8*224 pixels = 8*224*16 = 28672 bits
  // 2790 char rows per sec at 40Mhz = max 38 fps
#if TFT_SPICLK < 80000000 || defined(TFT_SCALE)  // a scaled screen needs ~26ms at 80Mhz
#define VIDEO_HALF_RATE
#endif

#if defined(E32R40T_DEMO_UI)
  // Fit Width is capped at 30 redraws/s; an overrun costs video only.
  // Emulation and audio run on their own clocks.
  for(int row=0;row<36;++row) {
    render_line(row);
    tft.writeRow(frame_buffer,row);
    if((row+1)%9==0 && row<35) {
      demoPoll(inMenu);
      tft.resumeAfterTouch(row+1);
    }
  }
  tft.finishFrame();
  const uint32_t renderUs=micros()-t0;
  const uint32_t interval=(wide || TFT_SPICLK<80000000)?33333:16667;
  static uint32_t nextDraw=0;
  if(!nextDraw || viewChanged || (int32_t)(t0-nextDraw)>int32_t(interval))
    nextDraw=t0;
  nextDraw+=interval;
  do {
    vTaskDelay(1);
    if((int32_t)(nextDraw-micros())>2500) demoPoll(inMenu);
  } while((int32_t)(nextDraw-micros())>0);
  static unsigned displayFrames=0;
  static uint32_t rateStart=0, priorFrames=0, work=0;
  const uint32_t now=millis();
  if(!rateStart || viewChanged) {
    rateStart=now; priorFrames=__atomic_load_n(&emulatedFrames,__ATOMIC_RELAXED);
    displayFrames=0; work=0;
  } else {
    ++displayFrames; work+=renderUs;
    if(now-rateStart>=4000) {
      const uint32_t frames=__atomic_load_n(&emulatedFrames,__ATOMIC_RELAXED);
      Serial.printf("E32R40T %s game=%d ready=%d emu=%.1f Hz video=%.1f fps render=%.2f ms\n",
        wide?"fit":"native",machine,game_started,
        (frames-priorFrames)*1000.0/(now-rateStart),
        displayFrames*1000.0/(now-rateStart),work/(1000.0*displayFrames));
#ifdef ENABLE_GALAGA
      static uint32_t pastSpriteSeq=0;
      if(MACHINE_IS_GALAGA) {
        Serial.printf("E32R40T Galaga sprite RAM changes %.1f/s LCD sampled=%u native repeat=%u skipped=%u\n",
            (spriteSeq-pastSpriteSeq)*1000.0/(now-rateStart),sampled,repeated,skipped);
        pastSpriteSeq=spriteSeq; sampled=repeated=skipped=0;
      }
#endif
      rateStart=now; priorFrames=frames; displayFrames=0; work=0;
    }
  }
#elif defined(VIDEO_HALF_RATE)
  // render and transmit screen in two halfs as the display
  // running at 40Mhz can only update every second 60 hz game frame
  for(int half=0;half<2;half++) {

    for(int c=18*half;c<18*(half+1);c+=3) {
      render_line(c+0); tft.writeRow(frame_buffer, c+0);
      render_line(c+1); tft.writeRow(frame_buffer, c+1);
      render_line(c+2); tft.writeRow(frame_buffer, c+2);

      // audio is refilled 6 times per screen update. The screen is updated
      // every second frame. So audio is refilled 12 times per 30 Hz frame.
      // Audio registers are udated by CPU3 two times per 30hz frame.
      snd_transmit();
    }

    // one screen at 60 Hz is 16.6ms
    unsigned long t1 = (micros()-t0)/1000;  // calculate time in milliseconds
    // printf("uspf %d\n", t1);
    if(t1<(half?33:16)) vTaskDelay((half?33:16)-t1);
    else if(half)       vTaskDelay(1);    // at least 1 ms delay to prevent watchdog timeout

    // physical refresh is 30Hz. So send vblank trigger twice a frame
    // to the emulation. This will make the game run with 60hz speed
    xTaskNotifyGive(emulationtask);
  }
#else
  #warning FULL SPEED

  // render and transmit screen at once as the display
  // running at 80Mhz can update at full 60 hz game frame
  for(int c=0;c<36;c+=6) {
    render_line(c+0); tft.writeRow(frame_buffer, c+0);
    render_line(c+1); tft.writeRow(frame_buffer, c+1);
    render_line(c+2); tft.writeRow(frame_buffer, c+2);
    render_line(c+3); tft.writeRow(frame_buffer, c+3);
    render_line(c+4); tft.writeRow(frame_buffer, c+4);
    render_line(c+5); tft.writeRow(frame_buffer, c+5);

    // audio is updated 6 times per 60 Hz frame
    snd_transmit();
  }

  // one screen at 60 Hz is 16.6ms
  unsigned long t1 = (micros()-t0)/1000;  // calculate time in milliseconds
  if(t1<16) vTaskDelay(16-t1);
  else      vTaskDelay(1);    // at least 1 ms delay to prevent watchdog timeout

  // physical refresh is 60Hz. So send vblank trigger once a frame
  xTaskNotifyGive(emulationtask);
#endif

#ifdef ENABLE_GALAGA
  // At half video rate, advance the stars for both emulated frames.
  static const signed char speeds[8] = { -1, -2, -3, 0, 3, 2, 1, 0 };
#if defined(E32R40T_DEMO_UI)
  const uint32_t current=__atomic_load_n(&emulatedFrames,__ATOMIC_RELAXED);
  static uint32_t previous=0;
  stars_scroll_y += (current-previous)*speeds[starcontrol & 7];
  previous=current;
#elif defined(VIDEO_HALF_RATE)
  stars_scroll_y += 2*speeds[starcontrol & 7];
#else
  stars_scroll_y += speeds[starcontrol & 7];
#endif
#endif
}

void emulation_task(void *p) {
  prepare_emulation();

#if defined(E32R40T_DEMO_UI)
  uint32_t deadline=micros();
  unsigned fraction=0, count=0, peak=0, late=0;
  while(true) {
    const uint32_t start=micros();
    emulate_frame();
#ifdef ENABLE_GALAGA
    if(MACHINE_IS_GALAGA) publishGalagaVideo();
#endif
    __atomic_fetch_add(&emulatedFrames,1,__ATOMIC_RELAXED);
    const uint32_t elapsed=micros()-start;
    if(elapsed>peak) peak=elapsed;
    deadline+=16666;
    fraction+=2;
    if(fraction>=3) { ++deadline; fraction-=3; }
    if((int32_t)(deadline-micros())<=0) ++late;
    // Leave an idle tick even on a genuine CPU overrun, and bound catch-up.
    do { vTaskDelay(1); } while((int32_t)(deadline-micros())>0);
    const uint32_t now=micros();
    if((int32_t)(now-deadline)>16667) deadline=now;
    if(++count==240) {
      Serial.printf("E32R40T emulator peak=%u us late=%u/%u\n",peak,late,count);
      peak=late=count=0;
    }
  }
#else
  while(1)
    emulate_frame();
#endif
}

void setup() {
#ifdef RGB_LED_RED_PIN
  digitalWrite(RGB_LED_RED_PIN, HIGH);
  digitalWrite(RGB_LED_GREEN_PIN, HIGH);
  digitalWrite(RGB_LED_BLUE_PIN, HIGH);
  pinMode(RGB_LED_RED_PIN, OUTPUT);
  pinMode(RGB_LED_GREEN_PIN, OUTPUT);
  pinMode(RGB_LED_BLUE_PIN, OUTPUT);
#endif

  Serial.begin(115200);
  Serial.println("Galagino");
#if defined(E32R40T_CONF)
#ifdef ENABLE_MAPPY
  Serial.println("Galagino E32R40T Mappy prototype 0.1 (4-inch ST7796S)");
#else
  Serial.println("Galagino E32R40T v2.3.3 (4-inch ST7796S)");
#endif
  Serial.printf("E32R40T reset reason: %d\n",(int)esp_reset_reason());
#endif

  Serial.print("ESP-IDF ");
  Serial.println(ESP_IDF_VERSION, HEX);

#ifdef WORKAROUND_I2S_APLL_PROBLEM
  Serial.println("I2S APLL workaround active");
#endif

  // this should not be needed as the CPU runs by default on 240Mhz nowadays
  setCpuFrequencyMhz(240);

  Serial.print("Free heap: "); Serial.println(ESP.getFreeHeap());
  Serial.print("Main core: "); Serial.println(xPortGetCoreID());
  Serial.print("Main priority: "); Serial.println(uxTaskPriorityGet(NULL));

  // allocate memory for a single tile/character row
  frame_buffer = (unsigned short*)malloc(224*8*2);
  sprite = (struct sprite_S*)malloc(128 * sizeof(struct sprite_S));
  Serial.print("Free heap: "); Serial.println(ESP.getFreeHeap());

#ifdef HEARTBEAT_RED_PIN
  pinMode(HEARTBEAT_RED_PIN, OUTPUT);
  pinMode(HEARTBEAT_GREEN_PIN, OUTPUT);
  heartbeat_ticker.attach_ms(HEARTBEAT_PERIOD_MS, heartbeat_toggle);
#endif

#ifdef SND_EN_PIN
  // enable the audio amplifier (active low)
  pinMode(SND_EN_PIN, OUTPUT);
  digitalWrite(SND_EN_PIN, LOW);
#endif

  // make button pins inputs
  pinMode(BTN_START_PIN, INPUT_PULLUP);
#ifdef BTN_COIN_PIN
  pinMode(BTN_COIN_PIN, INPUT_PULLUP);
#endif

#ifdef E32R40T_DEMO_UI
  demoLoad();
  Serial.println("E32R40T initialized touch settings");
#elif defined(NUNCHUCK_INPUT)
  nunchuckSetup();
#else
  pinMode(BTN_LEFT_PIN, INPUT_PULLUP);
  pinMode(BTN_RIGHT_PIN, INPUT_PULLUP);
  pinMode(BTN_DOWN_PIN, INPUT_PULLUP);
  pinMode(BTN_UP_PIN, INPUT_PULLUP);
  pinMode(BTN_FIRE_PIN, INPUT_PULLUP);
#endif

  // initialize audio to default bitrate (24khz unless dkong is
  // the only game installed, then audio will directly be
  // initialized to dkongs 11765hz)
#ifdef E32R40T_DEMO_UI
  Serial.println("E32R40T before audio");
#endif
  audio_init();
#ifdef E32R40T_DEMO_UI
  Serial.println("E32R40T after audio");
#endif

#ifdef LED_PIN
  leds_init();
#endif

#ifdef E32R40T_DEMO_UI
  Serial.println("E32R40T before emulation task");
#endif
  // let the cpu emulation run on the second core, so the main core
  // can completely focus on video
  xTaskCreatePinnedToCore(
      emulation_task, /* Function to implement the task */
      "emulation task", /* Name of the task */
      4096,  /* Stack size in words */
      NULL,  /* Task input parameter */
      2,  /* Priority of the task */
      &emulationtask,  /* Task handle. */
      0); /* Core where the task should run */

#ifdef TFT_TOUCH_CS
  digitalWrite(TFT_TOUCH_CS, HIGH);
  pinMode(TFT_TOUCH_CS, OUTPUT);
#endif
#ifdef E32R40T_DEMO_UI
  Serial.println("E32R40T before tft.begin");
#endif
  tft.begin();
#ifdef E32R40T_DEMO_UI
  xTaskCreatePinnedToCore(audio_service,"audio service",3072,nullptr,2,nullptr,1);
  Serial.printf("E32R40T initialized; backlight GPIO=%d, calibration=%s\n",
    digitalRead(TFT_BL), demoCalibrating?"needed":"loaded");
#endif
}

unsigned char buttons_get(void) {
  // galagino can be compiled without coin button. This will then
  // be implemented by the start button. Whenever the start button
  // is pressed, a virtual coin button will be sent first
  unsigned char input_states = 0;
#ifdef E32R40T_DEMO_UI
  if(machine!=MCH_MENU && !digitalRead(BTN_START_PIN)) cancel_attract_cycle();
  const unsigned char touch=demoButtons(machine==MCH_MENU);
  if(touch) return touch;
  if(machine==MCH_MENU && (demoSettings || demoCalibrating)) return BUTTON_EXTRA;
#elif defined(NUNCHUCK_INPUT)
  input_states |= getNunchuckInput();
#endif;

#ifndef BTN_COIN_PIN
#ifdef BTN_COIN_PIN
  input_states |= (!digitalRead(BTN_COIN_PIN)) ? BUTTON_EXTRA : 0;
#else
  input_states |= (!digitalRead(BTN_START_PIN)) ? BUTTON_EXTRA : 0;
#endif
  static unsigned long virtual_coin_timer = 0;
  static int virtual_coin_state = 0;
  switch(virtual_coin_state)  {
    case 0:  // idle state
      if(input_states & BUTTON_EXTRA) {
        virtual_coin_state = 1;   // virtual coin pressed
        virtual_coin_timer = millis();
      }
      break;
    case 1:  // start was just pressed
      // check if 100 milliseconds have passed
      if(millis() - virtual_coin_timer > 100) {
        virtual_coin_state = 2;   // virtual coin released
        virtual_coin_timer = millis();
      }
      break;
    case 2:  // virtual coin was released
      // check if 500 milliseconds have passed
      if(millis() - virtual_coin_timer > 500) {
        virtual_coin_state = 3;   // pause between virtual coin an start ended
        virtual_coin_timer = millis();
      }
      break;
    case 3:  // pause ended
      // check if 100 milliseconds have passed
      if(millis() - virtual_coin_timer > 100) {
        virtual_coin_state = 4;   // virtual start ended
        virtual_coin_timer = millis();
      }
      break;
    case 4:  // virtual start has ended
      // check if start button is actually still pressed
      if(! (input_states & BUTTON_EXTRA))
        virtual_coin_state = 0;   // button has been released, return to idle
      break;
  }
#endif

#ifndef SINGLE_MACHINE
  static unsigned long reset_timer = 0;

  // reset if coin (or start if no coin is configured) is held for
  // more than 1 second
  if(input_states & BUTTON_EXTRA) {
    if(machine != MCH_MENU) {

#ifdef MASTER_ATTRACT_GAME_TIMEOUT
       // if the game was started by the master attract mode then the user
       // pressing coin (or start) stops the timer, so the game keeps
       // running as long as the user wants
       master_attract_timeout = 0;
#endif

      if(!reset_timer)
        reset_timer = millis();

      if(millis() - reset_timer > 1000) {
        // disable backlight if pin is specified
#ifdef TFT_BL
        digitalWrite(TFT_BL, LOW);
#endif

        emulation_reset();
      }
    }
  } else
    reset_timer = 0;
#endif

  unsigned char startAndCoinState =
#ifdef BTN_COIN_PIN
      // there is a coin pin -> coin and start work normal
      (digitalRead(BTN_START_PIN) ? 0 : BUTTON_START) |
      (digitalRead(BTN_COIN_PIN) ? 0 : BUTTON_COIN);
#else
      ((virtual_coin_state != 1) ? 0 : BUTTON_COIN) |
      (((virtual_coin_state != 3) && (virtual_coin_state != 4)) ? 0 : BUTTON_START);
#endif

#ifdef NUNCHUCK_INPUT
      return startAndCoinState |
      input_states;
#else
      return startAndCoinState |
      (digitalRead(BTN_LEFT_PIN) ? 0 : BUTTON_LEFT) |
      (digitalRead(BTN_RIGHT_PIN) ? 0 : BUTTON_RIGHT) |
      (digitalRead(BTN_UP_PIN) ? 0 : BUTTON_UP) |
      (digitalRead(BTN_DOWN_PIN) ? 0 : BUTTON_DOWN) |
      (digitalRead(BTN_FIRE_PIN) ? 0 : BUTTON_FIRE);
#endif
}

void loop(void) {
  // run video in main task. This will send signals
  // to the emulation task in the background to
  // synchronize video
  update_screen();

#ifdef LED_PIN
  leds_update();
#endif
}
