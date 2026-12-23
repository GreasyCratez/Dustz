// dst_params.h - Dustz parameter list.
//
// SPDX-License-Identifier: MIT
//
// PARAMETER ORDER IS FROZEN once released (saved projects, the skin, the Q-Links and the MPC Sample Knob FX mapping
// depend on it). Only ever append.

#pragma once

namespace dst {

// the sixteen effects, in the order of the keys on the face: pads 1-8, the six small keys, HOLD, PITCH
enum Fx { kF303, kF404, kFCas, kFWarm, kFLofi, kFComp, kFEcho, kFVerb, kFFilt, kFIso, kFCho, kFPha, kFSlc, kFDwn, kFLoop, kFPit, kNumFx };

enum P
{
    kOutput,                        // master volume (50 % = unity). Param 0: nudged by the host on load
    kMix,                           // the untouched input against everything the box does
    kEngage,                        // the footswitch (on = effect)
    kOrder,                         // Dirt Last (all of it ends up on the record) / Dirt First (echo and reverb stay clean)
    kSelect,                        // which effect the face's CTRL knobs show; follows the last key or knob touched
    kOn1, kOnLast = kOn1 + kNumFx - 1,       // each effect on / off
    k3Comp, k3Noise, k3Wow, k3Level,                            // 303 VINYL
    k4Freq, k4Noise, k4Wow,                                     // 404 VINYL
    kCTone, kCHiss, kCAge, kCDrive, kCWow, kCCatch,             // CASSETTE
    kWDrive, kWLow, kWHigh, kWLevel,                            // WARM SAT
    kLRate, kLBits, kLFilter, kLBal,                            // LO-FI
    kPSustain, kPAttack, kPRatio, kPLevel,                      // COMP
    kETime, kEFeed, kELevel, kEHeads,                           // TAPE ECHO
    kRTime, kRTone, kRBal,                                      // REVERB
    kFCut, kFRes, kFDrive, kFType,                              // FILTER + DRIVE
    kILow, kIMid, kIHigh,                                       // ISOLATOR
    kHMode, kHNoise, kHBal,                                     // CHORUS
    kPhDepth, kPhRate, kPhRes,                                  // PHASER
    kSPat, kSRate, kSDepth, kSFeed,                             // SLICER
    kDDepth, kDRate, kDFilter, kDRes,                           // DOWNER
    kLoLen, kLoSpeed, kLoSize,                                  // LOOPER (its switch is HOLD)
    kQPit, kQFeed, kQBal, kQTwo,                                // PITCH
    // --- setup ---------------------------------------------------------------------------------------------------
    kRpm,                           // 33 / 45 / 78: how fast the record turns under the two vinyl effects
    kNoiseWhen,                     // noise and hiss Always, or only while something plays
    kSync, kTempo, kEchoSync,
    // --- display only (written by the plugin): the three digits, 0-9, 10 = blank -----------------------------------
    kDig1, kDig2, kDig3,
    // --- BENT page: inert while Bend is off ------------------------------------------------------------------------
    kBSkip, kBWarp, kBMotor, kBSpill, kBBurn, kBClock, kBBank, kBend,
    kNumParams
};

struct FxCol { int first, count; };                 // an effect's own parameters: consecutive, the first three = CTRL 1-3
inline FxCol fxCol(int fx)
{
    static const FxCol t[kNumFx] = { { k3Comp, 4 }, { k4Freq, 3 }, { kCTone, 6 }, { kWDrive, 4 }, { kLRate, 4 }, { kPSustain, 4 }, { kETime, 4 },
                                     { kRTime, 3 }, { kFCut, 4 }, { kILow, 3 }, { kHMode, 3 }, { kPhDepth, 3 }, { kSPat, 4 }, { kDDepth, 4 }, { kLoLen, 3 }, { kQPit, 4 } };
    return t[fx];
}

inline bool isDisplay(int i) { return i >= kDig1 && i <= kDig3; }

}  // namespace dst
