/*
 */

#ifndef VIDEO_H
#define VIDEO_H

#include <driver/spi_master.h>

class Video {
public:
  Video();

  void begin(void);
  void write(uint16_t *colors, uint32_t len);
  void writeRow(uint16_t *colors, int row);
#ifdef E32R40T_CONF
  bool readTouch(int &x, int &y);
  void beginFrame(bool wide, bool clear);
  void resumeFrame(int row);
  void resumeAfterTouch(int row);
  void finishFrame() { flushNative(); }
  void fillRect(int x, int y, int w, int h, uint16_t color);
#endif

private:
  void setAddrWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h);
  void sendCommand(uint8_t commandByte, uint8_t *dataBytes, uint8_t numDataBytes);
  void writeCommand(uint8_t cmd);
  void write8(uint8_t u8);
  void write16(uint16_t u16);
#ifdef E32R40T_CONF
  void flushNative();
  spi_device_handle_t touchHandle = nullptr;
  bool wideView = false;
  bool touchInterrupted = false;
  uint8_t scaleWeight[320];
  uint8_t scaleIndex = 0;
  uint16_t previousLine[320];
  uint16_t horizontal[8][320];
#endif
  bool dma_active = false;

protected:
  spi_device_handle_t handle;
  spi_transaction_t transaction;
  unsigned char *dma_buffer;  // use a second buffer for dma transfers
  uint16_t *scale_buffer[2];  // double buffered scaled tile rows
  spi_transaction_t scale_trans[2];
  uint8_t scale_xmap[320];    // source column for each output column
};

#endif // VIDEO_H
