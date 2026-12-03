#ifndef LED_H
#define LED_H

#include <stdint.h>

#define LED_COUNT 8
#define LED_PIN 15

void init_led(void);
void set_led_color(uint8_t red, uint8_t green, uint8_t blue);
void clear_led(void);
void test_led(void);
void set_led_level(uint8_t level);
void test_led_level(void);
void update_led_audio(const int16_t *samples,
                      uint32_t count);

#endif