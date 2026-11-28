/*
  ==============================================================================
    Superalloy 2 — dumpSuperalloy2.cpp
    Regression renderer. Drives the real plugin processor (oversampling, metal
    crossfades, true bypass) with fixed, platform-independent stimuli and writes
    every output sample as a raw little-endian double, so two builds can be
    compared bit for bit (cmp).

    Only the parameters "metal" and "bypass" are touched, so the same file builds
    against v0.1 and v0.2: in v0.2 the Gate switch stays at its default (Onset),
    which must reproduce v0.1 exactly.

    Usage: dumpSuperalloy2 <out.bin>
  ==============================================================================
*/
#include "PluginProcessor.h"
#include <cstdint>
#include <cstdio>
#include <vector>
#include <cmath>
#include "ConsoleUtf8.h"

namespace
{
    // Portable noise: 64-bit LCG, top 53 bits → [-1, 1).
    struct Lcg
    {
        uint64_t s = 0x5eed5eed12345678ull;
        double next() noexcept
        {
            s = s * 6364136223846793005ull + 1442695040888963407ull;
            return (double) (s >> 11) * (2.0 / 9007199254740992.0) - 1.0;
        }
    };

    void setParam (Superalloy2AudioProcessor& p, const char* id, float value)
    {
        auto* prm = p.apvts.getParameter (id);
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
    }

    template <typename Sample>
    void render (double fs, FILE* out, int& blocks)
    {
        Superalloy2AudioProcessor p;
        p.setPlayConfigDetails (2, 2, fs, 1024);
        p.prepareToPlay (fs, 1024);

        const int total = (int) std::lround (1.5 * fs);
        const int sizes[] = { 512, 37, 1024, 1, 300 };
        struct Event { double t; const char* id; float v; };
        const Event events[] = { { 0.25, "metal", 14.0f }, { 0.50, "metal", 7.0f }, { 0.52, "metal", 11.0f },
                                 { 0.60, "metal", 0.0f },  { 0.80, "bypass", 1.0f }, { 1.00, "bypass", 0.0f },
                                 { 1.20, "metal", 12.0f } };
        Lcg rng;
        juce::AudioBuffer<Sample> buf (2, 1024);
        juce::MidiBuffer midi;
        int pos = 0, k = 0, e = 0;
        std::vector<double> o;
        while (pos < total)
        {
            const int n = std::min (sizes[k++ % 5], total - pos);
            while (e < (int) (sizeof (events) / sizeof (events[0])) && events[e].t * fs <= (double) pos)
            {
                setParam (p, events[e].id, events[e].v);
                ++e;
            }
            buf.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) (pos + i) / fs;
                const double sweep = 2.0 * juce::MathConstants<double>::pi * 20.0 * 1.5 / std::log (1000.0)
                                   * (std::exp (std::log (1000.0) * t / 1.5) - 1.0);
                buf.setSample (0, i, (Sample) (0.3 * rng.next() + 0.2 * std::sin (2.0 * juce::MathConstants<double>::pi * 997.0 * t)));
                buf.setSample (1, i, (Sample) (0.7 * std::sin (sweep)));
            }
            p.processBlock (buf, midi);
            o.clear();
            for (int i = 0; i < n; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    o.push_back ((double) buf.getSample (ch, i));
            std::fwrite (o.data(), sizeof (double), o.size(), out);
            pos += n;
            ++blocks;
        }
        p.releaseResources();
    }
}

int main (int argc, char** argv)
{
    superalloy::tools::useUtf8Console();
    if (argc < 2) { std::printf ("usage: dumpSuperalloy2 <out.bin>\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI juce;
    FILE* out = std::fopen (argv[1], "wb");
    if (out == nullptr) { std::printf ("cannot write %s\n", argv[1]); return 1; }
    int blocks = 0;
    for (double fs : { 44100.0, 96000.0, 352800.0 })
    {
        render<float>  (fs, out, blocks);
        render<double> (fs, out, blocks);
    }
    std::fclose (out);
    std::printf ("wrote %d blocks to %s\n", blocks, argv[1]);
    return 0;
}
