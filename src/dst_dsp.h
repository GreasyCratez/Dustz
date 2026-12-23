// dst_dsp.h - Dustz building blocks: rings, filters, followers, random LFOs, saturation. All allocation happens in
// alloc() (called from the plugin's constructor); everything else is realtime safe.
//
// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dst {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float u01(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float dbg(float db) { return std::pow(10.0f, db * 0.05f); }
inline float expMap(float t, float lo, float hi) { return lo * std::pow(hi / lo, u01(t)); }
inline float flush(float x) { return std::fabs(x) < 1.0e-20f ? 0.0f : x; }

// rational tanh: exact sign, |y| < 1, cheap. Good to |x| = 4.97 then clamps.
inline float tanhF(float x)
{
    if (x > 4.97f) return 1.0f;
    if (x < -4.97f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
// soft saturator that is linear below |x| < k and bends into 1
inline float softKnee(float x, float k = 0.8f, float ceiling = 1.0f)
{
    const float a = std::fabs(x);
    if (a <= k) return x;
    const float r = ceiling - k;
    const float y = k + r * tanhF((a - k) / r);
    return x < 0.0f ? -y : y;
}
// fast sine for an LFO phase 0..1 (parabolic, error < 0.1 %)
inline float sinP(float ph)
{
    float x = ph - std::floor(ph);
    x = x * 2.0f - 1.0f;                     // -1..1 maps -pi..pi
    const float y = 4.0f * x * (1.0f - std::fabs(x));
    return -(0.775f * y + 0.225f * y * std::fabs(y));
}
inline float triP(float ph) { float x = ph - std::floor(ph); return x < 0.5f ? 4.0f * x - 1.0f : 3.0f - 4.0f * x; }

struct Rng
{
    uint32_t s = 0x9E3779B9u;
    void seed(uint32_t v) { s = v ? v : 0x9E3779B9u; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }   // 0..1
    float bi() { return uni() * 2.0f - 1.0f; }
};

// a power-of-two ring of floats with fractional reads (delay in samples, >= 1)
struct Ring
{
    std::vector<float> buf;
    uint32_t mask = 0, w = 0;
    void alloc(uint32_t minSize)
    {
        uint32_t n = 1;
        while (n < minSize) n <<= 1;
        buf.assign(n, 0.0f);
        mask = n - 1;
        w = 0;
    }
    void clear() { std::fill(buf.begin(), buf.end(), 0.0f); w = 0; }
    float maxDelay() const { return (float)(mask - 4); }
    void write(float x) { buf[w] = x; w = (w + 1) & mask; }
    float at(uint32_t back) const { return buf[(w - back) & mask]; }
    float readLin(float d) const
    {
        d = std::clamp(d, 1.0f, maxDelay());
        const uint32_t i = (uint32_t)d;
        const float f = d - (float)i;
        const float a = buf[(w - i) & mask], b = buf[(w - i - 1) & mask];
        return a + (b - a) * f;
    }
    float readCubic(float d) const
    {
        d = std::clamp(d, 2.0f, maxDelay());
        const uint32_t i = (uint32_t)d;
        const float f = d - (float)i;
        const float y0 = buf[(w - i + 1) & mask], y1 = buf[(w - i) & mask];
        const float y2 = buf[(w - i - 1) & mask], y3 = buf[(w - i - 2) & mask];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
    // read at an absolute (fractional) position in the ring
    float readAbs(double pos) const
    {
        const double n = (double)(mask + 1);
        pos = std::fmod(pos, n);
        if (pos < 0.0) pos += n;
        const uint32_t i = (uint32_t)pos;
        const float f = (float)(pos - (double)i);
        const float a = buf[i & mask], b = buf[(i + 1) & mask];
        return a + (b - a) * f;
    }
};

struct OnePole   // low pass; hp() gives the complement
{
    float a = 1.0f, z = 0.0f;
    void setHz(float hz, float fs) { a = 1.0f - std::exp(-kTwoPi * std::clamp(hz, 1.0f, 0.45f * fs) / fs); }
    float lp(float x) { z += a * (x - z); z = flush(z); return z; }
    float hp(float x) { return x - lp(x); }
    void reset() { z = 0.0f; }
};

// TPT state variable filter (coefficients per sub-block)
struct Svf
{
    float g = 0.1f, k = 1.4f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set(float hz, float q, float fs)
    {
        g = std::tan(kPi * std::clamp(hz, 10.0f, 0.46f * fs) / fs);
        k = 1.0f / std::max(q, 0.3f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void run(float x, float& lp, float& bp, float& hp)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = flush(2.0f * v1 - ic1);
        ic2 = flush(2.0f * v2 - ic2);
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
    float lp(float x) { float l, b, h; run(x, l, b, h); return l; }
    float hp(float x) { float l, b, h; run(x, l, b, h); return h; }
    float bp(float x) { float l, b, h; run(x, l, b, h); return b; }
    void reset() { ic1 = ic2 = 0.0f; }
};

// peak-ish envelope follower with separate attack / release
struct Env
{
    float at = 0.1f, rt = 0.001f, z = 0.0f;
    void set(float attMs, float relMs, float fs)
    {
        at = 1.0f - std::exp(-1.0f / (0.001f * std::max(attMs, 0.01f) * fs));
        rt = 1.0f - std::exp(-1.0f / (0.001f * std::max(relMs, 0.01f) * fs));
    }
    float run(float x)
    {
        const float a = std::fabs(x);
        z += (a > z ? at : rt) * (a - z);
        z = flush(z);
        return z;
    }
    void reset() { z = 0.0f; }
};

// smooth random wander: glides to a new random target every period
struct Wander
{
    Rng r;
    float cur = 0.0f, from = 0.0f, to = 0.0f, ph = 1.0f;
    void seed(uint32_t s) { r.seed(s); }
    // advance by dt seconds at rate hz; returns -1..1, smooth (cosine glide)
    float step(float hz, float dt)
    {
        ph += hz * dt;
        if (ph >= 1.0f) { ph -= std::floor(ph); from = to; to = r.bi(); }
        const float t = 0.5f - 0.5f * std::cos(kPi * ph);
        cur = from + (to - from) * t;
        return cur;
    }
    void reset() { cur = from = to = 0.0f; ph = 1.0f; }
};

// tilt EQ around a pivot: a one-pole split, low and high bands scaled oppositely
struct Tilt
{
    OnePole s;
    float gl = 1.0f, gh = 1.0f;
    void set(float tiltDb, float pivotHz, float fs)
    {
        s.setHz(pivotHz, fs);
        gl = dbg(-0.5f * tiltDb);
        gh = dbg(0.5f * tiltDb);
    }
    float run(float x) { const float l = s.lp(x); return l * gl + (x - l) * gh; }
    void reset() { s.reset(); }
};

struct DcBlock
{
    float x1 = 0, y1 = 0, r = 0.999f;
    void set(float fs) { r = 1.0f - kTwoPi * 12.0f / fs; }
    float run(float x) { const float y = x - x1 + r * y1; x1 = x; y1 = flush(y); return y1; }
    void reset() { x1 = y1 = 0.0f; }
};

// one-pole allpass (phaser stage): y = a*x + x1 - a*y1
struct Ap1
{
    float x1 = 0, y1 = 0;
    float run(float x, float a) { const float y = a * x + x1 - a * y1; x1 = x; y1 = flush(y); return y; }
    void reset() { x1 = y1 = 0.0f; }
};

// Schroeder allpass on a ring (reverb diffusion)
struct ApRing
{
    Ring r;
    float d = 100.0f;
    float run(float x, float g)
    {
        const float del = r.readLin(d);
        const float v = x + g * del;
        r.write(flush(v));
        return del - g * v;
    }
};

// a ramp that removes a click when a module switches: g goes 0 <-> 1 in ~8 ms
struct Fade
{
    float g = 0.0f, step = 0.004f;
    void set(float fs) { step = 1.0f / (0.008f * fs); }
    void toward(bool on) { g += on ? step : -step; g = u01(g); }
};

}  // namespace dst
