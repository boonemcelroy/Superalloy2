/*
  ==============================================================================
    Superalloy 2 — FieldEffect.h
    The field-effect transformer: the high-voltage windings (T1 secondary +
    T2 primary) sit inside a coaxial gate sleeve. A DC gate voltage moves the
    winding metal's Curie point until the metal sits just above its magnetic
    onset; the metal then carries a magnetisation, so the winding gains an
    internal inductance ("the superalloys become inductant").

    Real physics underneath [D]:
      • Chiba et al., Nature Materials 10, 853 (2011): a gate field of about
        ±2 MV/cm moves the Curie point of a cobalt film by up to 12 K and turns
        ferromagnetism on and off isothermally (≈ ±0.012 e per Co atom).
      • Liang et al., Science Advances 4, eaar2030 (2018): ionic gating makes
        platinum ferromagnetic.
      • Internal inductance of a round conductor: µ0·µr / (8π) per metre.
        Magnetisation inside a conductor is limited by eddy currents: first
        diffusion mode of a cylinder, τ = µ σ r² / j01², j01 = 2.40483.

    Physics edits (owner's licence) [DEL]:
      DEL-0  gate supply leads have zero inductance (owner)
      DEL-1  electrostatic screening deleted: the gate reaches every atom of the
             winding, not only the surface layer (in reality only films a few
             atoms thick respond)
      DEL-2  electrostatic side-effects of the gate charge deleted (force between
             gate and winding, discharge, leakage); the carrier change stays
      DEL-3  dielectric breakdown, Paschen and corona deleted (60 kV gate)
      DEL-4  self-heating (Joule, magnetocaloric) deleted: 25 °C held
      DEL-5  Barkhausen noise and magnetostriction deleted
      Gravity: no role in these electromagnetics; deleting it changes nothing.

    The circuit (line-referred, cores open in band — the Superalloy 6.4 network
    is solved first by TransformerEngine; this stage inserts the gated winding's
    extra impedance into the same loop):

        v ──[ Z_g = L(t) ‖ R_e ]──[ R_loop = windings + R_L ]── (output = v − v_g)

      L(t) = L_unit · χ(t)     L_unit = µ0/(8π) · length of the gated windings  [P]
      R_e  = (j01²/8) · R_gated                                                 [P]
             (L / R_e = τ, the eddy limit: copper's magnetisation follows only the
              bass, a superalloy's follows the whole band)
      χ(t) = χ_lock · w(D),  D = (T − T_C(t)) / (T − T_C,lock) = 1 + β·v(t)     [P]
             w(D) = 1/D in the paramagnet; 1/(2|D|) past the Curie point (mean
             field); rounded at D = 0 by D_r [A]
      β    = step-up / (gate coupling · lock margin): the stepped-up audio rides
             on the gate and moves the Curie point with the music (even order).

    The gate is locked at each metal's own onset (owner ruling): the gate voltage
    is (gap − lock margin) × one gate coupling, scaled so the most stubborn metal
    (Hastelloy C-276) needs exactly 60 kV.

    Labels: [D] published  [P] standard equation  [A] assumption  [INV] invention
  ==============================================================================
*/
#pragma once

#include "TransformerDesign.h"
#include <algorithm>
#include <cmath>
#include <complex>

namespace superalloy::field
{
    using namespace design;

    //---------------------------------------------------------------- constants
    inline constexpr double kGateMaxVolts = 60000.0;   // owner: the ladder reaches 60 kV
    inline constexpr double kLockT        = 1.01;      // [A] lock point T / T_C (≈ 2.95 K above onset)
    inline constexpr double kRounding     = 0.05;      // [A] D_r: finite-field rounding of the critical point
    inline constexpr double kJ01          = 2.404825557695773;
    inline constexpr double kEddyFactor   = kJ01 * kJ01 / 8.0;   // [P] R_e / R_dc = 0.7229

    // [INV: scale] Susceptibility of every metal at the lock point. Real alloys at
    // 3 K above onset reach χ ≈ 0.06 (MP35N's Curie constant); the waveshaping
    // needs ≈ 2300× that. Calibrated (verifySuperalloy2 --calibrate, 176.4 kHz) so
    // the worst metal gives 0.1 % THD on a 0 dBFS, 1 kHz sine (owner ruling).
    inline constexpr double kChiLock = 136.0873170;
    // Only verifySuperalloy2 --calibrate changes this (single-threaded, before any bank is built).
    inline double chiLock = kChiLock;

    //------------------------------------------------------------- the ladder
    inline constexpr double lockMargin() noexcept { return 1.0 - 1.0 / kLockT; }   // gap at the lock point

    inline double maxGap() noexcept
    {
        double g = 0.0;
        for (int m = 0; m < kNumMetals; ++m)
            if (m != kSuperconductor) g = std::max (g, kMetals[(size_t) m].magneticGap);
        return g;
    }

    // [P] volts of gate per unit of gap: one coupling for every metal [A].
    inline double gateCoupling() noexcept { return kGateMaxVolts / (maxGap() - lockMargin()); }

    inline bool isGated (int m) noexcept { return m != kSuperconductor; }

    // Gate voltage that holds metal m at its lock point (negative: pulls it back
    // out of magnetism, as for Monel at 25 °C).
    inline double gateVolts (int m) noexcept
    {
        return isGated (m) ? gateCoupling() * (kMetals[(size_t) m].magneticGap - lockMargin()) : 0.0;
    }

    // [P] kelvin of Curie-point shift per volt between gate and winding.
    inline double kelvinPerVolt() noexcept { return gap::kOperatingK / gateCoupling(); }

    // [P] β: relative change of (T − T_C) per LINE volt (the bus is ×kStepUp).
    inline double beta() noexcept { return kStepUp / (gateCoupling() * lockMargin()); }

    // Shared shape: χ / χ_lock as a function of D (1 at the lock point).
    inline double susceptibilityShape (double D) noexcept
    {
        const double r = kRounding;
        return (0.75 + 0.25 * std::tanh (D / r)) / std::sqrt (D * D + r * r);
    }

    //---------------------------------------------------------- the winding
    // [P] length of the gated windings at the Superalloy geometry (AWG 18):
    // R = ρ ℓ / A with the copper reference resistances, identical for every metal.
    inline double gatedLength() noexcept
    {
        const double area = kPi * kWireRadius * kWireRadius;
        return (kRsCopper + kRpCopper) * area / kRhoCopper;
    }
    inline double inductancePerUnitChi() noexcept { return kMu0 / (8.0 * kPi) * gatedLength(); }

    struct Params
    {
        bool   gated = false;
        double beta = 0.0;      // per line volt
        double L0 = 0.0;        // H, L_unit · χ_lock
        double Re = 0.0;        // Ω, eddy resistance
        double Rloop = 1.0;     // Ω, windings + load
        double invRloop = 1.0;
        double kk = 0.0;        // (T/2) · (R_e ‖ R_loop)
        double halfT = 0.0;
        double vgScale = 0.0;   // R_e / (1 + R_e / R_loop)

        void prepare (int m, double fs) noexcept
        {
            gated = isGated (m);
            const auto w = windingFor (m);
            Rloop = 2.0 * (w.Rp + w.Rs) + kRLoad;
            invRloop = 1.0 / Rloop;
            if (! gated) return;
            beta = field::beta();
            L0 = inductancePerUnitChi() * chiLock;
            Re = kEddyFactor * (w.Rs + w.Rp);
            halfT = 0.5 / fs;
            const double Rpar = Re * Rloop / (Re + Rloop);
            kk = halfT * Rpar;
            vgScale = Re / (1.0 + Re / Rloop);
        }

        // Small-signal transfer at the lock point (analytic; s = jω).
        std::complex<double> smallSignal (double hz) const noexcept
        {
            if (! gated) return { 1.0, 0.0 };
            const std::complex<double> sL (0.0, 2.0 * kPi * hz * L0);
            const auto Zg = sL * Re / (Re + sL);
            return Rloop / (Rloop + Zg);
        }
    };

    //---------------------------------------------------------------- stage
    // Trapezoidal (A-stable) integration of the flux linkage λ = L(t)·i_L.
    // L(t) depends on the stage's own input voltage, so each sample is a
    // linear solve: no iteration, exact to the integration rule.
    class Winding
    {
    public:
        void configure (const Params& p) noexcept { prm = &p; }
        void reset() noexcept { lam = 0.0; vgPrev = 0.0; }

        // Approximate steady state for input v (used when a metal is switched in).
        void primeFrom (double v) noexcept
        {
            if (prm == nullptr || ! prm->gated) { reset(); return; }
            lam = inductance (v) * v * prm->invRloop;
            vgPrev = 0.0;
        }

        double inductance (double v) const noexcept
        {
            return prm->L0 * susceptibilityShape (1.0 + prm->beta * v);
        }

        double process (double v) noexcept
        {
            if (prm == nullptr || ! prm->gated) return v;
            const double L = inductance (v);
            const double base = lam + prm->halfT * vgPrev;
            const double iL = (base + prm->kk * v * prm->invRloop) / (L + prm->kk);
            const double vg = prm->vgScale * (v * prm->invRloop - iL);
            lam = L * iL;
            vgPrev = vg;
            if (! std::isfinite (vg)) { reset(); return v; }   // never emit non-finite audio
            return v - vg;
        }

    private:
        const Params* prm = nullptr;
        double lam = 0.0, vgPrev = 0.0;
    };
}
