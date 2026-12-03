/*
 * audio_pwm.h  -  Simple PWM audio output (Pitch Perfect, checkoff version)
 *
 * How it works
 *   1. AUDIO SLICE: the PWM pin toggles very fast (clk_sys / 1024, about 146 kHz
 *      on RP2350). The duty cycle = the current audio sample. The RC filter
 *      smooths this square wave into an analog voltage.
 *   2. SAMPLE TIMER: a second PWM slice (no pin attached) is used only as a
 *      timer. It wraps exactly once per audio sample (e.g. 22050 times per
 *      second) and fires an interrupt. The interrupt takes the next sample
 *      from a small FIFO and writes it to the audio slice's duty cycle.
 *   3. Your code pushes samples into the FIFO with audio_pwm_write().
 *      If the FIFO is full, audio_pwm_write() waits. If it is empty, the
 *      output just sits at silence.
 *
 * Mono only. Volume, pause/resume and stereo are intentionally left out for now.
 */
#ifndef AUDIO_PWM_H
#define AUDIO_PWM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* CHANGE ME: GPIO wired to the RC filter input. Any GPIO works. */
#ifndef AUDIO_PWM_GPIO
#define AUDIO_PWM_GPIO 14
#endif

/* PWM slice used only as the sample-rate timer. Must NOT be the slice that
 * AUDIO_PWM_GPIO uses, and no teammate should be using it for a pin.
 * Default: the last slice (11 on RP2350, 7 on RP2040). */
#ifndef AUDIO_TIMER_SLICE
#define AUDIO_TIMER_SLICE (NUM_PWM_SLICES - 1)
#endif

/* 10-bit PWM: duty values 0..1023, silence = 512. */
#define AUDIO_PWM_BITS     10
#define AUDIO_PWM_WRAP     ((1u << AUDIO_PWM_BITS) - 1u)
#define AUDIO_PWM_MIDPOINT (1u << (AUDIO_PWM_BITS - 1))

/* Sample FIFO size (power of 2). 2048 samples = 93 ms at 22.05 kHz. */
#define AUDIO_FIFO_SIZE 2048u

/* Signed 16-bit PCM sample (-32768..32767) -> PWM duty value (0..1023). */
static inline uint16_t audio_pwm_sample_to_level(int32_t s)
{
    if (s > 32767)  s = 32767;
    if (s < -32768) s = -32768;
    return (uint16_t)((uint32_t)(s + 32768) >> (16 - AUDIO_PWM_BITS));
}

/* Set up both PWM slices and the interrupt. Output ramps up to the
 * silence level gently so the speaker doesn't pop. */
bool     audio_pwm_init(uint32_t sample_rate_hz);

/* Change sample rate (waits for queued samples to finish first).
 * Returns the actual rate achieved. */
uint32_t audio_pwm_set_sample_rate(uint32_t sample_rate_hz);
uint32_t audio_pwm_get_sample_rate(void);

/* Queue samples for playback. Blocks while the FIFO is full. */
void     audio_pwm_write(const int16_t *samples, size_t n);
void     audio_pwm_write_sample(int16_t sample);

/* Wait until every queued sample has been played. */
void     audio_pwm_wait_done(void);

/* Debug: samples waiting in the FIFO, and how many times it ran empty. */
uint32_t audio_pwm_fifo_level(void);
uint32_t audio_pwm_underruns(void);

#endif /* AUDIO_PWM_H */
