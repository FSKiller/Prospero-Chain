// SDL3 audio calls used by Astral Chain, implemented with sceAudioOut on PS5.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SDLCALL
#define SDL_INIT_AUDIO 0x00000010u
typedef uint32_t SDL_AudioDeviceID;
#define SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK ((SDL_AudioDeviceID)0xffffffffu)
typedef enum { SDL_AUDIO_S16 = 0x8010u, SDL_AUDIO_F32 = 0x8120u } SDL_AudioFormat;
typedef struct { SDL_AudioFormat format; int channels; int freq; } SDL_AudioSpec;
typedef struct SDL_AudioStream SDL_AudioStream;
typedef void (*SDL_AudioStreamCallback)(void *, SDL_AudioStream *, int, int);
bool SDL_InitSubSystem(uint32_t flags);
void SDL_QuitSubSystem(uint32_t flags);
const char *SDL_GetError(void);
SDL_AudioStream *SDL_OpenAudioDeviceStream(SDL_AudioDeviceID, const SDL_AudioSpec *, SDL_AudioStreamCallback, void *);
SDL_AudioDeviceID SDL_GetAudioStreamDevice(SDL_AudioStream *);
bool SDL_GetAudioDeviceFormat(SDL_AudioDeviceID, SDL_AudioSpec *, int *);
const char *SDL_GetAudioDeviceName(SDL_AudioDeviceID);
float SDL_GetAudioStreamGain(SDL_AudioStream *);
bool SDL_SetAudioStreamGain(SDL_AudioStream *, float);
int SDL_GetAudioStreamQueued(SDL_AudioStream *);
bool SDL_PutAudioStreamData(SDL_AudioStream *, const void *, int);
bool SDL_ResumeAudioStreamDevice(SDL_AudioStream *);
bool SDL_SetAudioStreamGetCallback(SDL_AudioStream *, SDL_AudioStreamCallback, void *);
void SDL_DestroyAudioStream(SDL_AudioStream *);
