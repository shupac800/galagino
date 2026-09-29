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

private:
  void setAddrWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h);
  void sendCommand(uint8_t commandByte, uint8_t *dataBytes, uint8_t numDataBytes);
  void writeCommand(uint8_t cmd);
  void write8(uint8_t u8);
  void write16(uint16_t u16);

protected:
  spi_device_handle_t handle;
  spi_transaction_t transaction;
  unsigned char *dma_buffer;  // use a second buffer for dma transfers
  uint16_t *scale_buffer[2];  // double buffered scaled tile rows
  spi_transaction_t scale_trans[2];
  uint8_t scale_xmap[320];    // source column for each output column
};

#endif // VIDEO_H
