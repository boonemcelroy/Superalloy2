#!/usr/bin/env python3
"""
Superalloy 2 — plotAnalysis2.py
All-metals analysis graphs for Superalloy 2 from the CSVs written by
measureSuperalloy2 (response.csv, at the native rate and at an oversampled host
rate) and analyzeSuperalloy2 (thd_freq, thd_level, imd, step, null).

Every metal keeps one colour AND one line style on every graph. Fifteen
colours cannot all be told apart by colour alone (especially with colour-
vision deficiency), so the line style and the legend column are the
second identifier, not decoration.

Usage: python plotAnalysis2.py [--only=g_magnitude,...] [--host=<response at a host rate>.csv,<rate>]
                              <response.csv> <analysis-dir> <out-dir> [sampleRate]
Needs: matplotlib, numpy, pandas
"""
import math
import os
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib import font_manager
from matplotlib.colors import LinearSegmentedColormap, TwoSlopeNorm
from matplotlib.lines import Line2D
from matplotlib.ticker import NullLocator, FixedLocator, FuncFormatter, MultipleLocator, NullFormatter
import numpy as np
import pandas as pd

# ---------------------------------------------------------------- metals
# (menu name, short label, resistivity Ω·m, colour, line style)
SOLID, DASH, DOT, DASHDOT = "-", (0, (6, 3)), (0, (1.2, 2.2)), (0, (7, 2.5, 1.5, 2.5))
METALS = [
    ("Superconductor (NbTi, 0 Ω reference)", "Superconductor", 0.0,       "#e8e8e8", DOT),
    ("Silver — Ohno Continuous Cast 7N",     "Silver OCC 7N",  15.87e-9,  "#a7b4c2", SOLID),
    ("Copper — Grade 1 6N OFC",              "Copper 6N OFC",  16.78e-9,  "#e07a3f", SOLID),
    ("Gold — pure",                          "Gold",           22.14e-9,  "#f2c230", SOLID),
    ("Rhodium",                              "Rhodium",        43.0e-9,   "#7fd6e8", DASH),
    ("Iridium",                              "Iridium",        49.0e-9,   "#9b7bea", DASH),
    ("Platinum-Iridium 10",                  "Pt-Ir 10",       250.0e-9,  "#e3a8f0", DASHDOT),
    ("Monel 400",                            "Monel 400",      0.53e-6,   "#6cc04a", SOLID),
    ("Haynes 188",                           "Haynes 188",     1.01e-6,   "#12c9b8", SOLID),
    ("MP35N",                                "MP35N",          1.03e-6,   "#5a8cff", DASH),
    ("Waspaloy",                             "Waspaloy",       1.22e-6,   "#e8559b", SOLID),
    ("Inconel 718",                          "Inconel 718",    1.24e-6,   "#ef4444", SOLID),
    ("Hastelloy C-276",                      "Hastelloy C-276",1.26e-6,   "#c8e04a", DASH),
    ("Inconel 625",                          "Inconel 625",    1.29e-6,   "#ff9db0", SOLID),
    ("René 41",                              "René 41",        1.29e-6,   "#2f6bff", DASH),
]
NM = len(METALS)
COPPER = 2
SUPER = 0
# Gate voltage that locks each metal at its magnetic onset (FieldEffect.h, verifySuperalloy2 section A)
GATE_KV = [None, 54.49, 54.49, 54.49, 33.07, 46.02, 29.70, -2.63, 58.70, 58.70, 8.29, 27.25, 60.00, 58.68, 17.18]


def gate_text(m):
    v = GATE_KV[m]
    return "not gated" if v is None else ("−" if v < 0 else "+") + f"{abs(v):.2f} kV"

# ---------------------------------------------------------------- style
SURFACE, PANEL = "#1a1a19", "#141413"
GRID, GRID_MAJOR = "#2b2a27", "#3a3935"
TEXT, TEXT_2, TEXT_3 = "#f0efec", "#c3c2b7", "#8f8e86"
BAND = "#1f1f1d"
for fam in ("Inter", "DejaVu Sans"):
    if any(fam == f.name for f in font_manager.fontManager.ttflist):
        plt.rcParams["font.family"] = fam
        break
plt.rcParams.update({
    "figure.facecolor": SURFACE, "axes.facecolor": PANEL, "axes.edgecolor": GRID_MAJOR,
    "axes.labelcolor": TEXT_2, "xtick.color": TEXT_3, "ytick.color": TEXT_3,
    "text.color": TEXT, "font.size": 11, "axes.titlecolor": TEXT, "axes.titlesize": 13,
})
LW = 1.9

def hz(v, _p=None):
    return f"{v / 1000:g}k" if v >= 1000 else f"{v:g}"


def signed(v, nd):
    r = round(v, nd)
    return f"{0:.{nd}f}" if r == 0 else f"{r:+.{nd}f}"


def figure(title, subtitle, n_rows=1, height_ratios=None, legend=True, width=15, height=8.8):
    fig = plt.figure(figsize=(width, height), dpi=150)
    right = 0.835 if legend else 0.965
    gs = fig.add_gridspec(n_rows, 1, height_ratios=height_ratios, hspace=0.16,
                          left=0.065, right=right, top=0.835, bottom=0.10)
    fig.text(0.065, 0.950, "SUPERALLOY 2  ·  v0.1  ·  ANALYSIS", color=TEXT_3, fontsize=10.5, fontweight="bold")
    fig.text(0.065, 0.900, title, color=TEXT, fontsize=23, fontweight="bold")
    fig.text(0.065, 0.862, subtitle, color=TEXT_2, fontsize=11.5)
    axes = [fig.add_subplot(gs[i]) for i in range(n_rows)]
    if legend:
        legend_column(fig, right + 0.012)
    return fig, axes


def legend_column(fig, x0, metals=range(NM)):
    lax = fig.add_axes([x0, 0.10, 0.99 - x0, 0.735])
    lax.axis("off")
    ms = list(metals)
    for i, m in enumerate(ms):
        _, label, _, col, ls = METALS[m]
        y = 1 - (i + 0.5) / len(ms)
        lax.add_line(Line2D([0.0, 0.17], [y, y], color=col, lw=2.4, ls=ls, transform=lax.transAxes))
        lax.text(0.22, y + 0.012, label, color=TEXT_2, fontsize=10, va="center", transform=lax.transAxes)
        lax.text(0.22, y - 0.017, gate_text(m), color=TEXT_3, fontsize=8.3, va="center", transform=lax.transAxes)


def footer(fig, text):
    if "\n" in text:
        # Two lines: lift the plotting area (bottom 0.10 -> 0.13, top unchanged) so the
        # x-axis label clears the footnote, then anchor the footnote to the bottom edge.
        lo, top, new_lo = 0.10, 0.835, 0.13
        k = (top - new_lo) / (top - lo)
        for ax in fig.axes:
            p = ax.get_position()
            y0, y1 = new_lo + (p.y0 - lo) * k, new_lo + (p.y1 - lo) * k
            ax.set_position([p.x0, y0, p.width, y1 - y0])
        fig.text(0.065, 0.012, text, color=TEXT_3, fontsize=9.5, va="bottom", linespacing=1.4)
    else:
        fig.text(0.065, 0.025, text, color=TEXT_3, fontsize=9.5)


def style_axes(ax):
    for s in ax.spines.values():
        s.set_visible(False)
    ax.tick_params(length=0, pad=6)
    ax.grid(which="major", color=GRID_MAJOR, linewidth=0.8)
    ax.grid(which="minor", color=GRID, linewidth=0.45)


def freq_axis(ax, fmin, fmax, shade=True, labels=True):
    ax.set_xscale("log")
    ax.set_xlim(fmin, fmax)
    majors = [v for v in (10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000)
              if fmin <= v <= fmax]
    ax.xaxis.set_major_locator(FixedLocator(majors))
    ax.xaxis.set_major_formatter(FuncFormatter(hz) if labels else NullFormatter())
    minors = [m * d for d in (1, 10, 100, 1000, 10000, 100000) for m in range(2, 10)
              if fmin <= m * d <= fmax and m * d not in majors]
    ax.xaxis.set_minor_locator(FixedLocator(minors))
    ax.xaxis.set_minor_formatter(NullFormatter())
    if shade:
        if fmin < 20:
            ax.axvspan(fmin, 20, color=BAND, zorder=0, lw=0)
        if fmax > 20000:
            ax.axvspan(20000, fmax, color=BAND, zorder=0, lw=0)
    style_axes(ax)


def draw(ax, x, y, m, **kw):
    _, label, _, col, ls = METALS[m]
    z = 3 + (m % 5) * 0.01
    ax.plot(x, y, color=col, ls=ls, lw=kw.pop("lw", LW), zorder=kw.pop("zorder", z), label=label, **kw)


# ---------------------------------------------------------------- data
def load(resp_csv, adir):
    r = pd.read_csv(resp_csv)
    d = dict(
        fr=r,
        thdf=pd.read_csv(os.path.join(adir, "thd_freq.csv")),
        thdl=pd.read_csv(os.path.join(adir, "thd_level.csv")),
        imd=pd.read_csv(os.path.join(adir, "imd.csv")),
        step=pd.read_csv(os.path.join(adir, "step.csv")),
        null=pd.read_csv(os.path.join(adir, "null.csv")),
    )
    return d


def fr(d, m, level=-18.0):
    s = d["fr"][(d["fr"].metal == m) & (d["fr"].level_dbfs == level)].sort_values("freq_hz")
    s = s.drop_duplicates(subset="freq_hz")
    return s.freq_hz.values, s.mag_db.values, s.phase_deg.values


def interp_log(x, y, xq):
    return np.interp(np.log10(xq), np.log10(x), y)


def group_delay(f, phase_deg):
    w = 2 * np.pi * f
    ph = np.unwrap(np.radians(phase_deg))
    return -np.gradient(ph, w)            # seconds


# ---------------------------------------------------------------- helpers (S2)
FLOOR = -200.0


def nice(lo, hi, step, pad=0.08):
    """Round limits outward to the tick step, with a little padding."""
    span = max(hi - lo, step)
    lo, hi = lo - pad * span, hi + pad * span
    return math.floor(lo / step) * step, math.ceil(hi / step) * step


def db_fmt(nd):
    return FuncFormatter(lambda v, _p: signed(v, nd) if abs(v) > 1e-9 else "0")


def pct_label(db, table=False):
    if db < -190:
        return "—"
    v = 100 * 10 ** (db / 20)
    return f"{v:#.3g}%" if table else f"{v:.3g}%"     # table: always 3 significant figures (0.0100 %, not 0.01 %)


def in_band(f):
    return (f >= 20) & (f <= 20000)


def save(fig, out, name):
    fig.savefig(os.path.join(out, name), facecolor=SURFACE)
    plt.close(fig)


# ---------------------------------------------------------------- graphs
def g_magnitude(d, out, fs):
    fig, (ax,) = figure("Frequency response, every metal", f"Magnitude at −18 dBFS  ·  {fs/1000:g} kHz native (no oversampling)  ·  0 dB = input level")
    vals = []
    for m in range(NM):
        f, mag, _ = fr(d, m)
        draw(ax, f, mag, m)
        vals.append(mag[in_band(f)])
    freq_axis(ax, 10, f[-1])
    v = np.concatenate(vals)
    ax.set_ylim(*nice(v.min(), v.max(), 0.05))
    ax.yaxis.set_major_locator(MultipleLocator(0.05))
    ax.yaxis.set_minor_locator(MultipleLocator(0.01))
    ax.yaxis.set_major_formatter(db_fmt(2))
    ax.set_ylabel("Magnitude (dB)")
    ax.set_xlabel("Frequency (Hz)")
    ax.axhline(0, color=TEXT_3, lw=0.9, zorder=1)
    ax.set_ylim(ax.get_ylim()[0], max(ax.get_ylim()[1], 0.06))
    footer(fig, "Vertical range set by 20 Hz – 20 kHz; ultrasonic roll-off continues below it (zoom graph).  Every metal is level-matched to the superconductor on pink noise, so the curves cross near 0 dB.\n"
                "Inconel 625 and René 41 share a resistivity, so their traces coincide (René 41 dashed on top) despite 58.7 vs 17.2 kV of gate: locked at onset, the gate voltage itself does not change the sound.")
    save(fig, out, "01_frequency_response.png")


def g_dev_copper(d, out, fs):
    fig, (ax,) = figure("Deviation from copper",
                        f"Magnitude of each metal minus copper (the reference metal), −18 dBFS  ·  {fs/1000:g} kHz")
    fc, mc, _ = fr(d, COPPER)
    vals = []
    for m in range(NM):
        f, mag, _ = fr(d, m)
        dv = mag - interp_log(fc, mc, f)
        draw(ax, f, dv, m)
        vals.append(dv[in_band(f)])
    freq_axis(ax, 10, f[-1])
    v = np.concatenate(vals)
    ax.set_ylim(*nice(v.min(), v.max(), 0.05))
    ax.yaxis.set_major_locator(MultipleLocator(0.05))
    ax.yaxis.set_minor_locator(MultipleLocator(0.01))
    ax.yaxis.set_major_formatter(db_fmt(2))
    ax.set_ylabel("Δ magnitude vs copper (dB)")
    ax.set_xlabel("Frequency (Hz)")
    ax.axhline(0, color=TEXT_3, lw=0.9, zorder=1)
    footer(fig, "Bass: winding resistance raises each transformer's low corner (as in Superalloy 1).  Top: the gated winding's magnetic inductance in series with the loop.  Range set by 20 Hz – 20 kHz.\n"
                "Silver and gold sit on copper: in these good conductors eddy currents stop the magnetisation following above a few hundred hertz, so the top stays open.")
    save(fig, out, "02_deviation_vs_copper.png")


def g_dev_zoom(d, out, fs):
    fig, axes = figure("Response zoom: deep bass and top octave", f"Magnitude vs input, −18 dBFS  ·  {fs/1000:g} kHz  ·  left: 10 – 200 Hz   right: 5 kHz – Nyquist")
    fig.delaxes(axes[0])
    gs = fig.add_gridspec(1, 2, left=0.065, right=0.835, top=0.835, bottom=0.10, wspace=0.16)
    axl, axr = fig.add_subplot(gs[0]), fig.add_subplot(gs[1])
    vl, vr = [], []
    for m in range(NM):
        f, mag, _ = fr(d, m)
        draw(axl, f, mag, m)
        draw(axr, f, mag, m)
        vl.append(mag[(f >= 10) & (f <= 200)])
        vr.append(mag[f >= 5000])
    freq_axis(axl, 10, 200, shade=True)
    freq_axis(axr, 5000, f[-1], shade=True)
    vl, vr = np.concatenate(vl), np.concatenate(vr)
    stl = 0.02 if vl.max() - vl.min() < 0.3 else 0.05
    axl.set_ylim(*nice(vl.min(), vl.max(), stl))
    axl.yaxis.set_major_locator(MultipleLocator(stl))
    str_ = 0.5 if vr.max() - vr.min() > 3 else (0.1 if vr.max() - vr.min() > 0.5 else 0.05)
    axr.set_ylim(*nice(vr.min(), vr.max(), str_))
    axr.yaxis.set_major_locator(MultipleLocator(str_))
    axl.yaxis.set_major_formatter(db_fmt(2))
    axr.yaxis.set_major_formatter(db_fmt(2))
    axl.set_ylabel("Magnitude (dB)")
    for a in (axl, axr):
        a.set_xlabel("Frequency (Hz)")
        a.axhline(0, color=TEXT_3, lw=0.9, zorder=1)
    footer(fig, "Different vertical scales left and right.  Shaded: outside 20 Hz – 20 kHz.")
    save(fig, out, "03_response_zoom_bass_and_top.png")


def g_heatmap(d, out, fs):
    centres = 1000.0 * 2.0 ** (np.arange(-17, 23) / 3.0)
    f, _, _ = fr(d, 0)
    centres = centres[centres <= f[-1]]
    M = np.zeros((NM, len(centres)))
    for m in range(NM):
        fm, mag, _ = fr(d, m)
        M[m] = interp_log(fm, mag, centres)
    lim = float(np.max(np.abs(M[:, centres <= 20000])))
    lim = max(0.05, math.ceil(lim * 20) / 20)
    cmap = LinearSegmentedColormap.from_list("div", ["#2a78d6", "#5598e7", "#9ec5f4", "#383835", "#f4a7a6", "#e66767", "#c43b3a"])
    fig, (ax,) = figure("Response map", f"Magnitude vs input per 1/3-octave band, −18 dBFS  ·  {fs/1000:g} kHz  ·  blue = cut, red = lift, grey = flat",
                        legend=False)
    ax.set_position([0.13, 0.10, 0.785, 0.735])
    im = ax.imshow(M, aspect="auto", cmap=cmap, norm=TwoSlopeNorm(vcenter=0.0, vmin=-lim, vmax=lim), interpolation="nearest")
    ax.set_yticks(range(NM))
    ax.set_yticklabels([f"{mt[1]}  {gate_text(i)}" for i, mt in enumerate(METALS)], fontsize=9.5)
    ax.set_xticks(range(len(centres)))
    nominal = ["20", "25", "31.5", "40", "50", "63", "80", "100", "125", "160", "200", "250", "315", "400", "500", "630", "800",
               "1k", "1.25k", "1.6k", "2k", "2.5k", "3.15k", "4k", "5k", "6.3k", "8k", "10k", "12.5k", "16k", "20k", "25k",
               "31.5k", "40k", "50k", "63k", "80k", "100k", "125k", "160k"]
    ax.set_xticklabels([nominal[i] if i % 2 == 0 else "" for i in range(len(centres))], fontsize=9)
    ax.set_xlabel("1/3-octave band centre (Hz)")
    for s in ax.spines.values():
        s.set_visible(False)
    ax.tick_params(length=0, pad=5)
    ax.set_xticks(np.arange(-0.5, len(centres), 1), minor=True)
    ax.set_yticks(np.arange(-0.5, NM, 1), minor=True)
    ax.grid(which="minor", color=SURFACE, linewidth=2)
    ax.grid(which="major", visible=False)
    k20 = int(np.argmin(np.abs(centres - 20000)))
    ax.axvline(k20 + 0.5, color=TEXT_3, lw=1.0, ls=(0, (3, 3)))
    ax.text(k20 + 0.6, -0.8, "20 kHz →", color=TEXT_3, fontsize=9.5, va="bottom")
    for m in range(NM):
        band = M[m, :k20 + 1]
        k = int(np.argmax(np.abs(band)))
        if abs(band[k]) >= 0.0005:
            ax.text(k, m, f"{band[k]:+.3f}".replace("0.", "."), ha="center", va="center", fontsize=7.5,
                    color=TEXT if abs(band[k]) > 0.5 * lim else "#111")
    cax = fig.add_axes([0.928, 0.10, 0.014, 0.735])
    cb = fig.colorbar(im, cax=cax)
    cb.set_label("dB", color=TEXT_2)
    cb.ax.tick_params(colors=TEXT_3, length=0)
    cb.outline.set_visible(False)
    footer(fig, f"Each row's largest in-band (20 Hz – 20 kHz) value is printed in its cell.  Colours saturate at ±{lim:g} dB; ultrasonic bands beyond that are drawn at full colour.")
    save(fig, out, "04_response_map_third_octave.png")


def g_phase(d, out, fs):
    fig, (ax,) = figure("Phase response", f"All metals at −18 dBFS  ·  {fs/1000:g} kHz native, zero latency  ·  positive = phase lead")
    vals = []
    for m in range(NM):
        f, _, ph = fr(d, m)
        draw(ax, f, ph, m)
        vals.append(ph[in_band(f)])
    freq_axis(ax, 10, f[-1])
    v = np.concatenate(vals)
    st = 2.0 if v.max() - v.min() < 30 else 5.0
    ax.set_ylim(*nice(v.min(), v.max(), st))
    ax.yaxis.set_major_locator(MultipleLocator(st))
    ax.yaxis.set_major_formatter(FuncFormatter(lambda x, _p: f"{x:+g}°" if x else "0°"))
    ax.set_ylabel("Phase")
    ax.set_xlabel("Frequency (Hz)")
    ax.axhline(0, color=TEXT_3, lw=0.9, zorder=1)
    footer(fig, "Bass lead: the winding resistance raises the transformer's low corner (largest for the superalloys).  Treble lag: the gated winding's magnetic inductance.\n"
                "Vertical range set by 20 Hz – 20 kHz.")
    save(fig, out, "05_phase_response.png")


def g_phase_dev(d, out, fs):
    fig, (ax,) = figure("Phase difference from copper", f"Phase of each metal minus copper, −18 dBFS  ·  {fs/1000:g} kHz")
    fc, _, pc = fr(d, COPPER)
    for m in range(NM):
        f, _, ph = fr(d, m)
        draw(ax, f, ph - interp_log(fc, pc, f), m)
    freq_axis(ax, 10, f[-1])
    ax.set_yscale("symlog", linthresh=0.01, linscale=0.6)
    ax.set_ylim(-40, 40)
    ticks = [-10, -1, -0.1, -0.01, 0, 0.01, 0.1, 1, 10]
    ax.yaxis.set_major_locator(FixedLocator(ticks))
    ax.yaxis.set_minor_locator(FixedLocator([]))
    ax.yaxis.set_major_formatter(FuncFormatter(lambda x, _p: f"{x:+g}°" if x else "0°"))
    ax.set_ylabel("Δ phase vs copper (log-scaled)")
    ax.set_xlabel("Frequency (Hz)")
    ax.axhline(0, color=TEXT_3, lw=0.9, zorder=1)
    footer(fig, "Vertical axis is logarithmic above ±0.01° and linear inside it, so large bass and tiny treble differences are both readable.")
    save(fig, out, "06_phase_difference_vs_copper.png")


def g_group_delay(d, out, fs):
    fig, (ax,) = figure("Group delay", f"−dφ/dω from the measured phase, −18 dBFS  ·  {fs/1000:g} kHz native, zero latency")
    for m in range(NM):
        f, _, ph = fr(d, m)
        gd = group_delay(f, ph) * 1e6
        draw(ax, f, gd, m)
    freq_axis(ax, 10, f[-1])
    ax.set_yscale("symlog", linthresh=0.01, linscale=0.6)
    ax.set_ylim(-0.1, 5e3)
    ax.set_yticks([-0.1, -0.01, 0, 0.01, 0.1, 1, 10, 100, 1000])
    ax.yaxis.set_minor_locator(NullLocator())

    def gd_fmt(v, _p=None):
        if v == 0:
            return "0"
        a = abs(v)
        t = f"{a/1000:g} ms" if a >= 1000 else (f"{a:g} µs" if a >= 1 else f"{a*1000:g} ns")
        return ("−" if v < 0 else "") + t
    ax.yaxis.set_major_formatter(FuncFormatter(gd_fmt))
    ax.axhline(0, color=TEXT_3, lw=0.9, zorder=1)
    ax.set_ylabel("Group delay (log above ±10 ns, linear inside)")
    ax.set_xlabel("Frequency (Hz)")
    footer(fig, "Where a metal's phase lag unwinds (phase rising with frequency), group delay dips just below zero: at most −72 ns (Pt-Ir), a slight lead, normal for a minimum-phase shelf.\n"
                "At DXD the plugin has no latency, so this is the frequency-dependent part only.  Below 176.4 kHz the oversampling adds a pure delay (101 samples at 44.1 / 48 kHz, 87 at 88.2 / 96 kHz), reported to the host.")
    save(fig, out, "07_group_delay.png")


def g_level_dependence(d, out, fs):
    fig, (ax,) = figure("Level dependence of the response",
                        f"Magnitude at 0 dBFS minus magnitude at −18 dBFS  ·  {fs/1000:g} kHz  ·  positive = louder input keeps more")
    vals = []
    for m in range(NM):
        f, a, _ = fr(d, m, -18.0)
        _, b, _ = fr(d, m, 0.0)
        draw(ax, f, b - a, m)
        vals.append((b - a)[in_band(f)])
    freq_axis(ax, 10, f[-1])
    v = np.concatenate(vals)
    st = 0.005 if v.max() - v.min() < 0.06 else 0.02
    ax.set_ylim(*nice(v.min(), v.max(), st))
    ax.yaxis.set_major_locator(MultipleLocator(st))
    ax.yaxis.set_major_formatter(db_fmt(3))
    ax.set_ylabel("Δ magnitude, 0 dBFS − (−18 dBFS) (dB)")
    ax.set_xlabel("Frequency (Hz)")
    ax.axhline(0, color=TEXT_3, lw=0.9, zorder=1)
    footer(fig, "Two level-dependent mechanisms: the 84 % Ni core (bottom octave, as in Superalloy 1), and the gate.  Louder audio swings the Curie point further,\n"
                "and the average magnetic inductance over a cycle rises, so the superalloys' top falls a little more at full scale.  Range set by 20 Hz – 20 kHz; the core's bass curves continue upward below 20 Hz.")
    save(fig, out, "08_level_dependence.png")


def g_thd_freq(d, out, fs):
    t = d["thdf"]
    fig, axes = figure("Harmonic distortion vs frequency", f"THD (H2–H9) re fundamental  ·  {fs/1000:g} kHz  ·  top: 0 dBFS   bottom: −18 dBFS",
                       n_rows=2, height_ratios=[1, 1])
    for ax, lv in zip(axes, (0.0, -18.0)):
        for m in range(NM):
            s = t[(t.metal == m) & (t.level_dbfs == lv)].sort_values("freq_hz")
            draw(ax, s.freq_hz.values, np.maximum(s.thd_db.values, FLOOR), m)
        freq_axis(ax, 10, 20000, labels=(lv == -18.0))
        ax.set_ylim(-180, -20)
        ax.yaxis.set_major_locator(MultipleLocator(20))
        ax.yaxis.set_minor_locator(MultipleLocator(10))
        ax.set_ylabel(f"THD at {signed(lv,0) if lv else '0'} dBFS (dB)")
        pct = {-40: "1%", -60: "0.1%", -80: "0.01%", -100: "0.001%", -120: "0.0001%"}
        ax.yaxis.set_major_formatter(FuncFormatter(lambda v, _p: f"{v:g}  ({pct[int(v)]})" if int(v) in pct else f"{v:g}"))
        if lv == 0.0:
            ax.axhline(-60, color="#8a6d3b", lw=1.0, ls=(0, (3, 3)), zorder=1)
            ax.plot([1000], [-60], marker="o", markersize=7, color="#c9a46a", zorder=6)
            ax.annotate("your budget: 0.1 % at 1 kHz, 0 dBFS", xy=(1000, -60), xytext=(1000, -140), color="#c9a46a", fontsize=9.5,
                        ha="center", va="center", arrowprops=dict(arrowstyle="-", color="#8a6d3b", lw=1.0, ls=(0, (2, 2))), zorder=6)
    for ax in axes:
        pos = ax.get_position()
        ax.set_position([0.125, pos.y0, 0.835 - 0.125, pos.height])
    axes[1].set_xlabel("Fundamental frequency (Hz)")
    footer(fig, "Harmonics up to H9 or 0.45·fs.  Below about 200 Hz the superalloys' distortion is the 84 % Ni core's (third harmonic, unchanged from Superalloy 1); above it, and for every metal\n"
                "in the midrange, it is the gate's (second harmonic).  The gate follows each metal's eddy corner: copper's magnetisation stops following above a few hundred hertz, a superalloy's never does.")
    save(fig, out, "09_thd_vs_frequency.png")


def g_thd_level(d, out, fs):
    t = d["thdl"]
    freqs = (100.0, 1000.0, 10000.0)
    fig, axes = figure("Harmonic distortion vs level", f"THD (H2–H9) re fundamental  ·  {fs/1000:g} kHz  ·  rows: 100 Hz, 1 kHz, 10 kHz",
                       n_rows=3, height_ratios=[1, 1, 1])
    for ax, fq in zip(axes, freqs):
        for m in range(NM):
            s = t[(t.metal == m) & (t.freq_hz == fq)].sort_values("level_dbfs")
            draw(ax, s.level_dbfs.values, np.maximum(s.thd_db.values, FLOOR), m)
        ax.set_xlim(-40, 36)
        ax.xaxis.set_major_locator(MultipleLocator(6))
        ax.xaxis.set_major_formatter(FuncFormatter(lambda v, _p: f"{v:+g}" if v else "0") if fq == freqs[-1] else NullFormatter())
        ax.set_ylim(-160, 0)
        ax.yaxis.set_major_locator(MultipleLocator(40))
        ax.yaxis.set_minor_locator(MultipleLocator(20))
        style_axes(ax)
        ax.axvspan(0, 36, color=BAND, zorder=0, lw=0)
        ax.axvline(10.77, color="#8a6d3b", lw=1.1, ls=(0, (3, 3)), zorder=1)
        if fq == freqs[0]:
            ax.text(11.3, -150, "+10.8 dBFS: negative peaks cross the Curie point", color="#c9a46a", fontsize=9.5, va="bottom")
        if fq == 1000.0:
            ax.plot([0], [-60], marker="o", markersize=7, color="#c9a46a", zorder=6)
            ax.text(-1, -57, "budget 0.1 %", color="#c9a46a", fontsize=9.5, va="bottom", ha="right")
        lab = f"{fq/1000:g} kHz" if fq >= 1000 else f"{fq:g} Hz"
        ax.set_ylabel(f"THD at {lab} (dB)")
    axes[-1].set_xlabel("Input level (dBFS)")
    footer(fig, "Shaded: above 0 dBFS (only reachable with floating-point input).  Below the crossing, the gate's distortion rises 1 dB per dB of level (second-harmonic led).\n"
                "Near +10.8 dBFS negative peaks cross the Curie point and distortion peaks; further up the magnetisation is held at its rounded critical value and the share falls.  "
                "At 100 Hz the core's own saturation appears above +32 dBFS.")
    save(fig, out, "10_thd_vs_level.png")


def g_compression(d, out, fs):
    t = d["thdl"]
    freqs = (20.0, 1000.0)
    fig, axes = figure("Level linearity and saturation", f"Fundamental gain vs input level, re the same metal at −40 dBFS  ·  {fs/1000:g} kHz  ·  top: 20 Hz   bottom: 1 kHz",
                       n_rows=2, height_ratios=[1, 1])
    for ax, fq in zip(axes, freqs):
        vals = []
        for m in range(NM):
            s = t[(t.metal == m) & (t.freq_hz == fq)].sort_values("level_dbfs")
            g = s.gain_db.values - s.gain_db.values[0]
            draw(ax, s.level_dbfs.values, g, m)
            vals.append(g)
        ax.set_xlim(-40, 36)
        ax.xaxis.set_major_locator(MultipleLocator(6))
        ax.xaxis.set_major_formatter(FuncFormatter(lambda v, _p: f"{v:+g}" if v else "0") if fq == freqs[-1] else NullFormatter())
        v = np.concatenate(vals)
        tight = v.min() > -0.5
        if tight:                                   # never near 1 dB: zoom so the small Curie-crossing dip is readable
            st = 0.01
            ax.set_ylim(*nice(v.min(), v.max(), st))
            ax.yaxis.set_major_formatter(db_fmt(3))
        else:
            lo = min(-1.5, v.min())
            st = 1.0 if v.max() - lo > 3 else 0.25
            ax.set_ylim(*nice(lo, max(0.2, v.max()), st))
            ax.yaxis.set_major_formatter(db_fmt(2))
        ax.yaxis.set_major_locator(MultipleLocator(st))
        style_axes(ax)
        ax.axvspan(0, 36, color=BAND, zorder=0, lw=0)
        if not tight:
            ax.axhline(-1, color="#8a6d3b", lw=1.0, ls=(0, (3, 3)), zorder=1)
        ax.axvline(10.77, color="#8a6d3b", lw=1.0, ls=(0, (1.5, 3)), zorder=1)
        ax.axhline(0, color=TEXT_3, lw=0.9, zorder=1)
        lab = f"{fq/1000:g} kHz" if fq >= 1000 else f"{fq:g} Hz"
        ax.set_ylabel(f"Gain change at {lab} (dB)")
    axes[-1].set_xlabel("Input level (dBFS)")
    footer(fig, "Dashed horizontal: 1 dB compression.  Dotted vertical: +10.8 dBFS, where negative peaks cross the Curie point.  20 Hz is the core's worst case (core flux follows voltage ÷ frequency).\n"
                "At 1 kHz nothing compresses up to +36 dBFS: the whole spread is −0.023 to +0.016 dB (note the zoomed scale), with a small dip just past the Curie crossing.")
    save(fig, out, "11_compression_saturation.png")


def g_harmonics(d, out, fs):
    t = d["thdl"]
    fig, axes = figure("Harmonic profile at 1 kHz", f"Each harmonic re fundamental, 1 kHz sine  ·  {fs/1000:g} kHz  ·  top: 0 dBFS   bottom: −18 dBFS",
                       n_rows=2, height_ratios=[1, 1])
    hcols = [f"h{k}_db" for k in range(2, 10)]
    for ax, lv in zip(axes, (0.0, -18.0)):
        s = t[(t.freq_hz == 1000.0) & (t.level_dbfs == lv)]
        for m in range(NM):
            row = s[s.metal == m]
            if row.empty:
                continue
            y = np.maximum(row[hcols].values[0].astype(float), FLOOR)
            x = np.arange(2, 10) + (m - NM / 2) * 0.022
            _, _, _, col, ls = METALS[m]
            ax.plot(x, y, color=col, ls=ls, lw=1.4, marker="o", markersize=5.5,
                    markeredgecolor=PANEL, markeredgewidth=1.2, zorder=3)
        ax.set_xlim(1.5, 9.5)
        ax.xaxis.set_major_locator(FixedLocator(range(2, 10)))
        ax.xaxis.set_major_formatter(FuncFormatter(lambda v, _p: f"H{int(v)}") if lv == -18.0 else NullFormatter())
        ax.set_ylim(-200, -40)
        ax.yaxis.set_major_locator(MultipleLocator(20))
        style_axes(ax)
        ax.set_ylabel(f"{signed(lv, 0) if lv else '0'} dBFS (dB re H1)")
    axes[1].set_xlabel("Harmonic")
    footer(fig, "The gate's Curie–Weiss law, χ = χ_lock / (1 + β·v), is asymmetric in the signal voltage, so the series starts with the second harmonic and each order falls away steeply:\n"
                "a smooth, low-order spectrum.  −18 dB of level lowers H2 by 18 dB and H3 by roughly twice that.  The odd residue at H5–H9 (−130 to −200 dB) is the 84 % Ni core.")
    save(fig, out, "12_harmonic_profile_1kHz.png")


def g_imd(d, out, fs):
    t = d["imd"]
    fig, (ax,) = figure("Intermodulation distortion", f"SMPTE (60 Hz + 7 kHz, 4:1), sidebands n = 1–4 re the 7 kHz carrier  ·  {fs/1000:g} kHz")
    for m in range(NM):
        s = t[t.metal == m].sort_values("peak_dbfs")
        draw(ax, s.peak_dbfs.values, np.maximum(s.imd_db.values, FLOOR), m)
    ax.set_xlim(-30, 12)
    ax.xaxis.set_major_locator(MultipleLocator(3))
    ax.xaxis.set_major_formatter(FuncFormatter(lambda v, _p: f"{v:+g}" if v else "0"))
    ax.set_ylim(-120, -20)
    ax.yaxis.set_major_locator(MultipleLocator(20))
    style_axes(ax)
    ax.axvspan(0, 12, color=BAND, zorder=0, lw=0)
    ax.set_ylabel("IMD (dB)")
    ax.set_xlabel("Combined peak level (dBFS)")
    footer(fig, "The 60 Hz tone swings the gate, which modulates the 7 kHz tone's path through the magnetised winding.  The superalloys follow 7 kHz fully, so they intermodulate most;\n"
                "silver, copper and gold barely do, because their magnetisation cannot follow 7 kHz.")
    save(fig, out, "13_imd_smpte.png")


def g_step(d, out, fs):
    t = d["step"]
    fig, (ax,) = figure("Step response", f"−18 dBFS step at 10 ms, output ÷ step height  ·  {fs/1000:g} kHz")
    for m in range(NM):
        s = t[t.metal == m]
        draw(ax, s.t_s.values * 1000, s.y.values, m)
    ax.set_xlim(0, 600)
    ax.xaxis.set_major_locator(MultipleLocator(50))
    ax.xaxis.set_minor_locator(MultipleLocator(10))
    ax.set_ylim(-0.15, 1.1)
    ax.yaxis.set_major_locator(MultipleLocator(0.1))
    style_axes(ax)
    ax.axhline(0, color=TEXT_3, lw=0.9, zorder=1)
    ax.axhline(1, color=TEXT_3, lw=0.7, ls=(0, (3, 3)), zorder=1)
    ax.set_ylabel("Output ÷ step")
    ax.set_xlabel("Time (ms)")
    footer(fig, "A transformer cannot pass DC, so every step decays.  Higher winding resistance raises the low corner: the superalloys fall to 1/e in 68–93 ms, Monel in 250 ms; silver, copper and gold still hold ~90 % at 600 ms.\n"
                "The superconductor's slow fall is the 0.01 Hz drive DC blocker.  The gate acts on microsecond to millisecond scales and does not show at this zoom.")
    save(fig, out, "14_step_response.png")


def g_null_spectrum(d, out, fs):
    t = d["null"]
    fig, (ax,) = figure("Programme null vs superconductor",
                        f"Pink noise at −16 dBFS RMS: 1/3-octave level of (metal output − superconductor output), re programme  ·  {fs/1000:g} kHz",
                        legend=False)
    legend_column(fig, 0.835 + 0.012, metals=range(1, NM))
    fig.axes[0].set_position([0.065, 0.10, 0.77, 0.735])
    vals = []
    for m in range(1, NM):
        s = t[(t.metal == m) & (t.band_hz > 0)].sort_values("band_hz")
        draw(ax, s.band_hz.values, s.null_vs_superconductor_db.values, m, marker="o", markersize=3.5)
        vals.append(s.null_vs_superconductor_db.values)
    freq_axis(ax, 18, 22000, shade=False)
    v = np.concatenate(vals)
    ax.set_ylim(*nice(v.min(), v.max(), 10))
    ax.yaxis.set_major_locator(MultipleLocator(10))
    ax.set_ylabel("Null residual (dB re programme)")
    ax.set_xlabel("1/3-octave band (Hz)")
    footer(fig, "Lower = closer to the environment with no metal.  The residual is mostly phase, not level (bass lead, treble lag), plus the gate's harmonics.")
    save(fig, out, "15_null_spectrum_vs_superconductor.png")


def g_null_bars(d, out, fs):
    t = d["null"]
    bb = t[t.band_hz == 0].set_index("metal")
    fig, (ax,) = figure("Null depth, broadband", "Pink noise at −16 dBFS RMS, 20 Hz – 20 kHz: residual of each metal re programme  ·  lower = closer to no metal",
                        legend=False)
    ax.set_position([0.16, 0.10, 0.80, 0.735])
    ms = list(range(1, NM))
    ys = np.arange(len(ms))[::-1]
    vals = [bb.loc[m, "null_vs_superconductor_db"] for m in ms] + [bb.loc[m, "null_vs_input_db"] for m in ms]
    lo = math.floor((min(vals) - 10) / 10) * 10
    hi = math.ceil((max(vals) + 12) / 10) * 10
    for y, m in zip(ys, ms):
        v = bb.loc[m, "null_vs_superconductor_db"]
        vin = bb.loc[m, "null_vs_input_db"]
        _, label, _, col, _ = METALS[m]
        ax.barh(y, v - lo, left=lo, height=0.62, color=col, zorder=3)
        ax.text(max(v, vin) + 0.8, y, f"{v:.1f} dB", va="center", ha="left", color=TEXT, fontsize=10, zorder=4)
        ax.plot([vin], [y], marker="|", markersize=16, mew=2, color=TEXT_2, zorder=5)
    ax.set_yticks(ys)
    ax.set_yticklabels([f"{METALS[m][1]}  {gate_text(m)}" for m in ms])
    ax.set_xlim(lo, hi)
    ax.xaxis.set_major_locator(MultipleLocator(10))
    ax.xaxis.set_major_formatter(FuncFormatter(lambda v, _p: f"{v:g} dB"))
    style_axes(ax)
    ax.grid(axis="y", visible=False)
    ax.set_xlabel("Residual (dB re programme)")
    sc = bb.loc[0, "null_vs_input_db"]
    footer(fig, f"Bar: null vs superconductor (isolates the metal).  Tick: null vs dry input (adds the shared 0.01 Hz drive DC blocker; the superconductor alone measures {sc:.1f} dB).")
    save(fig, out, "16_null_depth_broadband.png")


def g_host_rate(d, dh, rate, out, fs):
    """The same plugin at a host rate (oversampled) vs the native rate: is any state different?"""
    fig, (ax,) = figure(f"Host rate {rate/1000:g} kHz (oversampled ×{int(round(176400/rate)) if rate < 170000 else 1}) vs {fs/1000:g} kHz native",
                        f"Magnitude at {rate/1000:g} kHz minus magnitude at {fs/1000:g} kHz, every metal, −18 dBFS  ·  20 Hz – 20 kHz")
    vals = []
    lat = None
    for m in range(NM):
        f1, m1, _ = fr(d, m)
        s = dh["fr"][(dh["fr"].metal == m) & (dh["fr"].level_dbfs == -18.0)].sort_values("freq_hz").drop_duplicates(subset="freq_hz")
        lat = int(s.latency_samples.values[0])
        fh, mh = s.freq_hz.values, s.mag_db.values
        keep = (fh >= 20) & (fh <= 20000)
        dv = mh[keep] - interp_log(f1, m1, fh[keep])
        draw(ax, fh[keep], dv, m)
        vals.append(dv)
    freq_axis(ax, 20, 20000, shade=False)
    v = np.concatenate(vals)
    w = max(0.001, float(np.max(np.abs(v))))
    st = 0.001 if w < 0.006 else (0.005 if w < 0.03 else 0.01)
    ax.set_ylim(-max(2 * st, math.ceil(w / st) * st * 1.2), max(2 * st, math.ceil(w / st) * st * 1.2))
    ax.yaxis.set_major_locator(MultipleLocator(st))
    ax.yaxis.set_major_formatter(db_fmt(3))
    ax.set_ylabel("Δ magnitude (dB)")
    ax.set_xlabel("Frequency (Hz)")
    ax.axhline(0, color=TEXT_3, lw=0.9, zorder=1)
    footer(fig, f"Worst difference in band: {w:.4f} dB.  The oversampled path runs the same DSP at 176.4 kHz inside linear-phase half-band filters (flat to 20 kHz), "
                f"so it adds only a pure delay ({lat} samples, reported to the host).\n"
                "What remains is the internal rate itself (176.4 vs 352.8 kHz): the trapezoidal integration warps the highest frequencies very slightly differently.")
    save(fig, out, f"17_host_rate_{int(rate)}_vs_native.png")


def g_character(d, out, fs):
    """One picture per state: tone (top-octave tilt) against harmonics (THD at 1 kHz), bubble = bass lead."""
    t = d["thdf"]
    fs0, ms0, p0 = fr(d, SUPER)
    fig, (ax,) = figure("Character map: every metal at a glance",
                        f"Across: top-octave change vs superconductor at 20 kHz  ·  up: THD at 1 kHz, 0 dBFS  ·  ring size: bass phase lead at 20 Hz  ·  {fs/1000:g} kHz",
                        legend=False)
    ax.set_position([0.14, 0.13, 0.82, 0.70])
    pts = []
    for m in range(1, NM):
        f, mag, ph = fr(d, m)
        top = interp_log(f, mag, 20000.0) - interp_log(fs0, ms0, 20000.0)
        lead = interp_log(f, ph, 20.0) - interp_log(fs0, p0, 20.0)
        s = t[(t.metal == m) & (t.level_dbfs == 0.0)]
        thd = s.iloc[(s.freq_hz - 1000.0).abs().argsort()[:1]].thd_db.values[0]
        pts.append((m, top, thd, lead))
    for m, top, thd, lead in pts:
        _, label, _, col, _ = METALS[m]
        ax.scatter([top], [thd], s=60 + 90 * abs(lead), facecolor=col, edgecolor=PANEL, linewidth=1.5, zorder=4, alpha=0.95)
    # labels: the seven superalloys sit within 0.02 dB and 1 dB of each other, so they share one label
    cluster = [8, 9, 10, 11, 12, 13, 14]
    dy = {1: -1.1, 2: 1.1}                                  # silver below, copper above (0.9 dB apart)
    for m, top, thd, lead in pts:
        if m in cluster:
            continue
        ax.text(top + 0.006, thd + dy.get(m, 0.0), f"{METALS[m][1]}  {gate_text(m)}", color=TEXT_2, fontsize=10, va="center", zorder=5)
    cp = [p for p in pts if p[0] in cluster]
    cx = min(p[1] for p in cp)
    cy = max(p[2] for p in cp)
    ax.text(cx - 0.004, min(p[2] for p in cp) - 1.6,
            "Superalloys: Haynes 188, MP35N, Waspaloy, Inconel 718,\nHastelloy C-276, Inconel 625, René 41  (+8.3 … +60 kV)",
            color=TEXT_2, fontsize=10, va="top", ha="left", zorder=5, linespacing=1.4)
    xs = [p[1] for p in pts]
    ys = [p[2] for p in pts]
    ax.set_xlim(min(xs) - 0.03, max(xs) + 0.10)
    ax.set_ylim(min(ys) - 4, max(ys) + 3)
    ax.xaxis.set_major_formatter(db_fmt(2))
    ax.yaxis.set_major_formatter(FuncFormatter(lambda v, _p: f"{v:g} dB  ({pct_label(v)})"))
    style_axes(ax)
    ax.axhline(-60, color="#8a6d3b", lw=1.0, ls=(0, (3, 3)), zorder=1)
    ax.text(ax.get_xlim()[0] + 0.005, -59.5, "0.1 % budget", color="#c9a46a", fontsize=9.5, va="bottom")
    ax.set_xlabel("Top octave: magnitude at 20 kHz minus superconductor (dB)  ·  left = darker")
    ax.set_ylabel("THD at 1 kHz, 0 dBFS")
    footer(fig, "Three families appear: silver, copper and gold (open top, harmonics only in the bass); rhodium, iridium and Pt-Ir (in between); Monel and the superalloys (gentle top, harmonics across the band).\n"
                "Ring size grows with the bass phase lead at 20 Hz (the winding resistance).  Superconductor: the origin of the map (0 dB, no distortion), not drawn.")
    save(fig, out, "18_character_map.png")


def scorecard(d, out, fs):
    fs0, ms0, p0 = fr(d, SUPER)
    t, L, imd, nl = d["thdf"], d["thdl"], d["imd"], d["null"]
    rows = []
    for m in range(NM):
        f, mag, ph = fr(d, m)
        band = in_band(f)
        fc_, mc_, _ = fr(d, COPPER)
        dv = mag[band] - interp_log(fc_, mc_, f[band])
        worst = dv[np.argmax(np.abs(dv))]
        m20 = interp_log(f, mag, 20.0)
        m20k = interp_log(f, mag, 20000.0)
        p20 = interp_log(f, ph, 20.0)
        p20k = interp_log(f, ph, 20000.0)

        def thd_at(lv, fq):
            s = t[(t.metal == m) & (t.level_dbfs == lv)]
            return s.iloc[(s.freq_hz - fq).abs().argsort()[:1]].thd_db.values[0]

        th100, th1k, th10k = thd_at(0.0, 100.0), thd_at(0.0, 1000.0), thd_at(0.0, 10000.0)
        h = L[(L.metal == m) & (L.freq_hz == 1000.0) & (L.level_dbfs == 0.0)]
        h2 = h.h2_db.values[0] if not h.empty else float("nan")
        h3 = h.h3_db.values[0] if not h.empty else float("nan")
        im0 = imd[(imd.metal == m) & (imd.peak_dbfs == 0.0)].imd_db.values[0]
        nsc = nl[(nl.metal == m) & (nl.band_hz == 0)].null_vs_superconductor_db.values[0]
        rows.append([
            METALS[m][1], gate_text(m),
            signed(m20, 3), signed(m20k, 3),
            "ref" if m == COPPER else signed(worst, 3),
            f"{p20:+.2f}°", f"{p20k:+.2f}°",
            pct_label(th100, True), pct_label(th1k, True), pct_label(th10k, True),
            "—" if h2 < -190 else f"{h2:.1f} / {h3:.1f}",
            "—" if im0 < -190 else f"{im0:.1f} dB",
            "ref" if m == SUPER else f"{nsc:.1f} dB",
        ])
    cols = ["Metal", "Gate", "20 Hz\n(dB)", "20 kHz\n(dB)", "Worst Δ vs\ncopper (dB)", "Phase\n@ 20 Hz", "Phase\n@ 20 kHz",
            "THD 100 Hz\n0 dBFS", "THD 1 kHz\n0 dBFS", "THD 10 kHz\n0 dBFS", "H2 / H3 @ 1 kHz\n0 dBFS (dB)", "IMD SMPTE\n0 dBFS", "Null vs\nsupercond."]
    fig = plt.figure(figsize=(19, 9.6), dpi=150)
    fig.text(0.03, 0.950, "SUPERALLOY 2  ·  v0.1  ·  ANALYSIS", color=TEXT_3, fontsize=10.5, fontweight="bold")
    fig.text(0.03, 0.905, "Scorecard: every state of the plugin", color=TEXT, fontsize=23, fontweight="bold")
    fig.text(0.03, 0.870, f"Every number measured from the plugin processor at {fs/1000:g} kHz.  Response at −18 dBFS; deviation over 20 Hz – 20 kHz.  "
             "Bypass (not a row): output = input exactly.", color=TEXT_2, fontsize=11.5)
    ax = fig.add_axes([0.03, 0.07, 0.94, 0.77])
    ax.axis("off")
    widths = np.array([1.5, 0.95, 0.8, 0.8, 1.05, 0.8, 0.8, 0.9, 0.9, 0.9, 1.15, 0.95, 0.9])
    xs = np.concatenate([[0], np.cumsum(widths)]) / widths.sum()
    nrow = len(rows) + 1
    rh = 1.0 / nrow
    for j, c in enumerate(cols):
        ax.text(xs[j] + 0.004 if j == 0 else xs[j + 1] - 0.006, 1 - rh * 0.5, c, ha="left" if j == 0 else "right",
                va="center", color=TEXT_3, fontsize=9.5, fontweight="bold", transform=ax.transAxes)
    for i, r in enumerate(rows):
        y = 1 - rh * (i + 1.5)
        if i % 2 == 0:
            ax.add_patch(plt.Rectangle((0, y - rh / 2), 1, rh, color="#20201e", transform=ax.transAxes, zorder=0, lw=0))
        _, _, _, col, ls = METALS[i]
        ax.add_line(Line2D([0.002, 0.030], [y, y], color=col, lw=2.6, ls=ls, transform=ax.transAxes))
        for j, v in enumerate(r):
            if j == 0:
                ax.text(0.036, y, v, ha="left", va="center", color=TEXT, fontsize=10.5, transform=ax.transAxes)
            else:
                ax.text(xs[j + 1] - 0.006, y, v, ha="right", va="center",
                        color=TEXT if v not in ("ref", "—", "not gated") else TEXT_3, fontsize=10.5, transform=ax.transAxes,
                        family="DejaVu Sans Mono" if any(ch.isdigit() for ch in v) else None)
    ax.axhline(1 - rh, color=GRID_MAJOR, lw=1)
    fig.text(0.03, 0.03, "—: below the −190 dB measurement floor.   Gate: the voltage that locks the metal at its magnetic onset (negative for Monel: it is magnetic at 25 °C with no gate).   "
             "Null: pink noise at −16 dBFS RMS, 20 Hz – 20 kHz.", color=TEXT_3, fontsize=9.5)
    fig.savefig(os.path.join(out, "00_scorecard.png"), facecolor=SURFACE)
    plt.close(fig)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    flags = [a for a in sys.argv[1:] if a.startswith("--")]
    only = [f.split("=", 1)[1].split(",") for f in flags if f.startswith("--only=")]
    only = set(only[0]) if only else None
    host = [f.split("=", 1)[1] for f in flags if f.startswith("--host=")]
    resp, adir, out = args[0], args[1], args[2]
    fs = float(args[3]) if len(args) > 3 else 352800.0
    os.makedirs(out, exist_ok=True)
    d = load(resp, adir)
    for g in (scorecard, g_magnitude, g_dev_copper, g_dev_zoom, g_heatmap, g_phase, g_phase_dev, g_group_delay,
              g_level_dependence, g_thd_freq, g_thd_level, g_compression, g_harmonics, g_imd, g_step,
              g_null_spectrum, g_null_bars, g_character):
        if only is not None and g.__name__ not in only:
            continue
        g(d, out, fs)
        print("rendered", g.__name__)
    for h in host:
        csv, rate = h.split(",")
        if only is None or "g_host_rate" in only:
            g_host_rate(d, {"fr": pd.read_csv(csv)}, float(rate), out, fs)
            print("rendered g_host_rate", rate)


if __name__ == "__main__":
    main()
