// dst_engine.h - Dustz audio: the effects section of a sampler, sixteen effects that can all be on at once.
//
// SPDX-License-Identifier: MIT
//
// Signal flow (stereo):
//
//   in -+-> FILTER+DRIVE -> ISOLATOR -> COMP -> PITCH -+-> [ DIRT ]  <->  [ SPACE ] -+-> DOWNER -> LOOPER -> (bends) -+-> MIX -> OUTPUT
//       |                                     (ORDER swaps the two groups)                                  |
//       +---------------------------------------- dry -----------------------------------------------------+
//
//   DIRT  : WARM SAT -> LO-FI -> 303 VINYL -> 404 VINYL -> CASSETTE
//   SPACE : CHORUS -> PHASER -> SLICER -> TAPE ECHO -> REVERB
//
// Each effect's controls follow the published parameter lists of the machines it is modelled on. How it sounds is our
// own work: no code, coefficient table or sample comes from a hardware unit or from anybody else's emulation.
//
// 303 VINYL is a chain, in this order: a playback curve (broad +3 dB hump near 1.4 kHz, steep roll-off above 9 kHz), a
// stereo-linked compressor whose release gets longer the harder it has been working (the pumping people use it for,
// with noise and flutter down), a soft clip, the turntable's speed error (once per revolution, plus drift, plus a
// little flutter), then the record's own surface: crackle, hiss, rumble, and scratches that come round every turn.
//
// Time is cut into hops of 16 samples: controls, LFOs and the compressors' gain are worked out once per hop and glide
// in between; only filters, delay lines, clippers and noise run per sample. Effects that are off cost nothing.
// No allocation after alloc(); no locks, no I/O.

#pragma once

#include "dst_dsp.h"
#include "dst_params.h"

#include <cstring>

namespace dst {

constexpr int kHop = 16;

// ---- knob laws (shared with formatValue and the tests) --------------------------------------------------------------
inline float levelGain(float v) { return v <= 0.004f ? 0.0f : std::pow(v / 0.75f, 2.4f); }          // 75 % = unity, 100 % = +6 dB
inline float outGain(float v) { return dbg((u01(v) - 0.5f) * 24.0f); }
inline float cutHz(float v) { return expMap(v, 20.0f, 16000.0f); }
inline float warmDb(float v) { return 48.0f * u01(v); }
inline float eqDb(float v) { return 48.0f * (u01(v) - 0.5f); }
inline float isoDb(float v) { return v < 0.5f ? -41.87f * (1.0f - 2.0f * u01(v)) : 24.0f * (u01(v) - 0.5f); }   // 0 = -INF
inline float isoGain(float v) { return v <= 0.004f ? 0.0f : dbg(isoDb(v)); }
inline float lofiHz(float v) { return expMap(v, 1000.0f, 44100.0f); }
inline float lofiBits(float v) { return 2.0f + 14.0f * u01(v); }
inline float lofiCut(float v) { return expMap(v, 200.0f, 16000.0f); }
inline float echoSec(float v) { return expMap(v, 0.010f, 0.800f); }
inline float verbSec(float v) { return expMap(v, 0.3f, 9.0f); }
inline float phaHz(float v) { return v <= 0.004f ? 0.0f : expMap(v, 0.05f, 8.0f); }
inline float loopMs(float v) { return expMap(1.0f - u01(v), 12.0f, 230.0f); }                       // up = shorter, as on the hardware
inline float ageYears(float v) { return 60.0f * u01(v); }
inline float attMs(float v) { return expMap(v, 0.3f, 60.0f); }
inline float ratioOf(float v) { return expMap(v, 1.5f, 20.0f); }
inline float dryOf(float b) { return std::min(1.0f, 2.0f * (1.0f - u01(b))); }                       // BALANCE 100-0 .. 0-100
inline float wetOf(float b) { return std::min(1.0f, 2.0f * u01(b)); }

constexpr int kNumDivs = 10;
constexpr float kDivBeats[kNumDivs] = { 0.125f, 1.0f / 6.0f, 0.25f, 1.0f / 3.0f, 0.375f, 0.5f, 2.0f / 3.0f, 0.75f, 1.0f, 1.5f };
constexpr int kNumDwnRates = 7;
constexpr float kDwnBeats[kNumDwnRates] = { 0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f };
constexpr int kNumSlcRates = 4;
constexpr float kSlcBeats[kNumSlcRates] = { 8.0f, 4.0f, 2.0f, 1.0f };                                // the pattern's length
constexpr int kNumLoopBeats = 6;
constexpr float kLoopBeats[kNumLoopBeats] = { 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f };
inline int loopStep(float v) { return std::clamp((int)(u01(v) * kNumLoopBeats), 0, kNumLoopBeats - 1); }
inline int divFor(float sec, float bpm)                     // the note nearest to a time (by ratio)
{
    int best = 0; float bd = 1e9f;
    for (int i = 0; i < kNumDivs; ++i) { const float d = std::fabs(std::log(kDivBeats[i] * 60.0f / bpm / sec)); if (d < bd) { bd = d; best = i; } }
    return best;
}
// sixteen gate patterns of sixteen steps, first step in the highest bit
constexpr int kNumPats = 16;
constexpr uint16_t kPats[kNumPats] = { 0xAAAA, 0xCCCC, 0xF0F0, 0xEEEE, 0xB6DB, 0xAAEA, 0xD5D5, 0xE4E4,
                                       0x9249, 0xFCA8, 0xA0BA, 0xFF55, 0x8888, 0xEAB5, 0xF5A0, 0x8BEF };

// ---- helpers ---------------------------------------------------------------------------------------------------------
inline float fastLog2(float x)
{
    union { float f; uint32_t i; } u{ x < 1.0e-9f ? 1.0e-9f : x };
    const float e = (float)((int)(u.i >> 23) - 127);
    u.i = (u.i & 0x7FFFFFu) | 0x3F800000u;
    const float m = u.f;
    return e + (-0.33582878f * m + 2.0f) * m - 1.65871022f;
}
inline float fastDb(float x) { return 6.0205999f * fastLog2(x); }

// x / sqrt(1 + x^2), antialiased (first-order antiderivative): a clipper that stays clean at 48 dB of drive
struct Sat
{
    double x0 = 0.0, F0 = 1.0;
    float run(float xf)
    {
        const double x = xf, F = std::sqrt(1.0 + x * x), d = x - x0;
        double y;
        if (std::fabs(d) > 1.0e-4) y = (F - F0) / d;
        else { const double m = 0.5 * (x + x0); y = m / std::sqrt(1.0 + m * m); }
        x0 = x; F0 = F;
        return (float)y;
    }
    void reset() { x0 = 0.0; F0 = 1.0; }
};
inline float satMakeup(float g, float ref) { return std::sqrt(1.0f + ref * ref * g * g) / g; }       // level at `ref` stays put

// a ring that can be emptied in no time: anything older than the last clear() reads as silence
struct Tape
{
    std::vector<float> b;
    uint32_t mask = 0, w = 0, fill = 0;
    void alloc(uint32_t n) { b.assign(n, 0.0f); mask = n - 1; w = fill = 0; }
    void clear() { fill = 0; }
    void write(float x) { b[w] = x; w = (w + 1) & mask; if (fill < mask) ++fill; }
    float at(uint32_t back) const { return back > fill ? 0.0f : b[(w - back) & mask]; }
    float lin(float d) const
    {
        d = std::clamp(d, 1.0f, (float)(mask - 4));
        const uint32_t i = (uint32_t)d; const float f = d - (float)i, a = at(i);
        return a + (at(i + 1) - a) * f;
    }
    float cubic(float d) const
    {
        d = std::clamp(d, 2.0f, (float)(mask - 4));
        const uint32_t i = (uint32_t)d; const float f = d - (float)i;
        const float y0 = at(i - 1), y1 = at(i), y2 = at(i + 1), y3 = at(i + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
};
struct Tape2
{
    Tape l, r;
    void alloc(uint32_t n) { l.alloc(n); r.alloc(n); }
    void clear() { l.clear(); r.clear(); }
    void write(float a, float b) { l.write(a); r.write(b); }
};

struct Glide            // a value set once per hop that moves in a straight line until the next hop
{
    float v = 0.0f, d = 0.0f;
    void to(float t) { d = (t - v) * (1.0f / kHop); }
    float next() { v += d; return v; }
    void snap(float t) { v = t; d = 0.0f; }
};

struct Changed          // true when any of up to four numbers moved since the last call (skips needless pow / tan)
{
    float a = -1e9f, b = -1e9f, c = -1e9f, d = -1e9f;
    bool operator()(float x, float y = 0.0f, float z = 0.0f, float w = 0.0f)
    {
        if (std::fabs(x - a) < 1e-5f && std::fabs(y - b) < 1e-5f && std::fabs(z - c) < 1e-5f && std::fabs(w - d) < 1e-5f) return false;
        a = x; b = y; c = z; d = w; return true;
    }
    void reset() { a = b = c = d = -1e9f; }
};

struct Bell             // peaking band
{
    Svf s; float g = 0.0f;
    void set(float hz, float q, float gainDb, float fs) { s.set(hz, q, fs); g = (dbg(gainDb) - 1.0f) * s.k; }
    float run(float x) { return x + g * s.bp(x); }
};

// stereo-linked compressor. Its gain is worked out once per hop from the hop's peak and glides
struct Dyn
{
    float pk = 0.0f, env = 0.0f, gr = 0.0f, avg = 0.0f;
    Glide g;                                    // linear gain without make-up
    void reset() { pk = env = gr = avg = 0.0f; g.snap(1.0f); }
    void see(float l, float r) { pk = std::max(pk, std::max(std::fabs(l), std::fabs(r))); }
    // times in hops: 1 - exp(-hop / tau). `lag`: how much a long squeeze stretches the release (0 = not at all)
    void tick(float thr, float ratio, float knee, float aAtk, float aRel, float aEnv, float aAvg, float lag)
    {
        env = pk > env ? pk : env + aEnv * (pk - env);
        pk = 0.0f;
        const float over = fastDb(env) - thr, sl = 1.0f - 1.0f / ratio;
        const float want = over <= -0.5f * knee ? 0.0f : over >= 0.5f * knee ? over * sl : (over + 0.5f * knee) * (over + 0.5f * knee) / (2.0f * knee) * sl;
        avg += aAvg * (want - avg);
        gr += (want > gr ? aAtk : aRel / (1.0f + lag * std::min(1.0f, avg * (1.0f / 12.0f)))) * (want - gr);
        g.to(dbg(-gr));
    }
};

// ---- the record's surface ---------------------------------------------------------------------------------------------
struct Surface
{
    Rng rng;
    float fs = 48000.0f, rev = 0.0f, revInc = 0.0f, pClick = 0.0f;
    float hiss = 0.0f, crack = 0.0f, rumble = 0.0f;
    float hz[2] = {}, h2[2] = {}, ru[2] = {};
    float r1[2] = {}, r2[2] = {}, ra = 0.0f, rb = 0.0f;       // the click's ring (a two-pole resonator per channel)
    float ex[2] = {};
    struct Scratch { float at, amp, pan; } sc[5] = {};
    float th = 0.0f, thV = 0.0f, thPan = 0.0f;                // the thump of a scratch
    float aH = 0.5f, aR = 0.004f;
    int age = 0;
    void init(float rate, uint32_t seed)
    {
        fs = rate; rng.seed(seed);
        for (Scratch& s : sc) renew(s);
        aH = 1.0f - std::exp(-kTwoPi * 7000.0f / fs); aR = 1.0f - std::exp(-kTwoPi * 38.0f / fs);
        ring(2600.0f, 0.0009f);
    }
    void renew(Scratch& s) { s.at = rng.uni(); s.amp = 0.35f + 0.65f * rng.uni() * rng.uni(); s.pan = rng.bi() * 0.6f; }
    void ring(float f, float decay)
    {
        const float r = std::exp(-1.0f / (decay * fs));
        ra = 2.0f * r * std::cos(kTwoPi * f / fs); rb = -r * r;
    }
    // amounts are linear gains; dens = clicks per second
    void set(float amt, float dens, float hissLv, float crackLv, float rumbleLv, float revHz)
    {
        hiss = amt * hissLv; crack = amt * crackLv; rumble = amt * rumbleLv;
        pClick = dens * (0.15f + 0.85f * amt) / fs; revInc = revHz / fs;
    }
    void run(float& l, float& r)
    {
        const float wl = rng.bi(), wr = rng.bi();
        if (rng.uni() < pClick)
        {
            const float u = rng.uni(), a = (0.06f + 0.94f * u * u * u * u) * (rng.bi() > 0.0f ? 1.0f : -1.0f), p = rng.bi() * 0.7f;
            ex[0] += a * (1.0f - p); ex[1] += a * (1.0f + p);
            ring(1200.0f + 4600.0f * rng.uni(), 0.00018f + 0.0011f * (1.0f - u));
        }
        const float was = rev;
        rev += revInc;
        for (Scratch& s : sc)
            if (was < s.at && rev >= s.at)
            {
                const float a = s.amp * (0.7f + 0.3f * rng.uni());
                ex[0] += 1.1f * a * (1.0f - s.pan); ex[1] += 1.1f * a * (1.0f + s.pan);
                thV += 0.055f * a; thPan = s.pan;
            }
        if (rev >= 1.0f) { rev -= 1.0f; if (++age % 3 == 0) renew(sc[(age / 3) % 5]); }        // the groove moves on
        thV -= 0.0022f * th + 0.045f * thV;  th += thV;  th = flush(th);
        const float w[2] = { wl, wr }, pan[2] = { 1.0f - thPan, 1.0f + thPan };
        float o[2];
        for (int c = 0; c < 2; ++c)
        {
            hz[c] += aH * (w[c] - hz[c]);
            h2[c] += 0.03f * (hz[c] - h2[c]);
            ru[c] += aR * (w[c] - ru[c]);
            const float y = ra * r1[c] + rb * r2[c] + ex[c];
            ex[c] = 0.0f; r2[c] = r1[c]; r1[c] = flush(y);
            o[c] = hiss * (hz[c] - 0.7f * h2[c]) + crack * (0.30f * y + 0.5f * th * pan[c]) + rumble * ru[c];
        }
        l = o[0]; r = o[1];
    }
};

// ---- what every effect sees -------------------------------------------------------------------------------------------
struct Ctx
{
    float fs = 48000.0f, hopSec = kHop / 48000.0f;
    const float* v = nullptr;        // the parameters: floats smoothed, choices and switches as they are
    float bpm = 120.0f;
    double beat = 0.0;               // song position in beats at this hop
    float revHz = 0.5556f;           // the record's turns per second
    float noiseGate = 1.0f;          // 1 = noise at its set level
    float hopA(float sec) const { return 1.0f - std::exp(-hopSec / sec); }
    int pick(int i, int n) const { return std::clamp((int)std::lround(v[i]), 0, n - 1); }
};

// ---- 303 VINYL --------------------------------------------------------------------------------------------------------
struct Vinyl303
{
    Bell hump[2]; Svf lp[2], lp2[2]; OnePole hp[2]; Sat sat[2]; Dyn dyn; Surface sf; Tape2 line; Glide del, lev;
    Wander drift, flut; float ph = 0.0f, thr = -20.0f, ratio = 4.0f, mk = 1.0f, a1 = 0, a2 = 0, a3 = 0, a4 = 0, mw = 0.0f;
    Changed c;
    void alloc() { line.alloc(4096); }
    void init(const Ctx& x)
    {
        for (int i = 0; i < 2; ++i) { hump[i].set(1400.0f, 0.75f, 3.0f, x.fs); lp[i].set(9000.0f, 0.58f, x.fs); lp2[i].set(11500.0f, 0.9f, x.fs); hp[i].setHz(26.0f, x.fs); }
        a1 = x.hopA(0.0016f); a2 = x.hopA(0.16f); a3 = x.hopA(0.05f); a4 = x.hopA(0.35f);
        sf.init(x.fs, 303u); drift.seed(33u); flut.seed(78u);
        reset();
    }
    void reset()
    {
        for (int i = 0; i < 2; ++i) { hump[i].s.reset(); lp[i].reset(); lp2[i].reset(); hp[i].reset(); sat[i].reset(); }
        dyn.reset(); line.clear(); del.snap(2.5f); c.reset(); mw = 0.0f; lev.snap(0.0f);
    }
    void tick(const Ctx& x)
    {
        const float k = x.v[k3Comp];
        if (c(k)) { thr = -14.0f - 22.0f * k; ratio = 2.5f + 7.5f * k; mk = dbg(3.0f + 18.0f * k * (1.0f - 0.10f * k)); }
        dyn.tick(thr, ratio, 8.0f, a1, a2, a3, a4, 2.4f);
        const float n = x.v[k3Noise];
        sf.set(n * n * x.noiseGate, 26.0f, 0.040f, 0.62f, 0.45f, x.revHz);
        // the platter: an off-centre hole (one swing a turn, with a lopsided second), slow drift, a little motor flutter
        ph += x.revHz * x.hopSec; ph -= std::floor(ph);
        const float w = x.v[k3Wow], amt = w * w * 0.0085f * x.fs * std::min(1.0f, 0.5556f / x.revHz + 0.15f);
        const float s = 0.62f * sinP(ph) + 0.16f * sinP(2.0f * ph + 0.2f) + 0.22f * drift.step(0.9f, x.hopSec);
        const float f = 0.018f * sinP(ph * 13.0f) + 0.030f * flut.step(11.0f, x.hopSec);
        mw += 0.06f * (amt - mw);
        del.to(2.5f + mw * (1.05f + s + f));
        lev.to(levelGain(x.v[k3Level]));
    }
    void run(float& l, float& r)
    {
        float io[2] = { l, r };
        for (int i = 0; i < 2; ++i) { float y = io[i] - hp[i].lp(io[i]); y = hump[i].run(y); io[i] = lp2[i].lp(lp[i].lp(y)); }
        dyn.see(io[0], io[1]);
        const float g = dyn.g.next(), gm = g * mk;
        for (int i = 0; i < 2; ++i) io[i] = sat[i].run(io[i] * gm * 1.35f) * 1.03f;
        line.write(io[0], io[1]);
        const float d = del.next(), L = lev.next();
        float nl, nr;
        sf.run(nl, nr);
        const float ng = 0.35f + 0.65f * g;                   // the noise ducks under the music with the compressor
        l = (line.l.cubic(d) + nl * ng) * L;
        r = (line.r.cubic(d) + nr * ng) * L;
    }
};

// ---- 404 VINYL: gentler squeeze, and FREQUENCY sets how much of the spectrum the record player gets out ----------------
struct Vinyl404
{
    Bell honk[2]; Svf lp[2], hp[2]; Sat sat[2]; Dyn dyn; Surface sf; Tape2 line; Glide del;
    Wander drift, flut; float ph = 0.0f, a1 = 0, a2 = 0, a3 = 0, a4 = 0, mw = 0.0f, mk = 1.0f;
    Changed c;
    void alloc() { line.alloc(4096); }
    void init(const Ctx& x)
    {
        a1 = x.hopA(0.008f); a2 = x.hopA(0.22f); a3 = x.hopA(0.04f); a4 = x.hopA(0.35f);
        sf.init(x.fs, 404u); drift.seed(45u); flut.seed(16u);
        reset();
    }
    void reset()
    {
        for (int i = 0; i < 2; ++i) { honk[i].s.reset(); lp[i].reset(); hp[i].reset(); sat[i].reset(); }
        dyn.reset(); line.clear(); del.snap(2.5f); c.reset(); mw = 0.0f;
    }
    void tick(const Ctx& x)
    {
        const float f = x.v[k4Freq];
        if (c(f))
        {
            const float cut = expMap(f, 1700.0f, 15000.0f), low = expMap(1.0f - f, 24.0f, 330.0f), h = 1.0f - f;
            for (int i = 0; i < 2; ++i) { lp[i].set(cut, 0.8f, x.fs); hp[i].set(low, 0.75f, x.fs); honk[i].set(1150.0f, 0.8f, 1.0f + 4.0f * h, x.fs); }
            mk = dbg(6.2f + 1.6f * h);
        }
        dyn.tick(-21.0f, 2.4f, 10.0f, a1, a2, a3, a4, 1.0f);
        const float n = x.v[k4Noise];
        sf.set(n * n * x.noiseGate, 46.0f, 0.085f, 0.34f, 0.30f, x.revHz);
        ph += x.revHz * x.hopSec; ph -= std::floor(ph);
        const float w = x.v[k4Wow], amt = w * w * 0.0048f * x.fs * std::min(1.0f, 0.5556f / x.revHz + 0.15f);
        const float s = 0.70f * sinP(ph) + 0.30f * drift.step(1.3f, x.hopSec), q = 0.026f * sinP(ph * 11.0f) + 0.060f * flut.step(9.0f, x.hopSec);
        mw += 0.06f * (amt - mw);
        del.to(2.5f + mw * (1.09f + s + q));
    }
    void run(float& l, float& r)
    {
        float io[2] = { l, r };
        for (int i = 0; i < 2; ++i) io[i] = lp[i].lp(honk[i].run(hp[i].hp(io[i])));
        dyn.see(io[0], io[1]);
        const float g = dyn.g.next(), gm = g * mk;
        for (int i = 0; i < 2; ++i) io[i] = sat[i].run(io[i] * gm) ;
        line.write(io[0], io[1]);
        const float d = del.next();
        float nl, nr;
        sf.run(nl, nr);
        l = line.l.cubic(d) + nl * (0.6f + 0.4f * g);
        r = line.r.cubic(d) + nr * (0.6f + 0.4f * g);
    }
};

// ---- CASSETTE ----------------------------------------------------------------------------------------------------------
struct Cassette
{
    Tilt tilt[2]; Bell bump[2]; OnePole pre[2]; Svf lp[2]; Sat sat[2]; Tape2 line; Glide del, gain; Rng rng;
    Wander wow, flut, drop, az; float ph = 0.0f, mw = 0.0f, drv = 1.0f, mk = 1.0f, bias = 0.0f, hissG = 0.0f, hz[2] = {}, hzA = 0.5f;
    float wait = 1.0f, dipT = 0.0f, dipLen = 1.0f, dipAmt = 0.0f, stretch = 0.0f, pre2 = 0.8f;
    DcBlock dc[2]; Changed c, c2;
    void alloc() { line.alloc(8192); }
    void init(const Ctx& x)
    {
        rng.seed(60u); wow.seed(1u); flut.seed(2u); drop.seed(3u); az.seed(4u);
        for (int i = 0; i < 2; ++i) { bump[i].set(92.0f, 0.9f, 2.2f, x.fs); pre[i].setHz(3200.0f, x.fs); dc[i].set(x.fs); }
        hzA = 1.0f - std::exp(-kTwoPi * 6500.0f / x.fs);
        reset();
    }
    void reset()
    {
        for (int i = 0; i < 2; ++i) { tilt[i].reset(); bump[i].s.reset(); pre[i].reset(); lp[i].reset(); sat[i].reset(); dc[i].reset(); hz[i] = 0.0f; }
        line.clear(); del.snap(2.5f); gain.snap(1.0f); c.reset(); c2.reset(); mw = stretch = dipT = 0.0f; wait = 0.6f;
    }
    void tick(const Ctx& x)
    {
        const float age = x.v[kCAge], tone = x.v[kCTone], d = x.v[kCDrive];
        if (c(tone, age))
            for (int i = 0; i < 2; ++i) { tilt[i].set((tone - 0.5f) * 18.0f, 900.0f, x.fs); lp[i].set(expMap(1.0f - age, 2600.0f, 14500.0f), 0.66f, x.fs); }
        if (c2(d)) { drv = dbg(1.5f + 24.0f * d); mk = satMakeup(drv, 0.20f); bias = 0.10f + 0.12f * d; }
        const float h = x.v[kCHiss];
        hissG = h * h * (0.050f + 0.05f * age) * x.noiseGate;
        // oxide flaking off: an old tape loses level now and then
        const float q = std::max(0.0f, drop.step(3.5f, x.hopSec) - 0.35f) * 1.54f;
        gain.to(1.0f - 0.80f * age * age * q);
        // capstan and reels
        ph += 9.4f * x.hopSec; ph -= std::floor(ph);
        const float w = x.v[kCWow], amt = w * w * 0.0030f * x.fs;
        mw += 0.06f * (amt - mw);
        const float m = 0.88f * wow.step(1.7f, x.hopSec) + 0.045f * sinP(ph) + 0.045f * flut.step(14.0f, x.hopSec);
        // CATCH: the tape has stretched and sticks for a moment, then the reels pull it straight again
        const float cat = x.v[kCCatch];
        if (dipT > 0.0f)
        {
            dipT -= x.hopSec;
            const float t = u01(1.0f - dipT / dipLen);
            stretch += dipAmt * (0.5f - 0.5f * std::cos(kTwoPi * t)) * (float)kHop;
        }
        else if (cat > 0.004f)
        {
            wait -= x.hopSec * (0.25f + 1.9f * cat);
            if (wait <= 0.0f) { wait = 0.35f + 1.8f * rng.uni(); dipLen = 0.10f + 0.42f * rng.uni(); dipT = dipLen; dipAmt = cat * (0.02f + 0.13f * rng.uni()); }
        }
        stretch *= 1.0f - x.hopSec / 0.55f;
        del.to(2.5f + mw * (1.0f + m) + stretch);
    }
    void run(float& l, float& r)
    {
        float io[2] = { l, r };
        const float g = gain.next(), d = del.next();
        for (int i = 0; i < 2; ++i)
        {
            const float e = io[i] + pre2 * (io[i] - pre[i].lp(io[i]));                    // treble goes on hot: it saturates first
            io[i] = dc[i].run(sat[i].run(e * drv + bias)) * mk;
        }
        line.write(io[0], io[1]);
        io[0] = line.l.cubic(d); io[1] = line.r.cubic(d + 0.0f);
        for (int i = 0; i < 2; ++i)
        {
            hz[i] += hzA * (rng.bi() - hz[i]);
            const float y = io[i] * g + hissG * hz[i];
            io[i] = lp[i].lp(tilt[i].run(bump[i].run(y))) * 0.93f;
        }
        l = io[0]; r = io[1];
    }
};

// ---- WARM SAT ----------------------------------------------------------------------------------------------------------
struct Warm
{
    Sat sat[2]; OnePole lo[2], hi[2], sag[2]; DcBlock dc[2]; Glide g, mk, gl, gh; float b = 0.0f; Changed c, c2;
    void init(const Ctx& x) { for (int i = 0; i < 2; ++i) { lo[i].setHz(160.0f, x.fs); hi[i].setHz(4200.0f, x.fs); sag[i].setHz(240.0f, x.fs); dc[i].set(x.fs); } reset(); }
    void reset() { for (int i = 0; i < 2; ++i) { sat[i].reset(); lo[i].reset(); hi[i].reset(); sag[i].reset(); dc[i].reset(); } c.reset(); c2.reset(); fresh = true; }
    bool fresh = true;
    float tg = 1.0f, tm = 1.0f, tl = 1.0f, th = 1.0f;
    void tick(const Ctx& x)
    {
        if (c(x.v[kWDrive], x.v[kWLevel])) { tg = dbg(warmDb(x.v[kWDrive])); tm = satMakeup(tg, 0.22f) * levelGain(x.v[kWLevel]); b = 0.22f * std::min(1.0f, 4.0f * x.v[kWDrive]); }
        if (c2(x.v[kWLow], x.v[kWHigh])) { tl = dbg(eqDb(x.v[kWLow])); th = dbg(eqDb(x.v[kWHigh])); }
        if (fresh) { g.snap(tg); mk.snap(tm); gl.snap(tl); gh.snap(th); fresh = false; }
        g.to(tg); mk.to(tm); gl.to(tl); gh.to(th);
    }
    void run(float& l, float& r)
    {
        float io[2] = { l, r };
        const float G = g.next(), M = mk.next(), L = gl.next(), H = gh.next();
        for (int i = 0; i < 2; ++i)
        {
            const float x = io[i] + 0.35f * sag[i].lp(io[i]);                             // the low mids lean into it
            const float y = dc[i].run(sat[i].run(x * G + b)) * M * 0.92f;
            const float low = lo[i].lp(y), top = y - hi[i].lp(y);
            io[i] = low * L + (y - low - top) + top * H;
        }
        l = io[0]; r = io[1];
    }
};

// ---- LO-FI: the sample clock and the word length turned down -----------------------------------------------------------
struct Lofi
{
    float ph = 0.0f, inc = 1.0f, q = 32768.0f, iq = 1.0f, held[2] = {}, prev[2] = {}, was[2] = {}; Svf lp[2]; Changed c; Glide dg, wg; bool fresh = true;
    void init(const Ctx&) { reset(); }
    void reset() { ph = 0.0f; for (int i = 0; i < 2; ++i) { held[i] = prev[i] = was[i] = 0.0f; lp[i].reset(); } c.reset(); fresh = true; }
    void tick(const Ctx& x)
    {
        if (c(x.v[kLRate], x.v[kLBits], x.v[kLFilter]))
        {
            inc = std::min(1.0f, lofiHz(x.v[kLRate]) / x.fs);
            q = std::pow(2.0f, lofiBits(x.v[kLBits]) - 1.0f); iq = 1.0f / q;
            for (Svf& s : lp) s.set(lofiCut(x.v[kLFilter]), 0.75f, x.fs);
        }
        const float b = x.v[kLBal];
        if (fresh) { dg.snap(dryOf(b)); wg.snap(wetOf(b)); fresh = false; }
        dg.to(dryOf(b)); wg.to(wetOf(b));
    }
    void run(float& l, float& r)
    {
        const float in[2] = { l, r }, D = dg.next(), W = wg.next();
        float out[2];
        ph += inc;
        const bool tickNow = ph >= 1.0f;
        const float f = tickNow ? (ph - 1.0f) / inc : 0.0f;                               // how long ago the clock ticked, 0..1 samples
        if (tickNow) ph -= 1.0f;
        for (int i = 0; i < 2; ++i)
        {
            float y = held[i];
            if (tickNow)
            {
                const float s = in[i] + (prev[i] - in[i]) * f;                            // the input at that moment
                const float n = std::floor(std::clamp(s, -1.0f, 1.0f) * q + 0.5f) * iq;
                y = held[i] + (n - held[i]) * f;                                          // the step lands between two samples
                held[i] = n;
            }
            prev[i] = in[i];
            out[i] = in[i] * D + lp[i].lp(y) * W;
        }
        l = out[0]; r = out[1];
    }
};

// ---- COMP --------------------------------------------------------------------------------------------------------------
struct Comp
{
    Dyn dyn; Changed c; float thr = -20.0f, ratio = 4.0f, tm = 1.0f, a1 = 0.2f, a2 = 0, a3 = 0, a4 = 0; Glide mk; bool fresh = true;
    void init(const Ctx& x) { a2 = x.hopA(0.18f); a3 = x.hopA(0.03f); a4 = x.hopA(0.3f); reset(); }
    void reset() { dyn.reset(); c.reset(); fresh = true; }
    void tick(const Ctx& x)
    {
        if (c(x.v[kPSustain], x.v[kPAttack], x.v[kPRatio], x.v[kPLevel]))
        {
            thr = -6.0f - 32.0f * x.v[kPSustain]; ratio = ratioOf(x.v[kPRatio]); a1 = x.hopA(0.001f * attMs(x.v[kPAttack]));
            tm = dbg(1.15f * std::max(0.0f, -13.0f - thr) * (1.0f - 1.0f / ratio)) * levelGain(x.v[kPLevel]);
        }
        if (fresh) { mk.snap(tm); fresh = false; }
        mk.to(tm);
        dyn.tick(thr, ratio, 6.0f, a1, a2, a3, a4, 0.8f);
    }
    void run(float& l, float& r) { dyn.see(l, r); const float g = dyn.g.next() * mk.next(); l *= g; r *= g; }
};

// ---- FILTER + DRIVE ----------------------------------------------------------------------------------------------------
struct FiltDrive
{
    Svf a[2], b[2]; Sat sat[2]; Changed c, c2; int type = 0; Glide g, m; float tg = 1.0f, tm = 1.0f, w = 0.0f; bool fresh = true;
    void init(const Ctx&) { reset(); }
    void reset() { for (int i = 0; i < 2; ++i) { a[i].reset(); b[i].reset(); sat[i].reset(); } c.reset(); c2.reset(); fresh = true; }
    void tick(const Ctx& x)
    {
        type = x.pick(kFType, 4);
        if (c(x.v[kFCut], x.v[kFRes], (float)type))
        {
            const float q = 0.707f * std::pow(16.0f, x.v[kFRes]), hz = cutHz(x.v[kFCut]);
            for (int i = 0; i < 2; ++i) { a[i].set(hz, type == 3 ? std::max(0.8f * q, 0.54f) : q, x.fs); b[i].set(hz, 0.9f, x.fs); }
        }
        if (c2(x.v[kFDrive])) { tg = dbg(36.0f * x.v[kFDrive]); tm = satMakeup(tg, 0.22f); }
        w = std::min(1.0f, x.v[kFDrive] * 20.0f);
        if (fresh) { g.snap(tg); m.snap(tm); fresh = false; }
        g.to(tg); m.to(tm);
    }
    void run(float& l, float& r)
    {
        float io[2] = { l, r };
        const float G = g.next(), M = m.next();
        for (int i = 0; i < 2; ++i)
        {
            float lo, bp, hi;
            a[i].run(io[i], lo, bp, hi);
            float y = type == 1 ? hi : type == 2 ? bp * a[i].k : type == 3 ? b[i].lp(lo) : lo;
            const float s = sat[i].run(y * G) * M * 0.95f;
            y += (s - y) * w;
            io[i] = softKnee(y, 0.8f, 1.1f);
        }
        l = io[0]; r = io[1];
    }
};

// ---- ISOLATOR: 24 dB/oct crossovers at 250 Hz and 3.5 kHz; flat sums back to the input ----------------------------------
struct Iso
{
    Svf a[2][2], b[2][2], ap[2]; Glide g[3]; bool fresh = true; float k = 1.4142f;
    void init(const Ctx& x) { for (int i = 0; i < 2; ++i) { for (int j = 0; j < 2; ++j) { a[i][j].set(250.0f, 0.7071f, x.fs); b[i][j].set(3500.0f, 0.7071f, x.fs); } ap[i].set(3500.0f, 0.7071f, x.fs); a2[i].set(250.0f, 0.7071f, x.fs); b2[i].set(3500.0f, 0.7071f, x.fs); } k = ap[0].k; reset(); }
    Svf a2[2], b2[2];
    void reset() { for (int i = 0; i < 2; ++i) { for (int j = 0; j < 2; ++j) { a[i][j].reset(); b[i][j].reset(); } ap[i].reset(); a2[i].reset(); b2[i].reset(); } fresh = true; }
    void tick(const Ctx& x)
    {
        for (int j = 0; j < 3; ++j) { const float t = isoGain(x.v[kILow + j]); if (fresh) g[j].snap(t); g[j].to(t); }
        fresh = false;
    }
    void run(float& l, float& r)
    {
        float io[2] = { l, r };
        const float gl = g[0].next(), gm = g[1].next(), gh = g[2].next();
        for (int i = 0; i < 2; ++i)
        {
            float lo, bp, hi, l2, h2;
            a[i][0].run(io[i], lo, bp, hi);
            const float low = a[i][1].lp(lo), rest = a2[i].hp(hi);
            b[i][0].run(rest, l2, bp, h2);
            const float mid = b[i][1].lp(l2), top = b2[i].hp(h2);
            io[i] = gl * (low - 2.0f * k * ap[i].bp(low)) + gm * mid + gh * top;
        }
        l = io[0]; r = io[1];
    }
};

// ---- CHORUS: two bucket-brigade lines swept against each other by one triangle, modes I, II, I+II ------------------------
struct Chorus
{
    Tape2 line; float ph = 0.0f, nz[2] = {}; Glide dl, dr, dg, wg; OnePole a[2], b[2]; Rng rng; float ng = 0.0f; bool fresh = true;
    void alloc() { line.alloc(1024); }
    void init(const Ctx& x) { for (int i = 0; i < 2; ++i) { a[i].setHz(9500.0f, x.fs); b[i].setHz(9500.0f, x.fs); } rng.seed(106u); reset(); }
    void reset() { line.clear(); for (int i = 0; i < 2; ++i) { a[i].reset(); b[i].reset(); nz[i] = 0; } fresh = true; }
    void tick(const Ctx& x)
    {
        const int m = x.pick(kHMode, 3);
        static const float hz[3] = { 0.513f, 0.863f, 9.75f }, lo[3] = { 1.66f, 1.66f, 3.30f }, hi[3] = { 5.35f, 5.35f, 3.70f };
        ph += hz[m] * x.hopSec; ph -= std::floor(ph);
        const float t = triP(ph), mid = 0.0005f * (lo[m] + hi[m]) * x.fs, dep = 0.0005f * (hi[m] - lo[m]) * x.fs;
        const float L = mid + dep * t, R = m == 2 ? L : mid - dep * t, bl = x.v[kHBal];
        if (fresh) { dl.snap(L); dr.snap(R); dg.snap(dryOf(bl)); wg.snap(wetOf(bl)); fresh = false; }
        dl.to(L); dr.to(R); dg.to(dryOf(bl)); wg.to(wetOf(bl));
        ng = 0.020f * x.v[kHNoise] * x.v[kHNoise] * x.noiseGate;
    }
    void run(float& l, float& r)
    {
        const float D = dg.next(), W = wg.next(), m = a[0].lp(0.5f * (l + r));
        line.write(m + 0.35f * a[1].lp(0.5f * (l - r)), m - 0.0f);
        nz[0] += 0.4f * (rng.bi() - nz[0]); nz[1] += 0.4f * (rng.bi() - nz[1]);
        const float wl = b[0].lp(line.l.cubic(dl.next())) + ng * nz[0], wr = b[1].lp(line.r.cubic(dr.next())) + ng * nz[1];
        l = (l * D + wl * W) * 0.86f; r = (r * D + wr * W) * 0.86f;
    }
};

// ---- PHASER: six stages; RATE all the way down stops it and DEPTH sets the notches by hand --------------------------------
struct Phaser
{
    Ap1 s[2][6]; float ph = 0.0f, fb[2] = {}, k = 0.0f; Glide al, ar; bool fresh = true;
    void init(const Ctx&) { reset(); }
    void reset() { for (auto& c : s) for (Ap1& a : c) a.reset(); fb[0] = fb[1] = 0.0f; fresh = true; }
    static float coef(float hz, float fs) { const float t = std::tan(kPi * std::min(hz, 0.4f * fs) / fs); return (t - 1.0f) / (t + 1.0f); }
    void tick(const Ctx& x)
    {
        const float hz = phaHz(x.v[kPhRate]), d = x.v[kPhDepth];
        float L, R;
        if (hz > 0.0f)
        {
            ph += hz * x.hopSec; ph -= std::floor(ph);
            const float o = 1.75f * d;
            L = coef(850.0f * std::pow(2.0f, o * sinP(ph)), x.fs); R = coef(850.0f * std::pow(2.0f, o * sinP(ph + 0.22f)), x.fs);
        }
        else L = R = coef(expMap(d, 180.0f, 4200.0f), x.fs);
        if (fresh) { al.snap(L); ar.snap(R); fresh = false; }
        al.to(L); ar.to(R);
        k = 0.86f * x.v[kPhRes];
    }
    void run(float& l, float& r)
    {
        const float c[2] = { al.next(), ar.next() };
        float io[2] = { l, r };
        for (int i = 0; i < 2; ++i)
        {
            float y = io[i] + k * fb[i];
            for (Ap1& a : s[i]) y = a.run(y, c[i]);
            fb[i] = tanhF(y);
            io[i] = (io[i] + y) * (0.86f - 0.30f * k);
        }
        l = io[0]; r = io[1];
    }
};

// ---- SLICER: sixteen steps of gate in time with the song, with a flanger that FEEDBACK brings in --------------------------
struct Slicer
{
    Tape2 line; float gate = 1.0f, tg = 1.0f, aG = 0.01f, ph = 0.0f, fl = 0.0f, fr = 0.0f, k = 0.0f; Glide d, w; bool fresh = true;
    void alloc() { line.alloc(1024); }
    void init(const Ctx& x) { aG = 1.0f - std::exp(-1.0f / (0.0016f * x.fs)); reset(); }
    void reset() { line.clear(); fl = fr = 0.0f; fresh = true; }
    void tick(const Ctx& x)
    {
        const float len = kSlcBeats[x.pick(kSRate, kNumSlcRates)];
        const double p = x.beat / len;
        const int st = std::clamp((int)((p - std::floor(p)) * 16.0), 0, 15);
        tg = (kPats[x.pick(kSPat, kNumPats)] >> (15 - st)) & 1 ? 1.0f : 1.0f - x.v[kSDepth];
        ph += 0.16f * x.hopSec; ph -= std::floor(ph);
        const float D = (0.0026f + 0.0022f * sinP(ph)) * x.fs, f = x.v[kSFeed];
        if (fresh) { d.snap(D); w.snap(std::min(1.0f, 3.0f * f)); gate = tg; fresh = false; }
        d.to(D); w.to(std::min(1.0f, 3.0f * f)); k = 0.88f * f;
    }
    void run(float& l, float& r)
    {
        gate += aG * (tg - gate);
        const float D = d.next(), W = w.next();
        const float yl = line.l.lin(D), yr = line.r.lin(D);
        line.write(tanhF(l + k * yl), tanhF(r + k * yr));
        const float n = 1.0f - 0.42f * W;
        l = (l + W * yl) * n * gate; r = (r + W * yr) * n * gate;
    }
};

// ---- TAPE ECHO: one loop of tape, three playback heads --------------------------------------------------------------------
struct Echo
{
    Tape2 line; OnePole lp[2], lp2[2], hp[2]; Glide del, lev, g[3]; Wander w; float ph = 0.0f, t = 0.0f, k = 0.0f, nrm = 1.0f; bool fresh = true;
    void alloc() { line.alloc(131072); }
    void init(const Ctx& x) { for (int i = 0; i < 2; ++i) { lp[i].setHz(4600.0f, x.fs); lp2[i].setHz(7000.0f, x.fs); hp[i].setHz(85.0f, x.fs); } w.seed(201u); reset(); }
    void reset() { line.clear(); for (int i = 0; i < 2; ++i) { lp[i].reset(); lp2[i].reset(); hp[i].reset(); } fresh = true; }
    void tick(const Ctx& x)
    {
        float sec = echoSec(x.v[kETime]);
        if (x.v[kEchoSync] >= 0.5f) sec = std::min(kDivBeats[divFor(sec, x.bpm)] * 60.0f / x.bpm, 0.98f);
        const float want = std::min(sec * x.fs, 131000.0f / 2.8f);
        t = fresh ? want : t + x.hopA(0.16f) * (want - t);                                // the motor takes a moment: repeats bend
        ph += 1.1f * x.hopSec; ph -= std::floor(ph);
        const float D = t * (1.0f + 0.0011f * sinP(ph) + 0.0016f * w.step(2.3f, x.hopSec));
        static const uint8_t heads[7] = { 1, 2, 4, 3, 5, 6, 7 };
        const int m = heads[x.pick(kEHeads, 7)];
        const float n = m == 7 ? 0.62f : (m == 3 || m == 5 || m == 6) ? 0.75f : 1.0f;
        for (int i = 0; i < 3; ++i) { const float G = (m >> i) & 1 ? n : 0.0f; if (fresh) g[i].snap(G); g[i].to(G); }
        nrm = n;
        k = 1.12f * x.v[kEFeed];
        const float L = 1.15f * x.v[kELevel] * x.v[kELevel];
        if (fresh) { del.snap(D); lev.snap(L); fresh = false; }
        del.to(D); lev.to(L);
    }
    void run(float& l, float& r)
    {
        const float D = del.next(), L = lev.next(), a = g[0].next(), b = g[1].next(), c = g[2].next();
        const Tape* q[2] = { &line.l, &line.r };
        float in[2] = { l, r }, w_[2];
        for (int i = 0; i < 2; ++i)
        {
            float y = 0.0f;
            if (a > 0.001f) y += a * q[i]->lin(D);
            if (b > 0.001f) y += b * q[i]->lin(D * 1.90f);
            if (c > 0.001f) y += c * q[i]->lin(D * 2.76f);
            w_[i] = y;
            const float f = lp2[i].lp(lp[i].lp(in[i] + k * y));
            in[i] += L * y;
            w_[i] = 0.9f * tanhF((f - hp[i].lp(f)) * 1.12f);
        }
        line.write(w_[0], w_[1]);
        l = in[0]; r = in[1];
    }
};

// ---- REVERB: eight lines and a Hadamard mix, four allpasses in front ---------------------------------------------------------
struct Verb
{
    Tape ln[8], ap[4]; int len[8] = {}, al[4] = {}; float g[8] = {}, z[8] = {}, a = 0.5f, tl = 1.0f, th = 1.0f; OnePole hp, eq[2]; Changed c; Glide dg, wg; bool fresh = true;
    void alloc() { for (Tape& t : ln) t.alloc(16384); for (Tape& t : ap) t.alloc(2048); }
    void init(const Ctx& x)
    {
        static const int L[8] = { 1423, 1777, 2137, 2543, 2999, 3413, 3907, 4481 }, A[4] = { 149, 223, 389, 557 };
        const float s = x.fs / 48000.0f;
        for (int i = 0; i < 8; ++i) len[i] = std::min(16000, (int)((float)L[i] * s));
        for (int i = 0; i < 4; ++i) al[i] = std::min(2000, (int)((float)A[i] * s));
        hp.setHz(60.0f, x.fs); eq[0].setHz(1500.0f, x.fs); eq[1].setHz(1500.0f, x.fs);
        reset();
    }
    void reset() { for (Tape& t : ln) t.clear(); for (Tape& t : ap) t.clear(); for (float& q : z) q = 0.0f; hp.reset(); eq[0].reset(); eq[1].reset(); c.reset(); fresh = true; }
    void tick(const Ctx& x)
    {
        if (c(x.v[kRTime], x.v[kRTone]))
        {
            const float T = verbSec(x.v[kRTime]), t = 2.0f * x.v[kRTone] - 1.0f;
            for (int i = 0; i < 8; ++i) g[i] = std::pow(10.0f, -3.0f * (float)len[i] / (x.fs * T)) * 0.35355339f;
            a = 1.0f - std::exp(-kTwoPi * expMap(0.5f + 0.5f * t, 1800.0f, 11000.0f) / x.fs);
            tl = dbg(-5.0f * t); th = dbg(5.0f * t);
        }
        const float b = x.v[kRBal];
        if (fresh) { dg.snap(dryOf(b)); wg.snap(wetOf(b)); fresh = false; }
        dg.to(dryOf(b)); wg.to(wetOf(b));
    }
    void run(float& l, float& r)
    {
        float m = 0.5f * (l + r);
        m -= hp.lp(m);
        for (int i = 0; i < 4; ++i) { const float d = ap[i].at((uint32_t)al[i]), v = m + 0.62f * d; ap[i].write(flush(v)); m = d - 0.62f * v; }
        const float sd = 0.35f * (l - r);
        float y[8];
        for (int i = 0; i < 8; ++i) { z[i] += a * (ln[i].at((uint32_t)len[i]) - z[i]); z[i] = flush(z[i]); y[i] = z[i]; }
        const float ol = y[0] - y[2] + y[4] - y[6], or_ = y[1] - y[3] + y[5] - y[7];
        for (int s = 1; s < 8; s <<= 1)
            for (int i = 0; i < 8; ++i) if (!(i & s)) { const float p = y[i], q = y[i | s]; y[i] = p + q; y[i | s] = p - q; }
        for (int i = 0; i < 8; ++i) ln[i].write(y[i] * g[i] + ((i & 1) ? m - sd : m + sd) * ((i & 2) ? -1.0f : 1.0f));
        const float D = dg.next(), W = 0.40f * wg.next(), wl = eq[0].lp(ol), wr = eq[1].lp(or_);
        l = l * D + W * (wl * tl + (ol - wl) * th);
        r = r * D + W * (wr * tl + (or_ - wr) * th);
    }
};

// ---- DOWNER: over and over, the platter is let go and slows down -------------------------------------------------------------
struct Downer
{
    Tape2 line; Svf f[2]; float d = 2.0f, old = 2.0f, dd = 0.0f, od = 0.0f, x1 = 1.0f, xi = 0.004f; double last = 0.0; bool fresh = true;
    void alloc() { line.alloc(262144); }
    void init(const Ctx& x) { xi = 1.0f / (0.006f * x.fs); reset(); }
    void reset() { line.clear(); f[0].reset(); f[1].reset(); d = old = 2.0f; dd = od = 0.0f; x1 = 1.0f; fresh = true; }
    void tick(const Ctx& x)
    {
        const double p = x.beat / (double)kDwnBeats[x.pick(kDRate, kNumDwnRates)], fr = p - std::floor(p);
        if (fresh) { last = fr; fresh = false; }
        else if (fr < last || fr > last + 0.25) { old = d; od = dd; d = 2.0f; x1 = 0.0f; }       // let go of the platter: back to now
        last = fr;
        const float t = (float)fr, dep = x.v[kDDepth];
        dd = std::min(0.999f, dep * t * (2.0f - t));
        const float cut = 15500.0f * std::pow(2.0f, -6.0f * x.v[kDFilter] * dd);
        const float q = 0.7f * std::pow(11.0f, x.v[kDRes]);
        f[0].set(cut, q, x.fs); f[1].set(cut, q, x.fs);
    }
    void run(float& l, float& r)
    {
        line.write(l, r);
        const float m = 262000.0f;
        d = std::min(d + dd, m);
        float a = line.l.cubic(d), b = line.r.cubic(d);
        if (x1 < 1.0f) { old = std::min(old + od, m); x1 = std::min(1.0f, x1 + xi); a = line.l.cubic(old) * (1.0f - x1) + a * x1; b = line.r.cubic(old) * (1.0f - x1) + b * x1; }
        l = softKnee(f[0].lp(a), 0.8f, 1.1f); r = softKnee(f[1].lp(b), 0.8f, 1.1f);
    }
};

// ---- LOOPER: HOLD grabs the last moment and spins it, at any speed, either way ------------------------------------------------
struct Looper
{
    Tape2 line; double pos = 0.0; float len = 4800.0f, sp = 1.0f, xf = 140.0f; Glide spd, amp; bool fresh = true; float lim = 262000.0f;
    void alloc() { line.alloc(262144); }
    void init(const Ctx& x) { xf = 0.003f * x.fs; line.clear(); reset(); }
    void reset() { pos = 0.0; fresh = true; }
    void rec(float l, float r) { line.write(l, r); }          // always listening while HOLD is up
    void tick(const Ctx& x)
    {
        const float v = x.v[kLoLen];
        len = x.pick(kLoSize, 2) ? kLoopBeats[loopStep(v)] * 60.0f / x.bpm * x.fs : 0.001f * loopMs(v) * x.fs;
        len = std::clamp(len, 0.010f * x.fs, lim - 2.0f * xf);
        const float s = 2.0f * x.v[kLoSpeed] - 1.0f, a = std::min(1.0f, std::fabs(s) * 10.0f);
        if (fresh) { spd.snap(s); amp.snap(a); fresh = false; }
        spd.to(s); amp.to(a);
    }
    float head(const Tape& t, double p) const                   // p = samples after the loop's start
    {
        const float d = len - (float)p + 1.0f, a = t.cubic(std::max(d, 2.0f));
        const float e = ((float)p - (len - xf)) / xf;
        return e <= 0.0f ? a : a * (1.0f - e) + t.cubic(d + len) * e;
    }
    void run(float& l, float& r)
    {
        const float A = amp.next();
        pos += spd.next();
        if (pos >= len) pos = std::fmod(pos, (double)len);
        if (pos < 0.0) pos += len;
        pos = std::clamp(pos, 0.0, (double)len);
        l = head(line.l, pos) * A; r = head(line.r, pos) * A;
    }
};

// ---- PITCH: a delay line read faster or slower than it is written ----------------------------------------------------------
// The read head runs into the write head (or falls too far behind) and has to jump. Each jump goes to the spot whose
// waveform fits best (a correlation search on a quarter-rate mono copy, then to the sample), and cross-fades there. A
// search is about 10 000 multiplies and happens a few dozen times a second.
struct Pitch
{
    static constexpr int kT = 120, kDec = 4;                     // the piece compared: 120 quarter-rate points = 10 ms
    struct Voice { float d = 1000.0f, od = 0.0f, x = 1.0f, xi = 0.01f, r = 1.0f, rt = 1.0f, g = 0.0f, gt = 0.0f; };
    Tape2 line; Tape dec; Svf aa[2]; OnePole d1, d2, hp[2]; Voice vo[2]; Glide dg, wg; float k = 0.0f, fb[2] = {}, ms = 48.0f, aR = 0.01f, on = 0.0f; int dc = 0, age = 0; bool fresh = true; Changed c;
    void alloc() { line.alloc(16384); dec.alloc(4096); }
    void init(const Ctx& x) { ms = 0.001f * x.fs; aR = x.hopA(0.012f); d1.setHz(1800.0f, x.fs); d2.setHz(1800.0f, x.fs); hp[0].setHz(35.0f, x.fs); hp[1].setHz(35.0f, x.fs); reset(); }
    void reset() { line.clear(); dec.clear(); for (int i = 0; i < 2; ++i) { aa[i].reset(); hp[i].reset(); fb[i] = 0.0f; } d1.reset(); d2.reset(); c.reset(); on = 0.0f; age = 0; dc = 0; fresh = true; }
    static float xms(float r) { return r > 2.5f ? 12.0f / (r - 1.0f) : 8.0f; }                        // cross-fade, ms
    float low(float r) const { return (6.0f + (r > 1.0f ? xms(r) * (r - 1.0f) : 0.0f)) * ms; }        // the closest a head may get
    static float ratio(float semi) { return std::pow(2.0f, semi / 12.0f); }
    void tick(const Ctx& x)
    {
        const int two = (int)std::lround(x.v[kQTwo]);
        vo[0].rt = ratio((float)std::lround(x.v[kQPit])); vo[0].gt = 1.0f;
        if (two > 0) vo[1].rt = ratio((float)(two - 25));
        vo[1].gt = two > 0 ? 1.0f : 0.0f;
        const float b = x.v[kQBal], n = 1.0f / std::sqrt(dryOf(b) * dryOf(b) + wetOf(b) * wetOf(b));      // both at full in the middle: hold the level
        if (fresh)
        {
            for (Voice& v : vo) { v.r = v.rt; v.g = v.gt; v.d = low(v.r) + 20.0f * ms; v.x = 1.0f; }
            dg.snap(dryOf(b) * n); wg.snap(wetOf(b) * n); fresh = false;
        }
        for (Voice& v : vo) { v.r += aR * (v.rt - v.r); v.g += aR * (v.gt - v.g); if (std::fabs(v.r - v.rt) < 1.0e-5f) v.r = v.rt; }
        const float top = std::max(1.0f, std::max(vo[0].r, vo[1].g > 0.001f ? vo[1].r : 1.0f));
        if (c(top)) for (Svf& f : aa) f.set(std::min(16000.0f, 0.40f * x.fs / top), 0.7071f, x.fs);   // what would fold back after reading faster
        dg.to(dryOf(b) * n); wg.to(wetOf(b) * n * (1.0f - 0.28f * vo[1].g));
        k = 0.92f * x.v[kQFeed] / (1.0f + vo[1].g);                                                    // two voices must not feed more than one
    }
    // from delay d, the best delay lag further back (dir = 1) or nearer (dir = -1); lag between 12 and 36 ms
    float splice(float d, float dir) const
    {
        const int L0 = (int)(12.0f * ms) / kDec, L1 = std::min((int)(36.0f * ms) / kDec, 440), base = (int)d / kDec - kT / 2;
        float a[kT], b[kT + 446];
        const int from = dir > 0.0f ? base + L0 : base - L1, n = kT + L1 - L0 + 1;
        for (int i = 0; i < kT; ++i) a[i] = dec.at((uint32_t)std::max(1, base + i + 1));
        for (int i = 0; i < n; ++i) b[i] = dec.at((uint32_t)std::max(1, from + i + 1));
        auto score = [&](int o, int st) { float s = 0.0f, e = 1.0e-6f; for (int i = 0; i < kT; i += st) { s += a[i] * b[o + i]; e += b[o + i] * b[o + i]; } return s * std::fabs(s) / e; };
        int best = 0; float bs = -1.0e30f;
        for (int o = 0; o <= L1 - L0; o += 2) { const float s = score(o, 2); if (s > bs) { bs = s; best = o; } }
        const int c0 = best; bs = -1.0e30f;
        for (int o = std::max(0, c0 - 2); o <= std::min(L1 - L0, c0 + 2); ++o) { const float s = score(o, 1); if (s > bs) { bs = s; best = o; } }
        const float at0 = (float)((dir > 0.0f ? L0 + best : best - L1) * kDec);
        float bf = 0.0f; bs = -1.0e30f;                             // then to the sample, on the sound itself
        for (int o = -kDec; o <= kDec; ++o)
        {
            float s = 0.0f, e = 1.0e-6f;
            for (int i = -160; i < 160; i += 3)
            {
                const float p = d + (float)i; if (p < 1.0f || p + at0 + (float)o < 1.0f) continue;
                const uint32_t u = (uint32_t)p, w = (uint32_t)(p + at0 + (float)o);
                const float q = line.l.at(w) + line.r.at(w); s += (line.l.at(u) + line.r.at(u)) * q; e += q * q;
            }
            s = s * std::fabs(s) / e; if (s > bs) { bs = s; bf = (float)o; }
        }
        return d + at0 + bf;
    }
    void run(float& l, float& r)
    {
        const float il = aa[0].lp(l), ir = aa[1].lp(r);
        const float wl = softKnee(il + k * fb[0], 0.8f, 1.1f), wr = softKnee(ir + k * fb[1], 0.8f, 1.1f);
        line.write(wl, wr);
        const float m = d2.lp(d1.lp(wl + wr));
        if (++dc >= kDec) { dc = 0; dec.write(m); }
        float yl = 0.0f, yr = 0.0f;
        for (Voice& v : vo)
        {
            if (v.g < 0.001f && v.gt <= 0.0f) continue;
            const float sl = 1.0f - v.r;
            v.d += sl;
            if (v.x >= 1.0f)
            {
                const float lo = low(v.r), hi = 6.0f * ms + 38.0f * ms;
                if ((sl < 0.0f && v.d < lo) || (sl >= 0.0f && v.d > hi))
                {
                    v.od = v.d; v.d = splice(v.d, sl < 0.0f ? 1.0f : -1.0f); v.x = 0.0f; v.xi = 1.0f / (xms(v.r) * ms);
                }
            }
            v.d = std::clamp(v.d, 2.0f, 120.0f * ms);
            float a = line.l.cubic(v.d), b = line.r.cubic(v.d);
            if (v.x < 1.0f)
            {
                v.od = std::max(2.0f, v.od + sl); v.x = std::min(1.0f, v.x + v.xi);
                const float e = v.x * v.x * (3.0f - 2.0f * v.x);
                a = a * e + line.l.cubic(v.od) * (1.0f - e); b = b * e + line.r.cubic(v.od) * (1.0f - e);
            }
            yl += v.g * a; yr += v.g * b;
        }
        fb[0] = yl - hp[0].lp(yl); fb[1] = yr - hp[1].lp(yr);
        const float D = dg.next(), W = wg.next() * (1.0f - 0.25f * k);
        if (age < (int)(75.0f * ms)) ++age; else if (on < 1.0f) on = std::min(1.0f, on + 0.004f);     // dry until the line has filled
        l += on * (l * D + yl * W - l); r += on * (r * D + yr * W - r);
    }
};

// ---- the bends (BENT page): what a soldering iron does to the sampler ---------------------------------------------------------
struct Bends
{
    Tape2 line; Rng rng; Wander wob; float ph = 0.0f, sag = 0.0f, env = 0.0f, skip = 0.0f, want = 0.0f, old = 0.0f, x1 = 1.0f, xi = 0.002f, wait = 1.0f;
    Glide mod; float hold[2] = {}, div = 1.0f, cnt = 0.0f, burn = 0.0f, sp = 0.0f, fb[2] = {}, gate = 0.0f; int bank = 0, mask = 0, chunk = 12000, ci = 0; float maskT = 0.0f;
    void alloc() { line.alloc(131072); }
    void init(const Ctx& x) { rng.seed(101u); wob.seed(9u); xi = 1.0f / (0.004f * x.fs); chunk = (int)(0.25f * x.fs); reset(); }
    void reset() { line.clear(); sag = env = skip = old = 0.0f; x1 = 1.0f; mod.snap(2.0f); fb[0] = fb[1] = hold[0] = hold[1] = 0.0f; ci = 0; }
    void tick(const Ctx& x)
    {
        ph += x.revHz * x.hopSec; ph -= std::floor(ph);
        const float w = x.v[kBWarp], m = x.v[kBMotor];
        const float warp = w * w * 0.055f * x.fs * (1.0f + 0.8f * sinP(ph) + 0.2f * wob.step(1.3f, x.hopSec));
        sag += (m * std::min(1.0f, 2.4f * env) * 0.42f) * (float)kHop;                    // loud notes drag the motor down
        sag *= 1.0f - x.hopSec / 0.30f;
        mod.to(2.0f + warp + sag);
        const float s = x.v[kBSkip];
        if (s > 0.004f)
        {
            wait -= x.hopSec * (0.3f + 5.0f * s * s);
            if (wait <= 0.0f)
            {
                wait = 0.3f + rng.uni();
                old = skip; x1 = 0.0f;
                skip = rng.uni() < 0.35f ? 0.0f : std::min((0.05f + 0.75f * rng.uni() * rng.uni()) * x.fs, 60000.0f);
            }
        }
        else if (skip > 0.0f && x1 >= 1.0f) { old = skip; x1 = 0.0f; skip = 0.0f; }
        div = 1.0f + 23.0f * x.v[kBClock] * x.v[kBClock];
        burn = x.v[kBBurn]; sp = 0.96f * x.v[kBSpill]; bank = x.pick(kBBank, 3);
        maskT -= x.hopSec;
        if (maskT <= 0.0f) { maskT = 0.02f + 0.22f * rng.uni(); mask = rng.uni() < burn ? 1 << (6 + (int)(rng.uni() * (4.0f + 4.4f * burn))) : 0; if (rng.uni() < 0.5f * burn) mask |= 1 << (7 + (int)(rng.uni() * 5.0f)); }
    }
    void pre(float& l, float& r)                                 // the spill: the output soldered back to the input
    {
        const float a = std::max(std::fabs(l), std::fabs(r));
        gate += (a > gate ? 0.02f : 0.00004f) * (a - gate);
        const float g = sp * std::min(1.0f, gate * 12.0f);
        l = softKnee(l + g * fb[0], 0.7f, 1.0f); r = softKnee(r + g * fb[1], 0.7f, 1.0f);
    }
    void run(float& l, float& r)
    {
        const float a = std::max(std::fabs(l), std::fabs(r));
        env += (a > env ? 0.01f : 0.00025f) * (a - env);
        line.write(l, r);
        const float D = mod.next();
        float o[2] = { line.l.cubic(D + skip), line.r.cubic(D + skip) };
        if (x1 < 1.0f) { x1 = std::min(1.0f, x1 + xi); o[0] = o[0] * x1 + line.l.cubic(D + old) * (1.0f - x1); o[1] = o[1] * x1 + line.r.cubic(D + old) * (1.0f - x1); }
        if (bank == 1) { const float g = 1.9f * (float)chunk * 2.0f; o[0] = 0.8f * o[0] + 0.42f * line.r.lin(D + g); o[1] = 0.8f * o[1] + 0.42f * line.l.lin(D + g); }
        else if (bank == 2)                                       // chunks of the bank read backwards
        {
            if (++ci >= chunk) ci = 0;
            const float e = std::min(1.0f, (float)std::min(ci, chunk - ci) * 0.006f), dd = D + 2.0f * (float)ci;
            o[0] = line.l.lin(dd) * e; o[1] = line.r.lin(dd) * e;
        }
        cnt += 1.0f;
        if (cnt >= div) { cnt -= div; hold[0] = o[0]; hold[1] = o[1]; }
        for (int i = 0; i < 2; ++i)
        {
            float y = div > 1.01f ? hold[i] : o[i];
            if (mask) { const int q = (int)(std::clamp(y, -1.0f, 1.0f) * 32767.0f); y = (float)(int16_t)(q ^ (std::abs(q) > 60 ? mask : 0)) / 32767.0f; }
            o[i] = y; fb[i] = 0.75f * fb[i] + 0.25f * y;
        }
        l = o[0]; r = o[1];
    }
};

// ---- the box --------------------------------------------------------------------------------------------------------------
class Engine
{
public:
    void alloc()
    {
        v303_.alloc(); v404_.alloc(); cas_.alloc(); cho_.alloc(); slc_.alloc(); echo_.alloc(); verb_.alloc(); dwn_.alloc(); loop_.alloc(); pit_.alloc(); bent_.alloc();
    }
    void prepare(float fs)
    {
        x_.fs = fs > 8000.0f ? fs : 48000.0f; x_.hopSec = kHop / x_.fs; x_.v = sm_;
        smA_ = x_.hopA(0.014f); fade_ = 1.0f / (0.008f * x_.fs);
        v303_.init(x_); v404_.init(x_); cas_.init(x_); warm_.init(x_); lofi_.init(x_); comp_.init(x_); filt_.init(x_); iso_.init(x_);
        cho_.init(x_); pha_.init(x_); slc_.init(x_); echo_.init(x_); verb_.init(x_); dwn_.init(x_); loop_.init(x_); pit_.init(x_); bent_.init(x_);
        reset();
    }
    void reset()
    {
        for (float& g : g_) g = 0.0f;
        xf_ = 0.0f; bendG_ = 0.0f; sub_ = 0; snap_ = true; genv_ = 0.0f; beat_ = 0.0;
        loop_.line.clear(); bent_.reset();
    }
    // v = every parameter, plain. isFloat says which ones glide
    void set(const float* v, const bool* isFloat, float bpm, bool playing, double ppq)
    {
        std::memcpy(raw_, v, sizeof raw_);
        glide_ = isFloat;
        x_.bpm = bpm;
        static const float turns[3] = { 33.333f / 60.0f, 45.0f / 60.0f, 78.0f / 60.0f };
        x_.revHz = turns[std::clamp((int)std::lround(v[kRpm]), 0, 2)];
        if (playing) beat_ = ppq;
    }
    void render(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const bool eng = raw_[kEngage] >= 0.5f;
        for (int i = 0; i < n; ++i)
        {
            const float dl = inL[i], dr = inR[i];
            if (!eng && xf_ <= 0.0f) { loop_.rec(0.0f, 0.0f); outL[i] = dl; outR[i] = dr; advance(); continue; }
            if (sub_ == 0) hop();
            advance();
            const float a = std::max(std::fabs(dl), std::fabs(dr));
            genv_ += (a > genv_ ? 0.02f : relN_) * (a - genv_);
            float l = std::isfinite(dl) ? dl : 0.0f, r = std::isfinite(dr) ? dr : 0.0f;
            if (bendG_ > 0.0f) { float bl = l, br = r; bent_.pre(bl, br); l += bendG_ * (bl - l); r += bendG_ * (br - r); }
            fx(kFFilt, filt_, l, r); fx(kFIso, iso_, l, r); fx(kFComp, comp_, l, r); fx(kFPit, pit_, l, r);
            if (dirtFirst_) { dirt(l, r); space(l, r); } else { space(l, r); dirt(l, r); }
            fx(kFDwn, dwn_, l, r);
            if (g_[kFLoop] <= 0.0f) loop_.rec(l, r);
            fx(kFLoop, loop_, l, r);
            const bool bend = raw_[kBend] >= 0.5f;
            if (bend || bendG_ > 0.0f)
            {
                float bl = l, br = r;
                bent_.run(bl, br);
                bendG_ = u01(bendG_ + (bend ? fade_ : -fade_));
                l += bendG_ * (bl - l); r += bendG_ * (br - r);
            }
            const float m = mix_.next(), o = out_.next();
            l = softKnee((dl + (l - dl) * m) * o, 0.86f, 1.0f); r = softKnee((dr + (r - dr) * m) * o, 0.86f, 1.0f);
            xf_ = u01(xf_ + (eng ? fade_ : -fade_));
            outL[i] = xf_ >= 1.0f ? l : dl + (l - dl) * xf_;
            outR[i] = xf_ >= 1.0f ? r : dr + (r - dr) * xf_;
        }
    }
    double beat() const { return beat_; }

private:
    template <class M> void fx(int i, M& m, float& l, float& r)
    {
        if (!live_[i]) return;
        float a = l, b = r;
        m.run(a, b);
        float& g = g_[i];
        g = u01(g + (want_[i] ? fade_ : -fade_));
        if (g <= 0.0f) { live_[i] = false; return; }
        l += g * (a - l); r += g * (b - r);
    }
    void dirt(float& l, float& r) { fx(kFWarm, warm_, l, r); fx(kFLofi, lofi_, l, r); fx(kF303, v303_, l, r); fx(kF404, v404_, l, r); fx(kFCas, cas_, l, r); }
    void space(float& l, float& r) { fx(kFCho, cho_, l, r); fx(kFPha, pha_, l, r); fx(kFSlc, slc_, l, r); fx(kFEcho, echo_, l, r); fx(kFVerb, verb_, l, r); }
    template <class M> void hopFx(int i, M& m)
    {
        want_[i] = raw_[kOn1 + i] >= 0.5f;
        if (want_[i] && !live_[i]) { m.reset(); live_[i] = true; if (snap_) g_[i] = 1.0f; }
        if (live_[i]) m.tick(x_);
    }
    void advance() { sub_ = (sub_ + 1) & (kHop - 1); beat_ += (double)x_.bpm / 60.0 / (double)x_.fs; }
    void hop()
    {
        if (snap_) for (bool& b : live_) b = false;
        for (int i = 0; i < kNumParams; ++i) sm_[i] = snap_ || !glide_[i] ? raw_[i] : sm_[i] + smA_ * (raw_[i] - sm_[i]);
        x_.beat = beat_;
        relN_ = 1.0f / (0.5f * x_.fs);
        x_.noiseGate = sm_[kNoiseWhen] >= 0.5f ? std::min(1.0f, genv_ * 40.0f) : 1.0f;
        dirtFirst_ = raw_[kOrder] >= 0.5f;
        hopFx(kFFilt, filt_); hopFx(kFIso, iso_); hopFx(kFComp, comp_); hopFx(kFWarm, warm_); hopFx(kFLofi, lofi_); hopFx(kF303, v303_);
        hopFx(kF404, v404_); hopFx(kFCas, cas_); hopFx(kFCho, cho_); hopFx(kFPha, pha_); hopFx(kFSlc, slc_); hopFx(kFEcho, echo_);
        hopFx(kFVerb, verb_); hopFx(kFDwn, dwn_); hopFx(kFLoop, loop_); hopFx(kFPit, pit_);
        const bool bend = raw_[kBend] >= 0.5f;
        if (bend && !bendWas_ && bendG_ <= 0.0f) bent_.reset();
        bendWas_ = bend;
        if (bend || bendG_ > 0.0f) bent_.tick(x_);
        const float o = outGain(sm_[kOutput]);
        if (snap_) { mix_.snap(sm_[kMix]); out_.snap(o); xf_ = raw_[kEngage] >= 0.5f ? 1.0f : 0.0f; snap_ = false; }
        mix_.to(sm_[kMix]); out_.to(o);
    }

    Ctx x_;
    float raw_[kNumParams] = {}, sm_[kNumParams] = {};
    const bool* glide_ = nullptr;
    float g_[kNumFx] = {};
    bool live_[kNumFx] = {}, want_[kNumFx] = {};
    bool snap_ = true, dirtFirst_ = false, bendWas_ = false;
    int sub_ = 0;
    float smA_ = 0.02f, fade_ = 0.003f, xf_ = 0.0f, bendG_ = 0.0f, genv_ = 0.0f, relN_ = 0.0f;
    double beat_ = 0.0;
    Glide mix_, out_;
    Vinyl303 v303_; Vinyl404 v404_; Cassette cas_; Warm warm_; Lofi lofi_; Comp comp_; FiltDrive filt_; Iso iso_;
    Chorus cho_; Phaser pha_; Slicer slc_; Echo echo_; Verb verb_; Downer dwn_; Looper loop_; Pitch pit_; Bends bent_;
};

}  // namespace dst
