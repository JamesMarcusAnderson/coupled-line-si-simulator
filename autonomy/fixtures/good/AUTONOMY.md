# Autonomy

This repository behaves as a self-autonomous recursive function.

f(state): candidate edits to the editable surface (sisim.c, README.md,
AUTONOMY.md) are generated from re-derived evidence and staged fixtures,
applied in an isolated copy, and promoted only when the gate passes and
the health score improves. The loop then recurses on the promoted state.

Gate: autonomy/gate.py verifies the protected-set hashes pinned in
autonomy/protected.sha256, then runs the full suite (make test: the
lossy/lossless eye and NEXT acceptance ranges in test.sh).

Protected set: autonomy/protected.txt — the test script, the gate, the
metric (autonomy/derive.py), the configuration, and the fixtures. A
candidate touching any protected path is rejected before evaluation.
The loop may edit its own optimizer (autonomy/loop.py); a self-edit is
promoted only if the edited loop still judges the fixtures correctly
(good passes, bad is rejected, protected is rejected before evaluation)
and the gate passes.

Base case: a generation with no verified improvement, the generation
cap, or the wall-clock cap in autonomy/config.json.

Grounding: adjustments are justified only by re-derivation from this
repo's own evidence — the RLGC ladder constants in sisim.c are the spec
ceiling (Zodd re-derived as sqrt((L_self − L_mut) / (C_gnd + 2·C_mut))
= 45.5 Ω, differential ≈ 91 Ω, matched by the 91 Ω far-end termination),
and the README's reported eye/NEXT figures are checked against the
acceptance ranges the test script itself enforces. No unverified
external value is an input.

Log: autonomy/log.jsonl, append-only — every candidate, verdict, gate
result, and metric. Entry point: make autonomy
