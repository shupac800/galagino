#ifndef _CONFIG_H_
#define _CONFIG_H_

// disable e.g. if roms are missing
#define ENABLE_PACMAN
#define ENABLE_GALAGA
// #define ENABLE_DKONG
// #define ENABLE_FROGGER
#define ENABLE_DIGDUG
#if defined(E32R40T_CONF) && defined(E32R40T_MAPPY)
#define ENABLE_MAPPY
#endif
// #define ENABLE_1942

#if !defined(ENABLE_PACMAN) && !defined(ENABLE_GALAGA) && !defined(ENABLE_DKONG) && !defined(ENABLE_FROGGER) && !defined(ENABLE_DIGDUG) && !defined(ENABLE_1942)
#error "At least one machine has to be enabled!"
#endif

// check if only one machine is enabled
#if (( defined(ENABLE_PACMAN) && !defined(ENABLE_GALAGA) && !defined(ENABLE_DKONG) && !defined(ENABLE_FROGGER) && !defined(ENABLE_DIGDUG) && !defined(ENABLE_1942)) || \
     (!defined(ENABLE_PACMAN) &&  defined(ENABLE_GALAGA) && !defined(ENABLE_DKONG) && !defined(ENABLE_FROGGER) && !defined(ENABLE_DIGDUG) && !defined(ENABLE_1942)) || \
     (!defined(ENABLE_PACMAN) && !defined(ENABLE_GALAGA) &&  defined(ENABLE_DKONG) && !defined(ENABLE_FROGGER) && !defined(ENABLE_DIGDUG) && !defined(ENABLE_1942)) || \
     (!defined(ENABLE_PACMAN) && !defined(ENABLE_GALAGA) && !defined(ENABLE_DKONG) &&  defined(ENABLE_FROGGER) && !defined(ENABLE_DIGDUG) && !defined(ENABLE_1942)) || \
     (!defined(ENABLE_PACMAN) && !defined(ENABLE_GALAGA) && !defined(ENABLE_DKONG) && !defined(ENABLE_FROGGER) &&  defined(ENABLE_DIGDUG) && !defined(ENABLE_1942)) || \
     (!defined(ENABLE_PACMAN) && !defined(ENABLE_GALAGA) && !defined(ENABLE_DKONG) && !defined(ENABLE_FROGGER) && !defined(ENABLE_DIGDUG) &&  defined(ENABLE_1942)))
  #define SINGLE_MACHINE
#endif

// game config

#define MASTER_ATTRACT_MENU_TIMEOUT  20000   // start games randomly while sitting idle in menu for 20 seconds, undefine to disable
#define MASTER_ATTRACT_GAME_TIMEOUT  60000   // return to menu after 60 seconds of an attract-started game, undefine to disable

#include "dip_switches.h"

// #define CHEAP_YELLOW_DISPLAY_CONF
#if !defined(E32R40T_CONF)
#define E32R35T_CONF   // Default: LCDwiki 3.5" 320x480 ESP32-32E display
#endif

#if defined(E32R35T_CONF) || defined(E32R40T_CONF)

// Both boards use the same ST7796 SPI pinout. The 4-inch touch
// controller shares this bus and must stay deselected.
#if defined(E32R40T_CONF)
// E32R35T and E32R40T share the native HSPI routing. Use the slower
// fallback if a particular TFT cannot reliably run at 80 MHz.
#ifdef E32R40T_SAFE_SPI
#define TFT_SPICLK 40000000
#else
#define TFT_SPICLK 80000000
#endif
#define TFT_TOUCH_CS 33
#define TFT_TOUCH_IRQ 36
#ifndef SINGLE_MACHINE
#define E32R40T_DEMO_UI
#undef MASTER_ATTRACT_GAME_TIMEOUT  // title-specific loop markers replace the timer
#endif
#else
#define TFT_SPICLK 80000000   // 80 MHz, requires the IOMUX pins of the SPI host
#endif
#define TFT_SPI_HOST HSPI_HOST // IO12-15 are the HSPI IOMUX pins

#define TFT_MISO 12
#define TFT_MOSI 13
#define TFT_SCLK 14

#define TFT_CS 15
#define TFT_DC 2
#define TFT_RST -1  // LCD reset is tied to EN
#define TFT_BL 27
#define TFT_ST7796
// #define TFT_VFLIP   // define for upside down

// panel size and offset of the 224x288 game area centered inside it
#define TFT_WIDTH  320
#define TFT_HEIGHT 480
#define TFT_X_OFFSET 48
#define TFT_Y_OFFSET 96

// Keep the native 224x288 image for 60 Hz updates at 80 MHz SPI.
// Define TFT_SCALE to fill the panel width (320x411) at roughly 30 Hz instead.
// #define TFT_SCALE

// audio config
#define MASTER_VOLUME 64 // master volume scaler, default 64 (max), range 1-64
#define SND_LEFT_CHANNEL // Use GPIO 26 for audio
#define SND_EN_PIN 4     // audio amplifier enable, active low

// On-board RGB LED is active low; setup drives every channel high to keep it off.
#define RGB_LED_RED_PIN   22
#define RGB_LED_GREEN_PIN 16
#define RGB_LED_BLUE_PIN  17

#define NUNCHUCK_INPUT

// I2C connector
#define NUNCHUCK_SDA 32
#define NUNCHUCK_SCL 25

#define NUNCHUCK_MOVE_THRESHOLD 30 // This is the dead-zone for where minor movements on the stick will not be considered valid movements

// Pins used for buttons
#define BTN_START_PIN 0 //This is the "boot" button

#elif !defined(CHEAP_YELLOW_DISPLAY_CONF) // Config as it was before

// video config
#define TFT_SPICLK  40000000    // 40 Mhz. Some displays cope with 80 Mhz

#define TFT_CS   5
#define TFT_DC  32
#define TFT_RST 27
#define TFT_BL  13    // don't set if backlight is hard wired
#define TFT_ILI9341   // define for ili9341, otherwise st7789
#define TFT_VFLIP     // define for upside down

// x and y offset of 224x288 pixels inside the 240x320 screen
#define TFT_X_OFFSET  8
#define TFT_Y_OFFSET 16

#define LED_PIN        16   // pin used for optional WS2812 stripe
#define LED_BRIGHTNESS 50   // range 0..255

// audio config
#define MASTER_VOLUME  64   // master volume scaler, default 64 (max), range 1-64
// #define SND_DIFF   // set to output differential audio on GPIO25 _and_ inverted on GPIO26

// Pins used for buttons
#define BTN_START_PIN  22
#define BTN_COIN_PIN   21   // if this is not defined, then start will act as coin & start
#define BTN_LEFT_PIN   33
#define BTN_RIGHT_PIN  14
#define BTN_DOWN_PIN   15
#define BTN_UP_PIN      4
#define BTN_FIRE_PIN   12

#else                       // Cheap Yellow Display Conf

// video config
#define TFT_SPICLK 40000000 // 40 Mhz. Some displays cope with 80 Mhz

#define TFT_MISO 12
#define TFT_MOSI 13
#define TFT_SCLK 14

#define TFT_CS 15
#define TFT_DC 2
#define TFT_RST -1
#define TFT_BL 21   // don't set if backlight is hard wired
#define TFT_ILI9341 // define for ili9341, otherwise st7789
// #define TFT_VFLIP   // define for upside down

// #define TFT_MAC  0x20  // some CYD need this to rotate properly and have correct colors

// x and y offset of 224x288 pixels inside the 240x320 screen
#define TFT_X_OFFSET 8
#define TFT_Y_OFFSET 16

#define LED_PIN 16        // pin used for optional WS2812 stripe
#define LED_BRIGHTNESS 50 // range 0..255

// audio config (leave both commented out for GPIO 25 for Audio)
#define MASTER_VOLUME 64 // master volume scaler, default 64 (max), range 1-64
// #define SND_DIFF   // set to output differential audio on GPIO25 _and_ inverted on GPIO26
#define SND_LEFT_CHANNEL // Use GPIO 26 for audio

#define NUNCHUCK_INPUT

#define NUNCHUCK_SDA 22
#define NUNCHUCK_SCL 27

#define NUNCHUCK_MOVE_THRESHOLD 30 // This is the dead-zone for where minor movements on the stick will not be considered valid movements

// Pins used for buttons
#define BTN_START_PIN 0 //This is the "boot" button
// #define BTN_COIN_PIN 21 // if this is not defined, then start will act as coin & start

#endif // board selection

#endif // _CONFIG_H_
