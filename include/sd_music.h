#ifndef SD_MUSIC_H
#define SD_MUSIC_H

#include <stdint.h>
#include "ff.h"

void init_spi_sdcard(void);
void disable_sdcard(void);
void enable_sdcard(void);
void sdcard_io_high_speed(void);
void init_sdcard_io(void);

void test_sdcard(void);

int open_music(void);
int read_music(int16_t *buffer, UINT num_samples);
void close_music(void);

uint32_t get_sample_rate(void);
uint16_t get_channels(void);

#endif