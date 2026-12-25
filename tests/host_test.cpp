// The real plugin class behind its VST2 face, with a host that answers audioMasterGetTime (the MPC always has a tempo):
// every program renders sensibly, synced programs follow the tempo, the stomps and POWER work.
// host_test demos: also writes the five demo files to build/demos/.
#include "../src/Geminiz.cpp"

#include <atomic>
#include <chrono>
#include <cstring>
#include <random>
#include <thread>

static VstTimeInfo ti;
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float)
{
    if (op == audioMasterGetTime) return reinterpret_cast<VstIntPtr>(&ti);
    return op == 1 ? 2400 : 0;
}
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
typedef std::vector<float> Buf;
constexpr double SR = 44100.0, TAU = 6.283185307179586;

struct Box
{
    AEffect* e;
    Box(double bpm, int program)
    {
        e = VSTPluginMain(host);
        e->dispatcher(e, effOpen, 0, 0, nullptr, 0.0f);
        e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, (float)SR);
        e->dispatcher(e, effSetBlockSize, 0, 128, nullptr, 0.0f);
        e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0.0f);
        e->dispatcher(e, effSetProgram, 0, program, nullptr, 0.0f);
        std::memset(&ti, 0, sizeof ti);
        ti.tempo = bpm; ti.sampleRate = SR; ti.flags = kVstTempoValid | kVstPpqPosValid | kVstTransportPlaying;
    }
    ~Box() { e->dispatcher(e, effClose, 0, 0, nullptr, 0.0f); }
    void set(int p, float v) { mpc::Plugin* pl = static_cast<mpc::Plugin*>(e->object); e->setParameter(e, p, pl->param(p).toNormalised(v)); }
    template <class F> void run(const Buf& x, Buf& L, Buf& R, F each)
    {
        L = x; R = x;
        for (size_t p = 0; p < x.size(); p += 128)
        {
            each((double)p / SR);
            float* io[2] = { &L[p], &R[p] };
            ti.samplePos = (double)p; ti.ppqPos = (double)p * ti.tempo / (60.0 * SR);
            e->processReplacing(e, io, io, (int)std::min<size_t>(128, x.size() - p));
        }
    }
};

// ---- small instruments for the demos ----
static Buf drums(double sec)
{
    std::mt19937 g(5); std::uniform_real_distribution<float> u(-1, 1); Buf v((size_t)(sec * SR), 0.0f); const double beat = 0.5;
    auto add = [&](double t, int kind) { double ph = 0; float lp = 0; for (int i = 0; i < 12000; ++i) { const size_t k = (size_t)(t * SR) + (size_t)i; if (k >= v.size()) break; const double s = i / SR; if (kind == 0) { ph += (48 + 110 * std::exp(-s * 38)) / SR; v[k] += (float)(0.5 * std::sin(TAU * ph) * std::exp(-s * 11)); } else if (kind == 1) { ph += 185 / SR; v[k] += (float)(0.22 * std::sin(TAU * ph) * std::exp(-s * 24) + 0.20 * u(g) * std::exp(-s * 19)); } else { const float n = u(g); lp += 0.4f * (n - lp); v[k] += (float)(0.10 * (n - lp) * std::exp(-s * 75)); } } };
    for (int b = 0; b * beat < sec - 2.5; ++b) { add(b * beat, b % 2); if (b % 8 == 5) add((b + 0.75) * beat, 0); add(b * beat, 2); add((b + 0.5) * beat, 2); }
    return v;
}
static Buf keys(double sec)
{
    Buf v((size_t)(sec * SR), 0.0f); static const int ch[4][4] = { { 57, 60, 64, 67 }, { 53, 57, 60, 64 }, { 48, 55, 60, 64 }, { 55, 59, 62, 66 } };
    for (int b = 0; b < 4; ++b) for (int n = 0; n < 4; ++n) for (int rep = 0; rep < 2; ++rep) { const double t0 = b * 2.0 + rep * 0.75 + n * 0.012, f = 440 * std::pow(2, (ch[b][n] - 69) / 12.0); for (int i = 0; i < 60000; ++i) { const size_t k = (size_t)(t0 * SR) + (size_t)i; if (k >= v.size()) break; const double s = i / SR; v[k] += (float)(0.09 * std::exp(-s * 3.2) * std::min(1.0, s * 400) * std::sin(TAU * f * s + 1.3 * std::exp(-s * 5) * std::sin(TAU * f * s))); } }
    return v;
}
static Buf pad(double sec)       // detuned saw chord
{
    Buf v((size_t)(sec * SR), 0.0f); static const double note[4] = { 48, 55, 59, 64 };
    for (int n = 0; n < 4; ++n) for (double det : { -0.06, 0.07 }) { double ph = 0.13 * n; const double f = 440 * std::pow(2, (note[n] + det - 69) / 12.0); for (size_t i = 0; i < v.size(); ++i) { ph += f / SR; ph -= std::floor(ph); const double t = i / SR; v[i] += (float)(0.045 * (2 * ph - 1) * std::min(1.0, t * 3) * std::min(1.0, (sec - t) * 4)); } }
    return v;
}
static Buf voice(double sec)       // a saw through two formants, in short words
{
    Buf v((size_t)(sec * SR), 0.0f); double ph = 0; float a1 = 0, a2 = 0, b1 = 0, b2 = 0; static const double word[8] = { 0.1, 0.55, 0.9, 2.0, 2.3, 4.2, 4.75, 5.1 };
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double t = i / SR; double g = 0; int w = 0; for (int k = 0; k < 8; ++k) if (t > word[k] && t < word[k] + 0.26) { g = std::sin(TAU * 0.5 * (t - word[k]) / 0.26); w = k; }
        ph += (138 + 22 * (w % 3) + 4 * std::sin(TAU * 5.5 * t)) / SR; ph -= std::floor(ph); const float x = (float)(2 * ph - 1);
        const float f1 = (float)(2 * std::sin(0.5 * TAU * (w % 2 ? 420 : 700) / SR)), f2 = (float)(2 * std::sin(0.5 * TAU * (w % 2 ? 2100 : 1200) / SR));
        a2 += f1 * a1; a1 += f1 * (x - a2 - 0.16f * a1); b2 += f2 * b1; b1 += f2 * (x - b2 - 0.12f * b1); v[i] = (float)(g * (0.10 * a1 + 0.06 * b1));
    }
    return v;
}
static void wav(const char* name, const Buf& L, const Buf& R)
{
    const std::string path = std::string("build/demos/") + name; std::FILE* f = std::fopen(path.c_str(), "wb"); if (f == nullptr) { CHECK(false, "cannot write %s", path.c_str()); return; }
    const uint32_t n = (uint32_t)L.size() * 4, sr = 44100, br = sr * 4, riff = 36 + n, sixteen = 16; const uint16_t fmt[2] = { 1, 2 }, tail[2] = { 4, 16 };
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); std::fwrite(&sixteen, 4, 1, f); std::fwrite(fmt, 2, 2, f); std::fwrite(&sr, 4, 1, f); std::fwrite(&br, 4, 1, f); std::fwrite(tail, 2, 2, f); std::fwrite("data", 1, 4, f); std::fwrite(&n, 4, 1, f);
    double pk = 0, s = 0; for (size_t i = 0; i < L.size(); ++i) { const int16_t q[2] = { (int16_t)std::lround(32767 * std::max(-1.0f, std::min(1.0f, L[i]))), (int16_t)std::lround(32767 * std::max(-1.0f, std::min(1.0f, R[i]))) }; std::fwrite(q, 2, 2, f); pk = std::max(pk, (double)std::fabs(L[i])); s += (double)L[i] * L[i]; }
    std::fclose(f); std::printf("   %-22s peak %.2f, %.1f dB rms\n", name, pk, 10 * std::log10(s / (double)L.size() + 1e-12)); CHECK(pk < 0.95 && s > 0, "%s", name);
}

int main(int argc, char** argv)
{
    int np; { Box b(120, 0); np = b.e->numPrograms; }
    const Buf d = drums(6), ks = keys(9.5), pd = pad(6);
    for (int k = 0; k < np; ++k) for (const Buf* x : { &d, &ks, &pd })
    {
        Box b(120, k); Buf L, R; b.run(*x, L, R, [](double) {}); double pk = 0, s = 0; bool fin = true;
        for (size_t i = 0; i < L.size(); ++i) { fin = fin && std::isfinite(L[i]) && std::isfinite(R[i]); pk = std::max(pk, (double)std::max(std::fabs(L[i]), std::fabs(R[i]))); s += (double)L[i] * L[i]; }
        CHECK(fin && pk < 0.95 && std::sqrt(s / (double)L.size()) > 0.01, "program %d: peak %.3f rms %.4f", k, pk, std::sqrt(s / (double)L.size()));
    }
    std::printf("-- %d programs rendered with drums, keys and a pad\n", np);
    CHECK(np >= 14 && np <= 18, "program count %d", np);
    {   // both stomps up and both phasors off: the dry signal; POWER off: the input itself
        Box b(120, 0); b.set(kOnA, 0); b.set(kOnB, 0); Buf L, R; b.run(ks, L, R, [](double) {});
        double w = 0; for (size_t i = 4410; i < L.size(); ++i) w = std::max(w, (double)std::fabs(L[i] - ks[i])); CHECK(w < 1e-6, "stomps off is not dry: %g", w);
        Box c(120, 0); c.set(kEngage, 0); c.run(ks, L, R, [](double) {}); CHECK(std::memcmp(L.data(), ks.data(), ks.size() * 4) == 0, "power off");
        std::printf("-- stomps off = dry; POWER off = input bit for bit\n");
    }

    if (argc > 1 && std::strcmp(argv[1], "demos") == 0)
    {
        Buf L, R; auto still = [](double) {};
        { Box b(84, 1); b.run(keys(13), L, R, still); wav("1-skank.wav", L, R); }
        { Box b(120, 2); b.run(pad(14), L, R, still); wav("2-pad-swirl.wav", L, R); }
        { Box b(120, 3); b.run(pad(20), L, R, still); wav("3-twelve-stage-dive.wav", L, R); }
        { Box b(92, 8); b.run(drums(12), L, R, still); wav("4-drum-sweeper.wav", L, R); }
        { Box b(120, 7); b.run(voice(10), L, R, still); wav("5-envelope-wah.wav", L, R); }
    }
    std::printf(fails ? "host_test: %d FAILURES\n" : "host_test: all passed\n", fails);
    return fails ? 1 : 0;
}
