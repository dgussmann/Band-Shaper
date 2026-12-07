// Band Shaper self-test: measures the engine against what each control promises.
#include "BandEngine.h"
#include <cmath>
#include <cstdio>
#include <vector>
#include <array>
#include <algorithm>

using namespace bs;
static int failures = 0;
static void check (bool ok, const char* name, double v, const char* unit = "")
{
    std::printf ("%s  %-58s %10.3f %s\n", ok ? "PASS" : "FAIL", name, v, unit);
    if (! ok) ++failures;
}

constexpr double R = 48000.0, PI = 3.14159265358979;
using Bands = std::array<BandParams, kMaxBands>;

struct Rig
{
    Engine e; Bands b {}; GlobalParams g {};
    Rig (int phase = DynamicPhase) { g.phase = phase; e.setParams (b, g); e.prepare (R, 512); e.setParams (b, g); }
    void apply() { e.setParams (b, g); e.designPendingFirs(); }
    // run stereo signal, returns output
    void run (std::vector<float>& L, std::vector<float>& Rr, std::vector<float>* scL = nullptr)
    {
        const int n = (int) L.size();
        for (int i = 0; i < n; i += 512)
        {
            const int k = std::min (512, n - i);
            float* io[2] { L.data() + i, Rr.data() + i };
            if (scL) { const float* s[2] { scL->data() + i, scL->data() + i }; e.process (io, 2, s, 2, k); }
            else e.process (io, 2, nullptr, 0, k);
            e.designPendingFirs();
        }
    }
};

static std::vector<float> sine (double f, double amp, int n)
{
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i) v[(size_t) i] = (float) (amp * std::sin (2 * PI * f * i / R));
    return v;
}
static double rmsDb (const std::vector<float>& v, int from, int to)
{
    double s = 0; for (int i = from; i < to; ++i) s += (double) v[(size_t) i] * v[(size_t) i];
    return 10 * std::log10 (s / (to - from) + 1e-30);
}
static std::vector<float> noise (int n, unsigned seed = 1)
{
    std::vector<float> v ((size_t) n); unsigned s = seed;
    for (auto& x : v) { s = s * 1664525u + 1013904223u; x = ((s >> 8) / 8388608.0f - 1.0f) * 0.5f; }
    return v;
}
// tone level change (dB) through a rig at steady state
static double toneGain (Rig& r, double f, double amp)
{
    const int n = (int) R * 2;
    auto L = sine (f, amp, n), Rr = L, ref = L;
    r.run (L, Rr);
    const int lat = r.e.latencySamples();
    return rmsDb (L, n / 2 + lat, n) - rmsDb (ref, n / 2, n - lat);
}

int main()
{
    std::printf ("Band Shaper self-test\n\n");

    { // 1 all bands off = bit-exact pass-through
        Rig r; auto L = noise (48000), Rr = noise (48000, 7), l0 = L, r0 = Rr; r.run (L, Rr);
        double err = 0; for (size_t i = 0; i < L.size(); ++i) err = std::max (err, (double) std::fabs (L[i] - l0[i]) + std::fabs (Rr[i] - r0[i]));
        check (err == 0.0, "Dynamic: no bands = bit-exact pass-through (max err)", err);
    }
    { // 2 band on but idle (below threshold, 0 dB gain) = bit-exact
        Rig r; r.b[0].on = true; r.b[0].threshold = 0; r.b[0].knee = 0; r.apply();
        auto L = noise (48000), Rr = L, l0 = L; for (auto& x : L) x *= 0.1f; for (auto& x : l0) x *= 0.1f; Rr = L;
        r.run (L, Rr);
        double err = 0; for (size_t i = 24000; i < L.size(); ++i) err = std::max (err, (double) std::fabs (L[i] - l0[i]));
        check (err < 1e-6, "Dynamic: idle band leaves audio untouched (max err)", err);
    }
    { // 3 downward compression amount
        Rig r; auto& b = r.b[0]; b.on = true; b.freq = 1000; b.width = 1; b.threshold = -30; b.ratio = 4; b.knee = 0; b.range = 30; r.apply();
        const double gIn = toneGain (r, 1000, 0.5);   // peak -6 dBFS -> 24 dB over -> -18 dB
        check (std::fabs (gIn - (-18.0)) < 1.5, "Down comp 4:1, 24 dB over threshold -> -18 dB", gIn, "dB");
        Rig r2; r2.b = r.b; r2.apply();
        const double gOut = toneGain (r2, 8000, 0.5);
        check (std::fabs (gOut) < 1.0, "  ...a tone 3 octaves away is left alone", gOut, "dB");
    }
    { // 4 range limits
        Rig r; auto& b = r.b[0]; b.on = true; b.freq = 1000; b.threshold = -40; b.ratio = 100; b.knee = 0; b.range = 6; r.apply();
        const double gIn = toneGain (r, 1000, 0.5);
        check (std::fabs (gIn + 6.0) < 0.7, "Range 6 dB caps the gain reduction", gIn, "dB");
    }
    { // 5 upward compression lifts quiet in-band signal
        Rig r; auto& b = r.b[0]; b.on = true; b.freq = 1000; b.dir = Up; b.threshold = -20; b.ratio = 2; b.knee = 0; b.range = 12; r.apply();
        const double gIn = toneGain (r, 1000, 0.01);   // -40 dBFS peak -> 20 under -> +10 dB
        check (std::fabs (gIn - 10.0) < 1.5, "Up comp 2:1, 20 dB under threshold -> +10 dB", gIn, "dB");
    }
    { // 6 downward expansion (gate) cuts quiet signal
        Rig r; auto& b = r.b[0]; b.on = true; b.freq = 1000; b.mode = Expand; b.threshold = -30; b.ratio = 2; b.knee = 0; b.range = 20; r.apply();
        const double gIn = toneGain (r, 1000, 0.01);   // 10 under -> -10 dB
        check (std::fabs (gIn + 10.0) < 1.5, "Down expand 1:2, 10 dB under threshold -> -10 dB", gIn, "dB");
        Rig r2; r2.b = r.b; r2.apply();
        const double loud = toneGain (r2, 1000, 0.5);
        check (std::fabs (loud) < 0.5, "  ...loud signal above threshold passes unchanged", loud, "dB");
    }
    { // 7 upward expansion boosts loud signal
        Rig r; auto& b = r.b[0]; b.on = true; b.freq = 1000; b.mode = Expand; b.dir = Up; b.threshold = -20; b.ratio = 1.5f; b.knee = 0; b.range = 6; r.apply();
        const double gIn = toneGain (r, 1000, 0.5);    // 14 over * 0.5 = 7 -> capped 6
        check (std::fabs (gIn - 6.0) < 1.0, "Up expand boosts loud signal (capped by 6 dB range)", gIn, "dB");
    }
    { // 8 static band gain acts like an EQ
        Rig r; auto& b = r.b[0]; b.on = true; b.freq = 2000; b.threshold = 0; b.gain = 6; r.apply();
        const double gIn = toneGain (r, 2000, 0.1);
        check (std::fabs (gIn - 6.0) < 0.3, "Band gain +6 dB at its centre frequency", gIn, "dB");
    }
    { // 9 linear phase: idle = pure delay, latency reported correctly
        Rig r (LinearPhase); r.b[0].on = true; r.b[0].threshold = 0; r.apply();
        auto L = noise (48000), Rr = L, l0 = L; r.run (L, Rr);
        const int lat = r.e.latencySamples();
        double err = 0; for (int i = lat; i < 48000; ++i) err = std::max (err, (double) std::fabs (L[(size_t) i] - l0[(size_t) (i - lat)]));
        check (err < 1e-6, "Linear phase: idle = exact delay of reported latency", err);
        std::printf ("      (latency %d samples = %.1f ms)\n", lat, lat * 1000.0 / R);
    }
    { // 10 linear phase impulse response is symmetric (no phase distortion)
        Rig r (LinearPhase); auto& b = r.b[0]; b.on = true; b.freq = 300; b.width = 1; b.threshold = 0; b.gain = 9; r.apply();
        auto L = std::vector<float> (48000, 0.0f); L[1000] = 1; auto Rr = L; r.run (L, Rr);
        const int c = 1000 + r.e.latencySamples();
        double asym = 0, peak = 0;
        for (int k = 1; k < 4000; ++k) { asym = std::max (asym, (double) std::fabs (L[(size_t) (c + k)] - L[(size_t) (c - k)])); peak = std::max (peak, (double) std::fabs (L[(size_t) (c + k)])); }
        check (asym < 1e-4 && peak > 1e-3, "Linear phase: impulse response symmetric (max asym)", asym);
        const double gIn = toneGain (r, 300, 0.1);
        Rig r2 (LinearPhase); r2.b = r.b; r2.apply();
        check (std::fabs (toneGain (r2, 300, 0.1) - 9.0) < 0.4, "Linear phase: +9 dB band gain at centre", gIn, "dB");
    }
    { // 11 dynamic phase is zero latency with no pre-ringing
        Rig r; auto& b = r.b[0]; b.on = true; b.freq = 300; b.threshold = 0; b.gain = 9; r.apply();
        auto L = std::vector<float> (24000, 0.0f); L[1000] = 1; auto Rr = L; r.run (L, Rr);
        double pre = 0; for (int i = 0; i < 1000; ++i) pre = std::max (pre, (double) std::fabs (L[(size_t) i]));
        check (r.e.latencySamples() == 0 && pre == 0.0 && L[1000] != 0, "Dynamic phase: zero latency, no pre-ringing", pre);
    }
    { // 12 mid-only band leaves side untouched
        Rig r; auto& b = r.b[0]; b.on = true; b.freq = 1000; b.threshold = -40; b.ratio = 10; b.range = 20; b.stereo = Mid; r.apply();
        const int n = 96000; auto m = sine (1000, 0.3, n), s = sine (1000, 0.3, n);
        std::vector<float> L (n), Rr (n), sideIn (n);
        for (int i = 0; i < n; ++i) { const float sv = 0.5f * s[(size_t) i]; L[(size_t) i] = m[(size_t) i] + sv; Rr[(size_t) i] = m[(size_t) i] - sv; sideIn[(size_t) i] = sv; }
        r.run (L, Rr);
        std::vector<float> sideOut (n), midOut (n);
        for (int i = 0; i < n; ++i) { sideOut[(size_t) i] = 0.5f * (L[(size_t) i] - Rr[(size_t) i]); midOut[(size_t) i] = 0.5f * (L[(size_t) i] + Rr[(size_t) i]); }
        const double ds = rmsDb (sideOut, n / 2, n) - rmsDb (sideIn, n / 2, n);
        const double dm = rmsDb (midOut, n / 2, n) - rmsDb (m, n / 2, n);
        check (std::fabs (ds) < 0.05 && dm < -10, "Mid band compresses mid, side unchanged (side change)", ds, "dB");
    }
    { // 13 external sidechain: kick in sidechain ducks bass band
        Rig r; auto& b = r.b[0]; b.on = true; b.freq = 120; b.shape = LowShelf; b.threshold = -30; b.ratio = 8; b.range = 15; b.extSidechain = true; r.apply();
        const int n = 96000; auto L = sine (40, 0.3, n), Rr = L, ref = L; auto sc = sine (60, 0.5, n);
        r.run (L, Rr, &sc);
        const double d = rmsDb (L, n / 2, n) - rmsDb (ref, n / 2, n);
        Rig r2; r2.b = r.b; r2.apply(); auto L2 = sine (40, 0.3, n), R2 = L2; auto silent = std::vector<float> (n, 0.0f);
        r2.run (L2, R2, &silent);
        const double d2 = rmsDb (L2, n / 2, n) - rmsDb (ref, n / 2, n);
        check (d < -8 && std::fabs (d2) < 0.3, "External sidechain ducks band; silent sidechain = no change", d, "dB");
    }
    { // 13b processed audio matches the drawn curve (shelves and bells, both modes)
        double worst = 0;
        for (int ph = 0; ph < 2; ++ph)
            for (int shape = 0; shape < 3; ++shape)
                for (double gdb : { -12.0, 9.0 })
                    for (double f : { 50.0, 200.0, 700.0, 3000.0 })
                    {
                        Rig r (ph); auto& b = r.b[0]; b.on = true; b.shape = shape; b.freq = 400; b.width = 1.5f; b.threshold = 0; b.gain = (float) gdb; r.apply();
                        const double meas = toneGain (r, f, 0.05);
                        const double want = 20 * std::log10 (std::abs (bandResponse (ph, shape, 400, 1.5, R, f, gdb)));
                        worst = std::max (worst, std::fabs (meas - want));
                    }
        check (worst < 0.3, "Audio matches the drawn band curve (worst error)", worst, "dB");
    }
    { // 14 lookahead latency + mix 0 = dry
        Rig r; r.g.lookaheadMs = 5; r.b[0].on = true; r.b[0].threshold = -60; r.b[0].ratio = 100; r.g.mix = 0; r.apply();
        auto L = noise (48000), Rr = L, l0 = L; r.run (L, Rr);
        const int lat = r.e.latencySamples();
        double err = 0; for (int i = 24000; i < 48000; ++i) err = std::max (err, (double) std::fabs (L[(size_t) i] - l0[(size_t) (i - lat)]));
        check (lat == 240 && err < 1e-6, "Lookahead 5 ms = 240 samples latency; mix 0% = dry", err);
    }
    { // 15 stability under extreme settings & sweeps
        for (int ph = 0; ph < 2; ++ph)
        {
            Rig r (ph); bool ok = true;
            for (int k = 0; k < kMaxBands; ++k) { auto& b = r.b[(size_t) k]; b.on = true; b.freq = 25.0f * std::pow (2.0f, (float) k * 1.9f); b.width = 0.1f; b.ratio = 100; b.threshold = -60; b.range = 30; b.gain = (k % 2) ? 30.f : -30.f; b.attackMs = 0.05f; b.releaseMs = 5; b.dir = k % 2; b.mode = (k / 2) % 2; b.shape = k % 3; b.stereo = k % 5; }
            r.g.mix = 200; r.apply();
            for (int blk = 0; blk < 200 && ok; ++blk)
            {
                for (int k = 0; k < kMaxBands; ++k) r.b[(size_t) k].freq = 20.0f * std::pow (1000.0f, (float) ((blk * 7 + k * 13) % 100) / 100.0f);
                r.apply();
                auto L = noise (512, (unsigned) blk + 3), Rr = noise (512, (unsigned) blk + 99);
                for (auto& x : L) x *= 4; r.run (L, Rr);
                for (size_t i = 0; i < L.size(); ++i) if (! std::isfinite (L[i]) || std::fabs (L[i]) > 1.0e5f) ok = false;
            }
            check (ok, ph ? "Stable with extreme settings + sweeps (linear)" : "Stable with extreme settings + sweeps (dynamic)", 0);
        }
    }

    std::printf ("\n%s (%d failure%s)\n", failures ? "TESTS FAILED" : "ALL TESTS PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
