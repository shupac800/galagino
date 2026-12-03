#pragma once
#include <stdint.h>
#define MAPPY_BUTTON_LEFT 0x01
#define MAPPY_BUTTON_RIGHT 0x02
#define MAPPY_BUTTON_FIRE 0x10
#define MAPPY_BUTTON_START 0x20
#define MAPPY_BUTTON_COIN 0x40
#ifdef __cplusplus
extern "C" {
#endif
void mappy_port_reset(void);
void mappy_port_frame(uint8_t keys);
void mappy_port_prepare(void);
void mappy_port_row(int row,uint16_t *pixels);
const uint16_t *mappy_port_logo(void);
void mappy_port_audio(uint8_t regs[64],uint8_t *enabled);
const int8_t *mappy_port_wave(uint8_t waveform);
unsigned mappy_port_ready(void);
unsigned mappy_port_title(void);
#ifndef ARDUINO
unsigned mappy_port_pc(int sub);
uint8_t mappy_port_peek(uint16_t address);
#endif
#ifdef __cplusplus
}
#endif
