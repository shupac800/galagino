/*
 * video.cpp
 */

#include <Arduino.h>
#include "config.h"
#include "video.h"

static spi_device_interface_config_t if_cfg {
  .command_bits = 0,
  .address_bits = 0,
  .dummy_bits = 0,
  .mode = SPI_MODE0,
  .duty_cycle_pos = 128,
  .cs_ena_pretrans = 0,
  .cs_ena_posttrans = 0,
  .clock_speed_hz = TFT_SPICLK,
  .input_delay_ns = 0,
  .spics_io_num = -1,  // 5 = VSPI
  .flags = SPI_DEVICE_HALFDUPLEX,
  .queue_size = 3,
  .pre_cb = NULL,
  .post_cb = NULL,
};

#if !defined(TFT_MISO) || !defined(TFT_MOSI) || !defined(TFT_SCLK)
// At least one of the SPI pins is not defined, so we'll set that to default ESP32 SPI pins
#ifndef TFT_MISO
#define TFT_MISO MISO
#endif

#ifndef TFT_MOSI
#define TFT_MOSI MOSI
#endif

#ifndef TFT_SCLK
#define TFT_SCLK SCK
#endif

#endif

#ifndef TFT_MAC
#define TFT_MAC 0x48
#endif

#ifndef TFT_WIDTH
#define TFT_WIDTH  240
#endif

#ifndef TFT_HEIGHT
#define TFT_HEIGHT 320
#endif

#if defined(TFT_SCALE) || defined(E32R40T_CONF)
// the 224x288 game screen is scaled uniformly by TFT_WIDTH/224 to fill the
// panel width and is centered vertically
#define SCALED_H          ((288*TFT_WIDTH)/224)
#define SCALED_Y_OFFSET   ((TFT_HEIGHT-SCALED_H)/2)
// max number of output lines a single 8 pixel high tile row expands to
#define SCALED_ROW_LINES  ((8*TFT_WIDTH+223)/224)
#define MAX_TRANSFER      (TFT_WIDTH * SCALED_ROW_LINES * 2)
#if TFT_WIDTH > 320
#error "TFT_SCALE supports panels up to 320 pixels wide"
#endif
#else
#define MAX_TRANSFER      (224 * 8 * 2) // one complete 8x8 tile row at 16 bpp
#endif

// all unused pins must be -1. Otherwise they default to GPIO0 which e.g.
// prevents the use of the faster IOMUX pins
spi_bus_config_t bus_cfg{
    .mosi_io_num = TFT_MOSI,
    .miso_io_num = TFT_MISO,
    .sclk_io_num = TFT_SCLK,
    .quadwp_io_num = -1,
    .quadhd_io_num = -1,
    .data4_io_num = -1,
    .data5_io_num = -1,
    .data6_io_num = -1,
    .data7_io_num = -1,
    .max_transfer_sz = MAX_TRANSFER,
    .flags = SPICOMMON_BUSFLAG_MASTER,
};

#define W16(a)    (a>>8), (a&0xff)    // store 16 bit parameter

static const uint8_t init_cmd[] = {
#if defined(TFT_ST7796)
  0x11, 0,                          // Exit Sleep
  0xff, 120,                        // 120ms delay
  0xF0, 1, 0xC3,                    // Command set control, enable part 1
  0xF0, 1, 0x96,                    // Command set control, enable part 2
#ifdef TFT_VFLIP
  0x36, 1, TFT_MAC^0xc0,            // Memory Access Control
#else
  0x36, 1, TFT_MAC,                 // Memory Access Control
#endif
  0x3A, 1, 0x55,                    // 16 bit color
  0xB4, 1, 0x01,                    // 1-dot inversion
  0xB6, 3, 0x80, 0x02, 0x3B,        // Display Function Control
  0xE8, 8, 0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33, // Display output ctrl adjust
  0xC1, 1, 0x06,                    // Power control 2
  0xC2, 1, 0xA7,                    // Power control 3
  0xC5, 1, 0x18,                    // VCOM control
  0xff, 120,                        // 120ms delay
  0xE0, 14, 0xF0, 0x09, 0x0B, 0x06, 0x04, 0x15, 0x2F, // Set Gamma
    0x54, 0x42, 0x3C, 0x17, 0x14, 0x18, 0x1B,
  0xE1, 14, 0xE0, 0x09, 0x0B, 0x06, 0x04, 0x03, 0x2B, // Set Gamma
    0x43, 0x42, 0x3B, 0x16, 0x14, 0x17, 0x1B,
  0xff, 120,                        // 120ms delay
  0xF0, 1, 0x3C,                    // Command set control, disable part 1
  0xF0, 1, 0x69,                    // Command set control, disable part 2
  0xff, 120,                        // 120ms delay
  0x29, 0,                          // Display on
  0xff, 50,                         // 50ms delay
  0x00                              // End of list
#elif defined(TFT_ILI9341)
  0xEF, 3, 0x03, 0x80, 0x02,
  0xCF, 3, 0x00, 0xC1, 0x30,
  0xED, 4, 0x64, 0x03, 0x12, 0x81,
  0xE8, 3, 0x85, 0x00, 0x78,
  0xCB, 5, 0x39, 0x2C, 0x00, 0x34, 0x02,
  0xF7, 1, 0x20,
  0xEA, 2, 0x00, 0x00,
  0xC0, 1, 0x23,                    // Power control VRH[5:0]
  0xC1, 1, 0x10,                    // Power control SAP[2:0];BT[3:0]
  0xC5, 2, 0x3e, 0x28,              // VCM control
  0xC7, 1, 0x86,                    // VCM control2
#ifdef TFT_VFLIP
  0x36, 1, TFT_MAC^0xc0,            // Memory Access Control
#else
  0x36, 1, TFT_MAC,                 // Memory Access Control, with x/y order reversed
#endif
  0x37, 1, 0x00,                    // Vertical scroll zero
  0x3A, 1, 0x55,
  0xB1, 2, 0x00, 0x18,              // Framerate control
  0xB6, 3, 0x08, 0x82, 0x27,        // Display Function Control
  0xF2, 1, 0x00,                    // 3Gamma Function Disable
  0x26, 1, 0x01,                    // Gamma curve selected
  0xE0, 15, 0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, // Set Gamma
    0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00,
  0xE1, 15, 0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, // Set Gamma
    0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F,
  0x11, 0,                          // Exit Sleep
  0xff, 150,                        // 150ms delay
  0x29, 0,                          // Display on
  0xff, 150,                        // 150ms delay
  0x00                              // End of list
#else
  // Init commands for 7789 screens
  0x01, 0,                          // Software reset
  0xff, 150,                        // 150 ms delay
  0x11, 0,                          // Out of sleep mode
  0xff, 10,                         // 10 ms delay
  0x3a, 1, 0x55,                    // Set color mode 16-bit color
  0xff, 10,                         // 10 ms delay
#ifdef TFT_VFLIP
  0x36, 1, 0x00,                    // Mem access ctrl, upside down, RGB
#else
  0x36, 1, 0xc0,                    // Mem access ctrl, upside up, RGB
#endif
  0x2a, 4, W16(0), W16(240),        // Column addr set, XSTART = 0, XEND = 240     
  0x2b, 4, W16(0), W16(320),        // Row addr set, YSTART = 0, YEND = 320
  0x21, 0,                          // INV ON
  0xff, 10,                         // 10 ms delay
  0x13, 0,                          // Normal display on
  0xff, 10,                         // 10 ms delay
  0x29, 0,                          // Main screen turn on
  0xff, 10,                         // 10 ms delay
  0x00                              // End of list
#endif
};


Video::Video() {
#ifdef E32R40T_CONF
  digitalWrite(TFT_BL, LOW);
  pinMode(TFT_BL, OUTPUT);
#endif
  pinMode(TFT_CS, OUTPUT);
  digitalWrite(TFT_CS, HIGH); // Deselect
  pinMode(TFT_DC, OUTPUT);
  digitalWrite(TFT_DC, HIGH); // Data mode

  // allocate a background buffer which is kept untouched during DMA transfer
  dma_buffer = (unsigned char*)heap_caps_malloc(224*8*2, MALLOC_CAP_DMA);

#ifdef TFT_SCALE
  // two buffers for scaled tile rows, one is being filled while the other is transferred
  for(int i=0;i<2;i++)
    scale_buffer[i] = (uint16_t*)heap_caps_malloc(MAX_TRANSFER, MALLOC_CAP_DMA);

  // source pixel for each output column
  for(int x=0;x<TFT_WIDTH;x++)
    scale_xmap[x] = (x*224)/TFT_WIDTH;
#endif

#ifdef E32R40T_CONF
  for(int i=0;i<2;++i)
    scale_buffer[i] = (uint16_t*)heap_caps_malloc(MAX_TRANSFER, MALLOC_CAP_DMA);
  for(int x=0;x<TFT_WIDTH;++x) {
    scale_xmap[x]=x*7/10;
    scaleWeight[x]=min(7,10-(x*7)%10);
  }
  // Deselect XPT2046 before any LCD traffic (shared bus).
  digitalWrite(TFT_TOUCH_CS, HIGH);
  pinMode(TFT_TOUCH_CS, OUTPUT);
  pinMode(TFT_TOUCH_IRQ, INPUT);
#endif

  // 40Mhz is max possible rate with esp32 via the GPIO matrix, 80Mhz
  // requires the display to be connected to the IOMUX pins of the SPI host
  // 40Mhz = 2.5MPix/s. A frame has 64512 pixels
  // -> max 38 frames/s = 25.8ms/frame
#if defined(TFT_SPI_HOST)
  spi_bus_initialize(TFT_SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
  spi_bus_add_device(TFT_SPI_HOST, &if_cfg, &handle);
#elif defined(VSPI_HOST)
  spi_bus_initialize(VSPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
  spi_bus_add_device(VSPI_HOST, &if_cfg, &handle);
#else  
  spi_bus_initialize(SPI1_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
  spi_bus_add_device(SPI1_HOST, &if_cfg, &handle);
#endif

  // trigger hardware reset
  if (TFT_RST >= 0)
  {
    pinMode(TFT_RST, OUTPUT);
    digitalWrite(TFT_RST, LOW);
    delay(100);
    digitalWrite(TFT_RST, HIGH);
    delay(200);
  } else {
    sendCommand(0x01, NULL, 0);
    delay(150);
  }
}

void Video::begin(void) {
#ifdef E32R40T_CONF
  Serial.println("E32R40T before panel initialization");
#endif
#ifdef E32R40T_CONF
  Serial.println("E32R40T LCD initialization");
#endif
  uint8_t cmd;
  const uint8_t *addr = init_cmd;
  while(cmd = *addr++) {
    const uint8_t num = *addr++;
    if(cmd != 0xff) {
      sendCommand(cmd, (uint8_t*)addr, num);
      addr += num;
    } else
      delay(num);
  }

  // write the whole screen of 16 bit words to zero (black)
  digitalWrite(TFT_CS, LOW);
  setAddrWindow(0, 0, TFT_WIDTH, TFT_HEIGHT);

  memset(dma_buffer, 0, TFT_WIDTH*4*2);   // 4 lines per transfer, bytes must be less than 224*8*2
  for(int i=0;i<TFT_HEIGHT/4;i++) {
    transaction.flags = 0;
    transaction.length = TFT_WIDTH*4*16; // Length in bits
    transaction.tx_buffer = (const void *)dma_buffer;
    spi_device_transmit(handle, &transaction);
  }

#ifdef TFT_SCALE
  // set active screen area to the scaled game screen
  setAddrWindow(0, SCALED_Y_OFFSET, TFT_WIDTH, SCALED_H);
#else
  // set active screen area to centered 224x288 pixels
  setAddrWindow(TFT_X_OFFSET, TFT_Y_OFFSET, 224, 288);
#endif

#ifdef E32R40T_CONF
  Serial.println("E32R40T LCD RAM cleared");
#endif
  // enable backlight if pin is specified
#ifdef TFT_BL
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
#endif
}

void Video::write(uint16_t *colors, uint32_t len) {
  if(dma_active) {
    spi_transaction_t* r_trans;
    esp_err_t e = spi_device_get_trans_result(handle, &r_trans, portMAX_DELAY);
    if (e != ESP_OK) 
      printf("[ERROR] SPI device get trans result failed: %d\n", e);
  }

  transaction.flags = 0;
  transaction.length = 16*len; // Length in bits
  transaction.tx_buffer = dma_buffer;
  memcpy(dma_buffer, colors, 2*len);
  esp_err_t e = spi_device_queue_trans(handle, &transaction, portMAX_DELAY);
  if (e != ESP_OK) 
    printf("[ERROR] SPI device queue trans failed: %d\n", e);

  dma_active = 1;
}

// write one 224x8 tile row, the rows of a frame must be written in order 0..35
void Video::writeRow(uint16_t *colors, int row) {
#ifdef E32R40T_CONF
  if (!wideView) {
    write(colors, 224*8);
    return;
  }
  // Separable box coverage. Resample each source line just once,
  // then interpolate only the output lines crossing a source line.
  const auto blend = [](uint16_t a, uint16_t b, unsigned wa) {
    if(a==b) return a;
    a=__builtin_bswap16(a); b=__builtin_bswap16(b);
    const unsigned wb=7-wa;
    const auto div7=[](unsigned n){ return (n*9363u)>>16; };
    return __builtin_bswap16(
      (div7((a>>11)*wa+(b>>11)*wb+3)<<11) |
      (div7(((a>>5)&63)*wa+((b>>5)&63)*wb+3)<<5) |
      div7((a&31)*wa+(b&31)*wb+3));
  };
  for(int r=0;r<8;++r) {
    const uint16_t *src=colors+224*r;
    for(int x=0;x<TFT_WIDTH;++x) {
      const int sx=scale_xmap[x], wx=scaleWeight[x];
      horizontal[r][x]=wx==7 ? src[sx] : blend(src[sx],src[sx+1],wx);
    }
  }
  const int y0=80*row/7,y1=min(80*(row+1)/7,SCALED_H);
  uint16_t *dst=scale_buffer[scaleIndex];
  for(int y=y0;y<y1;++y,dst+=TFT_WIDTH) {
    const int yy=y*7,src=yy/10-8*row,wy=min(7,10-yy%10);
    const uint16_t *a=src<0?previousLine:horizontal[src];
    if(wy==7) memcpy(dst,a,2*TFT_WIDTH);
    else {
      const uint16_t *b=horizontal[src+1];
      for(int x=0;x<TFT_WIDTH;++x) dst[x]=blend(a[x],b[x],wy);
    }
  }
  memcpy(previousLine,horizontal[7],sizeof(previousLine));
  // The other DMA buffer can transmit while this strip is computed.
  flushNative();
  auto &trans=scale_trans[scaleIndex];
  memset(&trans,0,sizeof(trans));
  trans.length=(y1-y0)*TFT_WIDTH*16;
  trans.tx_buffer=scale_buffer[scaleIndex];
  const esp_err_t status=spi_device_queue_trans(handle,&trans,portMAX_DELAY);
  dma_active=status==ESP_OK;
  if(!dma_active) printf("E32R40T scale DMA error %d\n",int(status));
  scaleIndex^=1;
#elif !defined(TFT_SCALE)
  write(colors, 224*8);
#else
  static int idx = 0;        // buffer to be filled next
  static int in_flight = 0;  // number of queued transactions

  // the buffer to be filled was used two transfers ago, make sure that one is done
  if(in_flight == 2) {
    spi_transaction_t* r_trans;
    esp_err_t e = spi_device_get_trans_result(handle, &r_trans, portMAX_DELAY);
    if (e != ESP_OK)
      printf("[ERROR] SPI device get trans result failed: %d\n", e);
    in_flight--;
  }

  // output lines covered by this tile row
  int y0 = (8*row*TFT_WIDTH + 223)/224;
  int y1 = (8*(row+1)*TFT_WIDTH + 223)/224;
  if(y1 > SCALED_H) y1 = SCALED_H;

  // nearest neighbour scaling, repeated lines are copied
  uint16_t *dst = scale_buffer[idx];
  int last_src = -1;
  for(int y=y0;y<y1;y++, dst += TFT_WIDTH) {
    int src_line = (y*224)/TFT_WIDTH - 8*row;
    if(src_line == last_src)
      memcpy(dst, dst - TFT_WIDTH, 2*TFT_WIDTH);
    else {
      const uint16_t *src = colors + 224*src_line;
      for(int x=0;x<TFT_WIDTH;x++)
        dst[x] = src[scale_xmap[x]];
    }
    last_src = src_line;
  }

  memset(&scale_trans[idx], 0, sizeof(spi_transaction_t));
  scale_trans[idx].length = 16*TFT_WIDTH*(y1-y0); // Length in bits
  scale_trans[idx].tx_buffer = scale_buffer[idx];
  esp_err_t e = spi_device_queue_trans(handle, &scale_trans[idx], portMAX_DELAY);
  if (e != ESP_OK)
    printf("[ERROR] SPI device queue trans failed: %d\n", e);

  in_flight++;
  idx ^= 1;
#endif
}

#ifdef E32R40T_CONF
void Video::flushNative() {
  if (!dma_active) return;
  spi_transaction_t *result;
  spi_device_get_trans_result(handle, &result, portMAX_DELAY);
  dma_active = false;
}

bool Video::readTouch(int &x, int &y) {
  if (digitalRead(TFT_TOUCH_IRQ) != LOW) return false;
  if(!touchHandle) {
    spi_device_interface_config_t tc = {};
    tc.clock_speed_hz=2000000;
    tc.mode=0;
    tc.spics_io_num=-1;
    tc.queue_size=1;
    const esp_err_t status=spi_bus_add_device(TFT_SPI_HOST,&tc,&touchHandle);
    Serial.printf("E32R40T touch SPI device status %d\n",int(status));
    if(status!=ESP_OK) return false;
  }
  flushNative();
  touchInterrupted=true;
  digitalWrite(TFT_CS, HIGH);
  const auto convert = [&](uint8_t cmd)->int {
    spi_transaction_t t = {};
    t.flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA;
    t.length = 24;
    t.tx_data[0] = cmd;  // PD=00: return to PENIRQ mode after conversion
    digitalWrite(TFT_TOUCH_CS,LOW);
    const esp_err_t result=spi_device_polling_transmit(touchHandle, &t);
    digitalWrite(TFT_TOUCH_CS,HIGH);
    if (result != ESP_OK) return -1;
    return ((int(t.rx_data[1]) << 8) | t.rx_data[2]) >> 3 & 0xfff;
  };
  if (convert(0xd0) < 0) return false; // let the first conversion settle
  int xs[3], ys[3];
  for (int i=0;i<3;++i) {
    xs[i]=convert(0xd0);
    ys[i]=convert(0x90);
    if (xs[i]<0 || ys[i]<0) return false;
  }
  const auto median = [](int a,int b,int c){return a+b+c-min(a,min(b,c))-max(a,max(b,c));};
  x=median(xs[0],xs[1],xs[2]);
  y=median(ys[0],ys[1],ys[2]);
  return digitalRead(TFT_TOUCH_IRQ)==LOW && x>10 && x<4085 && y>10 && y<4085;
}

void Video::fillRect(int x,int y,int w,int h,uint16_t color) {
  flushNative();
  if (w<=0 || h<=0) return;
  digitalWrite(TFT_CS,LOW);
  setAddrWindow(x,y,w,h);
  // Fit even a full-width four-line strip in the native DMA buffer.
  const int strips = min(h,4);
  auto pixels = reinterpret_cast<uint16_t*>(dma_buffer);
  for (int i=0;i<w*strips;++i) pixels[i]=color;
  for (int j=0;j<h;j+=strips) {
    spi_transaction_t trans = {};
    trans.length = 16*w*min(strips,h-j);
    trans.tx_buffer = dma_buffer;
    spi_device_transmit(handle,&trans);
  }
}

void Video::beginFrame(bool wide, bool clear) {
  flushNative();
  wideView = wide && scale_buffer[0] && scale_buffer[1];
  if (clear) fillRect(0,0,TFT_WIDTH,TFT_HEIGHT,0);
  resumeFrame(0);
}

void Video::resumeAfterTouch(int row) {
  if(touchInterrupted) resumeFrame(row);
}

void Video::resumeFrame(int row) {
  touchInterrupted=false;
  flushNative();
  digitalWrite(TFT_CS,LOW);
  if(wideView) {
    const int y=80*row/7;
    setAddrWindow(0,SCALED_Y_OFFSET+y,TFT_WIDTH,SCALED_H-y);
  } else setAddrWindow(TFT_X_OFFSET,TFT_Y_OFFSET+8*row,224,288-8*row);
}
#endif

void Video::sendCommand(uint8_t commandByte, uint8_t *dataBytes, uint8_t numDataBytes) {
  digitalWrite(TFT_CS, LOW);
  writeCommand(commandByte);
  for(int i=0;i<numDataBytes;i++)
    write8(dataBytes[i]);
  digitalWrite(TFT_CS, HIGH);
}

void Video::writeCommand(uint8_t cmd) {
  digitalWrite(TFT_DC, LOW);
  write8(cmd);
  digitalWrite(TFT_DC, HIGH);
}

void Video::setAddrWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
  writeCommand(0x2A); // Column address set, same command for ili9341 and st7789
  write16(x);
  write16(x + w - 1);

  writeCommand(0x2B); // Row address set, same command for ili9341 and st7789
  write16(y);
  write16(y + h - 1);

  writeCommand(0x2C); // Write to RAM, same command for ili9341 and st7789
}

void Video::write16(uint16_t data) {
  transaction.flags = SPI_TRANS_USE_TXDATA;
  transaction.length = 16; // Length in bits
  transaction.rxlength = 0;
  transaction.tx_data[0] = ((data >> 8) & 0xFF);
  transaction.tx_data[1] = data & 0xFF;

  spi_device_transmit(handle, &transaction);
}

void Video::write8(uint8_t data) {
  transaction.flags = SPI_TRANS_USE_TXDATA;
  transaction.length = 8; // Length in bits
  transaction.rxlength = 0;
  transaction.tx_data[0] = data;

  spi_device_transmit(handle, &transaction);
}
