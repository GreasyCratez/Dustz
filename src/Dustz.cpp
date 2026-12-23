// Dustz.cpp - Dustz: the effects section of a turn-of-the-century phrase sampler as a box for standalone MPCs. Two
// record simulators, a cassette, a warm saturator, lo-fi, compressor, tape echo, reverb, filter + drive, isolator,
// chorus, phaser, slicer, a platter that slows down, a HOLD looper and a pitch shifter: sixteen effects, any of them at once.
// In the style of the hardware phrase samplers of that time; all DSP and artwork is our own.
//
// SPDX-License-Identifier: MIT
//
// Files: src/dst_engine.h (the audio; signal flow at its top), src/dst_dsp.h (filters, noise, LFOs),
// src/dst_params.h (the parameter list), src/dst_programs.h (defaults, programs).
//
// This file reads the parameters every block and hands them to the engine, points the face's CTRL knobs at the effect
// touched last (SELECT), and drives the three red digits: the tempo, or for a second and a half the value of the knob
// that just moved. The digits are display-only parameters, reported at most 12 times a second and never in the 2 s
// after a load. No threads, no allocation, no locks or I/O in process(); prepare() / reset() only raise flags.

#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "dst_engine.h"
#include "dst_params.h"
#include "dst_programs.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace dst;

class Dustz : public mpc::Plugin
{
public:
    Dustz() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        const float* d = defaults().v;
        auto knob = [&](const char* id, const char* name, int i) { addParam(floatParam(id, name, 0.0f, 1.0f, d[i], "", 3)); };
        auto sw = [&](const char* id, const char* name, int i) { addParam(boolParam(id, name, d[i] >= 0.5f)); };
        auto pick = [&](const char* id, const char* name, const std::vector<std::string>& c, int i) { addParam(choiceParam(id, name, c, (int)d[i])); };
        knob("output", "Output", kOutput);              // master volume, 50 % = unity
        knob("mix", "Mix", kMix);
        sw("engage", "Engage", kEngage);
        pick("order", "Order", { "Dirt Last", "Dirt First" }, kOrder);
        { Param p = choiceParam("select", "Select", { "303 Vinyl", "404 Vinyl", "Cassette", "Warm Sat", "Lo-Fi", "Comp", "Tape Echo", "Reverb",
                                                      "Filter", "Isolator", "Chorus", "Phaser", "Slicer", "Downer", "Looper", "Pitch" }, (int)d[kSelect]);
          p.automatable = false; addParam(p); }
        static const char* onId[kNumFx] = { "on_303", "on_404", "on_cassette", "on_warm", "on_lofi", "on_comp", "on_echo", "on_reverb", "on_filter", "on_iso", "on_chorus", "on_phaser", "on_slicer", "on_downer", "hold", "on_pitch" };
        static const char* onName[kNumFx] = { "303 On", "404 On", "Cassette On", "Warm On", "Lo-Fi On", "Comp On", "Echo On", "Reverb On", "Filter On", "Isolator On", "Chorus On", "Phaser On", "Slicer On", "Downer On", "Hold On", "Pitch On" };
        for (int i = 0; i < kNumFx; ++i) sw(onId[i], onName[i], kOn1 + i);
        knob("v3_comp", "303 Comp", k3Comp);            // the squeeze people use this effect for
        knob("v3_noise", "303 Noise", k3Noise);         // crackle, hiss, rumble
        knob("v3_wow", "303 Wow Flut", k3Wow);
        knob("v3_level", "303 Level", k3Level);
        knob("v4_freq", "404 Frequency", k4Freq);       // the record player's reach: small and boxy .. wide
        knob("v4_noise", "404 Noise", k4Noise);
        knob("v4_wow", "404 Wow Flut", k4Wow);
        knob("c_tone", "Cass Tone", kCTone);
        knob("c_hiss", "Cass Hiss", kCHiss);
        knob("c_age", "Cass Age", kCAge);               // 0 .. 60 years in a drawer
        knob("c_drive", "Cass Drive", kCDrive);
        knob("c_wow", "Cass Wow Flut", kCWow);
        knob("c_catch", "Cass Catch", kCCatch);         // stretched tape that sticks and lets go
        knob("w_drive", "Warm Drive", kWDrive);
        knob("w_low", "Warm EQ Low", kWLow);
        knob("w_high", "Warm EQ High", kWHigh);
        knob("w_level", "Warm Level", kWLevel);
        knob("l_rate", "Lo-Fi Rate", kLRate);
        knob("l_bits", "Lo-Fi Bit", kLBits);
        knob("l_filter", "Lo-Fi Filter", kLFilter);
        knob("l_bal", "Lo-Fi Balance", kLBal);
        knob("p_sustain", "Comp Sustain", kPSustain);
        knob("p_attack", "Comp Attack", kPAttack);
        knob("p_ratio", "Comp Ratio", kPRatio);
        knob("p_level", "Comp Level", kPLevel);
        knob("e_time", "Echo Time", kETime);
        knob("e_feed", "Echo Intensity", kEFeed);
        knob("e_level", "Echo Level", kELevel);
        pick("e_heads", "Echo Heads", { "S", "M", "L", "S+M", "S+L", "M+L", "S+M+L" }, kEHeads);
        knob("r_time", "Reverb Time", kRTime);
        knob("r_tone", "Reverb Tone", kRTone);
        knob("r_bal", "Reverb Balance", kRBal);
        knob("f_cut", "Cutoff", kFCut);
        knob("f_res", "Resonance", kFRes);
        knob("f_drive", "Drive", kFDrive);
        pick("f_type", "Filter Type", { "LPF", "HPF", "BPF", "Super LPF" }, kFType);
        knob("i_low", "Iso Low", kILow);
        knob("i_mid", "Iso Mid", kIMid);
        knob("i_high", "Iso High", kIHigh);
        pick("h_mode", "Chorus Mode", { "I", "II", "I + II" }, kHMode);
        knob("h_noise", "Chorus Noise", kHNoise);
        knob("h_bal", "Chorus Balance", kHBal);
        knob("ph_depth", "Phaser Depth", kPhDepth);
        knob("ph_rate", "Phaser Rate", kPhRate);
        knob("ph_res", "Phaser Reso", kPhRes);
        { std::vector<std::string> n; for (int i = 1; i <= kNumPats; ++i) { char b[8]; std::snprintf(b, sizeof b, "P%02d", i); n.push_back(b); } pick("s_pattern", "Slicer Pattern", n, kSPat); }
        pick("s_rate", "Slicer Rate", { "2 bars", "1 bar", "1/2", "1/4" }, kSRate);
        knob("s_depth", "Slicer Depth", kSDepth);
        knob("s_feed", "Slicer Flange", kSFeed);
        knob("d_depth", "Downer Depth", kDDepth);
        pick("d_rate", "Downer Rate", { "1/32", "1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars" }, kDRate);
        knob("d_filter", "Downer Filter", kDFilter);
        knob("d_res", "Downer Reso", kDRes);
        knob("lo_length", "Loop Length", kLoLen);
        knob("lo_speed", "Loop Speed", kLoSpeed);       // backwards .. stopped .. forwards
        pick("lo_size", "Loop Size", { "Short", "Beats" }, kLoSize);
        addParam(intParam("q_pitch", "Pitch", -24, 24, (int)d[kQPit]));     // semitones, two octaves either way
        knob("q_feed", "Pitch Feedback", kQFeed);       // the shifted sound goes round again: stairs
        knob("q_bal", "Pitch Balance", kQBal);
        { std::vector<std::string> n{ "Off" }; for (int i = -24; i <= 12; ++i) { char b[8]; std::snprintf(b, sizeof b, i ? "%+d" : "%d", i); n.push_back(b); } pick("q_two", "Pitch Voice 2", n, kQTwo); }
        pick("rpm", "Record Speed", { "33", "45", "78" }, kRpm);
        pick("noise_when", "Noise When", { "Always", "Playing" }, kNoiseWhen);
        pick("sync", "Sync", { "MPC", "Internal" }, kSync);
        addParam(floatParam("tempo", "Tempo", 40.0f, 240.0f, d[kTempo], "", 1));
        pick("echo_sync", "Echo Sync", { "Free", "Notes" }, kEchoSync);
        for (int i = 0; i < 3; ++i) { const std::string n = std::to_string(i + 1); Param p = intParam(("digit" + n).c_str(), ("Digit " + n).c_str(), 0, 10, 10); p.automatable = false; addParam(p); }
        // BENT page: the sampler after a circuit bender got to it. Plugin-only; inert while Bend is off.
        knob("b_skip", "Skip", kBSkip);         // the address counter is knocked back: a skipping needle
        knob("b_warp", "Warp", kBWarp);         // the clock pulled once a turn: a record left in the sun
        knob("b_motor", "Motor", kBMotor);      // loud notes drag the clock down
        knob("b_spill", "Spill", kBSpill);      // the output soldered back to the input
        knob("b_burn", "Burn", kBBurn);         // RAM data lines that short now and then
        knob("b_clock", "Clock", kBClock);      // the converter clock divided
        addParam(choiceParam("b_bank", "Bank", { "Stock", "Ghost", "Flip" }, 0));
        addParam(boolParam("b_bend", "Bend", false));   // the master toggle: off = stock, bit for bit
        if (numParams() != kNumParams) mpc::log("Dustz: parameter count mismatch");
        for (int i = 0; i < kNumParams && i < numParams(); ++i) isFloat_[i] = param(i).kind == mpc::Param::Kind::Float;
        engine_.alloc();
        for (const ProgDef& pd : programs())
        {
            std::vector<float> pv((size_t)numParams());
            for (int i = 0; i < numParams(); ++i) pv[(size_t)i] = param(i).def;
            for (int i = 0; i < kNumFx; ++i) pv[(size_t)(kOn1 + i)] = (pd.on >> i) & 1u ? 1.0f : 0.0f;
            for (const KV& x : pd.kv) pv[(size_t)x.p] = x.v;
            addProgram(pd.name, pv);
        }
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 48000.0, std::memory_order_release);
        resetPending_.store(true, std::memory_order_release);
    }
    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        const double newFs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (newFs > 0.0) { fs_ = (float)newFs; engine_.prepare(fs_); }
        float v[kNumParams];
        for (int i = 0; i < kNumParams; ++i) v[i] = get(i);
        if (resetPending_.exchange(false, std::memory_order_acq_rel) || first_)
        {
            if (first_) engine_.prepare(fs_);
            engine_.reset();
            quietUntil_ = clock_ + (uint64_t)(2.0f * fs_);
            wait_ = 0; showUntil_ = 0; first_ = false; lastProg_ = currentProgram();
            for (int i = 0; i < kNumParams; ++i) last_[i] = v[i];
        }
        const int prog = currentProgram();
        if (prog != lastProg_) { lastProg_ = prog; for (int i = 0; i < kNumParams; ++i) last_[i] = v[i]; }      // a pick turns no knob
        const int n = ctx.numFrames;

        const auto& t = ctx.transport;
        const bool host = v[kSync] < 0.5f && t.valid && t.tempoValid && t.bpm > 1.0;
        const float bpm = host ? (float)std::clamp(t.bpm, 30.0, 300.0) : std::clamp(v[kTempo], 40.0f, 240.0f);

        // the knob or key that moved: the CTRL knobs follow its effect, the digits show its value
        int moved = -1;
        for (int i = 0; i < kNumParams; ++i)
        {
            if (v[i] == last_[i]) continue;
            last_[i] = v[i];
            if (!isDisplay(i) && i != kSelect) moved = i;
        }
        if (moved >= 0)
        {
            int fx = -1;
            if (moved >= kOn1 && moved <= kOnLast) fx = v[moved] >= 0.5f ? moved - kOn1 : -1;
            else for (int f = 0; f < kNumFx; ++f) { const FxCol c = fxCol(f); if (moved >= c.first && moved < c.first + c.count) fx = f; }
            if (fx >= 0 && (int)std::lround(v[kSelect]) != fx)
            {
                v[kSelect] = last_[kSelect] = (float)fx;
                set(kSelect, (float)fx);
                if (clock_ >= quietUntil_) notifyHostParameterChanged(kSelect);
            }
            if (!(moved >= kOn1 && moved <= kOnLast) && moved != kEngage && moved != kTempo) { show_ = moved; showUntil_ = clock_ + (uint64_t)(1.5f * fs_); }
        }

        engine_.set(v, isFloat_, bpm, host && t.playing && t.ppqValid, t.ppqPos);
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        engine_.render(inL, inR, outL, outR, n);
        clock_ += (uint64_t)n;
        digits(v, bpm, n);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char b[48];
        auto say = [&](const char* f, double x) { std::snprintf(b, sizeof b, f, x); out = b; return true; };
        auto hz = [&](float f) { return f >= 1000.0f ? say("%.1f kHz", f / 1000.0) : say(f < 10.0f ? "%.2f Hz" : "%.0f Hz", f); };
        auto sec = [&](float s) { return s >= 1.0f ? say("%.2f s", s) : say("%.0f ms", s * 1000.0); };
        auto bal = [&]() { const int w = (int)std::lround(u01(v) * 100.0f); std::snprintf(b, sizeof b, "%d : %d", 100 - w, w); out = b; return true; };
        switch (index)
        {
            case kOutput: return say("%+.1f dB", (u01(v) - 0.5) * 24.0);
            case k3Level: case kWLevel: case kPLevel: { const float g = levelGain(v); if (g <= 0.0f) { out = "Off"; return true; } return say("%+.1f dB", 20.0 * std::log10(g)); }
            case kCAge: { const int y = (int)std::lround(ageYears(v)); if (y == 0) { out = "New"; return true; } return y == 1 ? say("%.0f year", y) : say("%.0f years", y); }
            case kWDrive: return say("%.1f dB", warmDb(v));
            case kWLow: case kWHigh: return say("%+.1f dB", eqDb(v));
            case kLRate: return hz(lofiHz(v));
            case kLBits: return say("%.1f bit", lofiBits(v));
            case kLFilter: return hz(lofiCut(v));
            case kLBal: case kRBal: case kHBal: case kQBal: return bal();
            case kPAttack: return say("%.1f ms", attMs(v));
            case kPRatio: return say("%.1f : 1", ratioOf(v));
            case kETime:
                if (get(kEchoSync) >= 0.5f) { static const char* n[kNumDivs] = { "1/32", "1/16 T", "1/16", "1/8 T", "1/16 D", "1/8", "1/4 T", "1/8 D", "1/4", "1/4 D" }; out = n[divFor(echoSec(v), std::max(40.0f, shownBpm_))]; return true; }
                return sec(echoSec(v));
            case kRTime: return sec(verbSec(v));
            case kRTone: return say("%+.0f", (u01(v) - 0.5) * 24.0);
            case kFCut: return hz(cutHz(v));
            case kILow: case kIMid: case kIHigh: if (v <= 0.004f) { out = "-INF"; return true; } return say("%+.1f dB", isoDb(v));
            case kPhRate: if (v <= 0.004f) { out = "Stop"; return true; } return hz(phaHz(v));
            case kLoLen:
                if (get(kLoSize) >= 0.5f) { static const char* n[kNumLoopBeats] = { "1 bar", "1/2", "1/4", "1/8", "1/16", "1/32" }; out = n[loopStep(v)]; return true; }
                return say("%.0f ms", loopMs(v));
            case kLoSpeed: return say("%+.0f", (2.0 * u01(v) - 1.0) * 100.0);
            case kQPit: return say(std::lround(v) ? "%+.0f" : "%.0f", (double)std::lround(v));
            case kTempo: return say("%.1f BPM", v);
            default: break;
        }
        if (index >= 0 && index < kNumParams && isFloat_[index])
        {
            const int q = (int)std::lround(u01(v) * 100.0f);
            if (q == 0 && index != kMix) { out = "Off"; return true; }
            return say("%.0f", q);
        }
        return false;
    }

    const Engine& engine() const { return engine_; }      // for the tests

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Dustz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('D', 's', 't', 'z');   // == "uid" in plugin.json
        i.version = 1000;                               // 0.1.0
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    void digits(const float* v, float bpm, int n)
    {
        shownBpm_ = bpm;
        wait_ -= n;
        if (clock_ < quietUntil_ || wait_ > 0) return;
        int num = (int)std::lround(bpm);
        if (clock_ < showUntil_)
        {
            const mpc::Param& p = param(show_);
            num = show_ == kQPit ? (int)std::lround(std::fabs(v[show_])) : isFloat_[show_] ? (int)std::lround(p.toNormalised(v[show_]) * 100.0f) : (int)std::lround(v[show_]) + 1;
        }
        num = std::clamp(num, 0, 999);
        const int want[3] = { num >= 100 ? num / 100 : 10, num >= 10 ? (num / 10) % 10 : 10, num % 10 };
        bool any = false;
        for (int i = 0; i < 3; ++i)
        {
            if (want[i] == getInt(kDig1 + i)) continue;
            set(kDig1 + i, (float)want[i]);
            last_[kDig1 + i] = (float)want[i];
            notifyHostParameterChanged(kDig1 + i);
            any = true;
        }
        if (any) wait_ = (int)(fs_ / 12.0f);
    }

    Engine engine_;
    bool isFloat_[kNumParams] = {};
    float fs_ = 48000.0f, shownBpm_ = 120.0f;
    uint64_t clock_ = 0, quietUntil_ = 0, showUntil_ = 0;
    int wait_ = 0, show_ = 0, lastProg_ = 0;
    bool first_ = true;
    float last_[kNumParams] = {};
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ true };
};

GC_PLUGIN_ENTRY(Dustz)
