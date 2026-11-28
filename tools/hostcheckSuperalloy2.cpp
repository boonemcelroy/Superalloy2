/*
  ==============================================================================
    Superalloy 2 — hostcheckSuperalloy2.cpp
    End-to-end check of the BUILT plugin binary, loaded the way a DAW loads it
    (JUCE's VST3 host), driven only through its exported parameters.

      1. The plugin loads and exports Metal, Gate (Below / Onset / Past, default
         Onset) and Bypass, and the host recognises Bypass as the plugin's bypass
         parameter (VST3 kIsBypass).
      2. Latency: reported to the host (oversampling below 176.4 kHz, none at
         or above), and the processed path is time-aligned with it.
      3. Engaged, the plugin changes the signal; Metal reaches the DSP.
      4. Bypass On: after the 40 ms crossfade the output equals the input,
         delayed by exactly the reported latency, bit for bit.
      5. Bypass Off: the output is identical to a second instance that was
         never bypassed (the engine kept running), and neither fade clicks.
      6. Saved state recalls Metal and Bypass in a new instance.
      7. Gate reaches the DSP (distortion Below < Onset < Past), changes without
         clicks, is recalled from saved state, and a v0.1 state (no Gate) recalls
         Onset.

    Usage: hostcheckSuperalloy2 <path/to/Superalloy 2.vst3>
    Exit code 0 = all checks passed.
  ==============================================================================
*/
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

#include "ConsoleUtf8.h"

namespace
{
    int failures = 0;

    void check (bool ok, const char* what, const juce::String& detail)
    {
        std::printf ("  [%s] %s  %s\n", ok ? "PASS" : "FAIL", what, detail.toRawUTF8());
        if (! ok) ++failures;
    }

    juce::AudioProcessorParameter* findParam (juce::AudioPluginInstance& p, const juce::String& name)
    {
        for (auto* q : p.getParameters())
            if (q->getName (64) == name)
                return q;
        return nullptr;
    }

    // Two independent channels of band-limited pink noise, -18 dBFS RMS: 600 log-spaced
    // tones from 20 Hz to 18 kHz with 1/f power and random phases. Band-limited so the
    // same test means the same thing at 44.1 kHz (where the oversampling filters must
    // roll off above 20 kHz) and at 352.8 kHz.
    std::vector<std::vector<double>> makeNoise (int n, double fs, unsigned seed)
    {
        std::vector<std::vector<double>> out (2, std::vector<double> ((size_t) n, 0.0));
        std::mt19937_64 rng (seed);
        std::uniform_real_distribution<double> ph (0.0, 2.0 * juce::MathConstants<double>::pi);
        for (auto& ch : out)
        {
            constexpr int kTones = 600;
            for (int k = 0; k < kTones; ++k)
            {
                const double f = 20.0 * std::pow (18000.0 / 20.0, (double) k / (kTones - 1));
                const double a = 1.0;                        // log spacing: equal power per tone = 1/f density
                const double p = ph (rng), w = 2.0 * juce::MathConstants<double>::pi * f / fs;
                const double c = std::cos (w), s1 = std::sin (w);
                double re = std::cos (p), im = std::sin (p);     // rotating phasor
                for (auto& v : ch)
                {
                    v += a * re;
                    const double nre = re * c - im * s1; im = re * s1 + im * c; re = nre;
                }
            }
            double ss = 0; for (auto v : ch) ss += v * v;
            const double k = std::pow (10.0, -18.0 / 20.0) / std::sqrt (ss / n);
            for (auto& v : ch) v *= k;
        }
        return out;
    }

    // Gain of the plugin at f (sine, latency-compensated), relative to its gain at 1 kHz.
    template <typename Sample>
    double passbandDB (juce::AudioPluginInstance& p, double fs, int block, double f)
    {
        const int n = (int) (0.5 * fs) / block * block, L = p.getLatencySamples();
        std::vector<std::vector<double>> in (2, std::vector<double> ((size_t) n)), out = in;
        for (int i = 0; i < n; ++i) in[0][(size_t) i] = in[1][(size_t) i] = 0.25 * std::sin (2.0 * juce::MathConstants<double>::pi * f * i / fs);
        for (int start = 0; start < n; start += block)
        {
            juce::AudioBuffer<Sample> buf (2, block);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) buf.setSample (c, i, (Sample) in[(size_t) c][(size_t) (start + i)]);
            juce::MidiBuffer midi; p.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) out[(size_t) c][(size_t) (start + i)] = (double) buf.getSample (c, i);
        }
        double so = 0, si = 0;
        for (int i = n / 2; i < n; ++i) { so += out[0][(size_t) i] * out[0][(size_t) i]; si += in[0][(size_t) (i - L)] * in[0][(size_t) (i - L)]; }
        return 10.0 * std::log10 (so / si);
    }

    // Residual after removing a least-squares sine fit at f (everything that is not the fundamental).
    template <typename Sample>
    double nonFundamentalDB (juce::AudioPluginInstance& p, double fs, int block, double f, double amp)
    {
        const int n = (int) (0.5 * fs) / block * block;
        std::vector<double> y ((size_t) n);
        for (int start = 0; start < n; start += block)
        {
            juce::AudioBuffer<Sample> buf (2, block);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i)
                buf.setSample (c, i, (Sample) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * f * (start + i) / fs)));
            juce::MidiBuffer midi; p.processBlock (buf, midi);
            for (int i = 0; i < block; ++i) y[(size_t) (start + i)] = (double) buf.getSample (0, i);
        }
        double cc = 0, ss = 0, sc = 0, yc = 0, ys = 0;
        for (int i = n / 2; i < n; ++i)
        {
            const double ph = 2.0 * juce::MathConstants<double>::pi * f * i / fs, c = std::cos (ph), s1 = std::sin (ph);
            cc += c * c; ss += s1 * s1; sc += s1 * c; yc += y[(size_t) i] * c; ys += y[(size_t) i] * s1;
        }
        const double det = cc * ss - sc * sc, a = (yc * ss - ys * sc) / det, b = (ys * cc - yc * sc) / det;
        double res = 0, fund = 0;
        for (int i = n / 2; i < n; ++i)
        {
            const double ph = 2.0 * juce::MathConstants<double>::pi * f * i / fs, m = a * std::cos (ph) + b * std::sin (ph);
            res += (y[(size_t) i] - m) * (y[(size_t) i] - m); fund += m * m;
        }
        return 10.0 * std::log10 (std::max (res, 1e-300) / fund);
    }

    template <typename Sample>
    void runBlock (juce::AudioPluginInstance& p, const std::vector<std::vector<double>>& in,
                   std::vector<std::vector<double>>& out, int start, int n)
    {
        juce::AudioBuffer<Sample> buf (2, n);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                buf.setSample (c, i, (Sample) in[(size_t) c][(size_t) (start + i)]);
        juce::MidiBuffer midi;
        p.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                out[(size_t) c][(size_t) (start + i)] = (double) buf.getSample (c, i);
    }

    // b is read lag samples earlier than a (lag = the plugin's reported latency).
    double residualDB (const std::vector<std::vector<double>>& a, const std::vector<std::vector<double>>& b, int from, int to, int lag = 0)
    {
        double e = 0, s = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = std::max (from, lag); i < to; ++i)
            {
                const double d = a[(size_t) c][(size_t) i] - b[(size_t) c][(size_t) (i - lag)];
                e += d * d; s += b[(size_t) c][(size_t) (i - lag)] * b[(size_t) c][(size_t) (i - lag)];
            }
        return 10.0 * std::log10 (std::max (e, 1e-300) / s);
    }

    double maxAbsDiff (const std::vector<std::vector<double>>& a, const std::vector<std::vector<double>>& b, int from, int to, int lag = 0)
    {
        double m = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = std::max (from, lag); i < to; ++i)
                m = std::max (m, std::abs (a[(size_t) c][(size_t) i] - b[(size_t) c][(size_t) (i - lag)]));
        return m;
    }

    // Lag (0 … maxLag) that best aligns output a with input b.
    int bestLag (const std::vector<std::vector<double>>& a, const std::vector<std::vector<double>>& b, int from, int to, int maxLag)
    {
        int best = 0; double bestR = 1e300;
        for (int lag = 0; lag <= maxLag; ++lag)
        {
            const double r = residualDB (a, b, from, to, lag);
            if (r < bestR) { bestR = r; best = lag; }
        }
        return best;
    }

    double maxStep (const std::vector<std::vector<double>>& a, int from, int to)
    {
        double m = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = std::max (1, from); i < to; ++i)
                m = std::max (m, std::abs (a[(size_t) c][(size_t) i] - a[(size_t) c][(size_t) (i - 1)]));
        return m;
    }

    std::unique_ptr<juce::AudioPluginInstance> load (juce::VST3PluginFormat& fmt, const juce::PluginDescription& d,
                                                     double fs, int block, bool dbl)
    {
        juce::String err;
        auto p = fmt.createInstanceFromDescription (d, fs, block, err);
        if (p == nullptr) { std::printf ("  load failed: %s\n", err.toRawUTF8()); return nullptr; }
        if (dbl) p->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
        p->prepareToPlay (fs, block);
        return p;
    }

    template <typename Sample>
    void runSuite (juce::VST3PluginFormat& fmt, const juce::PluginDescription& desc, double fs, int block)
    {
        const bool dbl = std::is_same_v<Sample, double>;
        std::printf ("\n%.1f kHz, block %d, %s precision\n", fs / 1000.0, block, dbl ? "double" : "single");

        auto a = load (fmt, desc, fs, block, dbl);    // the instance under test
        auto r = load (fmt, desc, fs, block, dbl);    // reference: never bypassed
        if (a == nullptr || r == nullptr) { check (false, "Plugin loads", "createInstanceFromDescription failed"); return; }
        if (dbl && ! a->isUsingDoublePrecision()) { std::printf ("  (host path is single precision only; skipped)\n"); return; }

        auto* metalA = findParam (*a, "Metal");   auto* metalR = findParam (*r, "Metal");
        auto* gateA  = findParam (*a, "Gate");
        auto* bypA   = a->getBypassParameter();
        check (metalA != nullptr && gateA != nullptr && findParam (*a, "Bypass") != nullptr && findParam (*a, "Contour") == nullptr
                   && a->getParameters().size() == 3,
               "Exports Metal, Gate and Bypass (no Contour)", juce::String (a->getParameters().size()) + " parameters");
        check (gateA != nullptr && gateA->getNumSteps() == 3 && gateA->getCurrentValueAsText() == "Onset",
               "Gate: three positions, default Onset", gateA != nullptr ? gateA->getCurrentValueAsText() : juce::String ("missing"));
        check (bypA != nullptr && bypA->getName (64) == "Bypass",
               "Host sees Bypass as the plugin's bypass (VST3 kIsBypass)", bypA != nullptr ? bypA->getName (64) : "none");
        if (metalA == nullptr || bypA == nullptr || metalR == nullptr) return;

        const int L = a->getLatencySamples();
        const bool expectOS = fs < 170000.0;
        check (expectOS ? L > 0 : L == 0, expectOS ? "Reports the oversampling latency" : "Reports zero latency (no oversampling)",
               juce::String (L) + " samples");

        const int n = (int) (4.0 * fs);
        auto in = makeNoise (n, fs, 2026u);
        for (auto& ch : in)                 // the host buffer holds Sample: compare against exactly what went in
            for (auto& v : ch) v = (double) (Sample) v;
        std::vector<std::vector<double>> oa (2, std::vector<double> ((size_t) n)), orf = oa;
        const int fade = (int) std::lround (0.040 * fs);
        auto blockStart = [block] (double t) { return ((int) t / block) * block; };
        const int t1 = blockStart (fs), t2 = blockStart (2.0 * fs), t3 = blockStart (3.0 * fs), tState = blockStart (2.5 * fs);
        std::unique_ptr<juce::AudioPluginInstance> c;

        for (int start = 0; start < n; start += block)
        {
            const int len = std::min (block, n - start);
            if (start == t1)        // Metal -> René 41 (both instances)
                for (auto* p : { metalA, metalR }) p->setValueNotifyingHost (14.0f / 14.0f);
            if (start == t2) bypA->setValueNotifyingHost (1.0f);
            if (start == t3) bypA->setValueNotifyingHost (0.0f);
            if (start == tState)
            {
                juce::MemoryBlock state;
                a->getStateInformation (state);
                juce::String err;
                c = fmt.createInstanceFromDescription (desc, fs, block, err);
                if (c != nullptr) c->setStateInformation (state.getData(), (int) state.getSize());
            }
            runBlock<Sample> (*a, in, oa, start, len);
            runBlock<Sample> (*r, in, orf, start, len);
        }

        const int lag = bestLag (oa, in, (int) (0.5 * fs), t1, std::max (64, 2 * L));
        check (lag == L, "Processed path is aligned with the reported latency", "best alignment " + juce::String (lag) + " samples");

        const double rDefault = residualDB (oa, in, (int) (0.5 * fs), t1, L);
        const double rRene    = residualDB (oa, in, (int) (1.5 * fs), t2, L);
        check (rDefault > -120.0 && rDefault < -30.0, "Engaged: Copper changes the signal, subtly",
               juce::String (rDefault, 1) + " dB residual vs delayed input");
        check (rRene > rDefault + 10.0, "Metal reaches the DSP (René 41)",
               juce::String (rRene, 1) + " dB residual vs delayed input; Metal reads \"" + metalA->getCurrentValueAsText() + "\"");

        {
            auto s = load (fmt, desc, fs, block, dbl);
            if (s != nullptr)
            {
                findParam (*s, "Metal")->setValueNotifyingHost (0.0f);      // superconductor: the DSP is a null
                const double ref = passbandDB<Sample> (*s, fs, block, 1000.0);
                double worst = 0.0; juce::String detail;
                for (double f : { 20.0, 10000.0, 18000.0, 20000.0 })
                {
                    const double g = passbandDB<Sample> (*s, fs, block, f) - ref;
                    worst = std::max (worst, std::abs (g));
                    detail << juce::String (f / 1000.0, 2) << " kHz " << juce::String (g, 4) << " dB  ";
                }
                check (worst <= 0.01, "Passband flat to 20 kHz (superconductor = oversampling + null)", detail);
            }
        }

        if (fs < 60000.0)
        {
            // Every harmonic of 15 kHz lies above the host Nyquist, so whatever remains
            // after removing the fundamental is aliasing (plus the engine's own floor).
            auto s = load (fmt, desc, fs, block, dbl);
            if (s != nullptr)
            {
                findParam (*s, "Metal")->setValueNotifyingHost (1.0f);       // René 41, the brightest distortion
                const double r = nonFundamentalDB<Sample> (*s, fs, block, 15000.0, 1.0);
                check (r < -100.0, "Aliasing suppressed (René 41, 15 kHz, 0 dBFS)", "non-fundamental residual " + juce::String (r, 1) + " dB");
            }
        }

        // ---- Gate (v0.2)
        if (gateA != nullptr)
        {
            auto withGate = [&] (int pos) -> std::unique_ptr<juce::AudioPluginInstance>
            {
                auto s = load (fmt, desc, fs, block, dbl);
                if (s != nullptr)
                {
                    findParam (*s, "Metal")->setValueNotifyingHost (1.0f);                 // René 41
                    findParam (*s, "Gate")->setValueNotifyingHost ((float) pos / 2.0f);
                }
                return s;
            };
            double nf[3] = {};
            bool ok = true;
            for (int pos = 0; pos < 3; ++pos)
                if (auto s = withGate (pos)) nf[pos] = nonFundamentalDB<Sample> (*s, fs, block, 1000.0, 0.5); else ok = false;
            check (ok && nf[0] < nf[1] - 6.0 && nf[1] < nf[2] - 6.0, "Gate reaches the DSP: distortion Below < Onset < Past (René 41, 1 kHz, -6 dBFS)",
                   juce::String (nf[0], 1) + " / " + juce::String (nf[1], 1) + " / " + juce::String (nf[2], 1) + " dB");

            if (fs < 60000.0)
                if (auto s = withGate (2))
                {
                    const double ra = nonFundamentalDB<Sample> (*s, fs, block, 15000.0, 1.0);
                    check (ra < -100.0, "Aliasing suppressed in Past (René 41, 15 kHz, 0 dBFS)", "non-fundamental residual " + juce::String (ra, 1) + " dB");
                }

            // Gate changes while playing: Onset -> Past -> Below, no clicks
            if (auto s = withGate (1))
            {
                const int m = (int) (2.0 * fs);
                std::vector<std::vector<double>> og (2, std::vector<double> ((size_t) m));
                const int g1 = blockStart (0.8 * fs), g2 = blockStart (1.4 * fs);
                for (int start = 0; start < m; start += block)
                {
                    if (start == g1) findParam (*s, "Gate")->setValueNotifyingHost (1.0f);
                    if (start == g2) findParam (*s, "Gate")->setValueNotifyingHost (0.0f);
                    runBlock<Sample> (*s, in, og, start, std::min (block, m - start));
                }
                const double sf = std::max (maxStep (og, g1 - block, g1 + fade + 2 * block), maxStep (og, g2 - block, g2 + fade + 2 * block));
                const double sr = std::max (maxStep (og, (int) (0.2 * fs), g1 - block), maxStep (in, 0, m));
                check (sf <= sr * 1.05, "No click on Gate changes (Onset -> Past -> Below)",
                       "max step in fades " + juce::String (sf, 5) + " vs programme " + juce::String (sr, 5));
            }

            // Gate recall, and a v0.1 session (no Gate in its state) recalls Onset
            if (auto s = withGate (2))
            {
                juce::MemoryBlock st;
                s->getStateInformation (st);
                juce::String err;
                auto t = fmt.createInstanceFromDescription (desc, fs, block, err);
                if (t != nullptr) t->setStateInformation (st.getData(), (int) st.getSize());
                auto* gt = t != nullptr ? findParam (*t, "Gate") : nullptr;
                check (gt != nullptr && gt->getCurrentValueAsText() == "Past", "Saved state recalls Gate (Past)",
                       gt != nullptr ? gt->getCurrentValueAsText() : juce::String ("?"));

                // A session saved by v0.1: the plugin's state has Metal and Bypass only. Built in
                // the host's own format (VST3PluginState, IComponent = plugin state + the JUCE
                // VST3 wrapper's private-data trailer), so it reaches the plugin as a DAW sends it.
                juce::XmlElement v01 ("Superalloy2");
                for (auto [id, v] : { std::pair<const char*, const char*> { "metal", "14.0" }, { "bypass", "0.0" } })
                {
                    auto* e = v01.createNewChildElement ("PARAM");
                    e->setAttribute ("id", id); e->setAttribute ("value", v);
                }
                juce::MemoryBlock comp;
                juce::AudioProcessor::copyXmlToBinary (v01, comp);
                juce::MemoryOutputStream trailer;
                trailer.writeInt64 (0); trailer.writeInt64 (0); trailer << "JUCEPrivateData";
                comp.append (trailer.getData(), trailer.getDataSize());
                juce::MemoryBlock hostState;
                s->getStateInformation (hostState);
                bool built = false;
                if (auto head = juce::AudioProcessor::getXmlFromBinary (hostState.getData(), (int) hostState.getSize()))
                    if (auto* ic = head->getChildByName ("IComponent"))
                    {
                        ic->deleteAllTextElements();
                        ic->addTextElement (comp.toBase64Encoding());
                        hostState.reset();
                        juce::AudioProcessor::copyXmlToBinary (*head, hostState);
                        built = true;
                    }
                if (built)
                    s->setStateInformation (hostState.getData(), (int) hostState.getSize());   // instance currently on Past
                auto* gs = findParam (*s, "Gate"); auto* ms = findParam (*s, "Metal");
                check (gs->getCurrentValueAsText() == "Onset" && ms->getCurrentValueAsText().contains ("41"),
                       "A v0.1 session (no Gate) recalls Onset, even into an instance set to Past",
                       ms->getCurrentValueAsText() + " / Gate " + gs->getCurrentValueAsText());
            }
        }

        const double byp = maxAbsDiff (oa, in, t2 + fade + block, t3, L);
        check (byp == 0.0, "Bypass On: output == input delayed by the latency, bit for bit", "max |out - in| = " + juce::String (byp));

        const double re = maxAbsDiff (oa, orf, t3 + fade + block, n);
        check (re == 0.0, "Bypass Off: identical to an instance never bypassed", "max |diff| = " + juce::String (re));

        const double stepFade = std::max (maxStep (oa, t2 - block, t2 + fade + 2 * block), maxStep (oa, t3 - block, t3 + fade + 2 * block));
        const double stepRef  = std::max (maxStep (orf, 0, n), maxStep (in, 0, n));
        check (stepFade <= stepRef * 1.05, "No click entering or leaving bypass",
               "max step in fades " + juce::String (stepFade, 5) + " vs programme " + juce::String (stepRef, 5));

        if (c != nullptr)
        {
            auto* bc = c->getBypassParameter();
            auto* mc = findParam (*c, "Metal");
            const bool ok = bc != nullptr && mc != nullptr && bc->getValue() >= 0.5f && mc->getCurrentValueAsText().contains ("41");
            check (ok, "Saved state recalls Metal and Bypass",
                   (mc ? mc->getCurrentValueAsText() : juce::String ("?")) + " / Bypass " + (bc ? juce::String (bc->getValue(), 0) : juce::String ("?")));

            if (dbl) c->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
            c->prepareToPlay (fs, block);
            std::vector<std::vector<double>> oc (2, std::vector<double> ((size_t) n));
            for (int start = 0; start < (int) fs; start += block)
                runBlock<Sample> (*c, in, oc, start, std::min (block, (int) fs - start));
            const int Lc = c->getLatencySamples();
            const double d = maxAbsDiff (oc, in, Lc, (int) fs, Lc);
            check (d == 0.0, "Recalled instance is bypassed from its first sample", "max |out - in| = " + juce::String (d));
        }
        else
            check (false, "Saved state recalls Metal and Bypass", "could not create a third instance");
    }
}

int main (int argc, char** argv)
{
    superalloy::tools::useUtf8Console();
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::printf ("usage: hostcheckSuperalloy2 <Superalloy 2.vst3>\n"); return 2; }
    const juce::String path = juce::File (juce::String (argv[1])).getFullPathName();

    juce::VST3PluginFormat fmt;
    juce::OwnedArray<juce::PluginDescription> types;
    fmt.findAllTypesForFile (types, path);
    std::printf ("Superalloy 2 host check: %s\n", path.toRawUTF8());
    check (types.size() == 1, "VST3 found and described", types.isEmpty() ? juce::String ("no types")
                                                          : types[0]->name + " " + types[0]->version + " by " + types[0]->manufacturerName);
    if (types.isEmpty()) return 1;

    runSuite<float>  (fmt, *types[0], 44100.0, 441);
    runSuite<float>  (fmt, *types[0], 96000.0, 512);
    runSuite<double> (fmt, *types[0], 48000.0, 480);
    runSuite<float>  (fmt, *types[0], 352800.0, 512);
    runSuite<double> (fmt, *types[0], 352800.0, 512);

    std::printf ("\nRESULT: %s (%d failure%s)\n", failures == 0 ? "ALL CHECKS PASSED" : "FAILURES", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
