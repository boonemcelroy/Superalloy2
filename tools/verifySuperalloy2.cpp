/*
  ==============================================================================
    Superalloy 2 — verifySuperalloy2.cpp
    Stand-alone verification harness. Uses the exact plugin DSP sources
    (TransformerEngine + FieldEffect + Channel2), no JUCE, at the internal rate.
    Oversampling, bypass and the host side are checked by pluginval and the
    host check on the built VST3.

    Usage:  verifySuperalloy2              run every check, write the report to stdout
            verifySuperalloy2 --calibrate  solve the lock susceptibility so the worst
                                           metal gives 0.1 % THD at 0 dBFS, 1 kHz
                                           (176.4 kHz), print it, then exit
  ==============================================================================
*/
#include "../Source/Channel2.h"

#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
#include <string>
#include <chrono>
#include <complex>
#include <random>
#include <algorithm>
#include <memory>

#include "ConsoleUtf8.h"

#if defined(__SSE__) || defined(_M_X64)
 #include <xmmintrin.h>
 #include <pmmintrin.h>
#endif

using namespace superalloy;
using cd = std::complex<double>;

static int g_failures = 0;
static constexpr double kFsInternal = 176400.0;
static constexpr double kThdBudget = 0.001;     // owner: 0.1 % at 0 dBFS, 1 kHz

static void check (bool ok, const char* what, const std::string& detail)
{
    std::printf ("  [%s] %s %s\n", ok ? "PASS" : "FAIL", what, detail.c_str());
    if (! ok) ++g_failures;
}
static double dB (double x) { return 20.0 * std::log10 (std::max (x, 1e-300)); }
static std::string fmt (const char* f, double a, double b = 0.0, double c = 0.0)
{
    char buf[256]; std::snprintf (buf, sizeof buf, f, a, b, c); return buf;
}
static std::string shortName (int m)
{
    std::string s = kMetals[(size_t) m].menuName;
    const auto p = s.find (" \xE2\x80\x94");          // cut at " —"
    if (p != std::string::npos) s = s.substr (0, p);
    const auto q = s.find (" (");
    if (q != std::string::npos) s = s.substr (0, q);
    return s;
}

static std::unique_ptr<MetalBank> makeBank (double fs)
{
    auto b = std::make_unique<MetalBank>();
    b->prepare (fs);
    return b;
}

//==============================================================================
static cd windowedBin (const std::vector<double>& x, double f, double fs)
{
    const size_t N = x.size();
    const double a0 = 0.35875, a1 = 0.48829, a2 = 0.14128, a3 = 0.01168;
    cd acc = 0.0; double wsum = 0.0;
    for (size_t n = 0; n < N; ++n)
    {
        const double t = 2.0 * design::kPi * (double) n / (double) (N - 1);
        const double w = a0 - a1 * std::cos (t) + a2 * std::cos (2 * t) - a3 * std::cos (3 * t);
        const double ph = -2.0 * design::kPi * f * (double) n / fs;
        acc += w * x[n] * cd (std::cos (ph), std::sin (ph));
        wsum += w;
    }
    return 2.0 * acc / wsum;
}

struct SineRun { std::vector<double> in, out; };

static SineRun runSine (Channel2& ch, double fs, double f, double dBFS, double settleSec = 0.3, double measSec = 0.1)
{
    SineRun r;
    const double A = std::pow (10.0, dBFS / 20.0);
    const double meas = std::max (measSec, 40.0 / f);
    const size_t nSettle = (size_t) std::llround (settleSec * fs), nMeas = (size_t) std::llround (meas * fs);
    r.in.reserve (nMeas); r.out.reserve (nMeas);
    for (size_t n = 0; n < nSettle + nMeas; ++n)
    {
        const double x = A * std::cos (2.0 * design::kPi * f * (double) n / fs);
        const double y = ch.process (x);
        if (n >= nSettle) { r.in.push_back (x); r.out.push_back (y); }
    }
    return r;
}

struct Harmonics { double thd; double h2, h3; };
static Harmonics harmonicsOf (const std::vector<double>& y, double f, double fs)
{
    const double f1 = std::abs (windowedBin (y, f, fs));
    double s = 0.0, h2 = 0.0, h3 = 0.0;
    for (int h = 2; h <= 9; ++h)
    {
        if (h * f >= 0.5 * fs) break;
        const double a = std::abs (windowedBin (y, h * f, fs));
        s += a * a;
        if (h == 2) h2 = a / f1;
        if (h == 3) h3 = a / f1;
    }
    return { std::sqrt (s) / f1, h2, h3 };
}

static Harmonics metalTHD (const MetalBank& bank, int m, double f, double dBFS, double fs)
{
    Channel2 ch; ch.prepare (bank, m);
    auto r = runSine (ch, fs, f, dBFS);
    return harmonicsOf (r.out, f, fs);
}

static double gainAt (const MetalBank& bank, int m, double fs, double f, double dBFS)
{
    Channel2 ch; ch.prepare (bank, m);
    auto r = runSine (ch, fs, f, dBFS, 0.5, 0.1);
    return std::abs (windowedBin (r.out, f, fs)) / std::abs (windowedBin (r.in, f, fs));
}

//==============================================================================
static double worstTHD (double fs, int* worstMetal = nullptr)
{
    auto bank = makeBank (fs);
    double w = 0.0;
    for (int m = 0; m < kNumMetals; ++m)
    {
        const double t = metalTHD (*bank, m, 1000.0, 0.0, fs).thd;
        if (t > w) { w = t; if (worstMetal) *worstMetal = m; }
    }
    return w;
}

static int calibrate()
{
    std::printf ("Calibrating the lock susceptibility: worst metal = %.3f %% THD at 0 dBFS, 1 kHz, %.1f kHz\n",
                 100.0 * kThdBudget, kFsInternal / 1000.0);
    double lo = 10.0, hi = 1000.0;
    for (int it = 0; it < 40; ++it)
    {
        const double mid = std::sqrt (lo * hi);
        field::chiLock = mid;
        (worstTHD (kFsInternal) > kThdBudget ? hi : lo) = mid;
    }
    field::chiLock = std::sqrt (lo * hi);
    int wm = 0;
    const double w = worstTHD (kFsInternal, &wm);
    std::printf ("kChiLock = %.7f   (worst metal %s: %.6f %%)\n", field::chiLock, shortName (wm).c_str(), 100.0 * w);
    return 0;
}

//==============================================================================
// Exact periodic pink noise: one period of N samples, sinusoids on every bin
// in 20 Hz – 20 kHz with 1/f power and random phases.
static std::vector<double> periodicPink (double fs, size_t N, double rmsDBFS, unsigned seed)
{
    std::mt19937_64 rng (seed);
    std::uniform_real_distribution<double> ph (0.0, 2.0 * design::kPi);
    std::vector<double> x (N, 0.0);
    const double df = fs / (double) N;
    const size_t k0 = (size_t) std::ceil (20.0 / df), k1 = (size_t) std::floor (20000.0 / df);
    for (size_t k = k0; k <= k1; ++k)
    {
        const double a = 1.0 / std::sqrt ((double) k * df);
        const double p = ph (rng);
        const double w = 2.0 * design::kPi * (double) k / (double) N;
        // recurrence-free direct evaluation keeps the period exact
        for (size_t n = 0; n < N; ++n) x[n] += a * std::cos (w * (double) n + p);
    }
    double s = 0.0; for (double v : x) s += v * v;
    const double g = std::pow (10.0, rmsDBFS / 20.0) / std::sqrt (s / (double) N);
    for (double& v : x) v *= g;
    return x;
}

static double programmeLevelDB (const MetalBank& bank, int m, const std::vector<double>& pink, int periods = 3)
{
    Channel2 ch; ch.prepare (bank, m);
    const size_t N = pink.size();
    for (int p = 0; p < periods - 1; ++p) for (size_t n = 0; n < N; ++n) ch.process (pink[n]);
    double sx = 0.0, sy = 0.0;
    for (size_t n = 0; n < N; ++n) { const double y = ch.process (pink[n]); sx += pink[n] * pink[n]; sy += y * y; }
    return 10.0 * std::log10 (sy / sx);
}

//==============================================================================
int main (int argc, char** argv)
{
    superalloy::tools::useUtf8Console();
#if defined(__SSE__) || defined(_M_X64)
    _MM_SET_FLUSH_ZERO_MODE (_MM_FLUSH_ZERO_ON);
    _MM_SET_DENORMALS_ZERO_MODE (_MM_DENORMALS_ZERO_ON);
#endif
    if (argc > 1 && std::strcmp (argv[1], "--calibrate") == 0)
        return calibrate();

    const auto t0 = std::chrono::steady_clock::now();
    std::printf ("Superalloy 2 v0.1 — verification report\n");
    std::printf ("Internal rate %.1f kHz (the plugin oversamples 44.1–96 kHz hosts to 176.4 / 192 kHz)\n\n", kFsInternal / 1000.0);

    //---------------------------------------------------------------- A
    std::printf ("A. The ladder: gate voltage that locks each metal at its magnetic onset\n");
    std::printf ("   step-up 1:%.0f   lock T/T_C = %.2f (margin %.4f)   gate coupling %.1f V per unit gap\n",
                 design::kStepUp, field::kLockT, field::lockMargin(), field::gateCoupling());
    std::printf ("   Curie shift %.3f mK per gate volt; signal: ±%.3f K at 0 dBFS (bus %.1f V peak), ±%.3f K at +18 dBFS\n",
                 1000.0 * field::kelvinPerVolt(),
                 field::kelvinPerVolt() * design::kStepUp * design::kVoltsAtFullScale,
                 design::kStepUp * design::kVoltsAtFullScale,
                 field::kelvinPerVolt() * design::kStepUp * design::kVoltsAtFullScale * std::pow (10.0, 18.0 / 20.0));
    const double crossDB = dB (1.0 / (field::beta() * design::kVoltsAtFullScale));
    std::printf ("   negative peaks cross the Curie point (D = 0) at %+.2f dBFS\n", crossDB);
    std::printf ("   %-22s %9s %10s  basis\n", "metal", "gap g", "gate kV");
    double vMax = 0.0; bool allInRange = true;
    for (int m = 0; m < kNumMetals; ++m)
    {
        const double v = field::gateVolts (m);
        if (field::isGated (m)) { vMax = std::max (vMax, v); allInRange &= std::abs (v) <= field::kGateMaxVolts + 1e-6; }
        std::printf ("   %-22s %9s %10s  %s\n", shortName (m).c_str(),
                     field::isGated (m) ? fmt ("%.4f", kMetals[(size_t) m].magneticGap).c_str() : "—",
                     field::isGated (m) ? fmt ("%+.2f", v / 1000.0).c_str() : "not gated",
                     kMetals[(size_t) m].gapBasis);
    }
    check (std::abs (vMax - field::kGateMaxVolts) < 1e-6, "A1 most stubborn metal needs exactly 60 kV", fmt ("(%.6f kV)", vMax / 1000.0));
    check (allInRange, "A2 every gate within ±60 kV", "");
    check (field::gateVolts (7) < 0.0, "A3 Monel needs a negative gate (magnetic at 25 °C with no gate)", fmt ("(%.2f kV)", field::gateVolts (7) / 1000.0));
    check (crossDB > 6.0, "A4 Curie crossing sits well above 0 dBFS", fmt ("(%+.2f dBFS)", crossDB));

    auto bank = makeBank (kFsInternal);

    //---------------------------------------------------------------- B
    std::printf ("\nB. Superconductor: not gated, the null reference\n");
    {
        Channel2 ch; ch.prepare (*bank, kSuperconductor);
        std::mt19937_64 rng (2);
        std::normal_distribution<double> nd (0.0, 0.1);
        double hx1 = 0.0, hy1 = 0.0, err = 0.0, ref = 0.0;
        const double K = std::tan (design::kPi * design::kDcBlockHz / kFsInternal);
        const double b0 = 1.0 / (1.0 + K), a1 = (1.0 - K) / (1.0 + K);
        for (int n = 0; n < (int) kFsInternal; ++n)
        {
            const double x = nd (rng);
            const double r = b0 * (x - hx1) + a1 * hy1; hx1 = x; hy1 = r;   // the same DC-free drive
            const double y = ch.process (x);
            if (n > 20000) { err = std::max (err, std::abs (y - r)); ref = std::max (ref, std::abs (r)); }
        }
        check (dB (err / ref) < -140.0, "B1 superconductor = DC-free input", fmt ("(residual %.1f dB)", dB (err / ref)));
        check (! bank->gate[kSuperconductor].gated, "B2 superconductor is never gated", "");
    }

    //---------------------------------------------------------------- C
    std::printf ("\nC. Waveshaping budget (owner: up to 0.1 %% THD, 0 dBFS, 1 kHz)\n");
    std::printf ("   %-22s %9s %8s %8s %10s %10s %10s\n", "metal", "THD 1k", "H2 dB", "H3 dB", "THD 100Hz", "THD 10k", "1k −18dB");
    double worst = 0.0, worstH3 = -999.0; bool levelLaw = true, evenDominant = true;
    for (int m = 0; m < kNumMetals; ++m)
    {
        const auto h1k = metalTHD (*bank, m, 1000.0, 0.0, kFsInternal);
        const auto h100 = metalTHD (*bank, m, 100.0, 0.0, kFsInternal);
        const auto h10k = metalTHD (*bank, m, 10000.0, 0.0, kFsInternal);
        const auto h18 = metalTHD (*bank, m, 1000.0, -18.0, kFsInternal);
        std::printf ("   %-22s %8.4f%% %8.1f %8.1f %9.4f%% %9.4f%% %9.5f%%\n", shortName (m).c_str(),
                     100.0 * h1k.thd, dB (h1k.h2), dB (h1k.h3), 100.0 * h100.thd, 100.0 * h10k.thd, 100.0 * h18.thd);
        worst = std::max (worst, h1k.thd);
        if (field::isGated (m))
        {
            const double drop = dB (h1k.thd / h18.thd);
            levelLaw &= drop > 15.0 && drop < 21.0;
            evenDominant &= h1k.h2 > h1k.h3;
            worstH3 = std::max (worstH3, dB (h1k.h3));
        }
    }
    check (worst <= kThdBudget * 1.0005, "C1 every metal within 0.1 % THD at 0 dBFS, 1 kHz", fmt ("(worst %.5f %%)", 100.0 * worst));
    check (worst >= kThdBudget * 0.97, "C2 budget used (calibration holds)", fmt ("(worst %.5f %%)", 100.0 * worst));
    check (levelLaw, "C3 distortion falls with level (−18 dBFS: 15–21 dB less)", "");
    check (evenDominant, "C4 second harmonic dominates (voltage route)", fmt ("(worst H3 %.1f dB)", worstH3));

    //---------------------------------------------------------------- D
    std::printf ("\nD. Small-signal response through the engine vs the analytic model (−40 dBFS)\n");
    {
        const double fr[] = { 20.0, 100.0, 1000.0, 5000.0, 10000.0, 20000.0 };
        double worstErr = 0.0;
        std::printf ("   %-22s", "metal (dB re input)");
        for (double f : fr) std::printf (" %9.0f", f);
        std::printf ("\n");
        for (int m = 0; m < kNumMetals; ++m)
        {
            std::printf ("   %-22s", shortName (m).c_str());
            for (double f : fr)
            {
                const double meas = dB (gainAt (*bank, m, kFsInternal, f, -40.0));
                const double ana = dB (bank->magnitude (m, f));
                worstErr = std::max (worstErr, std::abs (meas - ana));
                std::printf (" %+9.4f", meas);
            }
            std::printf ("\n");
        }
        check (worstErr < 0.005, "D1 engine matches analytic small-signal model", fmt ("(worst %.5f dB)", worstErr));
    }

    //---------------------------------------------------------------- E
    std::printf ("\nE. Programme level on exact pink noise, −20 dBFS RMS (owner: within 0.01 dB)\n");
    {
        const auto pink = periodicPink (kFsInternal, 1u << 16, -20.0, 630);
        double worstAbs = 0.0, worstAna = 0.0;
        for (int m = 0; m < kNumMetals; ++m)
        {
            const double L = programmeLevelDB (*bank, m, pink);
            worstAbs = std::max (worstAbs, std::abs (L));
            worstAna = std::max (worstAna, std::abs (10.0 * std::log10 (bank->pinkPower (m)) + 20.0 * std::log10 (bank->makeup[(size_t) m])));
            std::printf ("   %-22s %+8.5f dB\n", shortName (m).c_str(), L);
        }
        check (worstAbs <= 0.01, "E1 programme level, every metal", fmt ("(worst %.5f dB)", worstAbs));
        check (worstAna <= 1e-9, "E2 analytic pink match exact", fmt ("(%.2e dB)", worstAna));
    }

    //---------------------------------------------------------------- F
    std::printf ("\nF. Seamless metal changes (1 kHz, −6 dBFS, switched every 50 ms, incl. a change mid-fade)\n");
    {
        Channel2 ch; ch.prepare (*bank, 2);
        const int seq[] = { 14, 0, 7, 1, 11, 6, 2 };
        const double A = std::pow (10.0, -6.0 / 20.0), f = 1000.0, fs = kFsInternal;
        double prev = 0.0, maxStep = 0.0, maxSteadyStep = 0.0;
        bool finite = true;
        const int per = (int) (0.05 * fs);
        int k = 0;
        for (int n = 0; n < per * 9; ++n)
        {
            if (n % per == 0 && n > 0 && k < 7) ch.selectMetal (seq[k++]);
            if (n == per * 3 + per / 4) ch.selectMetal (12);                    // mid-fade change
            const double y = ch.process (A * std::sin (2.0 * design::kPi * f * n / fs));
            finite &= std::isfinite (y);
            const double st = std::abs (y - prev); prev = y;
            if (n > 2000) { if (ch.isFading()) maxStep = std::max (maxStep, st); else maxSteadyStep = std::max (maxSteadyStep, st); }
        }
        check (finite, "F1 output finite through every change", "");
        check (maxStep <= maxSteadyStep * 1.02, "F2 no clicks: largest step inside fades vs programme",
               fmt ("(%.5f vs %.5f)", maxStep, maxSteadyStep));
    }

    //---------------------------------------------------------------- G
    std::printf ("\nG. Beyond the Curie crossing and extreme float overs\n");
    {
        bool ok = true; double worstGain = 0.0;
        for (int m : { 2, 6, 7, 11, 14 })
            for (double lvl : { 12.0, 18.0, 24.0, 40.0 })
                for (double f : { 20.0, 1000.0 })
                {
                    Channel2 ch; ch.prepare (*bank, m);
                    auto r = runSine (ch, kFsInternal, f, lvl, 0.2, 0.1);
                    double pk = 0.0;
                    for (double y : r.out) { ok &= std::isfinite (y); pk = std::max (pk, std::abs (y)); }
                    worstGain = std::max (worstGain, pk / std::pow (10.0, lvl / 20.0));
                }
        check (ok, "G1 finite output at +12 … +40 dBFS (20 Hz and 1 kHz)", "");
        check (worstGain < 4.0, "G2 bounded: peak gain stays below +12 dB", fmt ("(worst peak gain %+.2f dB)", dB (worstGain)));
    }

    //---------------------------------------------------------------- H
    std::printf ("\nH. Determinism and rates\n");
    {
        auto run = [&] (double fs) { Channel2 c; auto b = makeBank (fs); c.prepare (*b, 11);
                                     std::vector<double> o; for (int n = 0; n < 20000; ++n) o.push_back (c.process (0.5 * std::sin (0.01 * n) + 0.3 * std::sin (0.37 * n))); return o; };
        check (run (kFsInternal) == run (kFsInternal), "H1 two runs bit-identical", "");
        bool ok = true; double spread = 0.0;
        for (double fs : { 176400.0, 192000.0, 352800.0, 384000.0 })
        {
            auto b = makeBank (fs);
            int wm = 0; double w = 0.0;
            for (int m = 1; m < kNumMetals; ++m) { const double t = metalTHD (*b, m, 1000.0, 0.0, fs).thd; if (t > w) { w = t; wm = m; } }
            spread = std::max (spread, std::abs (dB (w / kThdBudget)));
            std::printf ("   %.1f kHz: worst THD %.5f %% (%s)\n", fs / 1000.0, 100.0 * w, shortName (wm).c_str());
            ok &= w <= kThdBudget * 1.03;
        }
        check (ok, "H2 budget holds at every internal rate (±3 %)", fmt ("(spread %.3f dB)", spread));
    }

    //---------------------------------------------------------------- I
    std::printf ("\nI. CPU (one channel, internal rate)\n");
    {
        Channel2 ch; ch.prepare (*bank, 11);
        const int N = 2000000; double acc = 0.0;
        const auto a = std::chrono::steady_clock::now();
        for (int n = 0; n < N; ++n) acc += ch.process (0.5 * std::sin (0.013 * n));
        const double ns = std::chrono::duration<double, std::nano> (std::chrono::steady_clock::now() - a).count() / N;
        std::printf ("   %.1f ns per sample per channel → %.1f %% of one core for stereo at 176.4 kHz, %.1f %% at 352.8 kHz  (%g)\n",
                     ns, ns * 2 * 176400 / 1e7, ns * 2 * 352800 / 1e7, acc * 0.0);
    }

    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("\n%d failure(s), %.1f s\n", g_failures, secs);
    std::printf (g_failures == 0 ? "RESULT: ALL TESTS PASSED\n" : "RESULT: FAILURES\n");
    return g_failures == 0 ? 0 : 1;
}
