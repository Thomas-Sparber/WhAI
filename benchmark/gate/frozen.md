# Frozen gate parameters (committed before the confirmation run)

Tune run of 2026-12-28 (`tune/tune_analysis.txt`, `tune/*.out`), selection rule of `plan.md`:

**τ = 0.5, h_max = 0.8, r_max = 20** (`adaptive(0.5,0.8)`).

On the tune sets: A@1 minus bm25 = +0.007 (encyclopedia), +0.010 (MedQuAD), +0.000 (case reports); 73% of the
queries gated; mean share of candidate paragraphs 0.30. Five grid points reach the same minimum (+0.000); this one
has the lowest candidate share.

Confirmation: `run.sh confirm` with these parameters, analysed with
`tools_analyze_gate.py confirm "adaptive(0.5,0.8)" enc_confirm.out medquad_confirm.out cases_confirm.out`.
