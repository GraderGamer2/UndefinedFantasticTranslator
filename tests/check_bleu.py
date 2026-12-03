#!/usr/bin/env python3
"""Independent synthetic corpus BLEU-4 parity check (13a, exp, fixed order)."""
import argparse
from collections import Counter
import math
from pathlib import Path
import random
import re
import subprocess


def words(text):
    text = text.rstrip().replace('<skipped>', '').replace('-\n', '').replace('\n', ' ')
    for entity, char in (('&quot;', '"'), ('&amp;', '&'), ('&lt;', '<'), ('&gt;', '>')):
        text = text.replace(entity, char)
    text = ' ' + text + ' '
    for pattern, replacement in ((r'([\{-\~\[-\` -\&\(-\+\:-\@\/])', r' \1 '),
                                 (r'([^0-9])([.,])', r'\1 \2 '),
                                 (r'([.,])([^0-9])', r' \1 \2'),
                                 (r'([0-9])(-)', r'\1 \2 ')):
        text = re.sub(pattern, replacement, text)
    return text.split()


def reference(rows):
    matched = [0] * 4
    totals = [0] * 4
    hyp_len = ref_len = 0
    for h, r in rows:
        h, r = words(h), words(r)
        hyp_len += len(h)
        ref_len += len(r)
        for i in range(4):
            n = i + 1
            a = Counter(tuple(h[j:j+n]) for j in range(len(h)-n+1))
            b = Counter(tuple(r[j:j+n]) for j in range(len(r)-n+1))
            matched[i] += sum((a & b).values())
            totals[i] += sum(a.values())
    if not matched[0] or not totals[3]:
        return 0.0
    smooth = 1
    logs = []
    for m, t in zip(matched, totals):
        if not m:
            smooth *= 2
        logs.append(math.log(m/t if m else 1/(smooth*t)))
    return 100 * math.exp(min(0, 1-ref_len/hyp_len) + sum(logs)/4)


def cases():
    yield [('a b c d', 'a b c d')]
    yield [('a b c', 'a b c')]
    yield [('a b c d', 'w x y z')]
    yield [('a b c d', 'a b c d e f')]
    yield [('a a a a a', 'a b c d')]
    yield [('a b', 'a b'), ('c d', 'c d')]
    yield [('', 'a b c d'), ('a b c d', 'a b c d')]
    yield [('test &quot;one&quot; 1.2, 4-5!', 'test " one " 1.2 , 4 - 5 !')]
    yield [('a-\nb c d e <skipped> &amp;lt;', 'ab c d e <')]
    yield [('Café\u00a0b\u001cc\u0085d\u202fe', 'Café b c d e')]
    yield [('a..b,.,c 1,2.3 8-9', 'a . . b , . , c 1,2.3 8 - 9')]
    yield [('a b c d', '<skipped>')]
    rng = random.Random(20261203)
    vocabulary = ['a', 'b', 'C', 'é', 'Cafe\u0301', '日本', 'أب', '😀', '3.14', '12,000',
                  '7-8', '...', ',.', '&amp;', '&lt;', '<skipped>', 'a-\nb', 'word!', "don't"]
    for _ in range(160):
        rows = []
        for _ in range(rng.randint(1, 8)):
            r = [rng.choice(vocabulary) for _ in range(rng.randint(1, 25))]
            h = [w for w in r if rng.random() > 0.25]
            if rng.random() < 0.5:
                h.append(rng.choice(vocabulary))
            rows.append((rng.choice([' ', '\t', '\u00a0']).join(h), ' '.join(r)))
        yield rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    parser.add_argument('--sacrebleu', action='store_true')
    args = parser.parse_args()
    external = None
    if args.sacrebleu:
        import sacrebleu
        from sacrebleu.metrics import BLEU
        if sacrebleu.__version__ != '2.5.1':
            raise RuntimeError('Expected SacreBLEU 2.5.1')
        external = BLEU(tokenize='13a', smooth_method='exp', effective_order=False, lowercase=False)
    for count, rows in enumerate(cases(), 1):
        result = subprocess.run([str(args.probe.resolve()), *[x for row in rows for x in row]],
                                capture_output=True, text=True, check=True, timeout=10)
        native = float(result.stdout)
        expected = reference(rows)
        if not math.isclose(native, expected, rel_tol=0, abs_tol=1e-9):
            raise RuntimeError(f'Independent BLEU mismatch {count}: {native} vs {expected}')
        if external is not None:
            expected = external.corpus_score([h for h, _ in rows], [[r for _, r in rows]]).score
            if not math.isclose(native, expected, rel_tol=0, abs_tol=1e-9):
                raise RuntimeError(f'SacreBLEU mismatch {count}: {native} vs {expected}')
    for bad in ('\udcff',):
        result = subprocess.run([str(args.probe.resolve()), bad, 'a b c d'], capture_output=True, timeout=10)
        if result.returncode != 1:
            raise RuntimeError('Invalid UTF-8 was not rejected')
    print(f'bleu_13a_independent_cases={count}')
    if external is not None:
        print(f'bleu_13a_sacrebleu_2_5_1_cases={count}')


if __name__ == '__main__':
    main()
