// Band Shaper - multiband compressor / expander engine (no JUCE dependency, so it can be self-tested).
//
// Topology: every band adds  (g - 1) * part(x)  to the dry signal, where part() is the band's
// bell / low-shelf / high-shelf "slice" of the spectrum and g is the band's current gain.
// When a band's gain is 0 dB its contribution is exactly zero, so the plug-in is a perfect
// pass-through and only changes phase where (and while) a band is actually working.
//
//   Dynamic Phase  - parts are zero-latency IIR (TPT state-variable) filters.
//   Linear Phase   - parts are linear-phase FIRs run through a partitioned FFT convolver.
#pragma once
#include <array>
#include <atomic>
#include <complex>
#include <vector>
#include <cstdint>

namespace bs
{
constexpr int kMaxBands = 6;
constexpr float kMaxLookaheadMs = 20.0f;

enum Shape  { Bell = 0, LowShelf = 1, HighShelf = 2 };
enum Mode   { Compress = 0, Expand = 1 };
enum Dir    { Down = 0, Up = 1 };
enum Stereo { Both = 0, Mid = 1, Side = 2, Left = 3, Right = 4 };
enum Phase  { DynamicPhase = 0, LinearPhase = 1 };

struct BandParams
{
    bool  on = false, solo = false;
    int   shape = Bell;
    float freq = 1000.0f, width = 1.0f;          // width in octaves (bell)
    float threshold = -24.0f, ratio = 4.0f;      // ratio 1..100 (100 = infinity)
    float range = 12.0f, knee = 6.0f;            // dB
    float attackMs = 10.0f, releaseMs = 150.0f;
    float gain = 0.0f;                           // static band gain, dB
    int   mode = Compress, dir = Down, stereo = Both;
    float link = 100.0f;                         // % stereo link
    bool  extSidechain = false, scFree = false;
    float scFreq = 1000.0f, scWidth = 1.0f;
};

struct GlobalParams
{
    int   phase = DynamicPhase;
    float lookaheadMs = 0.0f;
    float mix = 100.0f;                           // 0..200 %
    float outputDb = 0.0f;
};

// Static gain curve: returns the dynamic gain change in dB for a detector level in dB.
float gainComputer (const BandParams&, float levelDb);

// Complex response of a band's "part" filter (what gets scaled by g - 1).
std::complex<double> partResponse (int shape, double f0, double widthOct, double rate, double f);
double widthToQ (double oct);

// Full response of one band at a static gain (dB) as heard in the given phase mode.
// Dynamic: bell = peaking EQ, shelves = minimum-phase shelf  x + (g-1)LP + (sqrt g - 1)kBP.
// Linear:  x + (g-1)|part|  (zero phase).
std::complex<double> bandResponse (int phase, int shape, double f0, double widthOct, double rate, double f, double gainDb);

class Engine
{
public:
    Engine() { for (auto& v : grDb) v.store (0.0f); for (auto& v : levelDb) v.store (-120.0f); }
    void prepare (double sampleRate, int maxBlock);
    void reset();
    void setParams (const std::array<BandParams, kMaxBands>&, const GlobalParams&);

    // io: nCh (1 or 2) channels, processed in place. sc: optional external sidechain (may be null).
    void process (float* const* io, int nCh, const float* const* sc, int scCh, int n);

    int latencySamples() const noexcept;
    int latencyFor (int phase, float lookaheadMs) const noexcept;

    // Call regularly from a non-audio thread: (re)designs linear-phase FIRs for moved bands.
    void designPendingFirs();

    // Meters (written by the audio thread)
    std::array<std::atomic<float>, kMaxBands> grDb {};      // current dynamic gain change
    std::array<std::atomic<float>, kMaxBands> levelDb {};   // detector level

    // Exposed for tests
    int firLength() const noexcept { return firLen; }
    int convBlock() const noexcept { return B; }

private:
    struct Svf
    {
        double a1[2] {}, a2[2] {}, a3[2] {}, k = 1.4142;
        double ic1[2] {}, ic2[2] {};
        void set (double f, double q, double rate) { setCh (0, f, q, rate); setCh (1, f, q, rate); }
        void setCh (int c, double f, double q, double rate);
        void resetState() { ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0; }
        struct Out { float main, aux; };   // band part, and k*BP (used by shelves)
        inline Out tick (int c, float x, int shape)
        {
            const double v3 = x - ic2[c];
            const double v1 = a1[c] * ic1[c] + a2[c] * v3;
            const double v2 = ic2[c] + a2[c] * ic1[c] + a3[c] * v3;
            ic1[c] = 2 * v1 - ic1[c]; ic2[c] = 2 * v2 - ic2[c];
            const float bpk = (float) (k * v1);
            if (shape == LowShelf)  return { (float) v2, bpk };
            if (shape == HighShelf) return { (float) (x - k * v1 - v2), bpk };
            return { bpk, 0.0f };
        }
    };

    using cpx = std::complex<float>;

    struct Fir   // partitioned spectrum of one band's linear-phase FIR
    {
        std::vector<std::vector<cpx>> parts; // P partitions x (B+1) bins
    };

    struct Band
    {
        BandParams p, target;
        Svf main, det;
        double fSm = 1000, wSm = 1, scfSm = 1000, scwSm = 1;
        float env[2] {}, amount = 0, gainSm = 0, lastG[2] { 1, 1 };
        bool  first = true;
        int   lastStereo = -1, lastShape = -1;
        // linear phase
        Fir fir[2];
        std::atomic<int> active { 0 };
        std::atomic<bool> pending { false };
        std::atomic<bool> hasFir { false };
        int designedShape = -1; float designedF = -1, designedW = -1;
        std::atomic<int> wantShape { 0 }; std::atomic<float> wantF { 1000 }, wantW { 1 };
    };

    void designFir (Band&, int slot);
    void processCore (float* const* io, int nCh, const float* const* sc, int scCh, int n);
    void convolveBlock();     // linear phase: fill partBuf from the delayed input block
    void updateFilters (Band&, int nSamples);
    void setShelfCutoff (Band&, int c, float g);

    double rate = 48000;
    int maxBlock = 512;
    std::array<Band, kMaxBands> bands;
    GlobalParams g, gTarget;
    int lookahead = 0, phase = DynamicPhase;
    float mixSm = 1, outSm = 1;

    // delay lines (input L/R and sidechain L/R)
    std::vector<float> dl[2], dsc[2];
    int dlMask = 0, wp = 0;
    inline float rd (const std::vector<float>& d, int pos) const { return d[(size_t) (pos & dlMask)]; }

    // linear phase convolver
    int B = 256, firLen = 8192, P = 32, M = 512;
    std::vector<cpx> tw;            // twiddles for size M
    std::vector<int> bitrev;
    std::vector<std::vector<cpx>> fdl[4];  // per source (L,R,M,S): P spectra of M bins (only B+1 used)
    int fdlPos = 0;
    std::vector<float> convIn[4];   // last M samples per source
    std::vector<float> partBuf[kMaxBands][2];
    std::vector<float> fifoIn[2], fifoOut[2], fifoSc[2];
    std::vector<cpx> scratch;
    int fifoPos = 0;

    void fft (std::vector<cpx>& a, bool inverse) const;
};
}
