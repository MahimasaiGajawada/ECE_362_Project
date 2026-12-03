/*
 * audio_player.c  -  Simple playback functions for the 3 checkoff stages
 */
#include "audio_player.h"
#include "audio_pwm.h"

#include <math.h>
#include "pico/stdlib.h"

#define SINE_TABLE_SIZE 256
static int16_t s_sine[SINE_TABLE_SIZE];

bool audio_player_init(void)
{
    /* One cycle of a sine wave, full scale. Built once at startup. */
    for (int i = 0; i < SINE_TABLE_SIZE; i++)
        s_sine[i] = (int16_t)(32767.0f * sinf(2.0f * 3.14159265f * (float)i / SINE_TABLE_SIZE));

    return audio_pwm_init(22050);
}

/* After a sound ends, go back to the silence level so the next sound
 * doesn't start with a jump (click). */
static void end_with_silence(void)
{
    audio_pwm_write_sample(0);
    audio_pwm_wait_done();
}

/* ---------------- Stage 1: generated sine wave ---------------- */
void audio_player_play_tone(uint32_t freq_hz, uint32_t duration_ms, int16_t amplitude)
{
    uint32_t rate = audio_pwm_set_sample_rate(22050);
    uint32_t total = (uint32_t)((uint64_t)rate * duration_ms / 1000u);

    /* Phase accumulator: top 8 bits of a 32-bit phase index the sine table.
     * Adding "step" each sample advances by freq_hz cycles per second. */
    uint32_t phase = 0;
    uint32_t step = (uint32_t)(((uint64_t)freq_hz << 32) / rate);

    for (uint32_t i = 0; i < total; i++) {
        int32_t s = s_sine[phase >> 24];
        audio_pwm_write_sample((int16_t)((s * amplitude) >> 15));
        phase += step;
    }
    end_with_silence();
}

/* ---------------- Stage 2: PCM array ---------------- */
void audio_player_play_pcm(const int16_t *samples, size_t count, uint32_t sample_rate)
{
    audio_pwm_set_sample_rate(sample_rate);
    audio_pwm_write(samples, count);
    end_with_silence();
}

/* ---------------- Stage 3: WAV reader stream ---------------- */
void audio_player_play_stream(uint32_t sample_rate, audio_read_fn read, void *ctx)
{
    static int16_t buf[512];
    audio_pwm_set_sample_rate(sample_rate);
    for (;;) {
        size_t n = read(buf, sizeof buf / sizeof buf[0], ctx);
        if (n == 0) break;
        audio_pwm_write(buf, n);   /* waits whenever the FIFO is full */
    }
    end_with_silence();
}

size_t audio_convert_to_mono16(const uint8_t *raw, size_t nbytes,
                               uint16_t channels, uint16_t bits, int16_t *out)
{
    size_t frame_bytes = (size_t)channels * (bits / 8u);
    if (frame_bytes == 0) return 0;
    size_t frames = nbytes / frame_bytes;

    for (size_t i = 0; i < frames; i++, raw += frame_bytes) {
        int32_t l, r;
        if (bits == 16) {
            l = (int16_t)(raw[0] | (raw[1] << 8));
            r = (channels == 2) ? (int16_t)(raw[2] | (raw[3] << 8)) : l;
        } else {                                  /* 8-bit WAV is unsigned, 128 = silence */
            l = ((int32_t)raw[0] - 128) * 256;
            r = (channels == 2) ? ((int32_t)raw[1] - 128) * 256 : l;
        }
        out[i] = (int16_t)((l + r) / 2);          /* stereo -> mono */
    }
    return frames;
}
