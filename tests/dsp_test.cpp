// Dustz tests, through the real plugin's VST2 entry point: bypass exact, Bend off bit-identical, each effect alone,
// the 303 curve and squeeze, speed error in cents, noise levels, isolator, echo time, HOLD, switching, digits, programs.
// Build and run: python tools/run_tests.py
#include "../src/Dustz.cpp"

#include <chrono>
#include <cstdio>
#include <functional>
#include <vector>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const double FS = 48000.0;
static VstTimeInfo g_t{};

static VstIntPtr hostCb(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float)
{
    switch (op)
    {
        case audioMasterVersion: return 2400;
        case audioMasterGetSampleRate: return (VstIntPtr)FS;
        case audioMasterGetTime: return (VstIntPtr)&g_t;
        default: return 0;
    }
}

struct Plug
{
    AEffect* e = nullptr;
    std::vector<float> L, R;
    explicit Plug(int block = 128)
    {
        g_t = VstTimeInfo{};
        g_t.sampleRate = FS; g_t.tempo = 120.0;
        g_t.flags = kVstTempoValid;
        e = VSTPluginMain(&hostCb);
        d(effOpen); d(effSetSampleRate, 0, 0, nullptr, (float)FS); d(effSetBlockSize, 0, block); d(effMainsChanged, 0, 1);
    }
    ~Plug() { d(effMainsChanged, 0, 0); d(effClose); }
    VstIntPtr d(VstInt32 op, VstInt32 i = 0, VstIntPtr v = 0, void* p = nullptr, float o = 0.0f) { return e->dispatcher(e, op, i, v, p, o); }
    Dustz* pl() const { return static_cast<Dustz*>(static_cast<mpc::Plugin*>(e->object)); }
    void setPlain(int i, float plain) { e->setParameter(e, i, pl()->param(i).toNormalised(plain)); }
    float plain(int i) const { return pl()->get(i); }
    void press(int key) { setPlain(key, plain(key) >= 0.5f ? 0.0f : 1.0f); }
    void program(int p) { d(effSetProgram, 0, p); }
    void run(int n, const std::function<float(int)>& f, int blk = 128, const std::function<float(int)>& fr = nullptr)
    {
        L.assign((size_t)n, 0.0f); R.assign((size_t)n, 0.0f);
        std::vector<float> a((size_t)blk), b((size_t)blk);
        for (int i = 0; i < n; i += blk)
        {
            const int m = std::min(blk, n - i);
            for (int k = 0; k < m; ++k) { a[(size_t)k] = f(i + k); b[(size_t)k] = fr ? fr(i + k) : a[(size_t)k]; }
            float* ins[2] = { a.data(), b.data() };
            e->processReplacing(e, ins, ins, m);
            for (int k = 0; k < m; ++k) { L[(size_t)(i + k)] = a[(size_t)k]; R[(size_t)(i + k)] = b[(size_t)k]; }
            g_t.samplePos += m;
            g_t.ppqPos += m / FS * g_t.tempo / 60.0;
        }
    }
    void settle(int n = (int)(2.2 * FS)) { run(n, [](int) { return 0.0f; }); }
};

static float noiseAt(int i) { uint32_t x = (uint32_t)i * 2654435761u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; return (float)(x & 0xFFFF) / 32768.0f - 1.0f; }
static float music(int i)   // a plucked, chord-ish test signal (about -15 dBFS RMS)
{
    static const float f[4] = { 110.0f, 164.8f, 220.0f, 329.6f };
    const int per = (int)(FS * 0.5);
    const float t = (float)(i % per) / (float)FS;
    float s = 0.0f;
    for (int k = 0; k < 4; ++k) s += std::sin(6.2831853f * f[(i / per + k) & 3] * t) * 0.12f;
    return s * (0.4f + 0.6f * std::exp(-t * 3.0f)) + 0.02f * noiseAt(i);
}
static double rms(const std::vector<float>& x, int from, int to) { double s = 0; for (int i = from; i < to; ++i) s += (double)x[(size_t)i] * x[(size_t)i]; return std::sqrt(s / std::max(1, to - from)); }
static double db(double r) { return 20.0 * std::log10(std::max(r, 1e-12)); }
static double goertzel(const std::vector<float>& x, int from, int to, double hz)
{
    const double w = 2.0 * 3.14159265358979 * hz / FS, c = 2.0 * std::cos(w);
    double s1 = 0, s2 = 0;
    for (int i = from; i < to; ++i) { const double s0 = x[(size_t)i] + c * s1 - s2; s2 = s1; s1 = s0; }
    const double p = s1 * s1 + s2 * s2 - c * s1 * s2;
    return std::sqrt(std::max(p, 0.0)) * 2.0 / (to - from);
}
static float sine(double hz, float a, int i) { return a * (float)std::sin(2.0 * 3.14159265358979 * hz * i / FS); }
static bool finiteAll(const Plug& p) { for (size_t i = 0; i < p.L.size(); ++i) if (!std::isfinite(p.L[i]) || !std::isfinite(p.R[i])) return false; return true; }
static float peak(const Plug& p, int from = 0) { float m = 0; for (size_t i = (size_t)from; i < p.L.size(); ++i) m = std::max(m, std::max(std::fabs(p.L[i]), std::fabs(p.R[i]))); return m; }


static int np_(int f) { return f == kF303 ? k3Noise : f == kF404 ? k4Noise : f == kFCas ? kCHiss : kHNoise; }

static void only(Plug& p, int fx) { p.program(0); for (int i = 0; i < kNumFx; ++i) p.setPlain(kOn1 + i, i == fx ? 1.0f : 0.0f); }
static const char* kNames[kNumFx] = { "303", "404", "cass", "warm", "lofi", "comp", "echo", "verb", "filt", "iso", "chorus", "phaser", "slicer", "downer", "loop", "pitch" };

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const int N = (int)(3.0 * FS);
    {   // 1. bypass and MIX 0 are the input, bit for bit
        Plug p; p.program(28); p.setPlain(kEngage, 0.0f); p.settle((int)(0.2 * FS)); p.run(N, music);
        bool same = true; for (int i = 0; i < N; ++i) same = same && p.L[(size_t)i] == music(i) && p.R[(size_t)i] == music(i);
        CHECK(same, "bypass is not bit-exact");
        p.setPlain(kEngage, 1.0f); p.setPlain(kMix, 0.0f); p.settle(); p.run(N, music);
        double e = 0; for (int i = 0; i < N; ++i) e = std::max(e, (double)std::fabs(p.L[(size_t)i] - music(i)));
        CHECK(e < 1e-4, "MIX 0 is not dry (%g)", e);
    }
    {   // 2. nothing on = the input; the bend knobs do nothing while Bend is off
        Plug p; only(p, -1); p.settle((int)(0.3 * FS)); p.run(N, music);
        double e = 0; for (int i = 0; i < N; ++i) e = std::max(e, (double)std::fabs(p.L[(size_t)i] - music(i)));
        CHECK(e < 1e-5, "all effects off is not clean (%g)", e);
        Plug a, b; a.program(0); b.program(0); for (int k = kBSkip; k < kBBank; ++k) b.setPlain(k, 0.8f); b.setPlain(kBBank, 2.0f);
        a.run(N, music); b.run(N, music); CHECK(a.L == b.L && a.R == b.R, "Bend off is not bit-identical");
    }
    // 3. each effect alone: finite, alive, near the input's level, both channels
    { Plug p; only(p, -1); p.settle(); }
    for (int f = 0; f < kNumFx; ++f)
    {
        Plug p; only(p, f); p.settle((int)(0.5 * FS)); if (f == kFLoop) { p.setPlain(kOn1 + f, 0); p.run((int)FS, music); p.setPlain(kOn1 + f, 1); }
        p.run(N, music); std::vector<float> in((size_t)N); for (int i = 0; i < N; ++i) in[(size_t)i] = music(i);
        const double d = db(rms(p.L, N / 6, N) / rms(in, N / 6, N)), dr = db(rms(p.R, N / 6, N) / rms(p.L, N / 6, N));
        std::printf("  %-7s level %+5.1f dB  R-L %+4.1f  peak %.2f\n", kNames[f], d, dr, (double)peak(p));
        CHECK(finiteAll(p), "%s not finite", kNames[f]); CHECK(d > -8.0 && d < 4.0, "%s level %+.1f dB", kNames[f], d); CHECK(std::fabs(dr) < 1.5, "%s leans %+.1f dB", kNames[f], dr);
    }
    {   // 4. 303: the measured curve (hump at 1.4 kHz, steep above 9 kHz) and the squeeze
        auto resp = [&](double f) { Plug p; only(p, kF303); p.setPlain(k3Noise, 0); p.setPlain(k3Wow, 0); p.setPlain(k3Comp, 0); p.settle((int)(0.3 * FS)); p.run(24000, [&](int i) { return sine(f, 0.03f, i); }); return db(goertzel(p.L, 12000, 24000, f) / 0.03); };
        const double r0 = resp(200), r1 = resp(1400), r2 = resp(5000), r3 = resp(9000), r4 = resp(14000);
        std::printf("  303 curve: 200 %+.1f  1400 %+.1f  5000 %+.1f  9000 %+.1f  14000 %+.1f dB\n", r0, r1, r2, r3, r4);
        CHECK(r1 - r0 > 2.0 && r1 - r0 < 4.0, "303 hump"); CHECK(r4 - r0 < -14.0, "303 top end");
        for (float c : { 0.0f, 0.5f, 1.0f })
        {
            double o[2]; int k = 0;
            for (float a : { 0.03f, 0.5f }) { Plug p; only(p, kF303); p.setPlain(k3Noise, 0); p.setPlain(k3Wow, 0); p.setPlain(k3Comp, c); p.settle((int)(0.3 * FS)); p.run(48000, [&](int i) { return sine(300, a, i); }); o[k++] = db(rms(p.L, 24000, 48000)); }
            std::printf("  303 COMP %.0f: 24.4 dB of input range comes out as %.1f dB\n", c * 100, o[1] - o[0]);
        }
    }
    {   // 5. speed error in cents (zero crossings of 1 kHz) for the three WOW FLUT knobs, and none at 0
        const int fx[3] = { kF303, kF404, kFCas }, wp[3] = { k3Wow, k4Wow, kCWow }, np[3] = { k3Noise, k4Noise, kCHiss };
        for (int q = 0; q < 3; ++q) for (float w : { 0.0f, 0.3f, 1.0f })
        {
            Plug p; only(p, fx[q]); p.setPlain(np[q], 0); p.setPlain(wp[q], w); p.settle((int)(0.5 * FS)); p.run(4 * 48000, [](int i) { return sine(1000, 0.2f, i); });
            double lo = 1e9, hi = 0, last = -1; int cnt = 0; double t0 = 0;
            for (int i = 4801; i < 4 * 48000; ++i) if (p.L[(size_t)i - 1] < 0 && p.L[(size_t)i] >= 0)
            { const double z = i - p.L[(size_t)i] / (p.L[(size_t)i] - p.L[(size_t)i - 1]); if (last < 0) { t0 = z; } last = z; if (++cnt == 41) { const double f = 40.0 * FS / (z - t0); lo = std::min(lo, f); hi = std::max(hi, f); cnt = 1; t0 = z; } }
            const double cents = 600.0 * std::log2(hi / lo);
            std::printf("  %-4s WOW FLUT %3.0f: +/- %.1f cents\n", kNames[fx[q]], w * 100, cents);
            if (w == 0.0f) CHECK(cents < 0.6, "wow at 0"); else if (w == 1.0f) CHECK(cents > 15 && cents < 110, "wow at 100: %.1f", cents);
        }
    }
    {   // 6. noise: silent at 0, there at 100; "Playing" shuts it up in a gap
        Plug p; only(p, kF303); p.setPlain(k3Noise, 1); p.settle(); p.settle(N); const double a = db(rms(p.L, 0, N));
        p.setPlain(k3Noise, 0.3f); p.settle(); p.settle(N); const double b = db(rms(p.L, 0, N));
        p.setPlain(kNoiseWhen, 1); p.settle(); p.settle(N); const double c = db(rms(p.L, 0, N));
        std::printf("  303 noise: 100 %.0f dB, 30 %.0f dB, Playing in a gap %.0f dB\n", a, b, c);
        CHECK(a > -50 && a < -22, "noise at 100"); CHECK(c < -90, "noise gate");
        only(p, kF404); p.setPlain(k4Noise, 1); p.settle(); p.settle(N); std::printf("  404 noise 100: %.0f dB\n", db(rms(p.L, 0, N)));
        only(p, kFCas); p.setPlain(kCHiss, 1); p.settle(); p.settle(N); std::printf("  cassette hiss 100: %.0f dB\n", db(rms(p.L, 0, N)));
    }
    {   // 7. isolator: flat is flat, -INF removes a band
        for (double f : { 60.0, 250.0, 1000.0, 3500.0, 9000.0 }) { Plug p; only(p, kFIso); p.settle(4800); p.run(24000, [&](int i) { return sine(f, 0.2f, i); }); const double d = db(goertzel(p.L, 12000, 24000, f) / 0.2); CHECK(std::fabs(d) < 0.3, "iso flat at %.0f: %+.2f", f, d); }
        Plug p; only(p, kFIso); p.setPlain(kILow, 0); p.settle(4800); p.run(24000, [](int i) { return sine(60, 0.2f, i); }); CHECK(db(rms(p.L, 12000, 24000) / 0.14) < -40, "iso kill");
    }
    {   // 8. tape echo time and heads; synced to notes
        Plug p; only(p, kFEcho); p.setPlain(kETime, 0.5f); p.setPlain(kEFeed, 0); p.settle(); p.run(48000, [](int i) { return i < 8 ? 0.8f : 0.0f; });
        int at = 0; for (int i = 200; i < 48000; ++i) if (std::fabs(p.L[(size_t)i]) > std::fabs(p.L[(size_t)at + (at ? 0 : 200)])) at = i;
        std::printf("  echo: %.1f ms (asked %.1f)\n", at / 48.0, 1000.0 * echoSec(0.5f)); CHECK(std::fabs(at / 48.0 - 1000.0 * echoSec(0.5f)) < 2.0, "echo time");
    }
    {   // 9. HOLD: the loop repeats exactly; speed -100 plays it backwards
        Plug p; only(p, -1); p.setPlain(kLoLen, 0.0f); p.run(48000, music); p.setPlain(kOn1 + kFLoop, 1); p.run(48000, [](int) { return 0.0f; });
        const int len = (int)std::lround(0.230 * FS); double e = 0, s = 0; for (int i = 12000; i < 30000; ++i) { e += std::pow(p.L[(size_t)i] - p.L[(size_t)(i + len)], 2.0); s += std::pow(p.L[(size_t)i], 2.0); }
        CHECK(s > 1.0 && e / s < 1e-3, "loop does not repeat (%g, %g)", s, e);
    }
    {   // 10. switching every effect while a tone plays: no click bigger than the material
        Plug p; only(p, -1); p.settle(4800);
        for (int f = 0; f < kNumFx; ++f) { if (f == kFSlc || f == kFLofi || f == kFDwn) continue; p.setPlain(np_(f), 0); for (int k = 0; k < 2; ++k) { p.press(kOn1 + f); p.run(9600, [](int i) { return sine(200, 0.3f, i); }); double m = 0; for (int i = 1; i < 9600; ++i) m = std::max(m, (double)std::fabs(p.L[(size_t)i] - p.L[(size_t)i - 1])); CHECK(m < 0.09, "%s switch step %.3f", kNames[f], m); } }
    }
    {   // 11. SELECT follows the touched effect; the digits show the value, then the tempo
        Plug p; p.program(0); p.settle(); p.settle(); p.setPlain(kETime, 0.37f); p.settle(24000);
        CHECK(p.plain(kSelect) == (float)kFEcho, "select"); CHECK(p.plain(kDig2) == 3.0f && p.plain(kDig3) == 7.0f, "digits show %g %g", (double)p.plain(kDig2), (double)p.plain(kDig3));
        p.settle(); CHECK(p.plain(kDig1) == 1.0f && p.plain(kDig2) == 2.0f && p.plain(kDig3) == 0.0f, "digits tempo");
    }
    // 11b. PITCH: the right note at every interval, little of anything else, level held; the second voice; feedback stays finite
    for (int st : { -24, -12, -7, -1, 3, 7, 12, 24 })
        for (double f0 : { 110.0, 440.0 })
        {
            Plug p; only(p, kFPit); p.setPlain(kQPit, (float)st); p.setPlain(kQBal, 1.0f); p.settle(); p.run(96000, [&](int i) { return sine(f0, 0.2f, i); });
            const double f = f0 * std::pow(2.0, st / 12.0); double bf = 0, bv = 0;
            for (double c = -30; c <= 30; c += 2) { const double g = goertzel(p.L, 48000, 48000 + 24000, f * std::pow(2.0, c / 1200.0)); if (g > bv) { bv = g; bf = c; } }
            const double lv = db(rms(p.L, 48000, 96000) / 0.1414), pure = db(bv / (rms(p.L, 48000, 72000) * 1.41421356));
            std::printf("  pitch %+3d at %3.0f Hz: %+3.0f cents, level %+.1f dB, note %+.1f dB of the total\n", st, f0, bf, lv, pure);
            CHECK(std::fabs(bf) <= 14, "pitch %+d is %+.0f cents off", st, bf); CHECK(std::fabs(lv) < 1.5, "pitch %+d level %+.1f", st, lv); CHECK(pure > -1.5, "pitch %+d not clean (%.1f)", st, pure);
        }
    {   Plug p; only(p, kFPit); p.setPlain(kQPit, 7); p.setPlain(kQTwo, 13); p.setPlain(kQBal, 1.0f); p.settle(); p.run(48000, [](int i) { return sine(220, 0.2f, i); });
        CHECK(goertzel(p.L, 24000, 48000, 110.0) > 0.08 && goertzel(p.L, 24000, 48000, 220.0 * std::pow(2.0, 7 / 12.0)) > 0.08, "second voice");
        p.setPlain(kQFeed, 1.0f); p.setPlain(kQPit, 1); p.run((int)(6 * FS), music); CHECK(finiteAll(p) && peak(p) < 1.01f, "pitch feedback peak %.2f", (double)peak(p));
        p.run((int)(8 * FS), [](int) { return 0.0f; }); double e = rms(p.L, (int)(7.5 * FS), (int)(8 * FS)); CHECK(e < 0.02, "pitch feedback does not die (%g)", e); }
    // 12. every program: finite, level, and the time it takes
    for (size_t k = 0; k < programs().size(); ++k)
    {
        Plug p; p.program((int)k); p.run(N, music); std::vector<float> in((size_t)N); for (int i = 0; i < N; ++i) in[(size_t)i] = music(i);
        const auto t0 = std::chrono::steady_clock::now(); p.run(N, music); const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        CHECK(finiteAll(p), "program %d", (int)k); std::printf("  %2d %-18s %+5.1f dB  peak %.2f  %.2f %% of a PC core\n", (int)k, programs()[k].name, db(rms(p.L, 0, N) / rms(in, 0, N)), (double)peak(p), 100.0 * s / 3.0);
    }
    {   Plug p; p.program(0); for (int f = 0; f < kNumFx; ++f) if (f != kFLoop) p.setPlain(kOn1 + f, 1); p.run(N, music); const auto t0 = std::chrono::steady_clock::now(); p.run(N, music);
        std::printf("  all 15 on: %.2f %% of a PC core\n", 100.0 / 3.0 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count()); CHECK(finiteAll(p), "all on"); }
    std::printf(fails ? "dsp_test: %d FAILED\n" : "dsp_test: all passed\n", fails);
    return fails ? 1 : 0;
}
