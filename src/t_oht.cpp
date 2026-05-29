#include <lv2/atom/atom.h>
#include <lv2/atom/util.h>
#include <lv2/core/lv2.h>
#include <lv2/midi/midi.h>
#include <lv2/urid/urid.h>

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define T_OHT_URI "urn:asier:lv2:t-oht"
#define TWO_PI 6.28318530717958647692f

enum PortIndex {
    PORT_MIDI_IN = 0,
    PORT_OUT_L = 1,
    PORT_OUT_R = 2,
    PORT_MACHINE_MODE = 3,
    PORT_MASTER_GAIN = 4,
    PORT_GLIDE_MS = 5,
    PORT_TUNING = 6,
    PORT_KICK_DECAY = 7,
    PORT_KICK_DRIVE = 8,
    PORT_SNAPPY = 9,
    PORT_SNARE_DECAY = 10,
    PORT_CLAP_DECAY = 11,
    PORT_HAT_DECAY = 12,
    PORT_HAT_TONE = 13,
    PORT_TOM_DECAY = 14,
    PORT_TOM_TUNE = 15,
    PORT_CYMBAL_DECAY = 16,
    PORT_RIM_DECAY = 17,
    PORT_COW_DECAY = 18,
    PORT_ACCENT_AMOUNT = 19,
    PORT_VELOCITY_SENSITIVITY = 20,
    PORT_FILTER_TONE = 21,
    PORT_NOISE_COLOR = 22,
    PORT_TRANSIENT_CLICK = 23,
    PORT_STEREO_WIDTH = 24,
    PORT_LIMITER_AMOUNT = 25,
    PORT_OUTPUT_TRIM = 26,
    PORT_COUNT = 27
};

enum ControlIndex {
    CTRL_MASTER_GAIN = 0,
    CTRL_GLIDE_MS,
    CTRL_TUNING,
    CTRL_KICK_DECAY,
    CTRL_KICK_DRIVE,
    CTRL_SNAPPY,
    CTRL_SNARE_DECAY,
    CTRL_CLAP_DECAY,
    CTRL_HAT_DECAY,
    CTRL_HAT_TONE,
    CTRL_TOM_DECAY,
    CTRL_TOM_TUNE,
    CTRL_CYMBAL_DECAY,
    CTRL_RIM_DECAY,
    CTRL_COW_DECAY,
    CTRL_ACCENT_AMOUNT,
    CTRL_VELOCITY_SENSITIVITY,
    CTRL_FILTER_TONE,
    CTRL_NOISE_COLOR,
    CTRL_TRANSIENT_CLICK,
    CTRL_STEREO_WIDTH,
    CTRL_LIMITER_AMOUNT,
    CTRL_OUTPUT_TRIM,
    CTRL_COUNT
};

enum VoiceType {
    VOICE_KICK = 0,
    VOICE_SNARE,
    VOICE_CLAP,
    VOICE_HAT,
    VOICE_TOM,
    VOICE_CYMBAL,
    VOICE_RIM,
    VOICE_COW,
    VOICE_COUNT
};

typedef struct {
    uint8_t active;
    uint8_t type;
    float env_a;
    float env_b;
    float decay_a;
    float decay_b;
    float phase_a;
    float phase_b;
    float freq_a;
    float freq_b;
    float pitch_sweep;
    float pan;
    float gain;
    float tone;
    float state;
} DrumVoice;

typedef struct {
    const LV2_Atom_Sequence* midi_in;
    float* out_l;
    float* out_r;
    const float* controls[PORT_COUNT];
    LV2_URID_Map* map;
    LV2_URID midi_event;
    double sample_rate;
    float inv_sample_rate;
    uint32_t noise_state;
    uint8_t machine_mode;
    float smoothed[CTRL_COUNT];
    float target[CTRL_COUNT];
    DrumVoice voices[VOICE_COUNT];
    float tone_state_l;
    float tone_state_r;
} TOht;

static inline float clampf(const float v, const float lo, const float hi) {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static inline float sanitize(const float x) {
    return isfinite(x) ? x : 0.0f;
}

static inline float port_value(const float* p, const float fallback) {
    return p ? *p : fallback;
}

static inline float quantize01(float x) {
    x = clampf(x, 0.0f, 1.0f);
    return floorf((x * 100.0f) + 0.5f) * 0.01f;
}

static inline float soft_sat(const float x) {
    const float v = sanitize(x);
    return v / (1.0f + fabsf(v));
}

static inline void wrap_phase(float* phase) {
    if (*phase >= 1.0f || *phase < 0.0f) {
        *phase -= floorf(*phase);
    }
}

static inline float decay_coeff(const float seconds, const float sr) {
    const float clamped = clampf(seconds, 0.001f, 6.0f);
    return expf(-1.0f / (clamped * sr));
}

static inline float lcg_noise(TOht* self) {
    self->noise_state = (self->noise_state * 1664525u) + 1013904223u;
    const uint32_t v = (self->noise_state >> 9u) & 0x007FFFFFu;
    return ((float)v * (1.0f / 4194303.5f)) - 1.0f;
}

static inline int note_to_voice(const uint8_t note) {
    switch (note) {
        case 36:
            return VOICE_KICK;
        case 38:
            return VOICE_SNARE;
        case 39:
            return VOICE_CLAP;
        case 42:
        case 46:
            return VOICE_HAT;
        case 45:
            return VOICE_TOM;
        case 49:
            return VOICE_CYMBAL;
        case 37:
            return VOICE_RIM;
        case 56:
            return VOICE_COW;
        default:
            if (note < 38) {
                return VOICE_KICK;
            }
            if (note < 42) {
                return VOICE_SNARE;
            }
            if (note < 46) {
                return VOICE_HAT;
            }
            if (note < 50) {
                return VOICE_TOM;
            }
            if (note < 54) {
                return VOICE_CYMBAL;
            }
            if (note < 58) {
                return VOICE_RIM;
            }
            return VOICE_COW;
    }
}

static void update_targets(TOht* self) {
    self->machine_mode = (uint8_t)(port_value(self->controls[PORT_MACHINE_MODE], 0.0f) >= 0.5f ? 1u : 0u);
    self->target[CTRL_MASTER_GAIN] = quantize01(port_value(self->controls[PORT_MASTER_GAIN], 0.82f));
    self->target[CTRL_GLIDE_MS] = quantize01(port_value(self->controls[PORT_GLIDE_MS], 0.20f));
    self->target[CTRL_TUNING] = quantize01(port_value(self->controls[PORT_TUNING], 0.50f));
    self->target[CTRL_KICK_DECAY] = quantize01(port_value(self->controls[PORT_KICK_DECAY], 0.60f));
    self->target[CTRL_KICK_DRIVE] = quantize01(port_value(self->controls[PORT_KICK_DRIVE], 0.45f));
    self->target[CTRL_SNAPPY] = quantize01(port_value(self->controls[PORT_SNAPPY], 0.52f));
    self->target[CTRL_SNARE_DECAY] = quantize01(port_value(self->controls[PORT_SNARE_DECAY], 0.55f));
    self->target[CTRL_CLAP_DECAY] = quantize01(port_value(self->controls[PORT_CLAP_DECAY], 0.48f));
    self->target[CTRL_HAT_DECAY] = quantize01(port_value(self->controls[PORT_HAT_DECAY], 0.46f));
    self->target[CTRL_HAT_TONE] = quantize01(port_value(self->controls[PORT_HAT_TONE], 0.62f));
    self->target[CTRL_TOM_DECAY] = quantize01(port_value(self->controls[PORT_TOM_DECAY], 0.52f));
    self->target[CTRL_TOM_TUNE] = quantize01(port_value(self->controls[PORT_TOM_TUNE], 0.50f));
    self->target[CTRL_CYMBAL_DECAY] = quantize01(port_value(self->controls[PORT_CYMBAL_DECAY], 0.58f));
    self->target[CTRL_RIM_DECAY] = quantize01(port_value(self->controls[PORT_RIM_DECAY], 0.40f));
    self->target[CTRL_COW_DECAY] = quantize01(port_value(self->controls[PORT_COW_DECAY], 0.44f));
    self->target[CTRL_ACCENT_AMOUNT] = quantize01(port_value(self->controls[PORT_ACCENT_AMOUNT], 0.50f));
    self->target[CTRL_VELOCITY_SENSITIVITY] = quantize01(port_value(self->controls[PORT_VELOCITY_SENSITIVITY], 0.70f));
    self->target[CTRL_FILTER_TONE] = quantize01(port_value(self->controls[PORT_FILTER_TONE], 0.56f));
    self->target[CTRL_NOISE_COLOR] = quantize01(port_value(self->controls[PORT_NOISE_COLOR], 0.47f));
    self->target[CTRL_TRANSIENT_CLICK] = quantize01(port_value(self->controls[PORT_TRANSIENT_CLICK], 0.38f));
    self->target[CTRL_STEREO_WIDTH] = quantize01(port_value(self->controls[PORT_STEREO_WIDTH], 0.62f));
    self->target[CTRL_LIMITER_AMOUNT] = quantize01(port_value(self->controls[PORT_LIMITER_AMOUNT], 0.48f));
    self->target[CTRL_OUTPUT_TRIM] = quantize01(port_value(self->controls[PORT_OUTPUT_TRIM], 0.64f));
}

static inline void smooth_controls(TOht* self) {
    const float glide_ms = 1.0f + (self->target[CTRL_GLIDE_MS] * 199.0f);
    const float coeff = expf(-1.0f / ((glide_ms * 0.001f) * (float)self->sample_rate));
    const float blend = 1.0f - coeff;
    for (int i = 0; i < CTRL_COUNT; ++i) {
        self->smoothed[i] += (self->target[i] - self->smoothed[i]) * blend;
    }
}

static void reset_voices(TOht* self) {
    memset(self->voices, 0, sizeof(self->voices));
    self->tone_state_l = 0.0f;
    self->tone_state_r = 0.0f;
    self->noise_state = 0xCAFE1234u;
}

static void trigger_voice(TOht* self, const int voice_id, const float velocity) {
    DrumVoice* v = &self->voices[voice_id];
    const float mode909 = self->machine_mode ? 1.0f : 0.0f;
    const float accent = 0.80f + (self->smoothed[CTRL_ACCENT_AMOUNT] * 0.80f);
    const float vel_sense = self->smoothed[CTRL_VELOCITY_SENSITIVITY];
    const float vel = clampf(velocity, 0.0f, 1.0f);
    const float gain = accent * ((1.0f - vel_sense) + (vel * vel_sense));
    const float tuning = (self->smoothed[CTRL_TUNING] * 2.0f) - 1.0f;
    const float tune_mul = powf(2.0f, tuning);
    const float click = self->smoothed[CTRL_TRANSIENT_CLICK];

    memset(v, 0, sizeof(*v));
    v->active = 1;
    v->type = (uint8_t)voice_id;
    v->env_a = 1.0f;
    v->env_b = 1.0f;
    v->gain = gain;
    v->phase_a = lcg_noise(self) * 0.5f + 0.5f;
    v->phase_b = lcg_noise(self) * 0.5f + 0.5f;

    switch (voice_id) {
        case VOICE_KICK: {
            const float decay = 0.10f + self->smoothed[CTRL_KICK_DECAY] * (mode909 ? 0.85f : 1.20f);
            v->freq_a = (mode909 ? 56.0f : 48.0f) * tune_mul;
            v->freq_b = (mode909 ? 124.0f : 88.0f) * tune_mul;
            v->pitch_sweep = (mode909 ? 90.0f : 140.0f) * (0.4f + self->smoothed[CTRL_KICK_DECAY] * 0.6f);
            v->decay_a = decay_coeff(decay, (float)self->sample_rate);
            v->decay_b = decay_coeff(0.012f + click * 0.030f, (float)self->sample_rate);
            v->pan = 0.0f;
            v->tone = 1.0f + self->smoothed[CTRL_KICK_DRIVE] * (mode909 ? 2.4f : 1.6f);
            break;
        }
        case VOICE_SNARE: {
            const float decay = 0.06f + self->smoothed[CTRL_SNARE_DECAY] * (mode909 ? 0.50f : 0.85f);
            v->freq_a = (mode909 ? 196.0f : 172.0f) * tune_mul;
            v->freq_b = (mode909 ? 331.0f : 286.0f) * tune_mul;
            v->decay_a = decay_coeff(decay, (float)self->sample_rate);
            v->decay_b = decay_coeff(decay * 0.60f, (float)self->sample_rate);
            v->pan = -0.06f;
            v->tone = 0.20f + self->smoothed[CTRL_SNAPPY] * (mode909 ? 1.20f : 0.90f);
            break;
        }
        case VOICE_CLAP: {
            const float decay = 0.05f + self->smoothed[CTRL_CLAP_DECAY] * (mode909 ? 0.65f : 0.90f);
            v->freq_a = mode909 ? 980.0f : 760.0f;
            v->freq_b = mode909 ? 1240.0f : 920.0f;
            v->decay_a = decay_coeff(decay, (float)self->sample_rate);
            v->decay_b = decay_coeff(0.018f + click * 0.026f, (float)self->sample_rate);
            v->pan = 0.04f;
            v->tone = 0.5f;
            break;
        }
        case VOICE_HAT: {
            const float decay = 0.02f + self->smoothed[CTRL_HAT_DECAY] * (mode909 ? 0.55f : 0.35f);
            const float tone = 0.30f + self->smoothed[CTRL_HAT_TONE] * 0.70f;
            v->freq_a = (1900.0f + tone * 2800.0f) * (mode909 ? 1.15f : 0.95f);
            v->freq_b = v->freq_a * (mode909 ? 1.61f : 1.47f);
            v->decay_a = decay_coeff(decay, (float)self->sample_rate);
            v->decay_b = decay_coeff(decay * 0.45f, (float)self->sample_rate);
            v->pan = 0.35f;
            v->tone = tone;
            break;
        }
        case VOICE_TOM: {
            const float decay = 0.08f + self->smoothed[CTRL_TOM_DECAY] * (mode909 ? 0.65f : 0.90f);
            const float tune = 0.5f + self->smoothed[CTRL_TOM_TUNE];
            v->freq_a = (mode909 ? 132.0f : 118.0f) * tune * tune_mul;
            v->freq_b = v->freq_a * 1.49f;
            v->decay_a = decay_coeff(decay, (float)self->sample_rate);
            v->decay_b = decay_coeff(decay * 0.42f, (float)self->sample_rate);
            v->pan = -0.27f;
            v->tone = 0.45f;
            break;
        }
        case VOICE_CYMBAL: {
            const float decay = 0.10f + self->smoothed[CTRL_CYMBAL_DECAY] * (mode909 ? 1.40f : 1.00f);
            v->freq_a = mode909 ? 2130.0f : 1820.0f;
            v->freq_b = mode909 ? 3370.0f : 2970.0f;
            v->decay_a = decay_coeff(decay, (float)self->sample_rate);
            v->decay_b = decay_coeff(decay * 0.55f, (float)self->sample_rate);
            v->pan = 0.18f;
            v->tone = 0.6f;
            break;
        }
        case VOICE_RIM: {
            const float decay = 0.02f + self->smoothed[CTRL_RIM_DECAY] * (mode909 ? 0.30f : 0.20f);
            v->freq_a = mode909 ? 920.0f : 760.0f;
            v->freq_b = mode909 ? 1240.0f : 980.0f;
            v->decay_a = decay_coeff(decay, (float)self->sample_rate);
            v->decay_b = decay_coeff(0.011f + click * 0.020f, (float)self->sample_rate);
            v->pan = -0.20f;
            v->tone = 0.8f;
            break;
        }
        case VOICE_COW: {
            const float decay = 0.04f + self->smoothed[CTRL_COW_DECAY] * (mode909 ? 0.60f : 0.50f);
            v->freq_a = mode909 ? 610.0f : 540.0f;
            v->freq_b = mode909 ? 845.0f : 760.0f;
            v->decay_a = decay_coeff(decay, (float)self->sample_rate);
            v->decay_b = decay_coeff(decay * 0.70f, (float)self->sample_rate);
            v->pan = 0.22f;
            v->tone = 0.6f;
            break;
        }
    }
}

static inline float render_voice(TOht* self, DrumVoice* v) {
    if (!v->active) {
        return 0.0f;
    }

    const float sr = (float)self->sample_rate;
    const float nyq = 0.45f * sr;
    float freq_a = clampf(v->freq_a + (v->pitch_sweep * v->env_b), 18.0f, nyq);
    float freq_b = clampf(v->freq_b, 18.0f, nyq);

    v->phase_a += freq_a * self->inv_sample_rate;
    v->phase_b += freq_b * self->inv_sample_rate;
    wrap_phase(&v->phase_a);
    wrap_phase(&v->phase_b);

    const float sa = sinf(TWO_PI * v->phase_a);
    const float sb = sinf(TWO_PI * v->phase_b);
    const float noise = lcg_noise(self);
    const float noise_color = self->smoothed[CTRL_NOISE_COLOR];

    float y = 0.0f;

    switch (v->type) {
        case VOICE_KICK: {
            float body = sa * (0.65f + v->tone * 0.35f);
            body = soft_sat(body * (1.0f + self->smoothed[CTRL_KICK_DRIVE] * 3.0f));
            const float click = noise * v->env_b * (0.05f + self->smoothed[CTRL_TRANSIENT_CLICK] * 0.25f);
            y = (body * v->env_a + click) * v->gain;
            break;
        }
        case VOICE_SNARE: {
            v->state += (noise - v->state) * (0.08f + noise_color * 0.32f);
            const float tonal = (sa * 0.75f + sb * 0.45f) * v->env_b;
            const float noisy = (noise * (1.0f - noise_color) + v->state * noise_color) * v->tone;
            y = (tonal + noisy * v->env_a) * v->gain * 0.8f;
            break;
        }
        case VOICE_CLAP: {
            const float burst = (v->phase_a < 0.09f || (v->phase_a > 0.16f && v->phase_a < 0.22f) ||
                                 (v->phase_a > 0.31f && v->phase_a < 0.36f))
                                    ? 1.0f
                                    : 0.0f;
            const float noisy = noise * (0.8f + 0.2f * noise_color);
            y = (noisy * burst * v->env_b + noisy * v->env_a * 0.45f) * v->gain * 0.85f;
            break;
        }
        case VOICE_HAT: {
            const float metal = (sa > 0.0f ? 1.0f : -1.0f) * (sb > 0.0f ? 1.0f : -1.0f);
            const float noisy = (noise * 0.5f + metal * 0.5f) * (0.55f + v->tone * 0.45f);
            y = noisy * (v->env_a * 0.8f + v->env_b * 0.2f) * v->gain * 0.65f;
            break;
        }
        case VOICE_TOM: {
            const float body = (sa * 0.85f + sb * 0.15f);
            const float atk = noise * v->env_b * 0.08f;
            y = (body * v->env_a + atk) * v->gain * 0.75f;
            break;
        }
        case VOICE_CYMBAL: {
            const float metal = (sa + sb + sinf(TWO_PI * (v->phase_a + v->phase_b * 0.7f))) * 0.333f;
            const float noisy = noise * (0.3f + noise_color * 0.7f);
            y = (metal * v->env_a + noisy * v->env_b * 0.65f) * v->gain * 0.72f;
            break;
        }
        case VOICE_RIM: {
            const float pulse = (v->phase_a < 0.12f) ? 1.0f : -1.0f;
            y = (pulse * 0.55f + sb * 0.45f) * v->env_a * v->gain * 0.7f;
            break;
        }
        case VOICE_COW: {
            const float ring = sinf(TWO_PI * (v->phase_a + sb * 0.13f));
            y = (ring * 0.7f + sb * 0.3f) * v->env_a * v->gain * 0.72f;
            break;
        }
    }

    v->env_a *= v->decay_a;
    v->env_b *= v->decay_b;
    if (v->env_a < 0.00008f && v->env_b < 0.00008f) {
        v->active = 0;
    }

    return sanitize(y);
}

static inline void process_range(TOht* self, const uint32_t start, const uint32_t end) {
    const float mode909 = self->machine_mode ? 1.0f : 0.0f;
    for (uint32_t i = start; i < end; ++i) {
        smooth_controls(self);

        float left = 0.0f;
        float right = 0.0f;
        const float width = self->smoothed[CTRL_STEREO_WIDTH];

        for (int v = 0; v < VOICE_COUNT; ++v) {
            DrumVoice* voice = &self->voices[v];
            if (!voice->active) {
                continue;
            }
            const float s = render_voice(self, voice);
            const float pan = clampf(voice->pan * (0.15f + 0.85f * width), -0.95f, 0.95f);
            const float lg = 0.5f * (1.0f - pan);
            const float rg = 0.5f * (1.0f + pan);
            left += s * lg;
            right += s * rg;
        }

        const float tone = self->smoothed[CTRL_FILTER_TONE];
        const float alpha = 0.02f + tone * tone * 0.45f;
        self->tone_state_l += (left - self->tone_state_l) * alpha;
        self->tone_state_r += (right - self->tone_state_r) * alpha;

        const float tone_mix = 0.20f + (1.0f - tone) * (mode909 ? 0.32f : 0.48f);
        left = left * (1.0f - tone_mix) + self->tone_state_l * tone_mix;
        right = right * (1.0f - tone_mix) + self->tone_state_r * tone_mix;

        const float master = 0.30f + self->smoothed[CTRL_MASTER_GAIN] * 1.90f;
        const float trim = 0.55f + self->smoothed[CTRL_OUTPUT_TRIM] * 0.95f;
        const float lim = 0.8f + self->smoothed[CTRL_LIMITER_AMOUNT] * 4.0f;

        left = soft_sat(left * master * trim * lim) / lim;
        right = soft_sat(right * master * trim * lim) / lim;

        if (!isfinite(left) || fabsf(left) < 1.0e-20f) {
            left = 0.0f;
        }
        if (!isfinite(right) || fabsf(right) < 1.0e-20f) {
            right = 0.0f;
        }

        self->out_l[i] = clampf(left, -1.0f, 1.0f);
        self->out_r[i] = clampf(right, -1.0f, 1.0f);
    }
}

static inline void handle_midi_event(TOht* self, const LV2_Atom_Event* ev) {
    if (ev->body.type != self->midi_event || ev->body.size < 3) {
        return;
    }

    const uint8_t* msg = (const uint8_t*)(ev + 1);
    const uint8_t status = msg[0] & 0xF0u;

    if (status == 0x90u && msg[2] > 0u) {
        const int voice = note_to_voice(msg[1]);
        trigger_voice(self, voice, (float)msg[2] * (1.0f / 127.0f));
    }
}

static LV2_Handle instantiate(const LV2_Descriptor* descriptor,
                              double rate,
                              const char* bundle_path,
                              const LV2_Feature* const* features) {
    (void)descriptor;
    (void)bundle_path;

    TOht* self = (TOht*)calloc(1u, sizeof(TOht));
    if (!self) {
        return NULL;
    }

    self->sample_rate = (rate > 1000.0) ? rate : 48000.0;
    self->inv_sample_rate = 1.0f / (float)self->sample_rate;

    for (const LV2_Feature* const* f = features; f && *f; ++f) {
        if (!strcmp((*f)->URI, LV2_URID__map)) {
            self->map = (LV2_URID_Map*)(*f)->data;
        }
    }

    if (!self->map) {
        free(self);
        return NULL;
    }

    self->midi_event = self->map->map(self->map->handle, LV2_MIDI__MidiEvent);
    reset_voices(self);

    return (LV2_Handle)self;
}

static void connect_port(LV2_Handle instance, uint32_t port, void* data) {
    TOht* self = (TOht*)instance;
    if (!self || port >= PORT_COUNT) {
        return;
    }

    switch (port) {
        case PORT_MIDI_IN:
            self->midi_in = (const LV2_Atom_Sequence*)data;
            break;
        case PORT_OUT_L:
            self->out_l = (float*)data;
            break;
        case PORT_OUT_R:
            self->out_r = (float*)data;
            break;
        default:
            self->controls[port] = (const float*)data;
            break;
    }
}

static void activate(LV2_Handle instance) {
    TOht* self = (TOht*)instance;
    if (!self) {
        return;
    }

    update_targets(self);
    for (int i = 0; i < CTRL_COUNT; ++i) {
        self->smoothed[i] = self->target[i];
    }
    reset_voices(self);
}

static void run(LV2_Handle instance, uint32_t n_samples) {
    TOht* self = (TOht*)instance;
    if (!self || !self->out_l || !self->out_r) {
        return;
    }

    for (uint32_t i = 0; i < n_samples; ++i) {
        self->out_l[i] = 0.0f;
        self->out_r[i] = 0.0f;
    }

    update_targets(self);

    uint32_t frame = 0;
    if (self->midi_in) {
        LV2_ATOM_SEQUENCE_FOREACH (self->midi_in, ev) {
            const uint32_t ev_frame = (ev->time.frames > n_samples) ? n_samples : ev->time.frames;
            if (ev_frame > frame) {
                process_range(self, frame, ev_frame);
                frame = ev_frame;
            }
            handle_midi_event(self, ev);
        }
    }

    if (frame < n_samples) {
        process_range(self, frame, n_samples);
    }
}

static void cleanup(LV2_Handle instance) {
    free(instance);
}

static const void* extension_data(const char* uri) {
    (void)uri;
    return NULL;
}

static const LV2_Descriptor DESCRIPTOR = {
    T_OHT_URI,
    instantiate,
    connect_port,
    activate,
    run,
    NULL,
    cleanup,
    extension_data
};

extern "C" LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor(uint32_t index) {
    return (index == 0u) ? &DESCRIPTOR : NULL;
}
