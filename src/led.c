#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"
#include "ws2812.pio.h"
#include "led.h"

static PIO led_pio = pio0;
static uint led_sm;

void init_led(void) {
    led_sm = pio_claim_unused_sm(led_pio, true);

    uint offset = pio_add_program(
        led_pio, &ws2812_program
    );

    pio_gpio_init(led_pio, LED_PIN);

    pio_sm_set_consecutive_pindirs(
        led_pio, led_sm, LED_PIN, 1, true
    );

    pio_sm_config c =
        ws2812_program_get_default_config(offset);

    sm_config_set_sideset_pins(&c, LED_PIN);

    sm_config_set_out_shift(&c, false, true, 24);

    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);

    float div = (float)clock_get_hz(clk_sys)
                / 8000000.0f;

    sm_config_set_clkdiv(&c, div);

    pio_sm_init(led_pio, led_sm, offset, &c);

    pio_sm_set_enabled(led_pio, led_sm, true);

    clear_led();
}

void set_led_color(uint8_t red, uint8_t green,
                   uint8_t blue) {

    uint32_t color = ((uint32_t)green << 24)
                   | ((uint32_t)red << 16)
                   | ((uint32_t)blue << 8);

    for (int i = 0; i < LED_COUNT; i++) {
        pio_sm_put_blocking(led_pio, led_sm, color);
    }

    sleep_us(600);
}

void clear_led(void) {
    set_led_color(0, 0, 0);
}

void test_led(void) {
    set_led_color(16, 0, 0);
    sleep_ms(1000);

    set_led_color(0, 16, 0);
    sleep_ms(1000);

    set_led_color(0, 0, 16);
    sleep_ms(1000);

    set_led_color(16, 0, 16);
    sleep_ms(1000);

    clear_led();
    sleep_ms(1000);
}

void set_led_level(uint8_t level) {
    if (level > LED_COUNT) {
        level = LED_COUNT;
    }

    for (int i = 0; i < LED_COUNT; i++) {
        uint32_t color = 0;

        if (i < level) {
            if (i < 4) {
                // Green
                color = (uint32_t)16 << 24;
            }
            else if (i < 6) {
                // Yellow
                color = ((uint32_t)16 << 24)
                      | ((uint32_t)16 << 16);
            }
            else {
                // Red
                color = (uint32_t)16 << 16;
            }
        }

        pio_sm_put_blocking(led_pio, led_sm, color);
    }

    sleep_us(600);
}

void test_led_level(void) {
    for (int i = 0; i <= LED_COUNT; i++) {
        set_led_level(i);
        sleep_ms(200);
    }

    for (int i = LED_COUNT; i >= 0; i--) {
        set_led_level(i);
        sleep_ms(200);
    }
}

void update_led_audio(const int16_t *samples,
                      uint32_t count) {
    int32_t peak = 0;

    for (uint32_t i = 0; i < count; i++) {
        int32_t amplitude = samples[i];

        if (amplitude < 0) {
            amplitude = -amplitude;
        }

        if (amplitude > peak) {
            peak = amplitude;
        }
    }

    uint8_t level = (peak * LED_COUNT) / 32768;

    set_led_level(level);
}