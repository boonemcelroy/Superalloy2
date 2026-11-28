# Superalloy 2 — v0.1

**wavRely Mastering Systems** · VST3 (AAX when the Avid SDK is supplied) · Windows, macOS (universal), Linux · JUCE 9.0.6

Superalloy 2 is the field-effect sequel to Superalloy. The metal-wound 1:10 step-up / 10:1 step-down transformer pair is unchanged from Superalloy 6.4. Its high-voltage windings now sit inside a gate sleeve. A DC gate voltage moves each metal's Curie point until the metal sits just above its **magnetic onset**. The winding then carries a magnetisation: it becomes inductive. The stepped-up audio rides on the gate, so the music moves the metal's magnetism. That is the waveshaping.

The panel has one dropdown (**Metal**), a **Gate** readout showing the voltage that locks the chosen metal at onset, and **Bypass** (true bypass).

---

## 1. The physics, and what we changed about it

Real effects underneath:
- **Chiba et al., Nature Materials 10, 853 (2011):** a gate field of about ±2 MV/cm moves the Curie point of a cobalt film by up to 12 K, switching ferromagnetism on and off at room temperature.
- **Liang et al., Science Advances 4, eaar2030 (2018):** gating makes platinum ferromagnetic.
- A magnetised conductor's internal inductance is µ0·µr/(8π) per metre. Its magnetisation is limited by eddy currents: τ = µσr²/j01².

Laws deleted on purpose (owner's licence: "in the computer just do what you want"):

| ID | Deleted | Why |
|---|---|---|
| DEL-0 | Inductance of the gate supply leads (owner) | The gate follows instantly. |
| DEL-1 | **Electrostatic screening** | In real metal only the top atomic layer feels a gate. With screening gone, the whole winding does. |
| DEL-2 | Side-effects of the gate charge: force, discharge, leakage | The carrier change, which is the field effect itself, stays. |
| DEL-3 | Dielectric breakdown, Paschen, corona | 60 kV across the gate gap. |
| DEL-4 | Self-heating (Joule, magnetocaloric) | 25 °C is held. |
| DEL-5 | Barkhausen noise, magnetostriction | No crackle, no hum. |

Gravity has no role in these electromagnetics, so deleting it changes nothing.

## 2. The gate ladder (gate locked at each metal's onset)

The gap g is how far a metal sits from magnetism at 25 °C:
- **Ni/Co alloys:** g = (T − θ)/T, from the published Curie point or permeability.
- **Pure metals:** g = 1/S, from the Stoner enhancement.

One gate coupling for every metal turns the gap into volts. It is scaled so the most stubborn metal needs exactly 60 kV, and the gate holds every metal at T/T_C = 1.01, just above onset.

| Metal | Gap g | Gate | Basis |
|---|---|---|---|
| Monel 400 | −0.034 | **−2.63 kV** | Curie point 21–49 °C: magnetic at 25 °C with no gate, so the gate pulls it back |
| Waspaloy | 0.147 | +8.29 kV | permeability 1.004 + Curie–Weiss with MP35N's C [A] |
| René 41 | 0.293 | +17.18 kV | permeability < 1.002, bound used as the value [A] |
| Inconel 718 | 0.460 | +27.25 kV | Curie −112 °C |
| Pt-Ir 10 | 0.500 | +29.70 kV | Pt S = 2.2, diluted [A] |
| Rhodium | 0.556 | +33.07 kV | S ≈ 1.8 [A] |
| Iridium | 0.769 | +46.02 kV | S ≈ 1.3 [A] |
| Silver, Copper, Gold | 0.909 | +54.49 kV | Cu S = 1.1; Ag, Au taken equal [A] |
| Inconel 625, Haynes 188, MP35N | ≈ 0.979 | +58.7 kV | MP35N θ = 6.4 K measured; the others by proxy [A] |
| Hastelloy C-276 | 1.000 | **+60.00 kV** | permeability 1.0002, θ = 0 taken [A] |
| Superconductor | — | not gated | the null reference |

**Signal route:**
- The bus is 10× line: 0 dBFS = 173.7 V peak.
- The gate coupling is 4.92 mK of Curie shift per volt, so the audio moves the Curie point **±0.86 K at 0 dBFS** and ±6.8 K at +18 dBFS.
- Negative peaks above **+10.8 dBFS** cross the Curie point: a second, magnetic, ceiling. The output stays bounded (the eddy resistance limits it) and finite (verified to +40 dBFS).

## 3. The DSP

```
host rate ─ (oversample to ≥ 176.4 kHz) ─ DC-free drive ─ Superalloy 6.4 transformer engine (metal winding R, 84 % Ni cores)
          ─ gated winding: L(t) ‖ R_e in the loop ─ skin shelf ─ programme-level match ─ (back down) ─ true bypass ─ out
```

- **Gated winding** (`FieldEffect.h`):
  - L(t) = µ0/(8π) · ℓ · χ(t).
  - χ(t) = χ_lock / D with D = 1 + β·v (Curie–Weiss); past the Curie point, the mean-field 1/(2|D|), rounded at D = 0.
  - R_e = 0.7229 · R_gated: the eddy limit.
  - Trapezoidal integration of the flux linkage λ = L(t)·i_L. Each sample is a linear solve, with no iteration.
- **Where the metal shows:**
  - The eddy limit L/R_e scales with conductivity. Copper's magnetisation follows only the bass (corner about 350 Hz); a superalloy's follows the whole band (about 26 kHz).
  - So:
    - noble metals: harmonics mostly in the bass, top flat;
    - superalloys: harmonics across the band, and a gentle top (−0.24 dB at 20 kHz).
- **Level:** every metal is matched to the superconductor on exact pink noise, 20 Hz – 20 kHz.
- **Oversampling** at 44.1–96 kHz uses linear-phase half-band FIR stages:
  - flat to 20 kHz (measured 0.0000 dB);
  - stopband −120 dB;
  - latency a whole number of samples, with no fractional all-pass: **101 samples at 44.1/48 kHz, 87 at 88.2/96 kHz, none at 176.4 kHz and above.**
- **True bypass:** a 40 ms crossfade. Once settled, the output is the input delayed by the reported latency, bit for bit.

## 4. Owner rulings (26 Nov 2026)

- Magnetism lives in the **winding** (the 84 % Ni core is unchanged).
- Gate **locked at each metal's onset**.
- Waveshaping budget: **0.1 % THD on a 0 dBFS, 1 kHz sine**.
- New repository, loads side by side with Superalloy (plugin code `Sal2`, bundle `com.wavrely.superalloy2`).

## 5. Verification (this build)

| Test | Result |
|---|---|
| verifySuperalloy2 (Linux, GCC 13, 176.4–384 kHz internal) | **ALL TESTS PASSED** (A–I) |
| Worst THD, 0 dBFS / 1 kHz | 0.1000 % (Pt-Ir 10). Superalloys 0.072–0.080 %, Monel 0.096 %, copper 0.006 % |
| THD at −18 dBFS | about 18 dB lower: distortion falls with level |
| Harmonic balance | second harmonic dominates; H3 ≤ −75 dB |
| Programme level vs superconductor (exact pink) | ≤ 0.0003 dB (limit 0.01) |
| Engine vs analytic small-signal model | ≤ 0.0006 dB |
| Superconductor null | −213.6 dB |
| Metal switching | no clicks (largest step 0.01799 vs programme 0.01792) |
| hostcheckSuperalloy2 (built VST3 in JUCE's VST3 host) at 44.1 and 96 kHz float, 48 kHz double, 352.8 kHz float and double | **ALL CHECKS PASSED**: latency reported and aligned, passband flat to 20 kHz, aliasing at 44.1/48 kHz −116 dB, bypass bit-exact, recall |
| pluginval strictness 10, 44.1–352.8 kHz × blocks 1/64/512/4096 | **SUCCESS** |

Reports are in `reports/`.

## 6. Disclosed in writing

1. **The waveshaping strength is invented.** χ_lock = 136 is about 2300× what a real alloy reaches 3 K above onset, calibrated to the owner's 0.1 % budget. Ratios between metals (gate volts, eddy corners, resistance) are physics; the absolute strength is not.
2. **The budget is set at 1 kHz.** Distortion from the superalloys rises with frequency: **0.52 % on a 0 dBFS, 10 kHz sine.** It falls with level, so a −20 dBFS 10 kHz component sits near 0.05 %.
3. **Latency at base rates** (Superalloy 1 had none). There is none at DXD.
4. Only the **voltage route** is modelled. The audio current's own field would saturate the magnetisation only at physically impossible strength, so v0.1 leaves it out. No hysteresis.
5. The gated winding is inserted into the loop after the Superalloy 6.4 network solve, which assumes the cores are open in band.
6. **Monel is magnetic** in Superalloy 2. This reverses the Superalloy 1 ruling.
7. Hosts below 44.1 kHz run at 4×, internally below 176.4 kHz.
8. The Newton tolerance in the 6.4 engine is now relative (the fix offered in the 6.4 field study). It is identical wherever |x| ≤ 1 V.

## 7. Build

**Windows (VS 2026):** run `build_windows.cmd` from the repository folder, or double-click it.
```
build_windows.cmd                 build Release x64, then run every check
build_windows.cmd install         ...then install (Administrator command prompt)
build_windows.cmd clean           delete build-win first
build_windows.cmd nohostcheck     skip the host check
build_windows.cmd nopluginval     skip pluginval
```
- **Checks the tools first:** Visual Studio 2026 with the C++ workload, a CMake that has the `Visual Studio 18 2026` generator (CMake 4.2+; Visual Studio's own copy first, then PATH), JUCE 9 at `C:\Dev\JUCE`.
- **Builds** into `build-win` and **tests what it built:** `verifySuperalloy2`, `hostcheckSuperalloy2` (the built VST3 in a VST3 host) and pluginval strictness 10 at 44.1–352.8 kHz × blocks 1/64/512/4096, if `pluginval.exe` is found.
- **Reports** go to `reports\windows\` (configure, build log, verify, hostcheck, pluginval, summary).
- **install** copies the tested `Superalloy 2.vst3` to `C:\Program Files\Common Files\VST3\` only if every check passed, then confirms the installed binary is byte-identical to the tested one.
- **Settings** (set before running): `JUCE_DIR` (your JUCE 9 folder, or `fetch` to download 9.0.6), `AAX_SDK` (adds AAX; needs PACE signing), `PLUGINVAL` (path to pluginval.exe).

Manual equivalent:
```
cmake -S . -B build-win -G "Visual Studio 18 2026" -A x64 -DWAVRELY_JUCE_DIR=C:/Dev/JUCE -DWAVRELY_BUILD_HOSTCHECK=ON
cmake --build build-win --config Release --parallel
build-win\Release\verifySuperalloy2.exe
build-win\hostcheckSuperalloy2_artefacts\Release\hostcheckSuperalloy2.exe "build-win\Superalloy2_artefacts\Release\VST3\Superalloy 2.vst3"
```

**macOS:** `.github/workflows/macos.yml` builds the universal VST3 and runs all three checks on Apple Silicon and Intel.

**Linux:**
```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DWAVRELY_BUILD_HOSTCHECK=ON
cmake --build build
```

**Tools:**
- `verifySuperalloy2 --calibrate` re-solves χ_lock.
- `-DWAVRELY_BUILD_SNAPSHOT=ON` builds the GUI snapshot tool.

## Sources

- Chiba et al., *Nature Materials* 10, 853 (2011), doi 10.1038/nmat3130; MRS Bulletin 36, 953 (2011).
- Liang et al., *Science Advances* 4, eaar2030 (2018); arXiv 1802.04448.
- Zwierzycki et al., cond-mat/0402088, Table III (Stoner enhancement: Cu 1.1, Pt 2.2).
- Special Metals bulletins: Monel 400, Inconel 718 (SMC-045), Inconel 625, Waspaloy (SMC-011). Haynes R-41 datasheet. K-Tube MP35N datasheet.
- Lu et al., arXiv 1704.04275 (MP35N Curie–Weiss fit).
- Giant magneto-impedance: arXiv physics/0208035.
- Superalloy 6.4 sources (Whitlock/Jensen, Lundahl, Sowter, Cinemag, metal datasheets): see the Superalloy repository.
