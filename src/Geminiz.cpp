// Geminiz.cpp - a double optical phaser on a desk console, for standalone MPCs. Modelled on the classic double phasor of
// the 1970s: two six-stage phasers, two sweep generators, a pedal and a two-button foot box.
//
// SPDX-License-Identifier: MIT
//
// The sound (and the signal-flow picture) is in src/gem_engine.h, the parameter list in src/gem_params.h. This file maps
// the parameters and the MPC's tempo to the engine. No threads of its own; process() never calls the host (the exception:
// the short report after a preset pick, gc_preset_report.h). prepare() / reset() may arrive on another thread, so they
// only leave a note.

#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "gem_engine.h"
#include "gem_params.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

using namespace gmp;

class Geminiz : public mpc::Plugin
{
public:
    Geminiz() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        auto knob = [&](const char* id, const char* name, float lo, float hi, float def) { addParam(floatParam(id, name, lo, hi, def, "", 1)); };
        auto pct = [&](const char* id, const char* name, float def) { addParam(floatParam(id, name, 0.0f, 100.0f, def, "", 0)); };
        auto list = [&](const char* id, const char* name, std::vector<std::string> c, int def) { addParam(choiceParam(id, name, std::move(c), def)); };
        auto key = [&](const char* id, const char* name, bool def) { addParam(boolParam(id, name, def)); };
        addParam(floatParam("level", "Level", -24.0f, 12.0f, 0.0f, "", 1));
        // the console
        knob("rate1", "Rate 1", 1.0f, 10.0f, 3.6f);                // 0.1 .. 18 Hz
        list("ratectl", "Rate Control", { "MAN", "PED" }, 0);
        list("shape1", "Shape 1", { "SINE", "SQUARE" }, 0);
        list("shape2", "Shape 2", { "SINE", "SQUARE" }, 0);
        knob("rate2", "Rate 2", 1.0f, 10.0f, 4.6f);
        knob("deptha", "Depth A", 1.0f, 10.0f, 8.0f);
        knob("fba", "Feedback A", 0.0f, 10.0f, 4.0f);
        list("sweepa", "Sweep A", { "GEN 1", "PED" }, 0);
        list("binput", "B Input", { "IN A", "OUT A", "IN B" }, 0);
        list("sweepsync", "Sweep Sync", { "NORM", "REV" }, 0);
        list("sweepb", "Sweep B", { "GEN 1", "GEN 2", "PED" }, 1);
        knob("depthb", "Depth B", 1.0f, 10.0f, 7.0f);
        knob("fbb", "Feedback B", 0.0f, 10.0f, 5.0f);
        key("ona", "Phasor A", true);
        key("onb", "Phasor B", true);
        key("engage", "Engage", true);
        // ours
        pct("pedal", "Pedal", 50.0f);
        key("sync1", "Sync 1", false);
        list("div1", "Division 1", { kDivName, kDivName + kNumDivs }, 3);
        key("sync2", "Sync 2", false);
        list("div2", "Division 2", { kDivName, kDivName + kNumDivs }, 4);
        list("lock", "Gen 2 Lock", { kLockName, kLockName + kNumLocks }, 0);
        pct("mix", "Mix", 100.0f);
        pct("width", "Width", 100.0f);
        pct("center", "Center", 50.0f);
        pct("drive", "Drive", 0.0f);
        pct("lag", "Lamp Speed", 65.0f);
        pct("env", "Env to Pedal", 0.0f);
        addParam(floatParam("tone", "Tone", -100.0f, 100.0f, 0.0f, "", 0));
        // BENT: every one is inert while Bend is down
        pct("b_bleed", "Lamp Bleed", 0.0f);
        pct("b_stuck", "Stuck Cells", 0.0f);
        pct("b_flicker", "Flicker", 0.0f);
        pct("b_ripple", "Ripple", 0.0f);
        pct("b_sag", "Sag", 0.0f);
        pct("b_wind", "Overwind", 0.0f);
        list("b_wire", "Wiring", { "STOCK", "CROSS", "FLIP" }, 0);
        key("b_bend", "Bend", false);
        if (numParams() != kNumParams) mpc::log("Geminiz: parameter count mismatch");
        addPrograms();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 48000.0, std::memory_order_release);
    }
    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        mpc::ScopedDenormalsOff noDenormals;
        const double fs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (fs > 0.0) { engine_.prepare(fs); resetPending_.store(false); ready_ = true; }
        if (!ready_) { engine_.prepare(ctx.sampleRate); ready_ = true; }
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) engine_.reset();
        if (ctx.numInputs < 1 || ctx.numOutputs < 1) return;
        const gmz::Settings s = settings(ctx.transport);
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : inL;
        if (ctx.numOutputs > 1) engine_.process(s, inL, inR, ctx.outputs[0], ctx.outputs[1], ctx.numFrames);
        else
            for (int p = 0; p < ctx.numFrames; p += kScratch)
                engine_.process(s, inL + p, inR + p, ctx.outputs[0] + p, scratch_, std::min(kScratch, ctx.numFrames - p));
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char b[32];
        const int iv = (int)std::lround(v);
        switch (index)
        {
            case kLevel: std::snprintf(b, sizeof b, "%+.1f dB", (double)v); break;
            case kRate1: case kRate2:
            {
                if (index == kRate1 && getInt(kRateCtl) == 1) { out = "Pedal"; return true; }
                if (index == kRate2 && getInt(kLock) > 0) { std::snprintf(b, sizeof b, "Lock %s", kLockName[pick(kLock, kNumLocks)]); break; }
                if (getBool(index == kRate1 ? kSync1 : kSync2)) { out = kDivName[pick(index == kRate1 ? kDiv1 : kDiv2, kNumDivs)]; return true; }
                const double hz = gmz::rateHz(v);
                std::snprintf(b, sizeof b, hz < 1.0 ? "%.2f Hz" : "%.1f Hz", hz);
                break;
            }
            case kDepthA: case kDepthB: case kFbA: case kFbB: std::snprintf(b, sizeof b, "%.1f", (double)v); break;
            case kPedal: case kMix: case kWidth: case kLag: std::snprintf(b, sizeof b, "%d %%", iv); break;
            case kCenter: std::snprintf(b, sizeof b, iv == 50 ? "Stock" : "%+d", iv - 50); break;
            case kTone: std::snprintf(b, sizeof b, iv == 0 ? "Flat" : "%+d", iv); break;
            case kDrive: case kEnv: case kBBleed: case kBStuck: case kBFlicker: case kBRipple: case kBSag: case kBWind:
                if (iv <= 0) { out = "Off"; return true; }
                std::snprintf(b, sizeof b, "%d %%", iv); break;
            default: return false;
        }
        out = b;
        return true;
    }

private:
    static constexpr int kScratch = 1024;

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Geminiz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('G', 'm', 'n', 'z');   // == "uid" in plugin.json
        i.version = 1000;                                 // 0.1.0 = X*10000 + Y*1000 + Z*10
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 48000;
        return i;
    }

    int pick(int p, int count) const { const int v = getInt(p); return v < 0 ? 0 : (v >= count ? count - 1 : v); }

    gmz::Settings settings(const mpc::Transport& t) const
    {
        auto u = [&](int p) { return get(p) * 0.01f; };
        gmz::Settings s;
        s.level = std::pow(10.0f, get(kLevel) * 0.05f);            // once per block
        s.rate1 = get(kRate1); s.rate2 = get(kRate2); s.ratePed = getInt(kRateCtl) == 1;
        s.square1 = getInt(kShape1) == 1; s.square2 = getInt(kShape2) == 1;
        s.depthA = get(kDepthA); s.depthB = get(kDepthB); s.fbA = get(kFbA) * 0.1f; s.fbB = get(kFbB) * 0.1f;
        s.sweepA = pick(kSweepA, 2); s.sweepB = pick(kSweepB, 3); s.bInput = pick(kBInput, 3); s.rev = getInt(kSweepSync) == 1;
        s.onA = getBool(kOnA); s.onB = getBool(kOnB); s.engage = getBool(kEngage);
        s.pedal = u(kPedal);
        s.sync1 = getBool(kSync1); s.sync2 = getBool(kSync2);
        s.div1 = kDivQuarters[pick(kDiv1, kNumDivs)]; s.div2 = kDivQuarters[pick(kDiv2, kNumDivs)];
        s.lock = kLockRatio[pick(kLock, kNumLocks)];
        s.mix = u(kMix); s.width = u(kWidth); s.center = u(kCenter); s.drive = u(kDrive); s.lag = u(kLag); s.env = u(kEnv); s.tone = u(kTone);
        s.bpm = t.valid && t.tempoValid && t.bpm > 1.0 ? t.bpm : 120.0;
        s.playing = t.valid && t.playing && t.ppqValid;
        s.ppq = s.playing ? t.ppqPos : 0.0;
        s.bend = getBool(kBend);
        s.bleed = u(kBBleed); s.stuck = u(kBStuck); s.flicker = u(kBFlicker); s.ripple = u(kBRipple); s.sag = u(kBSag); s.wind = u(kBWind);
        s.wire = pick(kBWire, 3);
        return s;
    }

    void addPrograms()
    {
        std::vector<float> def((size_t)numParams());
        for (int i = 0; i < numParams(); ++i) def[(size_t)i] = param(i).def;
        struct KV { int p; float v; };
        auto prog = [&](const char* name, std::initializer_list<KV> kv) {
            std::vector<float> v = def;
            for (const KV& x : kv) v[(size_t)x.p] = x.v;
            addProgram(name, v);
        };
        prog("Init", {});
        prog("Skank Upstroke", { { kLevel, 1.4f }, { kBInput, 1 }, { kSweepB, 0 }, { kSync1, 1 }, { kDiv1, 3 }, { kDepthA, 8.5f }, { kFbA, 6.0f }, { kDepthB, 6.0f }, { kFbB, 3.0f } });
        prog("String Pad Swirl", { { kRate1, 2.2f }, { kRate2, 2.6f }, { kDepthA, 8.0f }, { kDepthB, 8.0f }, { kFbA, 3.0f }, { kFbB, 3.0f }, { kLag, 45 } });
        prog("Twelve Stage Dive", { { kLevel, -1.4f }, { kBInput, 1 }, { kSweepB, 0 }, { kRate1, 1.4f }, { kDepthA, 10.0f }, { kDepthB, 10.0f }, { kFbA, 7.0f }, { kFbB, 6.0f }, { kCenter, 40 } });
        prog("Counter Orbit", { { kSweepB, 0 }, { kSweepSync, 1 }, { kRate1, 3.0f }, { kDepthA, 9.0f }, { kDepthB, 9.0f }, { kFbA, 5.0f }, { kFbB, 5.0f } });
        prog("Square Step Chords", { { kShape1, 1 }, { kShape2, 1 }, { kSync1, 1 }, { kDiv1, 4 }, { kLock, 5 }, { kSweepSync, 1 }, { kDepthA, 6.5f }, { kDepthB, 6.5f }, { kFbA, 7.0f }, { kFbB, 7.0f }, { kLag, 50 } });
        prog("Ring Metal", { { kRate1, 9.6f }, { kRate2, 10.0f }, { kDepthA, 7.0f }, { kDepthB, 7.0f }, { kFbA, 9.0f }, { kFbB, 9.0f }, { kLag, 100 }, { kCenter, 62 } });
        prog("Auto Wah Follower", { { kLevel, 1.4f }, { kSweepA, 1 }, { kSweepB, 2 }, { kBInput, 1 }, { kPedal, 12 }, { kEnv, 60 }, { kDepthA, 9.0f }, { kDepthB, 7.0f }, { kFbA, 6.5f }, { kFbB, 4.0f }, { kCenter, 45 }, { kLag, 80 } });
        prog("Break Beat Sweeper", { { kLevel, 0.8f }, { kSync1, 1 }, { kDiv1, 2 }, { kSync2, 1 }, { kDiv2, 4 }, { kBInput, 1 }, { kDepthA, 9.0f }, { kFbA, 5.5f }, { kDepthB, 5.0f }, { kFbB, 2.0f }, { kDrive, 15 } });
        prog("Pedal Slow Burn", { { kRateCtl, 1 }, { kPedal, 35 }, { kSweepB, 0 }, { kSweepSync, 1 }, { kEnv, 25 }, { kDepthA, 8.0f }, { kDepthB, 8.0f }, { kFbA, 5.0f }, { kFbB, 5.0f } });
        prog("Two Room Stereo", { { kBInput, 2 }, { kRate1, 2.6f }, { kRate2, 3.3f }, { kDepthA, 8.0f }, { kDepthB, 8.0f }, { kFbA, 4.0f }, { kFbB, 4.0f }, { kWidth, 80 } });
        prog("Ratio Waltz", { { kRate1, 3.8f }, { kLock, 6 }, { kDepthA, 8.0f }, { kDepthB, 8.0f }, { kFbA, 5.0f }, { kFbB, 4.0f }, { kCenter, 55 } });
        prog("Gentle Vintage Keys", { { kRate1, 3.0f }, { kDepthA, 7.0f }, { kFbA, 1.5f }, { kOnB, 0 }, { kDrive, 12 }, { kTone, -10 } });
        prog("Note Picker", { { kBInput, 1 }, { kSweepB, 1 }, { kRate1, 2.0f }, { kRate2, 5.5f }, { kDepthA, 8.0f }, { kDepthB, 4.0f }, { kFbA, 10.0f }, { kFbB, 8.0f } });
        prog("Bent: Lamps Arguing", { { kBend, 1 }, { kBBleed, 65 }, { kBWire, 1 }, { kRate1, 3.0f }, { kRate2, 6.0f }, { kFbA, 6.0f }, { kFbB, 6.0f } });
        prog("Bent: Dead Cells", { { kLevel, 1.0f }, { kBend, 1 }, { kBStuck, 80 }, { kBFlicker, 35 }, { kBInput, 1 }, { kRate1, 4.0f }, { kFbA, 7.0f } });
        prog("Bent: Mains Sickness", { { kLevel, -1.5f }, { kBend, 1 }, { kBRipple, 60 }, { kBSag, 55 }, { kDrive, 35 }, { kRate1, 2.5f }, { kFbA, 6.0f } });
        prog("Bent: Over Wound", { { kLevel, -7.0f }, { kBend, 1 }, { kBWind, 85 }, { kBWire, 2 }, { kRate1, 2.0f }, { kRate2, 2.4f }, { kDepthA, 9.0f }, { kDepthB, 9.0f } });
    }

    gmz::Engine engine_;
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ false };
    bool ready_ = false;
    float scratch_[kScratch] = {};
};

GC_PLUGIN_ENTRY(Geminiz)
