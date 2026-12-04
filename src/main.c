/*
 * main.c  -  Combined Pitch Perfect Audio Output & TFT LCD Visualizer
 *
 * Core 0 (Audio & Serial Control):
 *   On power-up it plays:
 *     Stage 1: 440 Hz sine wave for 1.5 s, then an 880 Hz tone
 *     Stage 2: the PCM sample array (Twinkle Twinkle, first line)
 *   Then it waits for keys on the serial terminal (115200 baud, USB):
 *     1 = sine wave    2 = PCM array    3 = song.WAV from the SD card    4 = LED test
 *
 * Core 1 (TFT LCD Display):
 *   Continuously renders the scrolling waveform and 32-band frequency visualizer
 *   at ~30 FPS without being blocked by audio playback.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>

#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/spi.h"

#include "audio_pwm.h"
#include "audio_player.h"
#include "pcm_sample.h"
#include "lcd.h"
#include "sd_music.h"
#include "led.h"
#include "spi_bus.h"
#include <stdatomic.h>
#include <string.h>
#include "pico/mutex.h"

#define VIS_SAMPLES 512

auto_init_mutex(vis_mutex);

static int16_t vis_audio[VIS_SAMPLES];
static uint32_t vis_rate = 44100;


/******************************************/
// TFT PIN CONFIGURATION

#define PIN_SDI    3
#define PIN_CS     4
#define PIN_SCK    2
#define PIN_DC     6
#define PIN_nRESET 5

#define SCREEN_W 240
#define SCREEN_H 320

// RGB565 COLORS
#define BLACK   0x0000
#define WHITE   0xFFFF
#define CYAN    0x07FF
#define GREEN   0x07E0
#define PURPLE  0x801F

#define PI 3.14159265f

#define WAVE_SAMPLES 240
#define NUM_BANDS 32

#define SCREEN_WIDTH 240
#define WAVE_HEIGHT 100
#define WAVE_Y_OFFSET 48

uint16_t wave_buffer[WAVE_HEIGHT][SCREEN_WIDTH];
static atomic_bool music_playing = false;

/******************************************/
// AUDIO PLAYBACK STAGES (CORE 0)

static void stage1_sine(void)
{
    printf("Stage 1: sine wave\n");
    audio_player_play_tone(440, 1500, 20000);
    sleep_ms(200);
    audio_player_play_tone(880, 1000, 20000);
}

static void stage2_pcm(void)
{
    printf("Stage 2: PCM array (%d samples @ %d Hz)\n", PCM_SAMPLE_COUNT, PCM_SAMPLE_RATE);
    audio_player_play_pcm(pcm_sample, PCM_SAMPLE_COUNT, PCM_SAMPLE_RATE);
}

/* ------------------------------------------------------------------------
 * Stage 3: play song.WAV from the SD card (sd_music.c), with the LED meter.
 * sd_music gives interleaved 16-bit samples; the audio player wants mono.
 * ------------------------------------------------------------------------ */

static size_t wav_read_cb(int16_t *dst,
                          size_t max, void *ctx)
{
    (void)ctx;

    static int16_t raw[1024];

    uint16_t ch = get_channels();
    size_t want = max * ch;

    if (want > sizeof raw / sizeof raw[0])
        want = sizeof raw / sizeof raw[0];

    want -= want % ch;

    int got = read_music(raw, (UINT)want);

    if (got <= 0)
        return 0;

    // Update LEDs using real audio
    update_led_audio(raw, (uint32_t)got);

    // Convert stereo to mono
    size_t n = audio_convert_to_mono16(
        (const uint8_t *)raw,
        (size_t)got * 2,
        ch, 16, dst
    );

    // Share audio samples with LCD
    size_t copy_n = n;

    if (copy_n > VIS_SAMPLES)
        copy_n = VIS_SAMPLES;

    mutex_enter_blocking(&vis_mutex);

    memcpy(vis_audio, dst,
           copy_n * sizeof(int16_t));

    for (size_t i = copy_n; i < VIS_SAMPLES; i++)
        vis_audio[i] = 0;

    vis_rate = get_sample_rate();

    mutex_exit(&vis_mutex);

    return n;
}



static void stage3_wav(void)
{
    if (open_music() != 0) {
        printf("Failed to open song.WAV\n");
        return;
    }

    printf("Stage 3: song.WAV (%lu Hz, %u ch)\n",
           (unsigned long)get_sample_rate(),
           get_channels());

    // Start LCD animation
    atomic_store(&music_playing, true);

    // Play music and update LEDs
    audio_player_play_stream(get_sample_rate(),
                             wav_read_cb, NULL);

    // Stop LCD animation
    atomic_store(&music_playing, false);

    close_music();
    clear_led();

    printf("underruns: %lu (0 = no skipping)\n",
           (unsigned long)audio_pwm_underruns());
}


/******************************************/
// SPI LCD INITIALIZATION (CORE 1)

static void init_spi_lcd(void)
{
    gpio_set_function(PIN_CS, GPIO_FUNC_SIO);
    gpio_set_function(PIN_DC, GPIO_FUNC_SIO);
    gpio_set_function(PIN_nRESET, GPIO_FUNC_SIO);

    gpio_set_dir(PIN_CS, GPIO_OUT);
    gpio_set_dir(PIN_DC, GPIO_OUT);
    gpio_set_dir(PIN_nRESET, GPIO_OUT);

    gpio_put(PIN_CS, 1);
    gpio_put(PIN_DC, 0);
    gpio_put(PIN_nRESET, 1);

    gpio_set_function(PIN_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SDI, GPIO_FUNC_SPI);

    // SPI0 itself is set up by spi_bus_init() in main() and shared with
    // the SD card; the LCD's speed (24 MHz) is applied when it takes the bus.
}

/******************************************/
// DRAWING HELPER FUNCTIONS

// Draw a filled rectangle
static void fill_rect(int x, int y, int w, int h, uint16_t color)
{
    for (int i = x; i < x + w; i++) {
        for (int j = y; j < y + h; j++) {
            if (i >= 0 && i < SCREEN_W &&
                j >= 0 && j < SCREEN_H) {
                LCD_DrawPoint(i, j, color);
            }
        }
    }
}

// Draw a line using Bresenham's algorithm
static void draw_line(int x0, int y0,
                      int x1, int y1,
                      uint16_t color)
{
    int dx = abs(x1 - x0);
    int dy = abs(y1 - y0);

    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;

    int err = dx - dy;

    while (1) {
        if (x0 >= 0 && x0 < SCREEN_W &&
            y0 >= 0 && y0 < SCREEN_H) {
            LCD_DrawPoint(x0, y0, color);
        }

        if (x0 == x1 && y0 == y1)
            break;

        int e2 = 2 * err;

        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }

        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/******************************************/
// MOCK AUDIO DATA


static int16_t lcd_audio[VIS_SAMPLES];
static uint32_t lcd_rate = 44100;

// Get a safe copy of the latest audio samples
static void get_visual_audio(void)
{
    mutex_enter_blocking(&vis_mutex);

    memcpy(lcd_audio, vis_audio,
           sizeof(lcd_audio));

    lcd_rate = vis_rate;

    mutex_exit(&vis_mutex);
}

// Generate waveform from actual music
static void generate_waveform(float samples[])
{
    for (int i = 0; i < WAVE_SAMPLES; i++) {

        int index = i * VIS_SAMPLES / WAVE_SAMPLES;

        samples[i] = lcd_audio[index] / 32768.0f;
    }
}

// Generate frequency bars from actual music
static void generate_bands(float bands[])
{
    for (int b = 0; b < NUM_BANDS; b++) {

        // Frequencies from bass to treble
        float freq = 80.0f *
            powf(125.0f,
                 (float)b / (NUM_BANDS - 1));

        float target = 0.0f;

        if (freq < lcd_rate / 2.0f) {

            float omega = 2.0f * PI *
                          freq / lcd_rate;

            float coeff = 2.0f * cosf(omega);

            float s1 = 0.0f;
            float s2 = 0.0f;

            for (int i = 0; i < VIS_SAMPLES; i++) {

                float sample =
                    lcd_audio[i] / 32768.0f;

                float s0 = sample +
                           coeff * s1 - s2;

                s2 = s1;
                s1 = s0;
            }

            float power = s1 * s1 + s2 * s2
                          - coeff * s1 * s2;

            target = 8.0f *
                sqrtf(fmaxf(power, 0.0f))
                / VIS_SAMPLES;

            if (target > 1.0f)
                target = 1.0f;
        }

        // Smooth the movement of the bars
        bands[b] = bands[b] * 0.4f
                 + target * 0.6f;
    }
}


/******************************************/
// DRAW LINE INSIDE WAVEFORM BUFFER

void draw_buffer_line(int x0, int y0, int x1, int y1)
{
    int dx = abs(x1 - x0);
    int dy = abs(y1 - y0);

    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;

    int err = dx - dy;

    while (1) {
        if (x0 >= 0 && x0 < SCREEN_WIDTH &&
            y0 >= 0 && y0 < WAVE_HEIGHT) {
            wave_buffer[y0][x0] = CYAN;
        }

        if (x0 == x1 && y0 == y1)
            break;

        int e2 = 2 * err;

        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }

        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/******************************************/
// DRAW WAVEFORM

static void draw_waveform_step(float samples[], int *wave_x)
{
    static int previous_y = 50;

    int center_y = 50;
    int amplitude = 38;

    // Draw 8 columns per frame.
    for (int i = 0; i < 8; i++) {
        int x = *wave_x;

        // Calculate waveform position.
        int sample_y = center_y -
                       (int)(samples[x] * amplitude);

        if (sample_y < 0) sample_y = 0;
        if (sample_y >= WAVE_HEIGHT)
            sample_y = WAVE_HEIGHT - 1;

        // Clear only the current column.
        fill_rect(
            x,
            WAVE_Y_OFFSET,
            1,
            WAVE_HEIGHT,
            BLACK
        );

        // Connect to previous sample.
        if (x > 0) {
            draw_line(
                x - 1,
                previous_y + WAVE_Y_OFFSET,
                x,
                sample_y + WAVE_Y_OFFSET,
                CYAN
            );
        }

        // Draw current sample.
        LCD_DrawPoint(
            x,
            sample_y + WAVE_Y_OFFSET,
            CYAN
        );

        previous_y = sample_y;

        // Advance waveform position.
        *wave_x = (*wave_x + 1) % SCREEN_WIDTH;
    }
}

/******************************************/
// DRAW 32 FREQUENCY BARS

static void draw_frequency_bars(float bands[])
{
    static int previous_heights[NUM_BANDS] = {0};

    int bar_width = 5;
    int spacing = 2;

    int bottom_y = 290;
    int max_height = 105;

    for (int i = 0; i < NUM_BANDS; i++) {
        int x = 4 + i * (bar_width + spacing);

        float value = bands[i];

        if (value < 0.0f) value = 0.0f;
        if (value > 1.0f) value = 1.0f;

        int height = (int)(value * max_height);

        if (height < 2)
            height = 2;

        uint16_t color;

        if (i < 11)
            color = CYAN;
        else if (i < 22)
            color = GREEN;
        else
            color = PURPLE;

        int old_height = previous_heights[i];

        // Bar is growing: draw only the new upper section.
        if (height > old_height) {
            fill_rect(
                x,
                bottom_y - height,
                bar_width,
                height - old_height,
                color
            );
        }
        // Bar is shrinking: erase only the section that disappeared.
        else if (height < old_height) {
            fill_rect(
                x,
                bottom_y - old_height,
                bar_width,
                old_height - height,
                BLACK
            );
        }

        previous_heights[i] = height;
    }
}

/******************************************/
// CORE 1 ENTRY: LCD VISUALIZER LOOP

static void core1_lcd_main(void)
{
    init_spi_lcd();
    LCD_Setup();
    LCD_Clear(BLACK);

    // static: core 1 only has a 2 KB stack, so keep these big arrays off it.
    static float waveform[WAVE_SAMPLES] = {0};
    static float bands[NUM_BANDS] = {0};

    int wave_x = 0;

    // Draw bottom reference line once.
    draw_line(0, 290, 239, 290, WHITE);

    while (true) {

        if (atomic_load(&music_playing)) {

            get_visual_audio();

            generate_waveform(waveform);
            draw_waveform_step(waveform, &wave_x);

            generate_bands(bands);
            draw_frequency_bars(bands);
        }

        sleep_ms(33);
    }
}

/******************************************/
// CORE 0 ENTRY: AUDIO & SERIAL MENU

int main(void)
{
    stdio_init_all();

    // SPI0 is shared by the LCD and the SD card: set it up once, here,
    // before core 1 starts using it.
    spi_bus_init();
    spi_bus_acquire(SPI_DEV_SD);
    init_sdcard_io();
    spi_bus_release(SPI_DEV_SD);

    init_led();

    // Launch the TFT LCD visualizer on Core 1 so it runs smoothly
    // while Core 0 handles blocking audio playback and serial input.
    multicore_launch_core1(core1_lcd_main);

    sleep_ms(1000);
    printf("\nPitch Perfect audio checkoff\n");

    // SD card check (from the old SD test program).
    if (open_music() == 0) {
        printf("SD card and song.WAV opened successfully!\n");
        close_music();
    } else {
        printf("SD card check failed: could not open song.WAV\n");
    }

    if (!audio_player_init()) {
        printf("audio init failed: AUDIO_PWM_GPIO is on the timer slice, pick another pin\n");
        while (true) tight_loop_contents();
    }
    printf("sample rate %lu Hz\n", (unsigned long)audio_pwm_get_sample_rate());

    stage1_sine();
    sleep_ms(500);
    stage2_pcm();

    printf("Press 1 (sine), 2 (PCM array), 3 (WAV from SD), 4 (LED test)\n");
    while (true) {
        int c = getchar_timeout_us(100000);
        if (c == '1') stage1_sine();
        else if (c == '2') stage2_pcm();
        else if (c == '3') stage3_wav();
        else if (c == '4') { test_led(); test_led_level(); }
    }

    return 0;
}
