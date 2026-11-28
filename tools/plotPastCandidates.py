"""Superalloy 2 — plotPastCandidates.py: draws the Past voicing study.
Usage: python3 plotPastCandidates.py <curves.csv from pastCandidates> <out-dir>"""
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import plotAnalysis2 as P
import numpy as np, pandas as pd
import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter, MultipleLocator, FixedLocator
from matplotlib.lines import Line2D

d = pd.read_csv(sys.argv[1])
C = [  # d0, label, colour, style
    (3.00, "Below  (8.9 K above Curie)",            "#e8dcc4", (0, (1.2, 2.2))),
    (1.00, "Onset  (2.95 K above, v0.1)",           "#c9a46a", "-"),
    (0.50, "A  Warm  (1.48 K above)",               "#e07b39", "-"),
    (0.35, "B  Thick  (1.03 K above)",              "#d14b4b", (0, (6, 2))),
    (-0.25, "C  Magnetic  (0.74 K past Curie)",     "#a463c9", "-"),
    (-0.10, "D  Fuzz  (0.30 K past Curie)",         "#5b8def", (0, (3, 1.5, 1, 1.5))),
]
fig, (ax1, ax2) = P.figure("Past: four candidates, René 41",
                           "THD (H2–H9) of a 1 kHz sine vs level, and the harmonic ladder at −6 dBFS  ·  176.4 kHz internal rate  ·  the other superalloys measure within about 12 %",
                           n_rows=2, height_ratios=[1.35, 1], legend=False)
fig.texts[0].set_text("SUPERALLOY 2  ·  v0.2  ·  DESIGN")
ax1.get_subplotspec().get_gridspec().update(hspace=0.34, left=0.075)
for d0, lab, col, ls in C:
    s = d[np.isclose(d.d0, d0)].sort_values("level")
    ax1.plot(s.level, 20 * np.log10(s.thd), color=col, ls=ls, lw=2.2 if d0 not in (3.0, 1.0) else 1.8, label=lab)
P.style_axes(ax1)
ax1.set_xlim(-42, 3); ax1.set_ylim(-110, -30)
ax1.xaxis.set_major_locator(MultipleLocator(6))
ax1.xaxis.set_major_formatter(FuncFormatter(lambda v, _p: f"{v:+g}" if v else "0"))
pct = {-40: "1 %", -60: "0.1 %", -80: "0.01 %", -100: "0.001 %"}
ax1.yaxis.set_major_locator(FixedLocator([-100, -80, -60, -40]))
ax1.yaxis.set_minor_locator(MultipleLocator(10))
ax1.yaxis.set_major_formatter(FuncFormatter(lambda v, _p: pct.get(int(round(v)), "")))
ax1.set_ylabel("THD at 1 kHz")
ax1.set_xlabel("Input level (dBFS)")
ax1.axvline(-1.3, color="#a463c9", lw=0.9, ls=(0, (1, 3)))
ax1.text(-1.6, -106, "C crosses Curie\n−1.3 dBFS", color="#a463c9", fontsize=9, ha="right", va="bottom")
ax1.axvline(-9.2, color="#5b8def", lw=0.9, ls=(0, (1, 3)))
ax1.text(-9.5, -106, "D crosses Curie\n−9.2 dBFS", color="#5b8def", fontsize=9, ha="right", va="bottom")
ax1.legend(loc="upper left", frameon=False, labelcolor=P.TEXT_2, fontsize=10.5, ncol=2)

# harmonic ladder at -6 dBFS
orders = [2, 3, 4, 5, 6, 7]
w = 0.13
for i, (d0, lab, col, ls) in enumerate(C):
    s = d[np.isclose(d.d0, d0) & np.isclose(d.level, -6.0)].iloc[0]
    vals = [20 * np.log10(max(s[f"h{k}"], 1e-12)) for k in orders]
    x = np.arange(len(orders)) + (i - 2.5) * w
    ax2.bar(x, [v + 160 for v in vals], bottom=-160, width=w * 0.86, color=col, edgecolor=P.SURFACE, linewidth=0.6)
P.style_axes(ax2)
ax2.set_xticks(range(len(orders))); ax2.set_xticklabels([f"H{k}" for k in orders])
ax2.set_ylim(-160, -30); ax2.yaxis.set_major_locator(MultipleLocator(20))
ax2.yaxis.set_major_formatter(FuncFormatter(lambda v, _p: f"{v:g} dB"))
ax2.set_ylabel("Harmonic re fundamental, −6 dBFS")
ax2.grid(axis="x", visible=False)
P.footer(fig, "Musical when THD rises smoothly with level and each harmonic sits below the one before it.  A, B and C do both; D flattens out (H2, H3 and H4 at similar levels) and stays gritty at low level.\n"
              "The dotted lines mark where the music swings the metal across its Curie point.  Below that level the curve is smooth; above it the character changes.")
P.save(fig, sys.argv[2], "Superalloy2_v0.2_Past_candidates.png")
print("ok")
