// gem_params.h - Geminiz's parameter list.
//
// SPDX-License-Identifier: MIT
//
// PARAMETER ORDER IS FROZEN once released (saved projects, the skin and Q-Links depend on it). Only ever append.
// Order: 0 = Level (ours, harmless), the console's controls in panel order (top row, Phasor A, Phasor B), the foot box's two
// stomps, Engage (the POWER switch), our deck, the eight BENT parameters.

#pragma once

namespace gmp {

enum P
{
    kLevel,                                                        // 0: output trim, dB
    kRate1, kRateCtl, kShape1, kShape2, kRate2,                    // the sweep generators
    kDepthA, kFbA, kSweepA,                                        // phasor A
    kBInput, kSweepSync, kSweepB, kDepthB, kFbB,                   // phasor B
    kOnA, kOnB, kEngage,                                           // foot box, power
    kPedal, kSync1, kDiv1, kSync2, kDiv2, kLock,                   // ours: pedal and time
    kMix, kWidth, kCenter, kDrive, kLag, kEnv, kTone,              // ours: sound
    kBBleed, kBStuck, kBFlicker, kBRipple, kBSag, kBWind, kBWire, kBend,   // BENT
    kNumParams
};

constexpr int kNumDivs = 13;
constexpr const char* kDivName[kNumDivs] = { "8 Bars", "4 Bars", "2 Bars", "1/1", "1/2", "1/4D", "1/4", "1/4T", "1/8D", "1/8", "1/8T", "1/16", "1/32" };
constexpr double kDivQuarters[kNumDivs] = { 32.0, 16.0, 8.0, 4.0, 2.0, 1.5, 1.0, 2.0 / 3.0, 0.75, 0.5, 1.0 / 3.0, 0.25, 0.125 };

constexpr int kNumLocks = 10;                                      // Gen 2 against Gen 1
constexpr const char* kLockName[kNumLocks] = { "Off", "1:4", "1:3", "1:2", "2:3", "1:1", "3:2", "2:1", "3:1", "4:1" };
constexpr double kLockRatio[kNumLocks] = { 0.0, 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 1.0, 1.5, 2.0, 3.0, 4.0 };

}  // namespace gmp
