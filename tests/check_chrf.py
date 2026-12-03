#!/usr/bin/env python3
"""Differential test of native chrF2 on synthetic strings only."""
import argparse
from collections import Counter
import math
from pathlib import Path
import random
import subprocess

def reference(rows):
    # Independent Counter-based implementation of the documented single-ref,
    # effective-order chrF2 definition, not an import of the native code.
    totals = [[0, 0, 0] for _ in range(6)]
    for h, r in rows:
        h, r = "".join(h.split()), "".join(r.split())
        for n in range(1, 7):
            a = Counter(h[i:i+n] for i in range(len(h)-n+1))
            b = Counter(r[i:i+n] for i in range(len(r)-n+1))
            totals[n-1][0] += sum(a.values()) if b else 0
            totals[n-1][1] += sum(b.values())
            totals[n-1][2] += sum((a & b).values())
    present = [(m/h, m/r) for h, r, m in totals if h and r]
    if not present:
        return 0.0
    p = sum(x[0] for x in present)/len(present)
    r = sum(x[1] for x in present)/len(present)
    return 500*p*r/(4*p+r) if p+r else 0.0

def cases():
    yield [("日本 語", "日本語")]
    yield [("abc", "a"), ("ab", "ab")]
    yield [("", "reference"), ("aaa", "a")]
    yield [("a", "b"), ("b", "a")]
    yield [("Café", "Cafe\u0301"), ("A😀\u00a0B", "A😀B")]
    yield [("١٢٣", "123"), ("أهلاً", "أهلا")]
    yield [("a\u001cb\u0085c\u202fd\u3000e", "abcde")]
    yield [("ABC", "abc")]
    rng = random.Random(20261203)
    alphabet = "abcABC012語界øé\u0301الع😀 \t\u00a0\u202f"
    for _ in range(128):
        rows = []
        for _ in range(rng.randint(1, 8)):
            r = "".join(rng.choice(alphabet) for _ in range(rng.randint(1, 80)))
            if not r.strip():
                r += "a"
            h = "".join(c for c in r if rng.random() > 0.25)
            if rng.random() < 0.5:
                h += rng.choice(alphabet)
            if rng.random() < 0.2:
                h = ""
            rows.append((h, r))
        yield rows

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=Path)
    parser.add_argument("--sacrebleu", action="store_true",
                        help="Also require independently installed SacreBLEU 2.5.1")
    args = parser.parse_args()
    metric = None
    if args.sacrebleu:
        import sacrebleu
        from sacrebleu.metrics import CHRF
        if sacrebleu.__version__ != "2.5.1":
            raise RuntimeError("Expected SacreBLEU 2.5.1")
        metric = CHRF(char_order=6, word_order=0, beta=2, lowercase=False,
                      whitespace=False, eps_smoothing=False)
    count = 0
    for rows in cases():
        count += 1
        values = [x for row in rows for x in row]
        run = subprocess.run([str(args.probe.resolve()), *values],
                             check=True, capture_output=True, text=True, timeout=10)
        native = float(run.stdout)
        expected = reference(rows)
        if not math.isclose(native, expected, rel_tol=0, abs_tol=1e-9):
            raise RuntimeError(f"Native/reference difference in synthetic case {count}: {native} vs {expected}")
        if metric is not None:
            external = metric.corpus_score([h for h, _ in rows], [[r for _, r in rows]]).score
            if not math.isclose(native, external, rel_tol=0, abs_tol=1e-9):
                raise RuntimeError(f"Native/SacreBLEU difference in synthetic case {count}: {native} vs {external}")
    print(f"chrf_independent_cases={count}")
    if metric is not None:
        print(f"chrf_sacrebleu_2_5_1_cases={count}")

if __name__ == "__main__":
    main()
