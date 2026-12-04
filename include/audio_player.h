/*
 * audio_player.h
 *
 *   Stage 1: audio_player_play_tone()   generated sine wave
 *   Stage 2: audio_player_play_pcm()    a PCM sample array stored in flash
 *   Stage 3: audio_player_play_stream() samples from Teammate 1's WAV reader
 *
 */
#ifndef AUDIO_PLAYER_H
#define AUDIO_PLAYER_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Call once at startup. */
bool audio_player_init(void);

/* Stage 1: sine wave at freq_hz for duration_ms. amplitude 0..32767. */
void audio_player_play_tone(uint32_t freq_hz, uint32_t duration_ms, int16_t amplitude);

/* Stage 2: play an array of signed 16-bit mono samples. */
void audio_player_play_pcm(const int16_t *samples, size_t count, uint32_t sample_rate);

typedef size_t (*audio_read_fn)(int16_t *dst, size_t max, void *ctx);

void audio_player_play_stream(uint32_t sample_rate, audio_read_fn read, void *ctx);

/* Convert raw WAV sample bytes to signed 16-bit mono.
 *   bits = 8 (unsigned) or 16 (signed little-endian), channels = 1 or 2.
 * Returns number of samples written to out (= nbytes / bytes_per_frame). */
size_t audio_convert_to_mono16(const uint8_t *raw, size_t nbytes,
                               uint16_t channels, uint16_t bits, int16_t *out);

#endif /* AUDIO_PLAYER_H */
