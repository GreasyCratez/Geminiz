// DSP measurements for Geminiz, with limits. The printed numbers are the ones quoted in docs/DESIGN.md.
#include "gem_engine.h"
#include "gem_params.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

using namespace gmz;
typedef std::vector<float> Buf;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
constexpr double FS = 48000, PI2 = 6.283185307179586;

struct Out { Buf l, r; std::vector<float> ha, hb; };
template <class F> static Out render(Engine& e, Settings s, const Buf& xl, const Buf& xr, F each, int block = 128)
{
    Out o{ Buf(xl.size()), Buf(xl.size()), {}, {} };
    for (size_t p = 0; p < xl.size(); p += (size_t)block)
    {
        const int n = (int)std::min((size_t)block, xl.size() - p);
        each(s, (double)p / FS);
        e.process(s, &xl[p], &xr[p], &o.l[p], &o.r[p], n);
        o.ha.push_back((float)e.cornerHz(0)); o.hb.push_back((float)e.cornerHz(1));
    }
    return o;
}
static Out render(Engine& e, const Settings& s, const Buf& x, int block = 128) { return render(e, s, x, x, [](Settings&, double) {}, block); }
static std::unique_ptr<Engine> make() { auto e = std::make_unique<Engine>(); e->prepare(FS); return e; }
static Buf sine(double hz, double amp, double sec) { Buf v((size_t)(sec * FS)); for (size_t i = 0; i < v.size(); ++i) v[i] = (float)(amp * std::sin(PI2 * hz * (double)i / FS)); return v; }
static Buf noise(double amp, double sec, unsigned seed = 3) { std::mt19937 g(seed); std::uniform_real_distribution<float> u((float)-amp, (float)amp); Buf v((size_t)(sec * FS)); for (auto& x : v) x = u(g); return v; }
static double rms(const Buf& v, double a = 0, double b = 1e9) { double s = 0; const size_t i0 = (size_t)(a * FS), i1 = std::min(v.size(), (size_t)std::min(b * FS, 1e12)); for (size_t i = i0; i < i1; ++i) s += (double)v[i] * v[i]; return std::sqrt(s / (double)(i1 - i0)); }
static double db(double x) { return 20.0 * std::log10(x + 1e-12); }
static double peak(const Buf& v) { double p = 0; for (float x : v) p = std::max(p, (double)std::fabs(x)); return p; }

// the response of the whole engine while the sweep is held still (pedal drives both), from a small impulse
static std::vector<std::pair<double, double>> response(Settings s, int side, double lo = 25, double hi = 20000)
{
    auto e = make();
    Buf x(FS / 2 + 16384, 0.0f); x[FS / 2] = 0.05f;          // half a second for the lamps to arrive
    const Out o = render(*e, s, x);
    const Buf& y = side ? o.r : o.l;
    std::vector<std::pair<double, double>> r;
    for (double f = lo; f < hi; f *= 1.006)
    {
        std::complex<double> c, w = std::polar(1.0, -PI2 * f / FS), z = 1.0;
        for (int i = 0; i < 16384; ++i) { c += (double)y[(size_t)(FS / 2) + (size_t)i] * z; z *= w; }
        r.push_back({ f, db(std::abs(c) / 0.05) });
    }
    return r;
}
static std::vector<double> extrema(const std::vector<std::pair<double, double>>& r, bool notch, double depth)
{
    std::vector<double> out;
    for (size_t i = 1; i + 1 < r.size(); ++i)
    {
        const double v = r[i].second;
        if (notch ? (v > r[i - 1].second || v > r[i + 1].second) : (v < r[i - 1].second || v < r[i + 1].second)) continue;
        double side = notch ? -200 : 200;                       // prominence against the 12 % neighbourhood
        for (size_t k = i > 80 ? i - 80 : 0; k < std::min(r.size(), i + 80); ++k) side = notch ? std::max(side, r[k].second) : std::min(side, r[k].second);
        if (std::fabs(v - side) > depth) out.push_back(r[i].first);
    }
    return out;
}
static Settings still(float pedal) { Settings s; s.sweepA = 1; s.sweepB = 2; s.pedal = pedal; s.fbA = s.fbB = 0; s.depthA = s.depthB = 8; return s; }

// power spectrum with a 4-term Blackman-Harris window (sidelobes -92 dB)
static std::vector<double> spectrum(const Buf& y, size_t from)
{
    const size_t N = 16384;
    std::vector<std::complex<double>> a(N);
    for (size_t i = 0; i < N; ++i) { const double t = PI2 * (double)i / (double)N; a[i] = y[from + i] * (0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t)); }
    for (size_t i = 1, j = 0; i < N; ++i) { size_t b = N >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= N; len <<= 1)
    {
        const std::complex<double> w = std::polar(1.0, -PI2 / (double)len);
        for (size_t i = 0; i < N; i += len) { std::complex<double> z = 1.0; for (size_t k = 0; k < len / 2; ++k) { const auto u = a[i + k], v = a[i + k + len / 2] * z; a[i + k] = u + v; a[i + k + len / 2] = u - v; z *= w; } }
    }
    std::vector<double> p(N / 2);
    for (size_t i = 0; i < N / 2; ++i) p[i] = std::norm(a[i]);
    return p;
}
// Everything that is neither DC nor a harmonic of f, in dB under a reference. The reference of the check is the input tone
// (a notch of the phaser may sit on the tone and take the output's fundamental away); the output's own fundamental is
// printed as well.
static double toneAt(const Buf& y, double f, double* rest = nullptr)
{
    const auto p = spectrum(y, y.size() - 16384);
    const double bin = FS / 16384.0;
    double fund = 0, other = 0;
    for (size_t i = 0; i < p.size(); ++i)
    {
        const double hz = (double)i * bin, k = std::floor(hz / f + 0.5);
        const bool near = std::fabs(hz - k * f) < 5.0 * bin;
        if (near && k == 1) fund += p[i];
        else if (!near && hz > 30.0) other += p[i];
    }
    if (rest) *rest = other;
    return fund;
}

int main(int argc, char** argv)
{
    (void)argc; (void)argv;
    // 1. notches
    std::printf("-- notches (Hz), sweep held by the pedal, Depth 8, feedback 0\n");
    for (float ped : { 0.0f, 0.5f, 1.0f })
    {
        Settings s = still(ped);
        const auto a = extrema(response(s, 0), true, 14.0);
        std::printf("   In A   pedal %3.0f %%:", (double)ped * 100); for (double f : a) std::printf(" %.0f", f); std::printf("\n");
        CHECK(a.size() == 3, "%d notches", (int)a.size());
    }
    {
        Settings s = still(0.5f); s.bInput = 1; s.depthA = 8; s.depthB = 8; s.sweepB = 1; s.rev = false; s.rate2 = 1.0;
        s.sweepB = 2;                                        // both on the pedal, B reversed: the two combs part
        s.rev = true; s.pedal = 0.25f;
        const auto a = extrema(response(s, 0), true, 12.0);
        std::printf("   Out A  12 stages (A at 25 %%, B reversed):"); for (double f : a) std::printf(" %.0f", f); std::printf("\n");
        CHECK(a.size() == 6, "%d notches in series", (int)a.size());
    }
    {
        Settings s = still(0.25f); s.bInput = 2; s.rev = true;
        const auto a = extrema(response(s, 0), true, 14.0), b = extrema(response(s, 1), true, 14.0);
        std::printf("   In B   left A:"); for (double f : a) std::printf(" %.0f", f); std::printf("   right B (reversed):"); for (double f : b) std::printf(" %.0f", f); std::printf("\n");
        CHECK(a.size() == 3 && b.size() == 3 && b[1] > a[1] * 2, "In B notches");
    }

    // 2. sweep range
    std::printf("-- sweep of the middle notch over a cycle (0.5 Hz sine)\n");
    for (double d : { 1.0, 3.0, 8.0, 10.0 })
    {
        auto e = make(); Settings s; s.rate1 = 1.0 + 9.0 * std::log(0.5 / 0.1) / std::log(180.0); s.depthA = d;
        const Out o = render(*e, s, noise(0.1, 6.0));
        float lo = 1e9f, hi = 0; for (size_t i = 400; i < o.ha.size(); ++i) { lo = std::min(lo, o.ha[i]); hi = std::max(hi, o.ha[i]); }
        std::printf("   Depth %2.0f: %.0f .. %.0f Hz (%.2f octaves; outer notches x0.27 and x3.7)\n", d, (double)lo, (double)hi, std::log2(hi / lo));
        CHECK(std::fabs(std::log2(hi / lo) - depthOct(d)) < 0.25, "depth %.0f", d);
    }

    // 3. the lamp: sine against square
    std::printf("-- 10 to 90 %% times of the sweep at 2 Hz (rise / fall, ms)\n");
    for (float lag : { 0.0f, 0.65f, 1.0f })
    {
        std::printf("   Lamp Speed %3.0f %%:", (double)lag * 100);
        double t[2][2];
        for (int sq = 0; sq < 2; ++sq)
        {
            auto e = make(); Settings s; s.rate1 = 1.0 + 9.0 * std::log(2.0 / 0.1) / std::log(180.0); s.square1 = sq; s.lag = lag;
            const Out o = render(*e, s, noise(0.1, 4.0), noise(0.1, 4.0), [](Settings&, double) {}, 16);
            std::vector<double> c; for (float h : o.ha) c.push_back(std::log2(h));
            const size_t a = 3000 * 1, b = c.size(); double lo = 1e9, hi = -1e9; for (size_t i = a; i < b; ++i) { lo = std::min(lo, c[i]); hi = std::max(hi, c[i]); }
            auto first = [&](size_t from, double frac, bool up) { const double v = lo + frac * (hi - lo); for (size_t i = from; i < b; ++i) if (up ? c[i] >= v : c[i] <= v) return i; return b; };
            const size_t trough = first(a, 0.02, false), r0 = first(trough, 0.1, true), r1 = first(r0, 0.9, true), top = first(r1, 0.95, true), f0 = first(top, 0.9, false), f1 = first(f0, 0.1, false);
            t[sq][0] = (double)(r1 - r0) * 16000.0 / FS; t[sq][1] = (double)(f1 - f0) * 16000.0 / FS;
            std::printf("  %s %.0f / %.0f", sq ? "square" : "sine", t[sq][0], t[sq][1]);
        }
        std::printf("\n");
        CHECK(t[1][0] < 0.5 * t[0][0] && t[1][1] > t[1][0], "square is not sharper / dark is not slower");
    }

    // 4. feedback: peaks, and a minute of it
    std::printf("-- feedback: tallest peak over the flat dry level (pedal at noon)\n");
    double pk[3];
    int k = 0;
    for (float fb : { 0.0f, 0.5f, 1.0f })
    {
        Settings s = still(0.5f); s.fbA = fb; s.mix = 1.0f;
        const auto r = response(s, 0);
        double m = -100; for (auto& p : r) m = std::max(m, p.second);
        pk[k++] = m;
        std::printf("   Feedback %4.1f: %+.1f dB, peaks at", (double)fb * 10, m); for (double f : extrema(r, false, 4.0)) std::printf(" %.0f", f); std::printf(" Hz\n");
    }
    CHECK(pk[1] > pk[0] + 2 && pk[2] > pk[1] + 6 && pk[2] < 18, "feedback law");
    for (int mode = 0; mode < 3; ++mode)
    {
        auto e = make(); Settings s; s.fbA = s.fbB = 1; s.bInput = mode; s.depthA = s.depthB = 10;
        const Out o = render(*e, s, noise(0.5, 60.0));
        bool fin = true; for (float v : o.l) fin = fin && std::isfinite(v);
        std::printf("   60 s of loud noise, feedback full, mode %d: peak %.2f, last second %.1f dB\n", mode, peak(o.l), db(rms(o.l, 59, 60)));
        CHECK(fin && peak(o.l) < 1.41 && peak(o.r) < 1.41, "runaway");
    }
    {
        auto e = make(); Settings s; s.bend = true; s.wind = 1; s.fbA = 1;
        Buf x = noise(0.3, 30.0); for (size_t i = (size_t)FS; i < x.size(); ++i) x[i] = 0;
        const Out o = render(*e, s, x);
        std::printf("   Bent overwound, 29 s after the input stopped: peak %.2f, %.1f dB\n", peak(o.l), db(rms(o.l, 29, 30)));
        CHECK(peak(o.l) < 1.41 && rms(o.l, 29, 30) > 0.01, "overwind does not sing");
    }

    // 5. rates
    std::printf("-- rate accuracy (knob -> measured Hz):");
    for (double knob : { 1.0, 3.0, 5.5, 8.0, 10.0 })
    {
        auto e = make(); Settings s; s.rate1 = knob; s.lag = 1.0f;
        const double want = rateHz(knob), sec = std::max(4.0, 6.0 / want);
        const Out o = render(*e, s, Buf((size_t)(sec * FS), 0.0f), Buf((size_t)(sec * FS), 0.0f), [](Settings&, double) {}, 16);
        std::vector<double> at; const double mid = std::log2(kCentreHz);
        for (size_t i = 100; i < o.ha.size(); ++i) if (std::log2(o.ha[i - 1]) < mid && std::log2(o.ha[i]) >= mid) at.push_back((double)i * 16 / FS);
        const double got = at.size() > 1 ? (double)(at.size() - 1) / (at.back() - at.front()) : 0;
        std::printf(" %.0f->%.3f", knob, got);
        CHECK(std::fabs(got / want - 1.0) < 0.01, "rate %.3f, wanted %.3f", got, want);
    }
    std::printf("\n");
    {   // tempo lock against the song position
        auto e = make(); Settings s; s.sync1 = true; s.div1 = 1.0; s.playing = true; s.bpm = 120; s.lag = 1.0f;
        const Out o = render(*e, s, Buf((size_t)(30 * FS), 0.0f), Buf((size_t)(30 * FS), 0.0f), [](Settings& q, double t) { q.ppq = t * 2.0; }, 128);
        // troughs sit on the beat
        double worst = 0;
        for (size_t i = 200; i + 1 < o.ha.size(); ++i)
            if (o.ha[i] < o.ha[i - 1] && o.ha[i] <= o.ha[i + 1]) { const double beats = (double)(i + 1) * 128 / FS * 2.0; worst = std::max(worst, std::fabs(beats - std::round(beats)) / 2.0); }
        std::printf("-- synced 1/4 at 120 BPM for 30 s: troughs within %.1f ms of the beat\n", worst * 1000);
        CHECK(worst < 0.008, "sync");
    }

    // the B Input switch must not jump in level
    {
        double lo = 100, hi = -100;
        std::printf("-- level against the input, noise, Init settings:");
        const Buf x = noise(0.2, 8.0);
        for (int rev = 0; rev < 2; ++rev)
            for (int mode = 0; mode < 3; ++mode)
            {
                auto e = make(); Settings s; s.bInput = mode; s.rev = rev; s.fbA = 0.43f; s.fbB = 0.5f;
                const Out o = render(*e, s, x);
                const double v = db(std::sqrt(0.5 * (rms(o.l, 1) * rms(o.l, 1) + rms(o.r, 1) * rms(o.r, 1))) / rms(x, 1));
                lo = std::min(lo, v); hi = std::max(hi, v);
                std::printf("  mode %d %s %+.1f", mode, rev ? "REV" : "NORM", v);
            }
        std::printf("\n");
        CHECK(hi - lo <= 1.5, "modes differ by %.1f dB", hi - lo);
    }

    // 6. A against B
    for (int rev = 0; rev < 2; ++rev)
    {
        auto e = make(); Settings s; s.sweepB = 0; s.rev = rev; s.rate1 = 4;
        const Out o = render(*e, s, noise(0.2, 8.0));
        double sa = 0, sb = 0, n = 0; for (size_t i = 300; i < o.ha.size(); ++i) { sa += std::log2(o.ha[i]); sb += std::log2(o.hb[i]); ++n; }
        double c = 0, va = 0, vb = 0; for (size_t i = 300; i < o.ha.size(); ++i) { const double a = std::log2(o.ha[i]) - sa / n, b = std::log2(o.hb[i]) - sb / n; c += a * b; va += a * a; vb += b * b; }
        const double corr = c / std::sqrt(va * vb);
        std::printf("-- B on Gen 1, %s: correlation of the two sweeps %+.2f\n", rev ? "REV " : "NORM", corr);
        CHECK(rev ? corr < -0.9 : corr > 0.95, "sweep sync");
    }

    // 7. mono sum
    std::printf("-- mono sum against the two sides (noise, 8 s)\n");
    for (int mode = 0; mode < 3; ++mode) for (int rev = 0; rev < 2; ++rev)
    {
        auto e = make(); Settings s; s.bInput = mode; s.rev = rev; s.sweepB = 0;
        const Buf x = noise(0.2, 8.0);
        const Out o = render(*e, s, x);
        Buf m(o.l.size()); for (size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (o.l[i] + o.r[i]);
        const double loss = db(rms(m)) - 0.5 * (db(rms(o.l)) + db(rms(o.r)));
        std::printf("   mode %d %s: %+.1f dB (level against the input %+.1f)\n", mode, rev ? "REV " : "NORM", loss, db(rms(o.l) / rms(x)));
        CHECK(loss > -3.5, "mono loss");
    }

    // 8. clicks: every switch thrown under a steady tone. The largest second difference against the same tone at rest
    {
        const Buf x = sine(330, 0.3, 3.0);
        auto worst = [&](const Out& o) { double w = 0; for (size_t i = 4800; i < o.l.size(); ++i) w = std::max({ w, std::fabs((double)o.l[i] - 2.0 * o.l[i - 1] + o.l[i - 2]), std::fabs((double)o.r[i] - 2.0 * o.r[i - 1] + o.r[i - 2]) }); return w; };
        auto e0 = make(); Settings s; const double rest = worst(render(*e0, s, x));
        double all = 0; const char* who = "";
        auto throwIt = [&](const char* name, auto flip) {
            auto e = make(); Settings q;
            const Out o = render(*e, q, x, x, [&](Settings& z, double t) { flip(z, ((int)(t / 0.23)) & 1); });
            const double w = worst(o);
            if (w > all) { all = w; who = name; }
            CHECK(w < 0.02, "%s clicks: %.4f", name, w);
        };
        throwIt("shape", [](Settings& z, int on) { z.square1 = z.square2 = on; });
        throwIt("rate control", [](Settings& z, int on) { z.ratePed = on; });
        throwIt("sweep A", [](Settings& z, int on) { z.sweepA = on; });
        throwIt("sweep B", [](Settings& z, int on) { z.sweepB = on ? 2 : 0; });
        throwIt("B input", [](Settings& z, int on) { z.bInput = on ? 1 : 0; });
        throwIt("B input 2", [](Settings& z, int on) { z.bInput = on ? 2 : 1; });
        throwIt("sweep sync", [](Settings& z, int on) { z.rev = on; });
        throwIt("stomp A", [](Settings& z, int on) { z.onA = !on; });
        throwIt("stomp B", [](Settings& z, int on) { z.onB = !on; });
        throwIt("power", [](Settings& z, int on) { z.engage = !on; });
        throwIt("lock", [](Settings& z, int on) { z.lock = on ? 2.0 : 0.0; });
        throwIt("bend", [](Settings& z, int on) { z.bend = on; z.wire = 1; z.stuck = 0.5f; });
        std::printf("-- switches under a 330 Hz tone: worst second difference %.4f (%s), the tone alone at rest %.4f\n", all, who, rest);
    }

    // 9. distortion, noise, bypass, bend off
    for (float drive : { 0.0f, 0.5f, 1.0f })
    {
        Settings s = still(0.5f); s.drive = drive; s.fbA = 0.4f;
        auto e = make(); const Buf x = sine(1000, 0.25, 1.5); const Out o = render(*e, s, x);
        double total = 0, f[2] = {}; const size_t i0 = 24000, n = 48000;
        for (size_t i = i0; i < i0 + n; ++i) { total += (double)o.l[i] * o.l[i]; f[0] += o.l[i] * std::sin(PI2 * 1000 * (double)i / FS); f[1] += o.l[i] * std::cos(PI2 * 1000 * (double)i / FS); }
        const double fund = 2.0 * (f[0] * f[0] + f[1] * f[1]) / ((double)n * (double)n), thd = std::sqrt(std::max(0.0, total / (double)n - fund) / fund);
        std::printf("-- THD, 1 kHz at -12 dBFS, Drive %3.0f %%: %.3f %%\n", (double)drive * 100, thd * 100);
        if (drive == 0) CHECK(thd < 0.001, "thd");
    }
    {
        auto e = make(); Settings s; s.fbA = s.fbB = 0.6f; const Out o = render(*e, s, Buf((size_t)(3 * FS), 0.0f));
        std::printf("-- idle: peak %.2e with silence in\n", peak(o.l)); CHECK(peak(o.l) == 0.0, "noise");
        auto e2 = make(); Settings q; q.engage = false; const Buf x = noise(1.2, 1.0); const Out b = render(*e2, q, x);
        CHECK(std::memcmp(b.l.data(), x.data(), x.size() * 4) == 0 && std::memcmp(b.r.data(), x.data(), x.size() * 4) == 0, "bypass is not the input");
        auto e3 = make(), e4 = make(); Settings st; Settings bt = st; bt.bleed = bt.stuck = bt.flicker = bt.ripple = bt.sag = bt.wind = 1; bt.wire = 0;
        const Buf y = noise(0.4, 2.0); const Out p = render(*e3, st, y), r = render(*e4, bt, y);
        CHECK(std::memcmp(p.l.data(), r.l.data(), y.size() * 4) == 0, "Bend off changes the sound");
        std::printf("-- Power off = input bit for bit; Bend off with every bend up = stock bit for bit\n");
    }
    {   // fuzz
        std::mt19937 g(9); std::uniform_real_distribution<float> u(0, 1);
        auto e = make(); Settings s; Buf x = noise(1.0, 30.0);
        x[5000] = std::nanf(""); x[9000] = INFINITY;
        const Out o = render(*e, s, x, x, [&](Settings& z, double) {
            if (u(g) > 0.1f) return;
            z.rate1 = 1 + 9 * u(g); z.rate2 = 1 + 9 * u(g); z.ratePed = u(g) > .7f; z.square1 = u(g) > .5f; z.depthA = 1 + 9 * u(g); z.depthB = 1 + 9 * u(g); z.fbA = u(g); z.fbB = u(g);
            z.sweepA = (int)(u(g) * 1.99f); z.sweepB = (int)(u(g) * 2.99f); z.bInput = (int)(u(g) * 2.99f); z.rev = u(g) > .5f; z.pedal = u(g); z.center = u(g); z.drive = u(g); z.lag = u(g); z.tone = 2 * u(g) - 1; z.mix = u(g); z.width = u(g); z.env = u(g);
            z.bend = u(g) > .6f; z.bleed = u(g); z.stuck = u(g); z.flicker = u(g); z.ripple = u(g); z.sag = u(g); z.wind = u(g); z.wire = (int)(u(g) * 2.99f);
        }, 37);
        bool fin = true; for (size_t i = 10000; i < o.l.size(); ++i) fin = fin && std::isfinite(o.l[i]) && std::isfinite(o.r[i]);
        std::printf("-- 30 s of random settings with a NaN and an infinity in: finite %d, peak %.2f\n", (int)fin, peak(o.l));
        CHECK(fin, "fuzz");
    }

    // 10. CPU
    {
        auto e = make(); Settings s; s.bInput = 1; s.drive = 0.5f; s.bend = true; s.wire = 1; s.stuck = 1; s.flicker = 1; s.ripple = 1; s.bleed = 1; s.sag = 1;
        const Buf x = noise(0.3, 20.0);
        const auto t0 = std::chrono::steady_clock::now(); const Out o = render(*e, s, x); const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("-- CPU, everything on (series, drive, bends): %.2f %% of one PC core\n", sec / 20.0 * 100);
        CHECK(sec / 20.0 < 0.03, "cpu");
    }

    // aliasing: the sweep held still, at the pedal position that is worst for each case
    std::printf("-- aliasing, -6 dBFS sine, worst of 41 held sweep positions, everything that is not a harmonic:\n"
                "   dB under the input tone (the check) | dB under the output's own fundamental (info)\n");
    for (double f : { 2000.0, 5000.0 })
        for (float drv : { 0.0f, 0.5f, 1.0f })
        {
            const Buf x = sine(f, 0.501, 1.0);
            const double ref = toneAt(x, f);
            double w[2] = { 999, 999 }, own[2] = { 999, 999 };
            for (int fb = 0; fb < 2; ++fb)
                for (int pk_ = 0; pk_ <= 40; ++pk_)
                {
                    auto e = make(); Settings z = still((float)pk_ / 40.0f); z.fbA = z.fbB = (float)fb; z.drive = drv;
                    const Out o = render(*e, z, x);
                    double rest = 0; const double fund = toneAt(o.l, f, &rest);
                    w[fb] = std::min(w[fb], 10.0 * std::log10(ref / (rest + 1e-30)));
                    own[fb] = std::min(own[fb], 10.0 * std::log10(fund / (rest + 1e-30)));
                }
            std::printf("   %4.0f Hz, Drive %3.0f %%: feedback 0 %5.1f | %5.1f dB, feedback 10 %5.1f | %5.1f dB\n", f, (double)drv * 100, w[0], own[0], w[1], own[1]);
            CHECK(w[0] >= 55.0 && w[1] >= 55.0, "aliasing at %.0f Hz drive %.2f", f, (double)drv);
        }
    std::printf(fails ? "dsp_test: %d FAILURES\n" : "dsp_test: all passed\n", fails);
    return fails ? 1 : 0;
}
