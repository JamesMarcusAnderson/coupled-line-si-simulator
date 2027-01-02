#!/usr/bin/env python3
import json
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def defines():
    out = {}
    with open(os.path.join(ROOT, "sisim.c")) as fh:
        for line in fh:
            m = re.match(r"#define (L_SELF|L_MUT|C_GND|C_MUT|R_DIFF_TERM)"
                         r" ([\d.]+)(e-?\d+)?", line)
            if m:
                val = float(m.group(2))
                if m.group(3):
                    val *= 10 ** int(m.group(3)[1:])
                out[m.group(1)] = val
    return out


def ranges():
    out = {}
    keys = {"lossy eye height (mV)": "lossy_h",
            "lossy eye width (ns)": "lossy_w",
            "lossless eye height (mV)": "lossless_h",
            "lossless eye width (ns)": "lossless_w",
            "NEXT (dB)": "next"}
    with open(os.path.join(ROOT, "test.sh")) as fh:
        for line in fh:
            m = re.match(r'check "([^"]+)"\s+"\$\w+"\s+(-?[\d.]+)\s+(-?[\d.]+)', line)
            if m and m.group(1) in keys:
                out[keys[m.group(1)]] = (float(m.group(2)), float(m.group(3)))
    return out


def derived():
    d = defines()
    zodd = math.sqrt((d["L_SELF"] - d["L_MUT"]) / (d["C_GND"] + 2 * d["C_MUT"]))
    return {"zodd": zodd, "zdiff": 2 * zodd, "rterm": d["R_DIFF_TERM"]}


def drifts():
    d = derived()
    rng = ranges()
    with open(os.path.join(ROOT, "README.md")) as fh:
        readme = fh.read()
    out = []
    m = re.search(r"Zodd ≈ ([\d.]+) Ω", readme)
    if not m or abs(float(m.group(1)) - d["zodd"]) > 0.05:
        out.append({"path": "README.md",
                    "old": m.group(0) if m else "",
                    "new": "Zodd ≈ %.1f Ω" % d["zodd"],
                    "claim": "zodd"})
    m = re.search(r"\| Differential impedance \| ≈ ([\d.]+) Ω", readme)
    if not m or abs(float(m.group(1)) - d["zdiff"]) > 0.5:
        out.append({"path": "README.md",
                    "old": m.group(0) if m else "",
                    "new": "| Differential impedance | ≈ %d Ω" % round(d["zdiff"]),
                    "claim": "zdiff"})
    figs = {}
    blocks = re.findall(r"EYE_HEIGHT_MV=([\d.]+)\nEYE_WIDTH_NS=([\d.]+)", readme)
    if len(blocks) >= 2:
        figs["lossy_h"] = float(blocks[0][0])
        figs["lossy_w"] = float(blocks[0][1])
        figs["lossless_h"] = float(blocks[1][0])
        figs["lossless_w"] = float(blocks[1][1])
    m = re.search(r"NEXT_DB=(-[\d.]+)", readme)
    if m:
        figs["next"] = float(m.group(1))
    for key, val in figs.items():
        lo, hi = rng[key]
        if not (lo <= val <= hi):
            out.append({"path": "README.md", "old": "", "new": "",
                        "claim": "figure_out_of_range:" + key})
    if abs(d["rterm"] - d["zdiff"]) > 0.5:
        out.append({"path": "README.md", "old": "", "new": "",
                    "claim": "termination_mismatch"})
    return out


def main():
    d = drifts()
    score = 1000 - 100 * len(d)
    if not os.path.isfile(os.path.join(ROOT, "AUTONOMY.md")):
        score -= 25
    if len(sys.argv) > 1 and sys.argv[1] == "--edits":
        print(json.dumps([e for e in d if e["old"]]))
    else:
        print(score)
    return 0


if __name__ == "__main__":
    sys.exit(main())
