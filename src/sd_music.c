#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "ff.h"
#include "diskio.h"
#include "sd_music.h"
#include <stdio.h>
#include <string.h>

/*******************************************************************/

#define SD_MISO 24
#define SD_CS   25
#define SD_SCK  30
#define SD_MOSI 27

extern spi_inst_t *sd;

static FATFS music_fs;
static FIL music_file;

static uint32_t audio_remaining;
static uint32_t wav_sample_rate;
static uint16_t wav_channels;
static bool music_open = false;

/*******************************************************************/

void init_spi_sdcard() {
    spi_init(sd, 400000);

    spi_set_format(sd, 8, SPI_CPOL_0,
                   SPI_CPHA_0, SPI_MSB_FIRST);

    gpio_set_function(SD_MISO, GPIO_FUNC_SPI);
    gpio_set_function(SD_SCK, GPIO_FUNC_SPI);
    gpio_set_function(SD_MOSI, GPIO_FUNC_SPI);

    gpio_init(SD_CS);
    gpio_put(SD_CS, 1);
    gpio_set_dir(SD_CS, GPIO_OUT);
}

void disable_sdcard() {
    gpio_put(SD_CS, 1);

    gpio_set_function(SD_MOSI, GPIO_FUNC_SPI);

    uint8_t data = 0xFF;
    spi_write_blocking(sd, &data, 1);

    gpio_set_function(SD_MOSI, GPIO_FUNC_SIO);
    gpio_put(SD_MOSI, 1);
    gpio_set_dir(SD_MOSI, GPIO_OUT);
}

void enable_sdcard() {
    gpio_set_function(SD_MOSI, GPIO_FUNC_SPI);
    gpio_put(SD_CS, 0);
}

void sdcard_io_high_speed() {
    spi_set_baudrate(sd, 12000000);
}

void init_sdcard_io() {
    init_spi_sdcard();
    disable_sdcard();
}

int read_wav_header(FIL *file) {
    uint8_t header[12];
    uint8_t chunk[8];
    uint8_t format[16];
    UINT bytes_read;
    uint32_t chunk_size;
    int format_valid = 0;

    if (f_read(file, header, 12, &bytes_read) != FR_OK
        || bytes_read != 12) {
        return -1;
    }

    if (memcmp(header, "RIFF", 4) != 0 ||
        memcmp(header + 8, "WAVE", 4) != 0) {
        return -1;
    }

    while (1) {
        if (f_read(file, chunk, 8, &bytes_read) != FR_OK
            || bytes_read != 8) {
            return -1;
        }

        chunk_size = (uint32_t)chunk[4]
                   | ((uint32_t)chunk[5] << 8)
                   | ((uint32_t)chunk[6] << 16)
                   | ((uint32_t)chunk[7] << 24);

        if (memcmp(chunk, "fmt ", 4) == 0) {
            if (chunk_size < 16) {
                return -1;
            }

            if (f_read(file, format, 16, &bytes_read) != FR_OK
                || bytes_read != 16) {
                return -1;
            }

            uint16_t audio_format = format[0] | (format[1] << 8);
            uint16_t channels = format[2] | (format[3] << 8);

            uint32_t sample_rate = (uint32_t)format[4]
                                 | ((uint32_t)format[5] << 8)
                                 | ((uint32_t)format[6] << 16)
                                 | ((uint32_t)format[7] << 24);

            uint16_t bits = format[14] | (format[15] << 8);

            printf("Channels: %u\n", channels);
            printf("Sample rate: %lu Hz\n",
                   (unsigned long)sample_rate);
            printf("Bits per sample: %u\n", bits);

            if (audio_format != 1 || bits != 16 ||
                (channels != 1 && channels != 2)) {
                return -1;
            }

            wav_sample_rate = sample_rate;
            wav_channels = channels;

            format_valid = 1;
            chunk_size -= 16;
        }

        else if (memcmp(chunk, "data", 4) == 0) {
            if (!format_valid) {
                return -1;
            }

            audio_remaining = chunk_size;
            printf("Audio data found!\n");
            printf("Audio size: %lu bytes\n",
                   (unsigned long)chunk_size);

            return 0;
        }

        if (f_lseek(file, f_tell(file) + chunk_size
                    + (chunk_size & 1)) != FR_OK) {
            return -1;
        }
    }
}

void test_sdcard() {
    FATFS fs;
    FIL file;
    FRESULT result;
    UINT bytes_read;
    uint8_t buffer[512];

    result = f_mount(&fs, "", 1);

    if (result != FR_OK) {
        printf("Mount failed: %d\n", result);
        return;
    }

    printf("SD card mounted successfully!\n");

    result = f_open(&file, "song.WAV", FA_READ);

    if (result != FR_OK) {
        printf("File open failed: %d\n", result);
        f_mount(NULL, "", 0);
        return;
    }

    printf("song.WAV opened successfully!\n");

    if (read_wav_header(&file) != 0) {
        printf("Invalid WAV header\n");
        f_close(&file);
        f_mount(NULL, "", 0);
        return;
    }

    result = f_read(&file, buffer, sizeof(buffer),
                    &bytes_read);

    if (result == FR_OK) {
        printf("Read %u bytes\n", bytes_read);
    } else {
        printf("Read failed: %d\n", result);
    }

    f_close(&file);
    f_mount(NULL, "", 0);
}

DWORD get_fattime(void) {
    return ((DWORD)(2026 - 1980) << 25)
         | ((DWORD)12 << 21)
         | ((DWORD)2 << 16);
}

int open_music(void) {
    FRESULT result;

    if (music_open) {
        return -1;
    }

    printf("Mounting SD card...\n");

    result = f_mount(&music_fs, "", 1);

    if (result != FR_OK) {
        printf("Mount failed: %d\n", result);
        return -1;
    }

    printf("SD card mounted successfully!\n");

    result = f_open(&music_file, "song.WAV", FA_READ);

    if (result != FR_OK) {
        printf("File open failed: %d\n", result);
        f_mount(NULL, "", 0);
        return -1;
    }

    printf("song.WAV found!\n");

    if (read_wav_header(&music_file) != 0) {
        printf("Invalid WAV header!\n");
        f_close(&music_file);
        f_mount(NULL, "", 0);
        return -1;
    }

    music_open = true;

    return 0;
}

int read_music(int16_t *buffer, UINT num_samples) {
    UINT bytes_read;
    UINT bytes_requested;

    if (!music_open) {
        return -1;
    }

    if (audio_remaining == 0) {
        return 0;
    }

    bytes_requested = num_samples * sizeof(int16_t);

    if (bytes_requested > audio_remaining) {
        bytes_requested = audio_remaining;
    }

    if (f_read(&music_file, buffer, bytes_requested,
               &bytes_read) != FR_OK) {
        return -1;
    }

    if (bytes_read != bytes_requested) {
        return -1;
    }

    audio_remaining -= bytes_read;

    return bytes_read / sizeof(int16_t);
}

void close_music(void) {
    if (music_open) {
        f_close(&music_file);
        f_mount(NULL, "", 0);
        music_open = false;
    }
}

uint32_t get_sample_rate(void) {
    return wav_sample_rate;
}

uint16_t get_channels(void) {
    return wav_channels;
}