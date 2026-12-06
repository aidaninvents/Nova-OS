#ifndef NOVA_AUDIO_H
#define NOVA_AUDIO_H

#include "nova_types.h"

bool audio_init(void);
bool audio_available(void);
const char *audio_device_name(void);
bool audio_play_pcm16(const int16_t *samples, size_t num_frames, uint32_t sample_rate, int channels);
void audio_stop(void);
void audio_play_chime(int freq_hz, int ms);

#endif
