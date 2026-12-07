#include "BandEngine.h"
#include <algorithm>
#include <cmath>
#include <mutex>

namespace bs
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
std::mutex designMutex;

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

// soft "relu" with a knee of width w (dB)
inline float softPos (float o, float w)
{
    if (w <= 0.0f) return std::max (o, 0.0f);
    if (o <= -0.5f * w) return 0.0f;
    if (o >=  0.5f * w) return o;
    const float t = o + 0.5f * w;
    return t * t / (2.0f * w);
}

struct FftTables { std::vector<std::complex<float>> tw; std::vector<int> br; };

FftTables makeTables (int n)
{
    FftTables t;
    t.tw.resize ((size_t) n / 2);
    for (int k = 0; k < n / 2; ++k)
        t.tw[(size_t) k] = std::polar (1.0f, (float) (-2.0 * kPi * k / n));
    t.br.resize ((size_t) n);
    int bits = 0; while ((1 << bits) < n) ++bits;
    for (int i = 0; i < n; ++i)
    {
        int r = 0;
        for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
        t.br[(size_t) i] = r;
    }
    return t;
}

void fftRun (std::complex<float>* a, int n, const std::complex<float>* tw, const int* br, bool inverse)
{
    for (int i = 0; i < n; ++i) if (i < br[i]) std::swap (a[i], a[br[i]]);
    for (int len = 2; len <= n; len <<= 1)
    {
        const int half = len >> 1, step = n / len;
        for (int i = 0; i < n; i += len)
            for (int j = 0; j < half; ++j)
            {
                auto w = tw[j * step];
                if (inverse) w = std::conj (w);
                const auto u = a[i + j], v = a[i + j + half] * w;
                a[i + j] = u + v; a[i + j + half] = u - v;
            }
    }
}
} // namespace

// Shelf poles are placed so the transition stays centred on the band frequency at any gain
// (poles at f/sqrt(M), zeros at f*sqrt(M) for a low shelf, mirrored for a high shelf; M = sqrt(g)).
static double shelfCutoff (int shape, double f, double g)
{
    const double m4 = std::pow (std::max (g, 1.0e-6), 0.25);   // sqrt(M)
    return shape == LowShelf ? f / m4 : f * m4;
}

double widthToQ (double oct)
{
    oct = std::clamp (oct, 0.05, 8.0);
    const double p = std::pow (2.0, oct);
    return std::sqrt (p) / (p - 1.0);
}

std::complex<double> partResponse (int shape, double f0, double widthOct, double rate, double f)
{
    const double nyq = 0.5 * rate;
    f = std::clamp (f, 0.0, nyq * 0.99999);
    f0 = std::clamp (f0, 5.0, nyq * 0.98);
    const double w = std::tan (kPi * f / rate) / std::tan (kPi * f0 / rate);
    const std::complex<double> s (0.0, w);
    const double q = shape == Bell ? widthToQ (widthOct) : 0.70710678;
    const double k = 1.0 / q;
    const auto den = s * s + k * s + 1.0;
    if (shape == LowShelf)  return 1.0 / den;
    if (shape == HighShelf) return s * s / den;
    return k * s / den;
}

std::complex<double> bandResponse (int ph, int shape, double f0, double w, double rate, double f, double gainDb)
{
    const double gg = std::pow (10.0, gainDb / 20.0);
    const auto part = partResponse (shape, f0, w, rate, f);
    if (ph == LinearPhase) return 1.0 + (gg - 1.0) * std::abs (part);
    if (shape == Bell) return 1.0 + (gg - 1.0) * part;
    // k*BP of the shelf's own (Q = 0.707) state-variable filter
    const double fc = shelfCutoff (shape, f0, gg);
    const auto lp = partResponse (LowShelf, fc, w, rate, f), hp = partResponse (HighShelf, fc, w, rate, f);
    const auto bpk = 1.0 - lp - hp;
    return 1.0 + (gg - 1.0) * (shape == LowShelf ? lp : hp) + (std::sqrt (gg) - 1.0) * bpk;
    return 1.0 + (gg - 1.0) * part + (std::sqrt (gg) - 1.0) * bpk;
}

float gainComputer (const BandParams& p, float e)
{
    const float r = std::clamp (p.ratio, 1.0f, 100.0f);
    const float comp = r >= 100.0f ? 1.0f : 1.0f - 1.0f / r;
    const float expd = r - 1.0f;
    float gr = 0.0f;
    if (p.mode == Compress)
        gr = p.dir == Down ? -comp * softPos (e - p.threshold, p.knee) : comp * softPos (p.threshold - e, p.knee);
    else
        gr = p.dir == Down ? -expd * softPos (p.threshold - e, p.knee) : expd * softPos (e - p.threshold, p.knee);
    return std::clamp (gr, -p.range, p.range);
}

void Engine::Svf::setCh (int c, double f, double q, double r)
{
    f = std::clamp (f, 5.0, r * 0.49);
    const double gg = std::tan (kPi * f / r);
    k = 1.0 / q;
    a1[c] = 1.0 / (1.0 + gg * (gg + k));
    a2[c] = gg * a1[c];
    a3[c] = gg * a2[c];
}


void Engine::setShelfCutoff (Band& b, int c, float g)
{
    b.main.setCh (c, shelfCutoff (b.target.shape, b.fSm, g), 0.70710678, rate);
}

void Engine::prepare (double sampleRate, int maxBlockSize)
{
    std::lock_guard<std::mutex> lock (designMutex);
    rate = sampleRate;
    maxBlock = std::max (1, maxBlockSize);
    B = rate > 100000 ? 512 : 256;
    firLen = rate <= 50000 ? 8192 : (rate <= 100000 ? 16384 : 32768);
    P = firLen / B;
    M = 2 * B;

    auto t = makeTables (M);
    tw = t.tw; bitrev = t.br;

    const int laMax = (int) std::ceil (kMaxLookaheadMs * 0.001 * rate);
    int need = firLen / 2 + laMax + std::max (B, 64) + 16, size = 1;
    while (size < need) size <<= 1;
    dlMask = size - 1;
    for (int c = 0; c < 2; ++c) { dl[c].assign ((size_t) size, 0.0f); dsc[c].assign ((size_t) size, 0.0f); }

    for (int s = 0; s < 4; ++s)
    {
        fdl[s].assign ((size_t) P, std::vector<cpx> ((size_t) B + 1));
        convIn[s].assign ((size_t) M, 0.0f);
    }
    for (auto& b : partBuf) for (auto& c : b) c.assign ((size_t) B, 0.0f);
    for (int c = 0; c < 2; ++c)
    {
        fifoIn[c].assign ((size_t) B, 0.0f); fifoOut[c].assign ((size_t) B, 0.0f);
        fifoSc[c].assign ((size_t) B, 0.0f);
    }

    for (auto& v : grDb) v.store (0.0f);
    for (auto& v : levelDb) v.store (-120.0f);
    for (auto& b : bands)
    {
        b.pending.store (false);
        b.active.store (0);
        b.designedShape = b.wantShape.load(); b.designedF = b.wantF.load(); b.designedW = b.wantW.load();
        designFir (b, 0);
        b.fir[1] = b.fir[0];
    }
    reset();
}

void Engine::reset()
{
    for (int c = 0; c < 2; ++c)
    {
        std::fill (dl[c].begin(), dl[c].end(), 0.0f);
        std::fill (dsc[c].begin(), dsc[c].end(), 0.0f);
        std::fill (fifoIn[c].begin(), fifoIn[c].end(), 0.0f);
        std::fill (fifoOut[c].begin(), fifoOut[c].end(), 0.0f);
        std::fill (fifoSc[c].begin(), fifoSc[c].end(), 0.0f);
    }
    for (int s = 0; s < 4; ++s)
    {
        for (auto& v : fdl[s]) std::fill (v.begin(), v.end(), cpx {});
        std::fill (convIn[s].begin(), convIn[s].end(), 0.0f);
    }
    fifoPos = 0; fdlPos = 0; wp = 0;
    for (auto& b : bands)
    {
        b.main.resetState(); b.det.resetState();
        b.env[0] = b.env[1] = 0;
        b.first = true;
    }
}

int Engine::latencyFor (int ph, float la) const noexcept
{
    const int l = (int) std::lround (std::clamp (la, 0.0f, kMaxLookaheadMs) * 0.001 * rate);
    return l + (ph == LinearPhase ? firLen / 2 + B : 0);
}

int Engine::latencySamples() const noexcept { return latencyFor (phase, (float) lookahead * 1000.0f / (float) rate); }

void Engine::setParams (const std::array<BandParams, kMaxBands>& bp, const GlobalParams& gp)
{
    if (gp.phase != phase) { phase = gp.phase; reset(); }
    g = gp;
    lookahead = (int) std::lround (std::clamp (gp.lookaheadMs, 0.0f, kMaxLookaheadMs) * 0.001 * rate);
    for (int i = 0; i < kMaxBands; ++i)
    {
        auto& b = bands[(size_t) i];
        b.target = bp[(size_t) i];
        b.wantShape.store (b.target.shape);
        b.wantF.store (b.target.freq);
        b.wantW.store (b.target.width);
    }
}

void Engine::designFir (Band& b, int slot)
{
    const int N = firLen;
    auto t = makeTables (N);
    std::vector<cpx> h ((size_t) N);
    for (int k = 0; k <= N / 2; ++k)
    {
        const double f = rate * k / N;
        const float mag = (float) std::abs (partResponse (b.designedShape, b.designedF, b.designedW, rate, f));
        h[(size_t) k] = mag;
        if (k > 0 && k < N / 2) h[(size_t) (N - k)] = mag;
    }
    fftRun (h.data(), N, t.tw.data(), t.br.data(), true);
    std::vector<float> ir ((size_t) N);
    for (int n = 0; n < N; ++n)
    {
        const int src = (n - N / 2 + N) % N;
        const double x = (double) n / N;   // Blackman window, zero at n = 0, peak at N/2
        const double w = 0.42 - 0.5 * std::cos (2 * kPi * x) + 0.08 * std::cos (4 * kPi * x);
        ir[(size_t) n] = (float) (h[(size_t) src].real() / N * w);
    }
    auto& fir = b.fir[slot];
    fir.parts.assign ((size_t) P, std::vector<cpx> ((size_t) B + 1));
    std::vector<cpx> buf ((size_t) M);
    for (int p = 0; p < P; ++p)
    {
        std::fill (buf.begin(), buf.end(), cpx {});
        for (int i = 0; i < B; ++i) buf[(size_t) i] = ir[(size_t) (p * B + i)];
        fftRun (buf.data(), M, tw.data(), bitrev.data(), false);
        for (int k = 0; k <= B; ++k) fir.parts[(size_t) p][(size_t) k] = buf[(size_t) k];
    }
    b.hasFir.store (true);
}

void Engine::designPendingFirs()
{
    std::lock_guard<std::mutex> lock (designMutex);
    if (tw.empty()) return;
    for (auto& b : bands)
    {
        if (b.pending.load (std::memory_order_acquire)) continue;
        const int s = b.wantShape.load(); const float f = b.wantF.load(), w = b.wantW.load();
        if (s == b.designedShape && f == b.designedF && w == b.designedW) continue;
        b.designedShape = s; b.designedF = f; b.designedW = w;
        designFir (b, 1 - b.active.load());
        b.pending.store (true, std::memory_order_release);
    }
}

void Engine::updateFilters (Band& b, int n)
{
    const auto& t = b.target;
    const double k = b.first ? 1.0 : 1.0 - std::exp (-(double) n / (0.03 * rate));
    auto glide = [k] (double& v, double target) { v = v * std::pow (target / v, k); };
    glide (b.fSm, std::max (10.0f, t.freq));
    b.wSm += (std::clamp ((double) t.width, 0.05, 8.0) - b.wSm) * k;
    glide (b.scfSm, std::max (10.0f, t.scFreq));
    b.scwSm += (std::clamp ((double) t.scWidth, 0.05, 8.0) - b.scwSm) * k;
    const double q = t.shape == Bell ? widthToQ (b.wSm) : 0.70710678;
    if (t.shape == Bell) b.main.set (b.fSm, q, rate);
    else { setShelfCutoff (b, 0, b.lastG[0]); setShelfCutoff (b, 1, b.lastG[1]); }
    if (t.scFree) b.det.set (b.scfSm, t.shape == Bell ? widthToQ (b.scwSm) : 0.70710678, rate);
    else          b.det.set (b.fSm, q, rate);
}

void Engine::process (float* const* io, int nCh, const float* const* sc, int scCh, int n)
{
    if (phase == LinearPhase)
    {
        int done = 0;
        while (done < n)
        {
            const int k = std::min (n - done, B - fifoPos);
            for (int c = 0; c < 2; ++c)
            {
                const float* src = io[std::min (c, nCh - 1)] + done;
                for (int i = 0; i < k; ++i) fifoIn[c][(size_t) (fifoPos + i)] = src[i];
                const float* s = (sc != nullptr && scCh > 0) ? sc[std::min (c, scCh - 1)] + done : nullptr;
                for (int i = 0; i < k; ++i) fifoSc[c][(size_t) (fifoPos + i)] = s ? s[i] : 0.0f;
            }
            for (int c = 0; c < nCh; ++c)
                for (int i = 0; i < k; ++i) io[c][done + i] = fifoOut[c][(size_t) (fifoPos + i)];
            fifoPos += k; done += k;
            if (fifoPos == B)
            {
                for (int c = 0; c < 2; ++c) fifoOut[c] = fifoIn[c];
                float* ptr[2] { fifoOut[0].data(), fifoOut[1].data() };
                const float* sptr[2] { fifoSc[0].data(), fifoSc[1].data() };
                processCore (ptr, 2, (sc != nullptr && scCh > 0) ? sptr : nullptr, 2, B);
                fifoPos = 0;
            }
        }
        return;
    }
    for (int done = 0; done < n;)
    {
        const int k = std::min (64, n - done);
        float* ptr[2] { io[0] + done, io[std::min (1, nCh - 1)] + done };
        const float* sptr[2] {};
        if (sc != nullptr && scCh > 0) { sptr[0] = sc[0] + done; sptr[1] = sc[std::min (1, scCh - 1)] + done; }
        processCore (ptr, nCh, (sc != nullptr && scCh > 0) ? sptr : nullptr, 2, k);
        done += k;
    }
}

void Engine::convolveBlock()
{
    // 1. new spectra for the four sources
    std::vector<cpx>& buf = scratch;
    buf.resize ((size_t) M);
    for (int s = 0; s < 4; ++s)
    {
        for (int i = 0; i < M; ++i) buf[(size_t) i] = convIn[s][(size_t) i];
        fftRun (buf.data(), M, tw.data(), bitrev.data(), false);
        auto& dst = fdl[s][(size_t) fdlPos];
        for (int k = 0; k <= B; ++k) dst[(size_t) k] = buf[(size_t) k];
    }
    // 2. per band, per channel: Y = sum_p X(t-p) H_p, inverse FFT, keep the last B samples
    auto convolve = [&] (int src, const Fir& fir, float* out, float fadeFrom, float fadeTo, bool accumulate)
    {
        std::fill (buf.begin(), buf.end(), cpx {});
        for (int p = 0; p < P; ++p)
        {
            const auto& X = fdl[src][(size_t) ((fdlPos - p + P) % P)];
            const auto& H = fir.parts[(size_t) p];
            for (int k = 0; k <= B; ++k) buf[(size_t) k] += X[(size_t) k] * H[(size_t) k];
        }
        for (int k = 1; k < B; ++k) buf[(size_t) (M - k)] = std::conj (buf[(size_t) k]);
        fftRun (buf.data(), M, tw.data(), bitrev.data(), true);
        const float scale = 1.0f / (float) M;
        for (int i = 0; i < B; ++i)
        {
            const float w = fadeFrom + (fadeTo - fadeFrom) * ((float) i + 0.5f) / (float) B;
            const float v = buf[(size_t) (B + i)].real() * scale * w;
            out[i] = accumulate ? out[i] + v : v;
        }
    };

    for (auto& b : bands)
    {
        if (! b.target.on && b.amount <= 0.0f) continue;
        int srcs[2] { 0, 1 }, nOut = 2;
        switch (b.target.stereo)
        {
            case Mid:   srcs[0] = 2; nOut = 1; break;
            case Side:  srcs[0] = 3; nOut = 1; break;
            case Left:  srcs[0] = 0; nOut = 1; break;
            case Right: srcs[0] = 1; nOut = 1; break;
            default: break;
        }
        const bool swap = b.pending.load (std::memory_order_acquire);
        const int a = b.active.load();
        for (int c = 0; c < nOut; ++c)
        {
            float* out = partBuf[&b - bands.data()][c].data();
            if (swap)
            {
                convolve (srcs[c], b.fir[a], out, 1.0f, 0.0f, false);
                convolve (srcs[c], b.fir[1 - a], out, 0.0f, 1.0f, true);
            }
            else convolve (srcs[c], b.fir[a], out, 1.0f, 1.0f, false);
        }
        if (swap) { b.active.store (1 - a); b.pending.store (false, std::memory_order_release); }
    }
    fdlPos = (fdlPos + 1) % P;
}

void Engine::processCore (float* const* io, int nCh, const float* const* sc, int, int n)
{
    // 1. write the new input into the delay lines
    for (int i = 0; i < n; ++i)
    {
        const int pos = (wp + i) & dlMask;
        const float l = io[0][i], r = nCh > 1 ? io[1][i] : l;
        dl[0][(size_t) pos] = l; dl[1][(size_t) pos] = r;
        dsc[0][(size_t) pos] = sc ? sc[0][i] : 0.0f;
        dsc[1][(size_t) pos] = sc ? sc[1][i] : 0.0f;
    }
    const int base = wp;
    wp = (wp + n) & dlMask;

    const bool lin = phase == LinearPhase;
    const int D = lookahead + (lin ? firLen / 2 : 0);   // direct-path delay
    const int dd = D - lookahead;                       // detector delay (runs ahead by the lookahead)

    if (lin)
    {
        for (int s = 0; s < 4; ++s)
            std::copy (convIn[s].begin() + B, convIn[s].end(), convIn[s].begin());
        for (int i = 0; i < n; ++i)
        {
            const float l = rd (dl[0], base + i - lookahead), r = rd (dl[1], base + i - lookahead);
            convIn[0][(size_t) (B + i)] = l; convIn[1][(size_t) (B + i)] = r;
            convIn[2][(size_t) (B + i)] = 0.5f * (l + r); convIn[3][(size_t) (B + i)] = 0.5f * (l - r);
        }
        convolveBlock();
    }

    // per-block coefficient updates
    bool anySolo = false;
    for (auto& b : bands)
    {
        if (b.target.on && b.target.solo) anySolo = true;
        const bool active = b.target.on || b.amount > 0.0f;
        if (! active) { b.first = true; continue; }
        if (b.first || b.target.stereo != b.lastStereo || b.target.shape != b.lastShape)
        {
            b.main.resetState(); b.det.resetState();
            if (b.first) { b.env[0] = b.env[1] = 0; b.gainSm = b.target.gain; b.amount = 0; b.lastG[0] = b.lastG[1] = 1; }
            b.lastStereo = b.target.stereo; b.lastShape = b.target.shape;
        }
        updateFilters (b, n);
        b.first = false;
    }

    const float smooth = 1.0f - std::exp (-1.0f / (0.01f * (float) rate));
    const float mixT = std::clamp (g.mix, 0.0f, 200.0f) * 0.01f, outT = dbToGain (g.outputDb);
    std::array<float, kMaxBands> grMax {}, lvl {};
    for (auto& v : lvl) v = -120.0f;

    for (int i = 0; i < n; ++i)
    {
        const int pos = base + i;
        const float xl = rd (dl[0], pos - D), xr = rd (dl[1], pos - D);
        float outL = xl, outR = xr, soloL = 0, soloR = 0;

        for (int bi = 0; bi < kMaxBands; ++bi)
        {
            auto& b = bands[(size_t) bi];
            const auto& t = b.target;
            if (! t.on && b.amount <= 0.0f) continue;
            b.amount += ((t.on ? 1.0f : 0.0f) - b.amount) * smooth;
            if (! t.on && b.amount < 1.0e-4f) b.amount = 0.0f;
            if (t.on && b.amount > 0.9999f) b.amount = 1.0f;
            b.gainSm += (t.gain - b.gainSm) * smooth;
            if (! lin && t.shape != Bell && (i & 15) == 0 && i > 0)
            { setShelfCutoff (b, 0, b.lastG[0]); setShelfCutoff (b, 1, b.lastG[1]); }

            const bool ext = t.extSidechain && sc != nullptr;
            const auto& s0 = ext ? dsc[0] : dl[0];
            const auto& s1 = ext ? dsc[1] : dl[1];
            const float sl = rd (s0, pos - dd), sr = rd (s1, pos - dd);

            const float aA = 1.0f - std::exp (-1.0f / (std::max (0.05f, t.attackMs) * 0.001f * (float) rate));
            const float aR = 1.0f - std::exp (-1.0f / (std::max (1.0f, t.releaseMs) * 0.001f * (float) rate));
            auto follow = [&] (float& env, float x) { const float e = std::fabs (x); env += (e > env ? aA : aR) * (e - env); };

            const int shape = t.shape;
            float pL = 0, pR = 0;
            if (t.stereo == Both)
            {
                follow (b.env[0], b.det.tick (0, sl, shape).main);
                follow (b.env[1], b.det.tick (1, sr, shape).main);
                const float lk = std::clamp (t.link, 0.0f, 100.0f) * 0.01f;
                const float m = std::max (b.env[0], b.env[1]);
                const float eL = gainToDb (lk * m + (1 - lk) * b.env[0]);
                const float eR = gainToDb (lk * m + (1 - lk) * b.env[1]);
                const float grL = gainComputer (t, eL), grR = gainComputer (t, eR);
                const float gL = 1.0f + b.amount * (dbToGain (grL + b.gainSm) - 1.0f);
                const float gR = 1.0f + b.amount * (dbToGain (grR + b.gainSm) - 1.0f);
                float aL = 0, aR2 = 0;
                if (lin) { pL = partBuf[bi][0][(size_t) i]; pR = partBuf[bi][1][(size_t) i]; }
                else
                {
                    const auto oL = b.main.tick (0, xl, shape), oR = b.main.tick (1, xr, shape);
                    pL = oL.main; pR = oR.main; aL = oL.aux; aR2 = oR.aux;
                }
                const float sL = std::sqrt (gL), sR = std::sqrt (gR);
                b.lastG[0] = gL; b.lastG[1] = gR;
                outL += (gL - 1.0f) * pL + (sL - 1.0f) * aL; outR += (gR - 1.0f) * pR + (sR - 1.0f) * aR2;
                if (t.solo) { soloL += gL * pL + sL * aL; soloR += gR * pR + sR * aR2; }
                const float grAbs = std::fabs (grL) > std::fabs (grR) ? grL : grR;
                if (std::fabs (grAbs) >= std::fabs (grMax[(size_t) bi])) grMax[(size_t) bi] = grAbs;
                lvl[(size_t) bi] = std::max (lvl[(size_t) bi], std::max (eL, eR));
            }
            else
            {
                float dIn = 0, xIn = 0;
                switch (t.stereo)
                {
                    case Mid:  dIn = 0.5f * (sl + sr); xIn = 0.5f * (xl + xr); break;
                    case Side: dIn = 0.5f * (sl - sr); xIn = 0.5f * (xl - xr); break;
                    case Left: dIn = sl; xIn = xl; break;
                    default:   dIn = sr; xIn = xr; break;
                }
                follow (b.env[0], b.det.tick (0, dIn, shape).main);
                const float e = gainToDb (b.env[0]);
                const float gr = gainComputer (t, e);
                const float gg = 1.0f + b.amount * (dbToGain (gr + b.gainSm) - 1.0f);
                float p = 0, aux = 0;
                if (lin) p = partBuf[bi][0][(size_t) i];
                else { const auto o = b.main.tick (0, xIn, shape); p = o.main; aux = o.aux; }
                const float sq = std::sqrt (gg);
                b.lastG[0] = b.lastG[1] = gg;
                const float d = (gg - 1.0f) * p + (sq - 1.0f) * aux, so = gg * p + sq * aux;
                switch (t.stereo)
                {
                    case Mid:  outL += d; outR += d; if (t.solo) { soloL += so; soloR += so; } break;
                    case Side: outL += d; outR -= d; if (t.solo) { soloL += so; soloR -= so; } break;
                    case Left: outL += d; if (t.solo) soloL += so; break;
                    default:   outR += d; if (t.solo) soloR += so; break;
                }
                if (std::fabs (gr) >= std::fabs (grMax[(size_t) bi])) grMax[(size_t) bi] = gr;
                lvl[(size_t) bi] = std::max (lvl[(size_t) bi], e);
            }
        }
        if (anySolo) { outL = soloL; outR = soloR; }

        mixSm += (mixT - mixSm) * smooth;
        outSm += (outT - outSm) * smooth;
        io[0][i] = (xl + mixSm * (outL - xl)) * outSm;
        if (nCh > 1) io[1][i] = (xr + mixSm * (outR - xr)) * outSm;
    }
    for (int bi = 0; bi < kMaxBands; ++bi)
    {
        grDb[(size_t) bi].store (grMax[(size_t) bi], std::memory_order_relaxed);
        levelDb[(size_t) bi].store (lvl[(size_t) bi], std::memory_order_relaxed);
    }
}
} // namespace bs
