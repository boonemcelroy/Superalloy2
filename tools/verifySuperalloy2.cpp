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

struct Harmonics { double thd; double h2, h3, h4, h5; };
static Harmonics harmonicsOf (const std::vector<double>& y, double f, double fs)
{
    const double f1 = std::abs (windowedBin (y, f, fs));
    double s = 0.0, h[10] = {};
    for (int k = 2; k <= 9; ++k)
    {
        if (k * f >= 0.5 * fs) break;
        const double a = std::abs (windowedBin (y, k * f, fs));
        s += a * a;
        h[k] = a / f1;
    }
    return { std::sqrt (s) / f1, h[2], h[3], h[4], h[5] };
}

static Harmonics metalTHD (const MetalBank& bank, int m, double f, double dBFS, double fs, int pos = field::kOnset)
{
    Channel2 ch; ch.prepare (bank, m, pos);
    auto r = runSine (ch, fs, f, dBFS);
    return harmonicsOf (r.out, f, fs);
}

static double gainAt (const MetalBank& bank, int m, double fs, double f, double dBFS, int pos = field::kOnset)
{
    Channel2 ch; ch.prepare (bank, m, pos);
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

static double programmeLevelDB (const MetalBank& bank, int m, const std::vector<double>& pink, int periods = 3, int pos = field::kOnset)
{
    Channel2 ch; ch.prepare (bank, m, pos);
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
    std::printf ("Superalloy 2 v0.2 — verification report\n");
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
    check (allInRange, "A2 every onset gate within ±60 kV", "");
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
        bool never = true;
        for (int pos = 0; pos < field::kNumPositions; ++pos) never &= ! bank->gate[(size_t) pos][kSuperconductor].gated;
        check (never, "B2 superconductor is never gated (every Gate position)", "");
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
            worstAna = std::max (worstAna, std::abs (10.0 * std::log10 (bank->pinkPower (m)) + 20.0 * std::log10 (bank->makeup[field::kOnset][(size_t) m])));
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

    //---------------------------------------------------------------- J
    std::printf ("\nJ. Gate switch: Below / Onset / Past (owner: the same distance for every metal; every position musical)\n");
    {
        const double sens = field::beta() * design::kVoltsAtFullScale;          // ΔD per full-scale peak
        std::printf ("   %-6s %7s %16s %12s  Curie crossing\n", "pos", "D", "T − T_C", "gate shift");
        for (int pos = 0; pos < field::kNumPositions; ++pos)
        {
            const double D = field::kPositionD[pos];
            std::printf ("   %-6s %+7.2f %+13.3f K %+9.0f V  %s peaks above %+.2f dBFS\n", field::kPositionNames[pos], D,
                         field::kelvinAboveCurie (pos), field::gateVolts (12, pos) - field::gateVolts (12),
                         D > 0.0 ? "negative" : "positive", dB (std::abs (D) / sens));
        }

        // J1  Onset is v0.1: same operating point, same small-signal inductance, bit for bit.
        bool onsetSame = true;
        for (int m = 0; m < kNumMetals; ++m)
        {
            const auto& g = bank->gate[field::kOnset][(size_t) m];
            onsetSame &= g.d0 == 1.0 && g.Lss == g.L0;
        }
        check (onsetSame, "J1 Onset = v0.1 operating point (D = 1, small-signal L = L0, exact)", "");

        // J2  Voltages: one coupling, so the same shift for every metal.
        bool shiftOk = true;
        for (int m = 0; m < kNumMetals; ++m)
            if (field::isGated (m))
                shiftOk &= std::abs (field::gateVolts (m, field::kBelow) - (field::gateVolts (m) - 1200.0)) < 1e-6
                        && std::abs (field::gateVolts (m, field::kPast)  - (field::gateVolts (m) +  750.0)) < 1e-6;
        check (shiftOk, "J2 Below = onset − 1.20 kV, Past = onset + 0.75 kV, every metal", "");
        std::printf ("   %-22s %10s %10s %10s\n", "gate kV", "Below", "Onset", "Past");
        for (int m = 1; m < kNumMetals; ++m)
            std::printf ("   %-22s %+10.2f %+10.2f %+10.2f\n", shortName (m).c_str(), field::gateVolts (m, 0) / 1000.0,
                         field::gateVolts (m, 1) / 1000.0, field::gateVolts (m, 2) / 1000.0);
        check (std::abs (field::gateVolts (12, field::kPast) - 60750.0) < 1e-6, "J3 Past takes Hastelloy C-276 to 60.75 kV (0.75 kV past its 60 kV onset)", "");

        // J4  Strength ladder.
        std::printf ("   THD %%, 1 kHz       %-21s %-21s %-21s  20 kHz re 1 kHz (dB)\n", "−18 dBFS B/O/P", "0 dBFS B/O/P", "10 kHz 0 dBFS B/O/P");
        bool ordered = true; double belowWorst = 0.0, pastMinRatio = 1e9, pastMinOther = 1e9, pastTop = 0.0;
        std::string slowMetals;
        for (int m = 0; m < kNumMetals; ++m)
        {
            Harmonics a[3], b[3], c[3]; double top[3];
            for (int pos = 0; pos < 3; ++pos)
            {
                a[pos] = metalTHD (*bank, m, 1000.0, -18.0, kFsInternal, pos);
                b[pos] = metalTHD (*bank, m, 1000.0, 0.0, kFsInternal, pos);
                c[pos] = metalTHD (*bank, m, 10000.0, 0.0, kFsInternal, pos);
                top[pos] = dB (bank->magnitude (m, 20000.0, pos) / bank->magnitude (m, 1000.0, pos));
            }
            std::printf ("   %-18s %6.4f/%6.4f/%6.4f %6.4f/%6.4f/%6.4f %6.4f/%6.4f/%6.4f  %+5.2f/%+5.2f/%+5.2f\n", shortName (m).c_str(),
                         100 * a[0].thd, 100 * a[1].thd, 100 * a[2].thd, 100 * b[0].thd, 100 * b[1].thd, 100 * b[2].thd,
                         100 * c[0].thd, 100 * c[1].thd, 100 * c[2].thd, top[0], top[1], top[2]);
            if (! field::isGated (m)) continue;
            ordered &= a[0].thd < a[1].thd && a[1].thd < a[2].thd && b[0].thd < b[1].thd && b[1].thd < b[2].thd;
            belowWorst = std::max (belowWorst, b[0].thd);
            // Eddy corner of the gated winding (R_e / 2πL at the lock point): above it the
            // metal's own eddy currents stop the magnetisation following the signal.
            const auto& gp = bank->gate[field::kOnset][(size_t) m];
            const double corner = gp.Re / (2.0 * design::kPi * gp.L0);
            if (corner >= 3000.0) pastMinRatio = std::min (pastMinRatio, a[2].thd / a[1].thd);
            else { pastMinOther = std::min (pastMinOther, a[2].thd / a[1].thd); slowMetals += " " + shortName (m) + fmt (" %.0f Hz", corner); }
            pastTop = std::min (pastTop, top[2]);
        }
        check (ordered, "J4 every gated metal: Below < Onset < Past (1 kHz, −18 and 0 dBFS)", "");
        check (belowWorst <= 0.2 * kThdBudget, "J5 Below: worst metal at most a fifth of the Onset budget (1 kHz, 0 dBFS)",
               fmt ("(%.4f %%)", 100.0 * belowWorst));
        check (pastMinRatio >= 4.0, "J6 Past: at least 4× Onset's THD at −18 dBFS where the magnetisation follows 1 kHz (eddy corner ≥ 3 kHz)",
               fmt ("(least %.1f×)", pastMinRatio));
        std::printf ("   eddy corner below 3 kHz (the gate works mostly below it; Past/Onset at 1 kHz, −18 dBFS: least %.1f×):%s\n",
                     pastMinOther, slowMetals.c_str());
        check (pastTop >= -0.7, "J7 Past top end within −0.7 dB at 20 kHz", fmt ("(%.2f dB)", pastTop));

        // J8  Musical: THD rises smoothly with level (−42 … −3 dBFS; above that Past's knee is
        //     the owner's choice) and each harmonic sits below the one before it (H2 > H3 > H4
        //     at −6 dBFS, where they are above the −150 dB measurement floor).
        bool rising = true, ladder = true; std::string why;
        for (int m = 1; m < kNumMetals; ++m)
            for (int pos = 0; pos < field::kNumPositions; ++pos)
            {
                double prev = 0.0;
                for (double L = -42.0; L <= -3.0 + 1e-9; L += 3.0)
                {
                    const double t = metalTHD (*bank, m, 1000.0, L, kFsInternal, pos).thd;
                    if (t < prev * 0.98) { rising = false; why += " " + shortName (m) + "/" + field::kPositionNames[pos] + fmt ("@%+.0f", L); }
                    prev = std::max (prev, t);
                }
                if (! field::isGated (m)) continue;
                const auto h = metalTHD (*bank, m, 1000.0, -6.0, kFsInternal, pos);
                const double floorLin = std::pow (10.0, -150.0 / 20.0);
                const bool l23 = h.h2 > h.h3, l34 = h.h4 < floorLin || h.h3 > h.h4;
                if (! (l23 && l34)) { ladder = false; why += " ladder:" + shortName (m) + "/" + field::kPositionNames[pos]; }
            }
        check (rising, "J8 THD rises with level, every metal and position (1 kHz, −42 … −3 dBFS)", why.empty() ? "" : "(" + why + ")");
        check (ladder, "J9 harmonic ladder H2 > H3 > H4 at −6 dBFS, every gated metal and position", "");

        // J10 Programme level and J11 engine vs analytic, every position.
        const auto pink = periodicPink (kFsInternal, 1u << 16, -20.0, 630);
        double worstLvl = 0.0, worstAna = 0.0;
        for (int pos = 0; pos < field::kNumPositions; ++pos)
            for (int m = 0; m < kNumMetals; ++m)
            {
                worstLvl = std::max (worstLvl, std::abs (programmeLevelDB (*bank, m, pink, 3, pos)));
                for (double f : { 20.0, 1000.0, 10000.0, 20000.0 })
                    worstAna = std::max (worstAna, std::abs (dB (gainAt (*bank, m, kFsInternal, f, -40.0, pos)) - dB (bank->magnitude (m, f, pos))));
            }
        check (worstLvl <= 0.01, "J10 programme level within 0.01 dB, every metal and position (pink, −20 dBFS RMS)", fmt ("(worst %.5f dB)", worstLvl));
        check (worstAna < 0.005, "J11 engine matches analytic small-signal model, every position (−40 dBFS)", fmt ("(worst %.5f dB)", worstAna));

        // J12 Seamless position changes (alone, with a metal change, and mid-fade).
        {
            Channel2 ch; ch.prepare (*bank, 14, field::kOnset);
            struct Ev { int n; int metal; int pos; };
            const double fs = kFsInternal, A = std::pow (10.0, -3.0 / 20.0), f = 997.0;
            const int per = (int) (0.05 * fs);
            const Ev evs[] = { { per, 14, 2 }, { 2 * per, 14, 0 }, { 3 * per, 11, 2 }, { 3 * per + per / 4, 7, 0 },
                               { 4 * per, 7, 1 }, { 5 * per, 2, 2 }, { 6 * per, 12, 2 }, { 7 * per, 12, 0 }, { 8 * per, 0, 2 } };
            double prev = 0.0, maxStep = 0.0, maxSteadyStep = 0.0; bool finite = true; size_t e = 0;
            for (int n = 0; n < per * 10; ++n)
            {
                if (e < sizeof (evs) / sizeof (evs[0]) && n == evs[e].n) { ch.select (evs[e].metal, evs[e].pos); ++e; }
                const double y = ch.process (A * std::sin (2.0 * design::kPi * f * n / fs));
                finite &= std::isfinite (y);
                const double st = std::abs (y - prev); prev = y;
                if (n > 2000) { if (ch.isFading()) maxStep = std::max (maxStep, st); else maxSteadyStep = std::max (maxSteadyStep, st); }
            }
            check (finite, "J12 output finite through every Gate change", "");
            check (maxStep <= maxSteadyStep * 1.02, "J13 no clicks on Gate changes: largest step inside fades vs programme",
                   fmt ("(%.5f vs %.5f)", maxStep, maxSteadyStep));
        }

        // J14 Converges exactly: after a Gate round trip the output equals a channel that never moved.
        {
            Channel2 a, b; a.prepare (*bank, 11, field::kOnset); b.prepare (*bank, 11, field::kOnset);
            double worstDiff = 0.0;
            const int N = (int) (0.6 * kFsInternal);
            for (int n = 0; n < N; ++n)
            {
                if (n == 2000) a.select (11, field::kPast);
                if (n == 20000) a.select (11, field::kOnset);
                const double x = 0.4 * std::sin (2.0 * design::kPi * 440.0 * n / kFsInternal);
                const double ya = a.process (x), yb = b.process (x);
                if (n > (int) (0.4 * kFsInternal)) worstDiff = std::max (worstDiff, std::abs (ya - yb));
            }
            check (worstDiff < 1e-9, "J14 Onset → Past → Onset settles back onto the never-moved output", fmt ("(%.2e)", worstDiff));
        }

        // J15 Finite and bounded beyond the Curie crossing, every position.
        {
            bool ok = true; double worstGain = 0.0;
            for (int pos = 0; pos < field::kNumPositions; ++pos)
                for (int m : { 2, 6, 7, 12, 14 })
                    for (double lvl : { 6.0, 18.0, 40.0 })
                    {
                        Channel2 ch; ch.prepare (*bank, m, pos);
                        auto r = runSine (ch, kFsInternal, 1000.0, lvl, 0.2, 0.1);
                        double pk = 0.0;
                        for (double y : r.out) { ok &= std::isfinite (y); pk = std::max (pk, std::abs (y)); }
                        worstGain = std::max (worstGain, pk / std::pow (10.0, lvl / 20.0));
                    }
            check (ok && worstGain < 4.0, "J15 finite and bounded at +6 … +40 dBFS, every position", fmt ("(worst peak gain %+.2f dB)", dB (worstGain)));
        }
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
