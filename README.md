# Superalloy 2 — v0.2

**wavRely Mastering Systems** · VST3 · Audio Unit (macOS) · AAX when the Avid SDK is supplied · Windows, macOS (universal), Linux · JUCE 9.0.6

Superalloy 2 is the field-effect sequel to Superalloy. The metal-wound 1:10 step-up / 10:1 step-down transformer pair is unchanged from Superalloy 6.4. Its high-voltage windings now sit inside a gate sleeve. A DC gate voltage moves each metal's Curie point until the metal sits just above its **magnetic onset**. The winding then carries a magnetisation: it becomes inductive. The stepped-up audio rides on the gate, so the music moves the metal's magnetism. That is the waveshaping.

The panel has one dropdown (**Metal**), the three-position **Gate** switch (**Below / Onset / Past**, laid out like Superalloy's Contour switch), a readout under it (gate voltage for this metal and position, distance from the Curie point, the 1:10 step-up) and **Bypass** (true bypass).

![Superalloy 2 v0.2, Hastelloy C-276 at Past](docs/Superalloy2_v0.2_gui_past.png)

**New in v0.2:** the Gate switch. Onset is v0.1 exactly (bit-identical output). Below backs every metal off its onset for a cleaner sound; Past pushes it past the Curie point, magnetic at rest, for the extreme end.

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

## 2. The gate ladder (Onset: each metal locked at its onset)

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

## 2b. The Gate switch (v0.2)

Owner rulings, 28 Nov 2026: every metal moves the **same distance** from its onset; all three positions must be **musical**; Past is voicing **C, "Magnetic"**.

One gate coupling serves every metal, so the same distance in kelvin is the same step in volts: **Below = onset − 1.20 kV, Past = onset + 0.75 kV** for every metal.

| Position | T − T_C | Gate | Curie crossing | René 41, 1 kHz: −18 / 0 dBFS | 10 kHz, 0 dBFS | 20 kHz re 1 kHz | SMPTE IMD, −12 dBFS |
|---|---|---|---|---|---|---|---|
| **Below** | +8.86 K | onset − 1.20 kV | negative peaks above +20.3 dBFS | 0.0010 / 0.0077 % | 0.076 % | −0.05 dB | −73 dB |
| **Onset** (v0.1) | +2.95 K | onset | negative peaks above +10.8 dBFS | 0.0086 / 0.073 % | 0.52 % | −0.27 dB | −55 dB |
| **Past** | **−0.74 K** (magnetic at rest) | onset + 0.75 kV | **positive peaks above −1.3 dBFS** | 0.065 / 1.61 % | 2.7 % | −0.48 dB | −38 dB |

- **Below:** about 10× cleaner than Onset, pure second harmonic.
- **Onset:** unchanged from v0.1, bit for bit.
- **Past:** the metal is magnetic at rest.
  - The gate physics makes its curve the paramagnet's at 1.48 K above the Curie point, mirrored and driven 6 dB harder: χ ∝ 1/(1 − 4βv) against 1/(1 + 2βv). The small-signal response is identical.
  - Up to about −6 dBFS: smooth, H2-led, about 7–9× Onset on the superalloys.
  - In the top 3 dB, positive peaks swing the metal out of magnetism: a knee where H3 rises to meet H2. It acts instantly on each waveform: no attack, no release, no gain reduction (the fundamental moves < 0.03 dB at 1 kHz, +3 dBFS).
  - With −6 dB of clip gain before the plugin and +6 dB after, Past behaves like the gentler "Warm" candidate.
- **Musical by test** (verifySuperalloy2 J8–J9, every metal and position): THD rises smoothly with level from −42 to −3 dBFS, and the harmonic ladder falls (H2 > H3 > H4 at −6 dBFS).
- **Silver, copper, gold, rhodium, iridium:** their eddy corners (326–1006 Hz) keep the gate's work in the bass. The switch orders them the same way, but more gently at 1 kHz (Past ≈ 2–2.7× Onset).
- **The mechanism has a ceiling** of about 2.5 % THD at 1 kHz: the eddy resistance caps the gated winding's impedance, so Past cannot turn harsh.

| Gate kV | Below | Onset | Past |
|---|---|---|---|
| Monel 400 | −3.83 | −2.63 | −1.88 |
| Waspaloy | +7.09 | +8.29 | +9.04 |
| René 41 | +15.98 | +17.18 | +17.93 |
| Inconel 718 | +26.05 | +27.25 | +28.00 |
| Pt-Ir 10 | +28.50 | +29.70 | +30.45 |
| Rhodium | +31.87 | +33.07 | +33.82 |
| Iridium | +44.82 | +46.02 | +46.77 |
| Silver, Copper, Gold | +53.29 | +54.49 | +55.24 |
| Inconel 625 | +57.48 | +58.68 | +59.43 |
| Haynes 188, MP35N | +57.50 | +58.70 | +59.45 |
| Hastelloy C-276 | +58.80 | +60.00 | **+60.75** |

The voicing study behind Past (four candidates, measured): `docs/Superalloy2_v0.2_Past_candidates.png`, from `tools/pastCandidates.cpp` and `tools/plotPastCandidates.py`.

## 3. The DSP

```
host rate ─ (oversample to ≥ 176.4 kHz) ─ DC-free drive ─ Superalloy 6.4 transformer engine (metal winding R, 84 % Ni cores)
          ─ gated winding: L(t) ‖ R_e in the loop ─ skin shelf ─ programme-level match ─ (back down) ─ true bypass ─ out
```

- **Gated winding** (`FieldEffect.h`):
  - L(t) = µ0/(8π) · ℓ · χ(t).
  - χ(t) = χ_lock / D with D = D0 + β·v (Curie–Weiss); past the Curie point, the mean-field 1/(2|D|), rounded at D = 0. The Gate switch sets D0: 3 (Below), 1 (Onset), −0.25 (Past).
  - R_e = 0.7229 · R_gated: the eddy limit.
  - Trapezoidal integration of the flux linkage λ = L(t)·i_L. Each sample is a linear solve, with no iteration.
- **Where the metal shows:**
  - The eddy limit L/R_e scales with conductivity. Copper's magnetisation follows only the bass (corner about 350 Hz); a superalloy's follows the whole band (about 26 kHz).
  - So:
    - noble metals: harmonics mostly in the bass, top flat;
    - superalloys: harmonics across the band, and a gentle top (−0.24 dB at 20 kHz).
- **Level:** every metal, in every Gate position, is matched to the superconductor on exact pink noise, 20 Hz – 20 kHz.
- **Metal and Gate changes:** one 40 ms equal-gain crossfade between two running slots; the incoming engine starts from its own magnetised state.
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

**28 Nov 2026 (v0.2):**
- **Below / Onset / Past** switch, the same distance for every metal, every position musical.
- Past voicing **C, "Magnetic"**: 0.74 K past the Curie point.
- Same configuration and aesthetic as Superalloy's Contour switch.

## 5. Verification (this build)

| Test | Result |
|---|---|
| verifySuperalloy2 (Linux, GCC 13, 176.4–384 kHz internal) | **ALL TESTS PASSED**, 34 checks (A–J) |
| Worst THD, 0 dBFS / 1 kHz | 0.1000 % (Pt-Ir 10). Superalloys 0.072–0.080 %, Monel 0.096 %, copper 0.006 % |
| THD at −18 dBFS | about 18 dB lower: distortion falls with level |
| Harmonic balance | second harmonic dominates; H3 ≤ −75 dB |
| Programme level vs superconductor (exact pink) | ≤ 0.0003 dB (limit 0.01) |
| Engine vs analytic small-signal model | ≤ 0.0006 dB |
| Superconductor null | −213.6 dB |
| Metal switching | no clicks (largest step 0.01799 vs programme 0.01792) |
| **Gate:** Below < Onset < Past, every gated metal (1 kHz, −18 and 0 dBFS) | PASS |
| **Gate:** THD rises with level (−42 … −3 dBFS) and H2 > H3 > H4, every metal and position | PASS |
| **Gate:** programme level, every metal and position | ≤ 0.0012 dB (limit 0.01) |
| **Gate:** engine vs analytic, every position | ≤ 0.0006 dB |
| **Gate:** changes alone, with a metal change, and mid-fade | no clicks; Onset → Past → Onset settles exactly (0.0 difference) |
| **Gate:** finite and bounded at +6 … +40 dBFS, every position | peak gain ≤ +0.09 dB |
| **Regression:** Onset vs v0.1, full plugin processor (44.1 / 96 / 352.8 kHz, float and double, metal changes incl. mid-fade, bypass) | **bit-identical** (`reports/regression_v0.1_onset_linux.txt`) |
| hostcheckSuperalloy2 (built VST3 in JUCE's VST3 host) at 44.1 and 96 kHz float, 48 kHz double, 352.8 kHz float and double | **ALL CHECKS PASSED**, 90 checks: latency reported and aligned, passband flat to 20 kHz, aliasing at 44.1/48 kHz −116 dB (Onset) and −112 dB (Past), bypass bit-exact, Gate reaches the DSP (René 41, −6 dBFS: −85.5 / −69.2 / −49.8 dB), no clicks on Gate changes, Gate recalled, a v0.1 session recalls Onset, recall |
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
9. **Past exceeds the 60 kV top of the ladder for one metal.** Hastelloy C-276 needs exactly 60 kV to reach onset, so Past puts it at 60.75 kV.
10. **Past raises distortion most where the superalloys already put it: high frequencies.** It reaches 2.7 % on a full-scale 10 kHz sine. Programme content at 10 kHz sits 15–25 dB below the peaks, so this falls to about 0.6 % at −12 dBFS. Bass-on-treble intermodulation rises with it: −38 dB SMPTE at −12 dBFS, against −55 dB at Onset.
11. **The rounding of the critical point** (D_r = 0.05) is an assumption [A]. It matters only within about 0.15 K of the Curie point; Past sits 0.74 K past it, and the music reaches that region only on positive peaks above about −3 dBFS.
12. **Older sessions:** a session saved by v0.1 has no Gate. It recalls Onset, even when loaded into an instance set elsewhere. JUCE's state restore would otherwise keep the instance's value; setStateInformation now resets any parameter missing from the saved state to its default.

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

**macOS:** `.github/workflows/macos.yml` builds the universal VST3 and Audio Unit (`Superalloy 2.component`, type `aufx`, subtype `Sal2`, manufacturer `Wvry`). On Apple Silicon and on Intel it runs verifySuperalloy2, hostcheckSuperalloy2 (VST3), Apple's `auval` on the installed AU, and pluginval strictness 10 on both formats at 44.1–352.8 kHz. It also tests the package the way a user receives it: the zip is marked as a browser download, unpacked, and installed with `Install.command`, which must clear the quarantine flag and pass `auval`.

macOS install for users: `packaging/macos/INSTALL.txt` (shipped in the zip). Logic Pro loads Audio Units only; it does not load VST3.

**Linux:**
```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DWAVRELY_BUILD_HOSTCHECK=ON
cmake --build build
```

**Tools:**
- `verifySuperalloy2 --calibrate` re-solves χ_lock.
- `-DWAVRELY_BUILD_SNAPSHOT=ON` builds the GUI snapshot tool.
- `-DWAVRELY_BUILD_MEASURE=ON` builds `measureSuperalloy2` and `analyzeSuperalloy2` (both take `--gate=0|1|2` for Below / Onset / Past; `tools/plotAnalysis2.py` draws the graphs) and `dumpSuperalloy2` (raw render for bit-exact regression between builds).

## Sources

- Chiba et al., *Nature Materials* 10, 853 (2011), doi 10.1038/nmat3130; MRS Bulletin 36, 953 (2011).
- Liang et al., *Science Advances* 4, eaar2030 (2018); arXiv 1802.04448.
- Zwierzycki et al., cond-mat/0402088, Table III (Stoner enhancement: Cu 1.1, Pt 2.2).
- Special Metals bulletins: Monel 400, Inconel 718 (SMC-045), Inconel 625, Waspaloy (SMC-011). Haynes R-41 datasheet. K-Tube MP35N datasheet.
- Lu et al., arXiv 1704.04275 (MP35N Curie–Weiss fit).
- Giant magneto-impedance: arXiv physics/0208035.
- Superalloy 6.4 sources (Whitlock/Jensen, Lundahl, Sowter, Cinemag, metal datasheets): see the Superalloy repository.
