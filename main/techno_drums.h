#pragma once

#include <math.h>
#include <string.h>
#include "ESP32Synth.h"

/* Synthesized drum voices for ESP32Synth's WAVE_CUSTOM hook. noteOn clears
 * vo->cw, so every hit starts from t = 0; the engine's ADSR and volume still
 * scale the output. Shapes are tuned per preset through vo->cp[]. */
namespace TechnoDrums {

constexpr float kRate = 32000.0f;  /* must match the synth sample rate */
constexpr float kTwoPi = 6.2831853f;

struct State {
    uint32_t t;      /* samples since note-on */
    uint32_t phase;  /* oscillator phase */
    uint32_t rng;
    float lp, bp, aux;  /* filter states (f1/f2 are note macros in ESP32SynthNotes.h) */
};
static_assert(sizeof(State) <= sizeof(uint32_t) * SYNTH_CUSTOM_WAVE_STATES, "drum state must fit cw[]");

static inline State load(const Voice *vo) { State s; memcpy(&s, vo->cw, sizeof(s)); return s; }
static inline void store(Voice *vo, const State &s) { memcpy(vo->cw, &s, sizeof(s)); }

static inline float noise(uint32_t &rng)
{
    rng = rng * 1664525u + 1013904223u;
    return (int32_t)rng * (1.0f / 2147483648.0f);
}

static inline float sine(uint32_t phase) { return sineLUT[phase >> SINE_SHIFT] * (1.0f / 32767.0f); }
static inline uint32_t phase_inc(float hz) { return (uint32_t)(hz * (4294967296.0f / kRate)); }
static inline float env_exp(float t_ms, float tau_ms) { return expf(-t_ms / tau_ms); }
static inline float param(const Voice *vo, int i, float fallback) { return vo->cp[i] > 0 ? vo->cp[i] : fallback; }

/* Mixes `next()` (about -1..1) into the buffer through the engine envelope and volume. */
template<typename F>
static inline void render(Voice *vo, int32_t *mix, int samples, int32_t env, int32_t env_step, F &&next)
{
    const int32_t vol = ((uint32_t)vo->vol * vo->trmModGain) >> 8;
    for(int i = 0; i < samples; ++i) {
        int32_t env_safe = env >> 14;
        env_safe &= ~(env_safe >> 31);
        const int32_t gain = (env_safe * vol) >> 14;
        float x = next();
        x = x > 1.0f ? 1.0f : (x < -1.0f ? -1.0f : x);
        mix[i] += ((int32_t)(x * 32767.0f) * gain) >> 16;
        env += env_step;
    }
}

/* Sine with an exponential pitch drop onto a body note folded into
 * [fold, 2*fold) Hz. cp: 0 amp tau ms, 1 start pitch x10, 2 pitch tau ms,
 * 3 drive x10, 4 fold Hz. */
static void Kick(Voice *vo, int32_t *mix, int samples, int32_t env, int32_t env_step)
{
    State s = load(vo);
    const float amp_tau = param(vo, 0, 250), start = param(vo, 1, 50) / 10.0f, pitch_tau = param(vo, 2, 18);
    const float drive = vo->cp[3] / 10.0f, fold = param(vo, 4, 40);
    float body = vo->freqVal ? vo->freqVal / 100.0f : fold * 1.25f;
    while(body >= fold * 2) body *= 0.5f;
    while(body < fold) body *= 2.0f;
    const float norm = drive > 0 ? 1.0f / tanhf(1.0f + drive) : 1.0f;
    render(vo, mix, samples, env, env_step, [&] {
        const float t_ms = s.t++ * (1000.0f / kRate);
        s.phase += phase_inc(body * (1.0f + (start - 1.0f) * env_exp(t_ms, pitch_tau)));
        float x = sine(s.phase) * env_exp(t_ms, amp_tau);
        if(drive > 0) x = tanhf(x * (1.0f + drive)) * norm;
        return x;
    });
    store(vo, s);
}

/* 909-style clap: band-passed noise in three quick bursts then a tail. */
static void Clap(Voice *vo, int32_t *mix, int samples, int32_t env, int32_t env_step)
{
    State s = load(vo);
    if(s.rng == 0) s.rng = 0x9E3779B9u ^ (uint32_t)(uintptr_t)vo;
    const float f = 2.0f * sinf(3.14159265f * 1150.0f / kRate), damp = 0.6f;  /* state-variable band-pass */
    render(vo, mix, samples, env, env_step, [&] {
        const float t_ms = s.t++ * (1000.0f / kRate);
        const float x = noise(s.rng);
        s.lp += f * s.bp;
        const float high = x - s.lp - damp * s.bp;
        s.bp += f * high;
        float amp = t_ms >= 30.0f ? 0.8f * env_exp(t_ms - 30.0f, 75.0f) : 0.0f;
        for(int burst = 0; burst < 3; ++burst) {
            const float start = burst * 10.0f;
            if(t_ms >= start && t_ms < start + 12.0f) amp += env_exp(t_ms - start, 2.5f);
        }
        return s.bp * amp * 2.2f;
    });
    store(vo, s);
}

/* Hi-hat: noise through two high-pass stages. cp: 0 decay tau ms. */
static void Hat(Voice *vo, int32_t *mix, int samples, int32_t env, int32_t env_step)
{
    State s = load(vo);
    if(s.rng == 0) s.rng = 0x85EBCA6Bu ^ (uint32_t)(uintptr_t)vo;
    const float tau = param(vo, 0, 20);
    const float k = 1.0f - expf(-kTwoPi * 7000.0f / kRate);
    render(vo, mix, samples, env, env_step, [&] {
        const float t_ms = s.t++ * (1000.0f / kRate);
        float x = noise(s.rng);
        s.lp += k * (x - s.lp); x -= s.lp;
        s.bp += k * (x - s.bp); x -= s.bp;
        return x * env_exp(t_ms, tau) * 1.6f;
    });
    store(vo, s);
}

/* Snare: a pitched sine thump plus high-passed noise. */
static void Snare(Voice *vo, int32_t *mix, int samples, int32_t env, int32_t env_step)
{
    State s = load(vo);
    if(s.rng == 0) s.rng = 0xC2B2AE35u ^ (uint32_t)(uintptr_t)vo;
    const float k = 1.0f - expf(-kTwoPi * 1400.0f / kRate);
    render(vo, mix, samples, env, env_step, [&] {
        const float t_ms = s.t++ * (1000.0f / kRate);
        s.phase += phase_inc(185.0f * (1.0f + 0.6f * env_exp(t_ms, 10.0f)));
        const float tone = sine(s.phase) * env_exp(t_ms, 45.0f) * 0.6f;
        float n = noise(s.rng);
        s.lp += k * (n - s.lp);
        n -= s.lp;
        return tone + n * env_exp(t_ms, 85.0f) * 0.8f;
    });
    store(vo, s);
}

/* Rimshot: two short sine partials. */
static void Rim(Voice *vo, int32_t *mix, int samples, int32_t env, int32_t env_step)
{
    State s = load(vo);
    uint32_t second = 0;
    memcpy(&second, &s.lp, sizeof(second));
    render(vo, mix, samples, env, env_step, [&] {
        const float t_ms = s.t++ * (1000.0f / kRate);
        s.phase += phase_inc(1660.0f);
        second += phase_inc(500.0f);
        return (sine(s.phase) * 0.5f + sine(second) * 0.6f) * env_exp(t_ms, 8.0f);
    });
    memcpy(&s.lp, &second, sizeof(second));
    store(vo, s);
}

}  // namespace TechnoDrums
