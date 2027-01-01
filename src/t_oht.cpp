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
    VOICE_OPEN,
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
    float high, band, age, cursor, step, excite, quadrature;
    uint8_t digital;
} DrumVoice;

// Original short attacks. The rest of the decay is synthesized live.
static constexpr int kAttackRate = 24000;
static constexpr int kAttackSize = kAttackRate * 96 / 1000;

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
    float metal_phase[6], metal, blend;
    int8_t attacks[3][kAttackSize];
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
            return VOICE_HAT;
        case 46:
            return VOICE_OPEN;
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



// Render deterministic, independent 6-bit transients before audio starts.
static void build_attacks(TOht* self) {
    uint32_t seed = 0x544f4854u;
    for (int k = 0; k < 3; ++k) {
        float prev = 0.f;
        for (int j = 0; j < kAttackSize; ++j) {
            seed = 1664525u * seed + 1013904223u;
            const float n = (float)(seed >> 8) * (2.f / 16777216.f) - 1.f;
            const float t = (float)j / kAttackRate;
            const float base = k == 2 ? 2571.f : (k ? 4079.f : 4837.f);
            const float ring = sinf(TWO_PI * base * t) +
                .66f * sinf(TWO_PI * base * 1.427f * t) +
                .45f * sinf(TWO_PI * base * 2.179f * t);
            const float sample = .43f * (n - prev) + .21f * ring * expf(-t * (k ? 18.f : 48.f));
            self->attacks[k][j] = (int8_t)clampf(floorf(sample * 32.f + .5f), -32.f, 31.f);
            prev = n;
        }
    }
}

static inline float edge(float x, float dt) {
    if (x < dt) { x /= dt; return 2.f*x - x*x - 1.f; }
    if (x > 1.f - dt) { x = (x - 1.f)/dt; return x*x + 2.f*x + 1.f; }
    return 0.f;
}

static inline void advance_metal(TOht* self, bool audible, float* steps, float& previous_tune) {
    static const float hz[6] = {205.3f, 304.7f, 369.2f, 523.4f, 548.1f, 803.9f};
    const float tune = 1.f + .45f * (self->smoothed[CTRL_TUNING] - .5f);
    float sum = 0.f;
    if (tune != previous_tune) {
        previous_tune = tune;
        for (int k=0;k<6;++k) steps[k]=clampf(hz[k]*tune*self->inv_sample_rate,0.f,.45f);
    }
    for (int k=0; k<6; ++k) {
        const float dt = steps[k];
        float& x = self->metal_phase[k];
        x += dt;
        if (x >= 1.f) x -= 1.f;
        if (audible) sum += (x < .5f ? 1.f : -1.f) + edge(x, dt) - edge(x < .5f ? x+.5f : x-.5f, dt);
    }
    self->metal = sum * .41f;
}

static inline float render_metal(TOht* self, DrumVoice* v, float noise) {
    const bool cym = v->type == VOICE_CYMBAL;
    const float tone = cym ? .48f : self->smoothed[CTRL_HAT_TONE];
    float raw = self->metal;
    if (v->digital) {
        const int bank = cym ? 2 : (v->type == VOICE_OPEN ? 1 : 0);
        const int j = (int)v->cursor;
        raw = .67f * noise + .23f * sinf(TWO_PI*v->phase_b);
        if (j < kAttackSize-1) {
            const int8_t* a = self->attacks[bank];
            const float sample = (a[j]+(a[j+1]-a[j])*(v->cursor-j)) / 32.f;
            const float fade = clampf((kAttackSize-1-v->cursor)/(kAttackRate*.022f),0.f,1.f);
            raw += fade * (sample - raw);
            v->cursor += v->step;
        }
    }
    // Two high-pass stages followed by a variable low-pass pole.
    const float hp = clampf((cym ? 12000.f : 15500.f + tone*13200.f) * self->inv_sample_rate,.01f,.90f);
    v->state += hp*(raw-v->state);
    const float high = raw-v->state;
    v->high += hp*(high-v->high);
    v->band += (.54f + .44f*tone)*(high-v->high-v->band);
    const float body = v->band * (v->digital ? 1.8f : 2.4f) + noise * (cym ? .075f : .042f);
    return body * (v->env_a*.68f + v->env_b*.32f) * v->gain;
}

static void reset_voices(TOht* self) {
    for (int k=0;k<6;++k) self->metal_phase[k] = k / 6.f;
    memset(self->voices, 0, sizeof(self->voices));
    self->tone_state_l = 0.0f;
    self->tone_state_r = 0.0f;
    self->noise_state = 0xCAFE1234u;
}

static void trigger_voice(TOht* self, const int voice_id, const float velocity) {
    DrumVoice* v = &self->voices[voice_id];
    const float mode909 = self->machine_mode ? 1.0f : 0.0f;

    const float vel_sense = self->smoothed[CTRL_VELOCITY_SENSITIVITY];
    const float vel = clampf(velocity, 0.0f, 1.0f);
    const float strength = 1.f - vel_sense * (1.f - vel);
    const float accent = self->smoothed[CTRL_ACCENT_AMOUNT] * strength * strength;
    const float gain = strength * (.90f + .58f * accent);
    const float sr = (float)self->sample_rate;
    if (voice_id == VOICE_HAT || voice_id == VOICE_OPEN) {
        DrumVoice& other = self->voices[voice_id == VOICE_HAT ? VOICE_OPEN : VOICE_HAT];
        // Let the previous articulation die away instead of truncating the waveform.
        other.decay_a = other.decay_b = decay_coeff(.0015f, sr);
    }
    const float tuning = (self->smoothed[CTRL_TUNING] * 2.0f) - 1.0f;
    const float tune_mul = powf(2.0f, tuning);
    const float click = self->smoothed[CTRL_TRANSIENT_CLICK];

    memset(v, 0, sizeof(*v));
    v->active = 1;
    v->type = (uint8_t)voice_id;
    v->env_a = 1.0f;
    v->env_b = 1.f + .35f * accent;
    v->digital = self->machine_mode;
    v->step = kAttackRate * self->inv_sample_rate * tune_mul;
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
            v->phase_a = 0.f;
            if (!mode909) {
                v->pitch_sweep = 34.f * tune_mul;
                v->decay_b = decay_coeff(.009f, sr);
                v->decay_a = decay_coeff((.055f + .45f*self->smoothed[CTRL_KICK_DECAY])*(1.f+.25f*accent), sr);
                v->excite = 1.f + .33f*accent;
            }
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
        case VOICE_OPEN:
        case VOICE_HAT: {
            const bool open = voice_id == VOICE_OPEN;
            const float knob = self->smoothed[CTRL_HAT_DECAY];
            const float decay = (open ? .10f+.39f*knob : .012f+.047f*knob)
                              * (mode909 ? .91f : 1.f) * (1.f+.20f*accent);
            v->freq_b = 6970.f * tune_mul;
            v->decay_a = decay_coeff(decay, sr);
            v->decay_b = decay_coeff(open ? .039f : .008f, sr);
            v->pan = .35f;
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

    const auto sine_a = [&] { return sinf(TWO_PI * v->phase_a); };
    const auto sine_b = [&] { return sinf(TWO_PI * v->phase_b); };
    const float noise = lcg_noise(self);
    const float noise_color = self->smoothed[CTRL_NOISE_COLOR];

    float y = 0.0f;

    switch (v->type) {
        case VOICE_KICK: {
            if (!v->digital) {
                // Impulse-excited damped oscillator with a short pitch transient.
                const float theta = TWO_PI * freq_a * self->inv_sample_rate;
                const float sn = sinf(theta), cs = cosf(theta);
                const float a = v->state, b = v->quadrature + v->excite;
                v->excite = 0.f;
                v->state = (a*cs + b*sn) * v->decay_a;
                v->quadrature = (b*cs - a*sn) * v->decay_a;
                y = (soft_sat(v->state*v->tone) + noise*v->env_b*.19f*self->smoothed[CTRL_TRANSIENT_CLICK])*v->gain;
                break;
            }
            float body = sine_a() * (0.65f + v->tone * 0.35f);
            body = soft_sat(body * (1.0f + self->smoothed[CTRL_KICK_DRIVE] * 3.0f));
            const float click = noise * v->env_b * (0.05f + self->smoothed[CTRL_TRANSIENT_CLICK] * 0.25f);
            y = (body * v->env_a + click) * v->gain;
            break;
        }
        case VOICE_SNARE: {
            v->state += (noise - v->state) * (0.08f + noise_color * 0.32f);
            const float tonal = (sine_a() * 0.75f + sine_b() * 0.45f) * v->env_b;
            const float noisy = (noise * (1.0f - noise_color) + v->state * noise_color) * v->tone;
            y = (tonal + noisy * v->env_a) * v->gain * 0.8f;
            break;
        }
        case VOICE_CLAP: {
            const float spacing = v->digital ? .0105f : .0128f;
            const float t = v->age / spacing;
            const float burst = t < 3.f ? clampf(1.f - (t-floorf(t))*1.65f,0.f,1.f) : 0.f;
            v->state += (noise-v->state) * (.13f+.25f*noise_color);
            const float tail = clampf((t-2.f)*.75f,0.f,1.f) * v->env_a;
            y = (noise-v->state) * (burst*v->env_b+.32f*tail)*v->gain;
            break;
        }
        case VOICE_OPEN:
        case VOICE_HAT:
        case VOICE_CYMBAL:
            y = render_metal(self,v,noise);
            break;
        case VOICE_TOM: {
            const float body = (sine_a() * 0.85f + sine_b() * 0.15f);
            const float atk = noise * v->env_b * 0.08f;
            y = (body * v->env_a + atk) * v->gain * 0.75f;
            break;
        }
        case VOICE_RIM: {
            const float pulse = (v->phase_a < 0.12f) ? 1.0f : -1.0f;
            y = (pulse * 0.55f + sine_b() * 0.45f) * v->env_a * v->gain * 0.7f;
            break;
        }
        case VOICE_COW: {
            const float ring = sinf(TWO_PI * (v->phase_a + sine_b() * 0.13f));
            y = (ring * 0.7f + sine_b() * 0.3f) * v->env_a * v->gain * 0.72f;
            break;
        }
    }

    v->age += self->inv_sample_rate;
    v->env_a *= v->decay_a;
    v->env_b *= v->decay_b;
    if (v->env_a < 0.00008f && v->env_b < 0.00008f) {
        v->active = 0;
    }

    return sanitize(y);
}

static inline void process_range(TOht* self, const uint32_t start, const uint32_t end) {
    const float mode909 = self->machine_mode ? 1.0f : 0.0f;
    // Only advance ramps that can still change at this sample rate.
    unsigned moving[CTRL_COUNT], count=0;
    for (unsigned j=0; j<CTRL_COUNT; ++j) {
        const float v=self->smoothed[j];
        if (v+(self->target[j]-v)*self->blend!=v) moving[count++]=j;
    }
    // Only MIDI dispatch can start a voice between ranges. Keep all
    // metal phases running even when no analogue cymbal consumes them.
    unsigned slots[VOICE_COUNT], used=0;
    bool audible=false;
    for (unsigned j=0;j<VOICE_COUNT;++j) {
        const auto& v=self->voices[j];
        if (!v.active) continue;
        slots[used++]=j;
        if (!v.digital && (v.type==VOICE_OPEN || v.type==VOICE_HAT || v.type==VOICE_CYMBAL))
            audible=true;
    }
    float steps[6], previous_tune=-1.f;
    for (uint32_t i = start; i < end; ++i) {
        for (unsigned j=0; j<count; ++j) {
            const unsigned k=moving[j];
            self->smoothed[k]+=(self->target[k]-self->smoothed[k])*self->blend;
        }
        advance_metal(self,audible,steps,previous_tune);

        float left = 0.0f;
        float right = 0.0f;
        const float width = self->smoothed[CTRL_STEREO_WIDTH];

        for (unsigned slot=0; slot<used; ++slot) {
            DrumVoice* voice = &self->voices[slots[slot]];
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

    build_attacks(self);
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

    // process_range writes both channels for every frame.

    update_targets(self);

    const float glide_ms = 1.f + self->target[CTRL_GLIDE_MS] * 199.f;
    self->blend = 1.f - expf(-1000.f * self->inv_sample_rate / glide_ms);
    uint32_t frame = 0;
    if (self->midi_in) {
        LV2_ATOM_SEQUENCE_FOREACH (self->midi_in, ev) {
            const uint32_t ev_frame = ev->time.frames <= 0 ? 0u : (ev->time.frames > n_samples ? n_samples : (uint32_t)ev->time.frames);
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
