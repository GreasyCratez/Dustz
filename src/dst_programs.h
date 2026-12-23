// dst_programs.h - Dustz defaults and factory programs (shared with the tests).
//
// SPDX-License-Identifier: MIT
//
// Program 0 "Dusty Loop" has 303 VINYL, WARM SAT and FILTER + DRIVE switched on, the last one wide open, so the six
// MPC Sample Knob FX knobs (Comp, Noise, Mix; SHIFT: Wow, Drive, Cutoff) all do something. Names and settings are ours.

#pragma once

#include "dst_engine.h"
#include "dst_params.h"

#include <vector>

namespace dst {

struct KV { int p; float v; };
struct ProgDef { const char* name; unsigned on; std::vector<KV> kv; };        // on = one bit per effect

constexpr unsigned bit(int fx) { return 1u << fx; }
constexpr unsigned kOnDefault = bit(kF303) | bit(kFWarm) | bit(kFFilt);

struct Defaults
{
    float v[kNumParams];
    Defaults()
    {
        for (float& x : v) x = 0.0f;
        v[kOutput] = 0.5f; v[kMix] = 1.0f; v[kEngage] = 1; v[kOrder] = 0; v[kSelect] = kF303;
        for (int i = 0; i < kNumFx; ++i) v[kOn1 + i] = (kOnDefault >> i) & 1u ? 1.0f : 0.0f;
        v[k3Comp] = 0.45f; v[k3Noise] = 0.30f; v[k3Wow] = 0.25f; v[k3Level] = 0.75f;
        v[k4Freq] = 0.60f; v[k4Noise] = 0.35f; v[k4Wow] = 0.30f;
        v[kCTone] = 0.5f; v[kCHiss] = 0.30f; v[kCAge] = 0.25f; v[kCDrive] = 0.35f; v[kCWow] = 0.35f; v[kCCatch] = 0.0f;
        v[kWDrive] = 0.12f; v[kWLow] = 0.5f; v[kWHigh] = 0.5f; v[kWLevel] = 0.75f;
        v[kLRate] = 0.65f; v[kLBits] = 0.50f; v[kLFilter] = 0.80f; v[kLBal] = 1.0f;
        v[kPSustain] = 0.45f; v[kPAttack] = 0.50f; v[kPRatio] = 0.40f; v[kPLevel] = 0.75f;
        v[kETime] = 0.60f; v[kEFeed] = 0.40f; v[kELevel] = 0.60f; v[kEHeads] = 0;
        v[kRTime] = 0.45f; v[kRTone] = 0.45f; v[kRBal] = 0.25f;
        v[kFCut] = 1.0f; v[kFRes] = 0.0f; v[kFDrive] = 0.0f; v[kFType] = 0;
        v[kILow] = 0.5f; v[kIMid] = 0.5f; v[kIHigh] = 0.5f;
        v[kHMode] = 0; v[kHNoise] = 0.15f; v[kHBal] = 0.5f;
        v[kPhDepth] = 0.6f; v[kPhRate] = 0.35f; v[kPhRes] = 0.4f;
        v[kSPat] = 3; v[kSRate] = 1; v[kSDepth] = 1.0f; v[kSFeed] = 0.0f;
        v[kDDepth] = 0.6f; v[kDRate] = 4; v[kDFilter] = 0.5f; v[kDRes] = 0.1f;
        v[kQPit] = -12; v[kQFeed] = 0.0f; v[kQBal] = 0.5f; v[kQTwo] = 0;
        v[kLoLen] = 0.2f; v[kLoSpeed] = 1.0f; v[kLoSize] = 0;
        v[kRpm] = 0; v[kNoiseWhen] = 0; v[kSync] = 0; v[kTempo] = 90.0f; v[kEchoSync] = 0;
        v[kDig1] = 10; v[kDig2] = 10; v[kDig3] = 10;
    }
};
inline const Defaults& defaults() { static const Defaults d; return d; }

inline const std::vector<ProgDef>& programs()
{
    static const std::vector<ProgDef> p = {
        { "Dusty Loop", kOnDefault, {} },
        // --- the 303 way
        { "Squeeze Only", bit(kF303), { { k3Comp, 0.62f }, { k3Noise, 0 }, { k3Wow, 0 } } },
        { "Basement Tape", bit(kF303), { { k3Comp, 0.85f }, { k3Level, 0.79f }, { k3Noise, 0.42f }, { k3Wow, 0.38f } } },
        { "Flattened Break", bit(kF303) | bit(kFWarm), { { k3Comp, 1.0f }, { k3Noise, 0.12f }, { k3Wow, 0 }, { kWDrive, 0.2f }, { kWLow, 0.55f } } },
        { "Thumb On Wax", bit(kF303), { { k3Comp, 0.5f }, { k3Noise, 0.36f }, { k3Wow, 0.72f } } },
        { "Filtered Bassline", bit(kF303) | bit(kFFilt), { { kFCut, 0.42f }, { kFRes, 0.18f }, { kFDrive, 0.25f }, { k3Comp, 0.6f }, { k3Noise, 0.2f }, { k3Wow, 0.1f }, { kSelect, (float)kFFilt } } },
        // --- the 404 way
        { "Sunday Record", bit(kF404), { { k4Freq, 0.72f }, { k4Noise, 0.38f }, { k4Wow, 0.35f }, { kSelect, (float)kF404 } } },
        { "Kitchen Radio", bit(kF404), { { kOutput, 0.54f }, { k4Freq, 0.10f }, { k4Noise, 0.30f }, { k4Wow, 0.2f }, { kSelect, (float)kF404 } } },
        { "Beach Lo-Fi", bit(kF404) | bit(kFCho) | bit(kFVerb), { { k4Freq, 0.5f }, { k4Wow, 0.5f }, { kHBal, 0.4f }, { kRBal, 0.16f }, { kSelect, (float)kF404 } } },
        { "Old 78", bit(kF404) | bit(kFIso), { { kRpm, 2 }, { k4Freq, 0.05f }, { k4Noise, 0.62f }, { k4Wow, 0.45f }, { kILow, 0.2f }, { kSelect, (float)kF404 } } },
        // --- tape and heat
        { "Mixtape B Side", bit(kFCas), { { kSelect, (float)kFCas } } },
        { "Glovebox Tape", bit(kFCas), { { kCAge, 0.62f }, { kCHiss, 0.36f }, { kCWow, 0.6f }, { kCCatch, 0.35f }, { kCDrive, 0.5f }, { kSelect, (float)kFCas } } },
        { "Chewed Up", bit(kFCas), { { kCAge, 0.5f }, { kCCatch, 0.9f }, { kCWow, 0.5f }, { kSelect, (float)kFCas } } },
        { "Hot Cassette", bit(kFCas), { { kCDrive, 0.85f }, { kCHiss, 0.15f }, { kCAge, 0.1f }, { kCWow, 0.12f }, { kCTone, 0.56f }, { kSelect, (float)kFCas } } },
        { "Warm Bus", bit(kFWarm), { { kWDrive, 0.26f }, { kWLow, 0.54f }, { kWHigh, 0.53f }, { kSelect, (float)kFWarm } } },
        { "Red Hot Drums", bit(kFWarm) | bit(kFComp), { { kWDrive, 0.55f }, { kWLevel, 0.62f }, { kWLow, 0.55f }, { kWHigh, 0.46f }, { kPSustain, 0.4f }, { kSelect, (float)kFWarm } } },
        // --- grit
        { "Twelve Bit Crate", bit(kFLofi) | bit(kFWarm), { { kLRate, 0.86f }, { kLBits, 0.70f }, { kLFilter, 0.92f }, { kWDrive, 0.16f }, { kSelect, (float)kFLofi } } },
        { "Phone Sampler", bit(kFLofi) | bit(kFIso), { { kOutput, 0.55f }, { kLRate, 0.52f }, { kLBits, 0.42f }, { kLFilter, 0.68f }, { kILow, 0.18f }, { kSelect, (float)kFLofi } } },
        { "Resampled Twice", bit(kFLofi) | bit(kF303) | bit(kF404), { { kLRate, 0.80f }, { kLBits, 0.6f }, { k3Comp, 0.6f }, { k3Level, 0.86f }, { k3Noise, 0.2f }, { k3Wow, 0.15f }, { k4Freq, 0.8f }, { k4Noise, 0.2f }, { k4Wow, 0.2f }, { kSelect, (float)kFLofi } } },
        // --- space
        { "Dub On Wax", bit(kF303) | bit(kFEcho), { { kEchoSync, 1 }, { kETime, 0.76f }, { kEFeed, 0.55f }, { kELevel, 0.62f }, { k3Comp, 0.5f }, { kSelect, (float)kFEcho } } },
        { "Three Heads", bit(kFEcho) | bit(kFVerb), { { kEHeads, 6 }, { kETime, 0.48f }, { kEFeed, 0.42f }, { kELevel, 0.58f }, { kRBal, 0.14f }, { kSelect, (float)kFEcho } } },
        { "Dusty Room", bit(kF404) | bit(kFVerb), { { kRTime, 0.35f }, { kRBal, 0.28f }, { k4Freq, 0.65f }, { kSelect, (float)kFVerb } } },
        { "Warm Strings", bit(kFCho) | bit(kFCas), { { kHMode, 1 }, { kCWow, 0.25f }, { kCHiss, 0.2f }, { kSelect, (float)kFCho } } },
        { "Slow Phase", bit(kFPha) | bit(kFWarm), { { kPhRate, 0.18f }, { kPhDepth, 0.8f }, { kPhRes, 0.55f }, { kSelect, (float)kFPha } } },
        // --- hands on
        { "Chop Shop", bit(kFSlc) | bit(kF303), { { kOutput, 0.57f }, { kSPat, 5 }, { kSFeed, 0.3f }, { k3Comp, 0.4f }, { k3Noise, 0.2f }, { k3Wow, 0.05f }, { kSelect, (float)kFSlc } } },
        { "Letting Go", bit(kFDwn) | bit(kF404), { { kDRate, 4 }, { kDDepth, 0.5f }, { k4Freq, 0.8f }, { kSelect, (float)kFDwn } } },
        { "Bass Kill", bit(kFIso) | bit(kF303), { { k3Level, 0.80f }, { kILow, 0 }, { k3Comp, 0.4f }, { kSelect, (float)kFIso } } },
        { "Hold To Stutter", bit(kF303) | bit(kFWarm), { { kLoSize, 1 }, { kLoLen, 0.75f }, { kSelect, (float)kFLoop } } },
        { "Chipmunk Soul", bit(kFPit) | bit(kF303), { { kQPit, 5 }, { kQBal, 1.0f }, { k3Comp, 0.5f }, { k3Noise, 0.34f }, { k3Wow, 0.2f }, { kSelect, (float)kFPit } } },
        { "Slowed Down", bit(kFPit) | bit(kFCas), { { kQPit, -4 }, { kQBal, 1.0f }, { kCAge, 0.3f }, { kCHiss, 0.2f }, { kCWow, 0.3f }, { kSelect, (float)kFPit } } },
        { "Sub Octave", bit(kFPit) | bit(kFWarm), { { kQPit, -12 }, { kQBal, 0.45f }, { kWDrive, 0.2f }, { kSelect, (float)kFPit } } },
        { "Endless Stairs", bit(kFPit) | bit(kFVerb), { { kQPit, 7 }, { kQTwo, 13 }, { kQFeed, 0.8f }, { kQBal, 0.4f }, { kRBal, 0.2f }, { kSelect, (float)kFPit } } },
        { "Whole Machine", bit(kFFilt) | bit(kFComp) | bit(kFWarm) | bit(kFLofi) | bit(kF303) | bit(kFCas) | bit(kFEcho) | bit(kFVerb),
          { { kFCut, 0.93f }, { kPSustain, 0.3f }, { kLRate, 0.9f }, { kLBits, 0.75f }, { k3Comp, 0.3f }, { k3Noise, 0.22f }, { k3Wow, 0.2f }, { kCHiss, 0.18f }, { kCWow, 0.2f }, { kELevel, 0.42f }, { kRBal, 0.12f } } },
        // --- bent
        { "Bent: Skipping", bit(kF303), { { kBend, 1 }, { kBSkip, 0.55f }, { kBWarp, 0.3f } } },
        { "Bent: Dying Motor", bit(kFCas), { { kBend, 1 }, { kBMotor, 0.7f }, { kBClock, 0.25f }, { kSelect, (float)kFCas } } },
        { "Bent: Bad Memory", bit(kF303) | bit(kFLofi), { { kBend, 1 }, { kBBurn, 0.55f }, { kBSpill, 0.35f }, { kBBank, 1 }, { kLBits, 0.7f }, { kSelect, (float)kFLofi } } },
    };
    return p;
}

}  // namespace dst
