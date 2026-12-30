# coupled-line-si-simulator

A from-scratch signal-integrity simulator in pure C11. It models a
100 mm coupled differential pair as a lumped RLGC ladder (200 segments)
and advances it in the time domain with a staggered leapfrog scheme —
no commercial field solver, no third-party code, only libm.

It was written to simulate the channel on the
[usb2-hs-signal-integrity-board](https://github.com/JamesMarcusAnderson/usb2-hs-signal-integrity-board):
a 4-layer USB 2.0 test board with a 90 Ω controlled-impedance
differential pair.

## What it does

- **Default run** — drives the pair with a behavioral Thevenin source
  (±400 mV per side, 45 Ω source resistance, 500 ps raised-cosine
  edges) carrying a PRBS-7 stream at 480 Mbps, into a 91 Ω differential
  far-end termination. The far-end waveform is folded into an eye
  diagram; the program prints eye height and eye width.
- **`./sisim lossless`** — same run with R and G zeroed, as a sanity
  reference (the eye must open wider).
- **`./sisim next`** — adds a third, quiet single-ended victim line
  coupled to the pair and prints near-end crosstalk (NEXT) in dB.

## Build and test

```sh
make        # builds ./sisim with gcc -O2 -std=c11 -Wall -Wextra
make test   # runs test.sh: band checks on all three modes
```

## Parameters

| Parameter | Value |
|---|---|
| Line length | 100 mm |
| Ladder segments | 200 |
| L self / mutual | 306.7 nH/m / 60.3 nH/m |
| C to ground / mutual | 95 pF/m / 12 pF/m |
| Victim coupling L / C | 15 nH/m / 6 pF/m |
| Effective R | 6.0 Ω/m |
| Effective G | 0.015 S/m (ωC·tan δ, tan δ ≈ 0.02) |
| Differential impedance | ≈ 91 Ω (Zodd ≈ 45.5 Ω) |
| Driver | ±400 mV/side, 45 Ω, 500 ps edges, PRBS-7 @ 480 Mbps |
| Far-end termination | 91 Ω differential |

## Measured output (actual run of this code)

```
$ ./sisim
EYE_HEIGHT_MV=772.7
EYE_WIDTH_NS=1.840

$ ./sisim lossless
EYE_HEIGHT_MV=804.4
EYE_WIDTH_NS=1.840

$ ./sisim next
NEXT_DB=-27.51
```

So for the as-drawn channel geometry the simulator predicts an eye
height of **772.7 mV**, an eye width of **1.840 ns**, and near-end
crosstalk of **−27.5 dB**. These are the figures cited in the board's
design documentation (`simulation/SI-SIMULATION.md` in the board repo).

## Honest limits

- The driver is a behavioral Thevenin source using datasheet-style edge
  rates and output impedance — not a transistor-level or IBIS model.
- R and G are effective constants at the band of interest; there is no
  frequency-dependent skin effect or dielectric dispersion.
- Losses come only from the effective R and G values.
- The model is a uniform coupled line: connectors, vias, and the
  board's actual discontinuities are not represented.
