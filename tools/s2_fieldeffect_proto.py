#!/usr/bin/env python3
"""
Superalloy 2 — v0.1 design prototype: the field-effect transformer.

Computes, from published magnetic data, how far each of the 15 menu metals sits
from becoming magnetic at the virtual operating temperature, converts that gap
into the gate voltage that brings it to magnetic onset (one coupling constant for
every metal, scaled so the most stubborn metal needs exactly 60 kV), and draws the
mean-field (Weiss) magnetisation family that the gate moves each metal through.

Labels: [D] published value  [P] derived by standard equation  [A] assumption
        [DEL] law deleted on purpose (owner's licence)

Usage: python3 s2_fieldeffect_proto.py <outdir>
"""
import json, os, sys
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Patch

OUT = sys.argv[1] if len(sys.argv) > 1 else "."
os.makedirs(OUT, exist_ok=True)

T_OP = 298.15            # [A] virtual operating temperature, 25 °C
V_MAX = 60_000.0         # owner: the ladder reaches 60 kV
STEP_UP = 10.0           # owner: 1:10 step-up
V_FS_LINE = 17.37147     # [A, Superalloy 6.x] 0 dBFS sine = +24 dBu peak volts
C_PROXY = 0.175          # [D] Curie constant of MP35N (Lu et al., arXiv 1704.04275), used as proxy [A]

def cw_theta_from_mu(mu_r, C=C_PROXY, T=T_OP):
    """[P] Curie–Weiss: chi = C/(T - theta)  ->  theta = T - C/chi."""
    return T - C / (mu_r - 1.0)

# class: "curie" = Ni/Co alloy with a (paramagnetic) Curie point; gap g = (T - theta)/T
#        "stoner" = exchange-enhanced paramagnet; gap g = 1/S (S = Stoner enhancement)
#        "ref"   = superconductor reference, not gated
M = []
def add(name, cls, g, how, tag):
    M.append(dict(name=name, cls=cls, g=g, how=how, tag=tag))

add("Superconductor (NbTi)", "ref", None, "Meissner state: expels flux, never gated (null reference)", "physics")
add("Silver 7N OCC", "stoner", 1/1.1, "S ≈ 1.1 taken equal to copper (s-band noble metal)", "[A]")
add("Copper 6N OFC", "stoner", 1/1.1, "Stoner enhancement S = 1.1 (Zwierzycki et al., cond-mat/0402088, Table III)", "[D]")
add("Gold", "stoner", 1/1.1, "S ≈ 1.1 taken equal to copper (s-band noble metal)", "[A]")
add("Rhodium", "stoner", 1/1.8, "S ≈ 1.8 placed between Pt and Cu by measured susceptibility order Pt > Rh > Ir", "[A]")
add("Iridium", "stoner", 1/1.3, "S ≈ 1.3, same reasoning as Rh", "[A]")
add("Pt-Ir 10", "stoner", 1/2.0, "Pt (S = 2.2 [D]) diluted 10 % by Ir; S ≈ 2.0", "[A]")
th = 273.15 + 35.0
add("Monel 400", "curie", (T_OP - th)/T_OP, "Curie point 21–49 °C (Special Metals); midpoint 35 °C -> already magnetic at 25 °C", "[D]")
add("Haynes 188", "curie", (T_OP - 6.4)/T_OP, "'non-magnetic', no number published; Co-Ni-Cr base like MP35N, so MP35N's θ used", "[A]")
add("MP35N", "curie", (T_OP - 6.4)/T_OP, "θ = 6.4 K, C = 0.175 K measured (Lu et al., arXiv 1704.04275)", "[D]")
thw = cw_theta_from_mu(1.004)
add("Waspaloy", "curie", (T_OP - thw)/T_OP, f"µr 1.004 at 200 Oe (Special Metals) -> θ = {thw:.0f} K via Curie–Weiss with MP35N's C", "[D]+[A]")
add("Inconel 718", "curie", (T_OP - 161.15)/T_OP, "Curie point −112 °C, annealed + aged (Special Metals)", "[D]")
add("Hastelloy C-276", "curie", 1.0, "µr 1.0002 (Special Metals); proxy C gives θ < 0, so θ = 0 taken (no ordering tendency)", "[D]+[A]")
th625 = cw_theta_from_mu(1.0006)
add("Inconel 625", "curie", (T_OP - th625)/T_OP, f"Curie point below −196 °C (Special Metals); µr 1.0006 -> θ ≈ {th625:.1f} K", "[D]+[A]")
thr = cw_theta_from_mu(1.002)
add("René 41", "curie", (T_OP - thr)/T_OP, f"µr < 1.002 (Haynes, upper bound) -> θ ≤ {thr:.0f} K; bound used as value", "[D]+[A]")

g_max = max(m["g"] for m in M if m["g"] is not None)
K_GATE = V_MAX / g_max        # [A] one gate coupling for every metal
for m in M:
    if m["g"] is None:
        m["V_onset"] = None
    else:
        m["V_onset"] = max(0.0, K_GATE * m["g"])
        m["already_magnetic"] = m["g"] <= 0.0

# Signal-voltage route: the stepped-up audio rides on the gate.
v_bus_0dbfs = V_FS_LINE * STEP_UP
dTc_per_volt = T_OP * g_max / V_MAX                 # kelvin of Curie shift per gate volt (same for all)
route = dict(v_bus_peak_0dBFS=v_bus_0dbfs,
             v_bus_peak_plus18=v_bus_0dbfs * 10**(18/20),
             curie_shift_K_per_volt=dTc_per_volt,
             curie_shift_K_at_0dBFS=dTc_per_volt * v_bus_0dbfs,
             curie_shift_K_at_plus18=dTc_per_volt * v_bus_0dbfs * 10**(18/20))

with open(os.path.join(OUT, "s2_ladder.json"), "w") as fh:
    json.dump(dict(T_op=T_OP, g_max=g_max, K_gate=K_GATE, metals=M, signal_route=route), fh, indent=2)

# ------------------------------------------------------------------ console
print(f"T_op = {T_OP} K, gate coupling = {K_GATE:.0f} V per unit gap")
print(f"{'metal':24s} {'gap g':>7s} {'onset kV':>9s}  tag")
for m in sorted([m for m in M if m['g'] is not None], key=lambda r: r["g"]):
    print(f"{m['name']:24s} {m['g']:7.3f} {m['V_onset']/1e3:9.2f}  {m['tag']}")
print(json.dumps(route, indent=1))

# ------------------------------------------------------------------ mean field
def weiss_m(h, t, iters=200):
    """Reduced Weiss magnetisation, m = tanh((h + m)/t); stable branch sign(m) = sign(h)."""
    h = np.asarray(h, float)
    m = np.sign(h) * 0.999 + (h == 0) * 0.0
    m = np.where(h == 0, 0.0, m)
    for _ in range(iters):           # damped fixed point + Newton polish
        f = m - np.tanh((h + m) / t)
        fp = 1.0 - (1.0 - np.tanh((h + m) / t) ** 2) / t
        fp = np.where(np.abs(fp) < 1e-9, 1e-9, fp)
        m = m - f / fp
        m = np.clip(m, -1, 1)
    return m

# ------------------------------------------------------------------ styling
INK, INK2, GRID, SURF = "#191919", "#666666", "#e6e6e6", "#ffffff"
COL = {"curie": "#257de0", "stoner": "#f47230", "ref": "#9c9c9c"}
plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 10, "axes.edgecolor": GRID,
                     "axes.labelcolor": INK2, "xtick.color": INK2, "ytick.color": INK2,
                     "axes.spines.top": False, "axes.spines.right": False})

# Figure A — the voltage ladder
rows = sorted([m for m in M if m["g"] is not None], key=lambda r: r["V_onset"])
fig, ax = plt.subplots(figsize=(11, 7.2), dpi=150)
fig.patch.set_facecolor(SURF)
y = np.arange(len(rows))[::-1]
for yi, m in zip(y, rows):
    v = m["V_onset"] / 1e3
    assumed = "[A]" in m["tag"]
    ax.barh(yi, max(v, 0.15), height=0.62, color=COL[m["cls"]], edgecolor=SURF, linewidth=2,
            hatch="////" if assumed else None, alpha=0.95)
    label = "≈ 0 kV — already magnetic at 25 °C" if m.get("already_magnetic") else f"{v:,.1f} kV"
    ax.text(max(v, 0.15) + 0.8, yi, label, va="center", fontsize=9.5, color=INK)
ax.set_yticks(y)
ax.set_yticklabels([m["name"] for m in rows], fontsize=10, color=INK)
ax.set_xlim(0, 72)
ax.set_xlabel("Gate voltage that brings the metal to magnetic onset (kV)")
ax.axvline(0.63, color=INK2, lw=0.8, ls=(0, (2, 3)))
ax.text(0.9, y[0] + 0.62, "630 V (Superalloy 1 anchor)", fontsize=8.5, color=INK2)
ax.grid(axis="x", color=GRID, lw=0.8); ax.set_axisbelow(True)
ax.legend(handles=[Patch(color=COL["curie"], label="Ni / Co alloy: gate raises its Curie point"),
                   Patch(color=COL["stoner"], label="Pure metal: gate pushes it over the Stoner limit"),
                   Patch(facecolor="white", edgecolor=INK2, hatch="////", label="Hatched: gap estimated, not published")],
          loc="upper right", bbox_to_anchor=(1.0, 1.0), frameon=False, fontsize=9)
fig.suptitle("Superalloy 2 · v0.1 design · voltage ladder to magnetic onset", x=0.01, ha="left",
             fontsize=13, color=INK, weight="bold")
fig.text(0.01, 0.895, "Each bar is the metal's real distance from magnetism (published Curie point, permeability or Stoner factor) "
         "× one gate coupling,\nscaled so the most stubborn metal needs 60 kV. Superconductor is not gated.",
         fontsize=9, color=INK2, ha="left")
fig.subplots_adjust(left=0.2, right=0.97, top=0.83, bottom=0.08)
fig.savefig(os.path.join(OUT, "Superalloy2_v0.1_voltage_ladder.png"), facecolor=SURF)
plt.close(fig)

# Figure B — the waveshaper family the gate moves a metal through
states = [(1.25, "Below onset (paramagnet)", "#257de0"),
          (1.05, "Approaching onset", "#00b894"),
          (1.00, "At onset (critical, m ∝ h^1/3)", "#f47230"),
          (0.95, "Past onset (ferromagnet)", "#6a4ce2")]
fig, (a1, a2) = plt.subplots(1, 2, figsize=(12.5, 5.6), dpi=150)
fig.patch.set_facecolor(SURF)
h = np.linspace(-0.3, 0.3, 1201)
for t, lab, c in states:
    a1.plot(h, weiss_m(h, t), color=c, lw=2, label=lab)
a1.axhline(0, color=GRID, lw=0.8); a1.axvline(0, color=GRID, lw=0.8)
a1.set_xlabel("Field from the audio current, h (reduced)")
a1.set_ylabel("Magnetisation of the winding metal, m (reduced)")
a1.set_title("Transfer curve: field → magnetisation", fontsize=10.5, color=INK, loc="left")
a1.legend(frameon=False, fontsize=8.6, loc="upper left")
ph = np.linspace(0, 2*np.pi, 1000)
for t, lab, c in states:
    mt = weiss_m(0.12*np.sin(ph), t)
    a2.plot(ph/(2*np.pi), mt/np.max(np.abs(mt)), color=c, lw=2)
a2.plot(ph/(2*np.pi), np.sin(ph), color=INK2, lw=1, ls=(0, (3, 3)), label="input sine")
a2.set_xlabel("One cycle of a sine (h peak 0.12)")
a2.set_ylabel("Magnetisation, normalised to its own peak")
a2.set_title("Same sine, four gate settings: the waveshape", fontsize=10.5, color=INK, loc="left")
a2.legend(frameon=False, fontsize=8.6, loc="upper right")
for a in (a1, a2):
    a.grid(color=GRID, lw=0.6); a.set_axisbelow(True)
fig.suptitle("Superalloy 2 · v0.1 design · what the gate does to a metal (Weiss mean field, reduced units)",
             x=0.01, ha="left", fontsize=13, color=INK, weight="bold")
fig.text(0.01, 0.905, "The gate voltage moves the metal's Curie point. Shapes are universal in reduced units; "
         "each metal's resistivity and moment set how hard the audio drives it.", fontsize=9, color=INK2)
fig.subplots_adjust(left=0.07, right=0.98, top=0.82, bottom=0.11, wspace=0.22)
fig.savefig(os.path.join(OUT, "Superalloy2_v0.1_waveshaper_family.png"), facecolor=SURF)
plt.close(fig)
print("figures written to", OUT)
