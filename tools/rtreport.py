#!/usr/bin/env python3
"""rtreport - turn RTLab CSV output into charts and a readable report.

Standard library only: no numpy, no matplotlib, nothing to install.  SVG is
text, so the charts are small, diffable and render anywhere a browser does.

usage:
    python3 tools/rtreport.py results/ --out report/
"""
from __future__ import annotations

import argparse
import csv
import math
import os
import sys
from typing import Dict, List, Tuple

MODES = ["pulse", "posix", "sleep", "naive", "spin"]
TITLES = {
    "pulse": "QNX timer pulse",
    "posix": "POSIX timer + signal",
    "sleep": "sleep to deadline",
    "naive": "naive nanosleep",
    "spin": "busy wait (floor)",
}
COLORS = {
    "pulse": "#1f6feb",
    "posix": "#8250df",
    "sleep": "#bf8700",
    "naive": "#cf222e",
    "spin": "#1a7f37",
}
PIL_COLORS = {"none": "#cf222e", "inherit": "#1a7f37"}


# ------------------------------------------------------------------ loading
def load_csv(path: str) -> Tuple[Dict[str, str], List[int]]:
    """Returns (metadata, lateness values)."""
    meta: Dict[str, str] = {}
    lateness: List[int] = []
    with open(path, newline="", encoding="utf-8") as fh:
        first = True
        for row in csv.reader(fh):
            if not row:
                continue
            if row[0].startswith("#"):
                for token in row[0].lstrip("# ").split():
                    if "=" in token:
                        k, v = token.split("=", 1)
                        meta[k] = v
                continue
            if first:
                first = False  # header line
                continue
            try:
                lateness.append(int(row[1]))
            except (IndexError, ValueError):
                continue
    return meta, lateness


def pct(sorted_vals: List[int], p: float) -> float:
    if not sorted_vals:
        return 0.0
    if p <= 0:
        return float(sorted_vals[0])
    if p >= 100:
        return float(sorted_vals[-1])
    idx = (p / 100.0) * (len(sorted_vals) - 1)
    return float(sorted_vals[int(idx + 0.5)])


def human_ns(ns: float) -> str:
    a = abs(ns)
    if a < 1000:
        return f"{ns:.0f} ns"
    if a < 1_000_000:
        return f"{ns / 1000:.2f} us"
    return f"{ns / 1e6:.2f} ms"


# --------------------------------------------------------------------- svg
def esc(s: str) -> str:
    return (s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;"))


def svg_open(w: int, h: int, title: str) -> List[str]:
    return [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" '
        f'viewBox="0 0 {w} {h}" font-family="ui-sans-serif,Segoe UI,Helvetica,Arial" '
        f'font-size="12">',
        f'<rect width="{w}" height="{h}" fill="#ffffff"/>',
        f'<text x="{w/2:.0f}" y="24" text-anchor="middle" font-size="15" '
        f'font-weight="600" fill="#1f2328">{esc(title)}</text>',
    ]


def log_x(v: float, lo: float, hi: float, x0: float, x1: float) -> float:
    v = max(v, 1e-9)
    lo = math.log10(max(lo, 1e-9))
    hi = math.log10(max(hi, lo + 1e-9))
    frac = (math.log10(max(v, 10 ** lo)) - lo) / (hi - lo)
    return x0 + frac * (x1 - x0)


def axis_frame(parts: List[str], x0: float, y0: float, x1: float, y1: float,
               xlabel: str, ylabel: str) -> None:
    parts.append(f'<line x1="{x0}" y1="{y1}" x2="{x1}" y2="{y1}" stroke="#1f2328" stroke-width="1"/>')
    parts.append(f'<line x1="{x0}" y1="{y1}" x2="{x0}" y2="{y0}" stroke="#1f2328" stroke-width="1"/>')
    parts.append(f'<text x="{(x0 + x1) / 2:.0f}" y="{y1 + 42}" text-anchor="middle" fill="#59636e">{esc(xlabel)}</text>')
    parts.append(f'<text x="{x0 - 46}" y="{(y0 + y1) / 2:.0f}" text-anchor="middle" '
                 f'transform="rotate(-90 {x0 - 46} {(y0 + y1) / 2:.0f})" fill="#59636e">{esc(ylabel)}</text>')


def chart_cdf(data: Dict[str, List[int]], out: str) -> None:
    W, H = 760, 440
    x0, y0, x1, y1 = 90, 50, W - 30, H - 70
    allv = [v for vals in data.values() for v in vals if v > 0]
    if not allv:
        return
    lo = min(allv)
    hi = max(allv)
    parts = svg_open(W, H, "Distribution of wake-up lateness (cumulative)")

    # x grid: powers of ten from microseconds up
    for e in range(-2, 8):
        v = 10.0 ** e
        if v < lo * 0.5 or v > hi * 2:
            continue
        x = log_x(v, lo, hi, x0, x1)
        parts.append(f'<line x1="{x:.1f}" y1="{y0}" x2="{x:.1f}" y2="{y1}" stroke="#eaeef2"/>')
        label = human_ns(v)
        parts.append(f'<text x="{x:.1f}" y="{y1 + 16}" text-anchor="middle" fill="#59636e">{label}</text>')
    for p in (0, 25, 50, 75, 90, 99, 100):
        y = y1 - (p / 100.0) * (y1 - y0)
        parts.append(f'<line x1="{x0}" y1="{y:.1f}" x2="{x1}" y2="{y:.1f}" stroke="#eaeef2"/>')
        parts.append(f'<text x="{x0 - 10}" y="{y + 4:.1f}" text-anchor="end" fill="#59636e">{p}%</text>')

    for name in MODES:
        vals = data.get(name)
        if not vals:
            continue
        vals = sorted(vals)
        n = len(vals)
        step = max(1, n // 400)
        pts = []
        for i in range(0, n, step):
            x = log_x(vals[i], lo, hi, x0, x1)
            y = y1 - (100.0 * i / (n - 1)) * (y1 - y0)
            pts.append(f"{x:.1f},{y:.1f}")
        pts.append(f"{log_x(vals[-1], lo, hi, x0, x1):.1f},{y0:.1f}")
        parts.append(f'<polyline points="{" ".join(pts)}" fill="none" stroke="{COLORS.get(name, "#444")}" stroke-width="2"/>')

    axis_frame(parts, x0, y0, x1, y1, "lateness (log scale)", "wake-ups at or below (%)")
    legend_x = x0 + 8
    for i, name in enumerate([m for m in MODES if data.get(m)]):
        y = y0 + 14 + i * 18
        parts.append(f'<line x1="{legend_x}" y1="{y}" x2="{legend_x + 22}" y2="{y}" stroke="{COLORS.get(name, "#444")}" stroke-width="3"/>')
        parts.append(f'<text x="{legend_x + 30}" y="{y + 4}" fill="#1f2328">{esc(TITLES.get(name, name))}</text>')
    parts.append("</svg>")
    open(out, "w", encoding="utf-8").write("\n".join(parts))


def chart_bars(rows: List[Tuple[str, Dict[str, float]]], out: str, title: str,
               ylabel: str, color_by: Dict[str, str]) -> None:
    W, H = 760, 420
    x0, y0, x1, y1 = 100, 60, W - 30, H - 80
    series = ["p50", "p99", "p99.9", "max"]
    values = [r[1][s] for r in rows for s in series if r[1][s] > 0]
    if not values:
        return
    lo, hi = min(values), max(values)
    if hi <= lo:
        hi = lo * 2.0
    parts = svg_open(W, H, title)

    # log y grid
    for e in range(-3, 9):
        v = 10.0 ** e
        if v < lo * 0.5 or v > hi * 2:
            continue
        frac = (math.log10(v) - math.log10(lo)) / (math.log10(hi) - math.log10(lo))
        y = y1 - frac * (y1 - y0)
        parts.append(f'<line x1="{x0}" y1="{y:.1f}" x2="{x1}" y2="{y:.1f}" stroke="#eaeef2"/>')
        parts.append(f'<text x="{x0 - 8}" y="{y + 4:.1f}" text-anchor="end" fill="#59636e">{human_ns(v)}</text>')

    group_w = (x1 - x0) / max(1, len(rows))
    bar_w = min(26.0, group_w / (len(series) + 1))
    for gi, (name, stats) in enumerate(rows):
        gx = x0 + gi * group_w
        color = color_by.get(name, "#1f6feb")
        for si, s in enumerate(series):
            v = stats[s]
            if v <= 0:
                continue
            frac = (math.log10(v) - math.log10(lo)) / (math.log10(hi) - math.log10(lo))
            h = max(2.0, frac * (y1 - y0))
            x = gx + group_w / 2 - (len(series) * bar_w) / 2 + si * bar_w
            opacity = 0.45 + 0.18 * si
            parts.append(f'<rect x="{x:.1f}" y="{y1 - h:.1f}" width="{bar_w - 3:.1f}" height="{h:.1f}" '
                         f'fill="{color}" opacity="{min(opacity, 1.0):.2f}" rx="2"/>')
        label = TITLES.get(name, name)
        parts.append(f'<text x="{gx + group_w / 2:.0f}" y="{y1 + 18}" text-anchor="middle" fill="#1f2328">{esc(label)}</text>')

    axis_frame(parts, x0, y0, x1, y1, "", ylabel)
    lx = x0 + 8
    for i, s in enumerate(series):
        y = y0 - 26 + 0
        parts.append(f'<rect x="{lx + i * 86}" y="{y - 9}" width="12" height="12" fill="#1f6feb" '
                     f'opacity="{min(0.45 + 0.18 * i, 1.0):.2f}" rx="2"/>')
        parts.append(f'<text x="{lx + i * 86 + 18}" y="{y + 1}" fill="#1f2328">{esc(s)}</text>')
    parts.append("</svg>")
    open(out, "w", encoding="utf-8").write("\n".join(parts))


def chart_pilab(data: Dict[str, List[int]], out: str) -> None:
    if not data:
        return
    W, H = 620, 360
    x0, y0, x1, y1 = 100, 60, W - 30, H - 80
    rows = []
    for proto in ("none", "inherit"):
        vals = sorted(data.get(proto, []))
        if not vals:
            continue
        rows.append((proto, {"p50": pct(vals, 50), "p99": pct(vals, 99),
                             "p99.9": pct(vals, 99.9), "max": float(vals[-1])}))
    if not rows:
        return
    chart_bars(rows, out, "Priority inversion: how long the high priority thread waits",
               "blocked time (log scale)",
               {"none": PIL_COLORS["none"], "inherit": PIL_COLORS["inherit"]})


def chart_pilab_title_fix(path: str) -> None:
    """Replace protocol keys with readable labels in the pilab chart."""
    try:
        text = open(path, encoding="utf-8").read()
    except OSError:
        return
    text = text.replace(">none<", ">no inheritance<").replace(">inherit<", ">priority inheritance<")
    open(path, "w", encoding="utf-8").write(text)


# ------------------------------------------------------------------ report
def main() -> int:
    ap = argparse.ArgumentParser(description="Build the RTLab report from CSV output")
    ap.add_argument("results", help="directory with rtlab CSV/JSON output")
    ap.add_argument("--out", default="report", help="output directory (default: report)")
    args = ap.parse_args()

    if not os.path.isdir(args.results):
        print(f"rtreport: no such directory: {args.results}", file=sys.stderr)
        return 2
    os.makedirs(args.out, exist_ok=True)

    data: Dict[str, List[int]] = {}
    meta: Dict[str, Dict[str, str]] = {}
    for name in MODES:
        path = os.path.join(args.results, f"{name}.csv")
        if os.path.exists(path):
            m, vals = load_csv(path)
            if vals:
                data[name] = vals
                meta[name] = m

    pilab: Dict[str, List[int]] = {}
    for proto in ("none", "inherit"):
        path = os.path.join(args.results, f"pilab-{proto}.csv")
        if os.path.exists(path):
            _, vals = load_csv(path)
            # pilab csv: attempt,block_ns -> load_csv takes column 1, which is right
            if vals:
                pilab[proto] = vals

    if not data:
        print("rtreport: no rtlab CSV files found", file=sys.stderr)
        return 1

    chart_cdf(data, os.path.join(args.out, "jitter-cdf.svg"))

    rows = []
    for name in MODES:
        if name not in data:
            continue
        vals = sorted(data[name])
        rows.append((name, {
            "p50": pct(vals, 50), "p99": pct(vals, 99),
            "p99.9": pct(vals, 99.9), "max": float(vals[-1]),
        }))
    chart_bars(rows, os.path.join(args.out, "jitter-bars.svg"),
               "Wake-up lateness by wait strategy", "lateness (log scale)",
               {m: COLORS.get(m, "#1f6feb") for m in MODES})

    if pilab:
        chart_pilab(pilab, os.path.join(args.out, "pilab.svg"))
        chart_pilab_title_fix(os.path.join(args.out, "pilab.svg"))

    platform = next((m.get("platform", "?") for m in meta.values()), "?")
    period = next((m.get("period_ns", "?") for m in meta.values()), "?")

    md = []
    md.append("# RTLab measurement report\n")
    if platform != "qnx":
        md.append("> **These numbers come from a development host build, not from QNX.** "
                  "They exist to prove the tool works. Report only QNX runs.\n")
    md.append(f"- platform: `{platform}`")
    md.append(f"- period: `{period}` ns")
    md.append(f"- modes measured: {', '.join(data)}\n")

    md.append("## Wake-up lateness\n")
    md.append("| strategy | p50 | p99 | p99.9 | max | ratio to best p99 |")
    md.append("|---|---|---|---|---|---|")
    best = min((s["p99"] for _, s in rows), default=1.0) or 1.0
    for name, s in rows:
        md.append(f"| {TITLES.get(name, name)} | {human_ns(s['p50'])} | {human_ns(s['p99'])} "
                  f"| {human_ns(s['p99.9'])} | {human_ns(s['max'])} | {s['p99'] / best:.1f}x |")
    md.append("")
    md.append("![lateness by strategy](jitter-bars.svg)\n")
    md.append("![cumulative lateness](jitter-cdf.svg)\n")

    if pilab:
        md.append("## Priority inversion\n")
        md.append("| mutex protocol | p50 wait | max wait |")
        md.append("|---|---|---|")
        for proto in ("none", "inherit"):
            if proto not in pilab:
                continue
            vals = sorted(pilab[proto])
            label = "no inheritance" if proto == "none" else "priority inheritance"
            md.append(f"| {label} | {human_ns(pct(vals, 50))} | {human_ns(float(vals[-1]))} |")
        md.append("")
        md.append("![priority inversion](pilab.svg)\n")

    open(os.path.join(args.out, "report.md"), "w", encoding="utf-8").write("\n".join(md))
    print(f"wrote {os.path.join(args.out, 'report.md')} and {len(os.listdir(args.out)) - 1} charts")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
