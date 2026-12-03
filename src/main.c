/* #include "pico/stdlib.h"
#include "sd_music.h"
#include "led.h"
#include <stdio.h>

static int16_t audio_buffer[4096];

int main(void) {
    stdio_init_all();
    sleep_ms(2000);

    // Initialize both peripherals
    init_sdcard_io();
    init_led();

    // Test LED colors and volume levels
    test_led();
    test_led_level();

    // Open WAV file
    if (open_music() != 0) {
        printf("Failed to open music\n");

        while (true) {
            sleep_ms(1000);
        }
    }

    printf("Music opened successfully!\n");

    uint32_t sample_rate = get_sample_rate();
    uint16_t channels = get_channels();

    uint32_t total_samples = 0;
    int samples_read;

    while (1) {
        uint64_t start = time_us_64();

        samples_read = read_music(audio_buffer, 4096);

        if (samples_read < 0) {
            printf("Audio read error!\n");
            break;
        }

        if (samples_read == 0) {
            printf("End of song!\n");
            break;
        }

        total_samples += samples_read;

        // Update LEDs based on audio amplitude
        update_led_audio(audio_buffer, samples_read);

        // Match the approximate duration of the audio
        uint64_t duration =
            ((uint64_t)samples_read * 1000000)
            / (sample_rate * channels);

        uint64_t elapsed = time_us_64() - start;

        if (elapsed < duration) {
            sleep_us(duration - elapsed);
        }
    }

    printf("Total samples: %lu\n",
           (unsigned long)total_samples);

    close_music();
    clear_led();

    while (true) {
        sleep_ms(1000);
    }
} */

#include "pico/stdlib.h"
#include "sd_music.h"
#include <stdio.h>

int main(void) {
    stdio_init_all();
    sleep_ms(2000);

    printf("Testing SD card...\n");

    init_sdcard_io();

    if (open_music() == 0) {
        printf("SD card and WAV file opened successfully!\n");
        close_music();
    } else {
        printf("Failed to open music!\n");
    }

    while (1) {
        sleep_ms(1000);
    }
}