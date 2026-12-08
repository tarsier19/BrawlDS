#include "sound.h"
#include "game.h"
#include <nds.h>
#include <stdlib.h>

#define SAMPLE_RATE 16384
#define MAX_SAMPLES 13
#define PCM_POOL_SIZE 46000

typedef struct {
    s8 *data;
    u32 length;
    u8 volume;
} PcmSample;

static PcmSample g_samples[MAX_SAMPLES];
static s8 s_pcmPool[PCM_POOL_SIZE] __attribute__((aligned(32)));
static s16 s_sinLut[256];

static void initSinLut(void) {
    for (int i = 0; i < 256; i++) {
        int x = (i < 128) ? i : (i - 256);
        int val = (x * (128 - (x < 0 ? -x : x))) * 8;
        if (val > 32767) val = 32767;
        if (val < -32767) val = -32767;
        s_sinLut[i] = (s16)val;
    }
}

static float fastSin(float turns) {
    int idx = ((int)(turns * 256.0f)) & 255;
    return (float)s_sinLut[idx] / 32768.0f;
}

static float fastNoise(u32 *seed) {
    *seed = (*seed * 1664525u) + 1013904223u;
    return ((float)((*seed >> 16) & 0x7FFF) / 16384.0f) - 1.0f;
}

static float fastClip(float x) {
    if (x > 1.0f) return 1.0f;
    if (x < -1.0f) return -1.0f;
    return x;
}

static void generateAllPcmSamples(void) {
    initSinLut();
    u32 poolOffset = 0;
    u32 seed = 1234567u;

    for (int i = 0; i < MAX_SAMPLES; i++) {
        u32 durSamples = 1800;
        switch (i) {
            case SFX_MENU_MOVE:   durSamples = 800;  break;
            case SFX_MENU_SELECT: durSamples = 2200; break;
            case SFX_JUMP:        durSamples = 2000; break;
            case SFX_LIGHT_ATK:   durSamples = 1900; break;
            case SFX_SIG_ATK:     durSamples = 4200; break;
            case SFX_HIT_LIGHT:   durSamples = 2400; break;
            case SFX_HIT_HEAVY:   durSamples = 5200; break;
            case SFX_DODGE:       durSamples = 2000; break;
            case SFX_PICKUP:      durSamples = 3200; break;
            case SFX_THROW:       durSamples = 2000; break;
            case SFX_KO:          durSamples = 9500; break;
            case SFX_COUNTDOWN:   durSamples = 2400; break;
            case SFX_LEDGE_GRAB:  durSamples = 1400; break;
        }

        if (poolOffset + durSamples > PCM_POOL_SIZE) break;
        s8 *buf = &s_pcmPool[poolOffset];
        poolOffset += durSamples;

        float phase = 0.0f;
        float phase2 = 0.0f;
        float lowpass = 0.0f;

        for (u32 n = 0; n < durSamples; n++) {
            float prog = (float)n / (float)durSamples;
            float inv = 1.0f - prog;
            float env = inv * inv;
            float out = 0.0f;

            switch (i) {
                case SFX_MENU_MOVE: {
                    phase += (680.0f + prog * 240.0f) / SAMPLE_RATE;
                    out = fastSin(phase) * env * 0.65f;
                    break;
                }
                case SFX_MENU_SELECT: {
                    float f = (prog < 0.35f) ? 587.3f : 880.0f;
                    phase += f / SAMPLE_RATE;
                    phase2 += (f * 1.5f) / SAMPLE_RATE;
                    out = (fastSin(phase) * 0.6f + fastSin(phase2) * 0.3f) * env;
                    break;
                }
                case SFX_JUMP: {
                    phase += (190.0f + prog * 340.0f) / SAMPLE_RATE;
                    lowpass = lowpass * 0.75f + fastNoise(&seed) * 0.25f;
                    out = (fastSin(phase) * 0.55f + lowpass * 0.65f) * env;
                    break;
                }
                case SFX_LIGHT_ATK: {
                    phase += (920.0f - prog * 540.0f) / SAMPLE_RATE;
                    lowpass = lowpass * 0.65f + fastNoise(&seed) * 0.35f;
                    float attackEnv = (prog < 0.15f) ? (prog / 0.15f) : env;
                    out = (lowpass * 0.85f + fastSin(phase) * 0.28f) * attackEnv;
                    break;
                }
                case SFX_SIG_ATK: {
                    float f = 160.0f + prog * 420.0f;
                    phase += f / SAMPLE_RATE;
                    phase2 += (f * 2.01f) / SAMPLE_RATE;
                    lowpass = lowpass * 0.7f + fastNoise(&seed) * 0.3f;
                    out = (fastSin(phase) * 0.55f + fastSin(phase2) * 0.35f + lowpass * 0.45f) * (1.0f - prog * 0.7f);
                    break;
                }
                case SFX_HIT_LIGHT: {
                    phase += (210.0f * env + 65.0f) / SAMPLE_RATE;
                    phase2 += 1240.0f / SAMPLE_RATE;
                    float metalEnv = env * env;
                    out = (fastSin(phase) * 0.75f + fastSin(phase2) * 0.35f * metalEnv + fastNoise(&seed) * 0.45f * metalEnv) * env;
                    break;
                }
                case SFX_HIT_HEAVY: {
                    phase += (155.0f * env + 42.0f) / SAMPLE_RATE;
                    phase2 += 980.0f / SAMPLE_RATE;
                    lowpass = lowpass * 0.6f + fastNoise(&seed) * 0.4f;
                    float burst = env * env;
                    out = (fastClip(fastSin(phase) * 1.8f) * 0.75f + fastSin(phase2) * 0.30f * burst + lowpass * 0.65f * burst) * (1.0f - prog * 0.85f);
                    break;
                }
                case SFX_DODGE: {
                    lowpass = lowpass * 0.55f + fastNoise(&seed) * 0.45f;
                    out = lowpass * fastSin(prog * 0.5f) * 0.75f;
                    break;
                }
                case SFX_PICKUP: {
                    phase += 1046.5f / SAMPLE_RATE;
                    phase2 += 1567.9f / SAMPLE_RATE;
                    out = (fastSin(phase) * 0.55f + fastSin(phase2) * 0.45f) * env;
                    break;
                }
                case SFX_THROW: {
                    phase += (440.0f - prog * 210.0f) / SAMPLE_RATE;
                    lowpass = lowpass * 0.7f + fastNoise(&seed) * 0.3f;
                    out = (fastSin(phase) * 0.45f + lowpass * 0.55f) * env;
                    break;
                }
                case SFX_KO: {
                    phase += (130.0f * env + 36.0f) / SAMPLE_RATE;
                    lowpass = lowpass * 0.82f + fastNoise(&seed) * 0.18f;
                    out = fastClip((fastSin(phase) * 1.5f + lowpass * 1.4f)) * (1.0f - prog * 0.8f) * 0.9f;
                    break;
                }
                case SFX_COUNTDOWN: {
                    phase += 523.25f / SAMPLE_RATE;
                    out = fastSin(phase) * env * 0.75f;
                    break;
                }
                case SFX_LEDGE_GRAB: {
                    phase += (240.0f - prog * 130.0f) / SAMPLE_RATE;
                    lowpass = lowpass * 0.6f + fastNoise(&seed) * 0.4f;
                    out = (fastSin(phase) * 0.6f + lowpass * 0.5f) * env * env;
                    break;
                }
            }

            int sampleVal = (int)(out * 118.0f);
            if (sampleVal > 127) sampleVal = 127;
            if (sampleVal < -128) sampleVal = -128;
            buf[n] = (s8)sampleVal;
        }

        DC_FlushRange(buf, durSamples);
        g_samples[i].data = buf;
        g_samples[i].length = durSamples;
        g_samples[i].volume = (i == SFX_HIT_HEAVY || i == SFX_KO) ? 120 : 95;
    }
}

void soundInitSystem(void) {
    soundEnable();
    generateAllPcmSamples();
}

void playSfx(SfxType type) {
    if (!g_game.soundEnabled) return;
    if (type < 0 || type >= MAX_SAMPLES) return;
    PcmSample *s = &g_samples[type];
    if (s->data && s->length > 0) {
        soundPlaySample(s->data, SoundFormat_8Bit, s->length, SAMPLE_RATE, s->volume, 64, false, 0);
    }
}

void updateSoundSystem(void) {
}
