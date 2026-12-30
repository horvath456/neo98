#!/usr/bin/env python3
"""regdiff.py REFERENCE.REG OTHER.REG: compare two REGEDIT4 exports by key and value."""
import sys, collections
def load(path):
    keys = {}; key = None; pending = ''
    for raw in open(path, 'rb').read().decode('latin-1').splitlines():
        if pending: raw = pending + raw.lstrip(); pending = ''
        if raw.endswith('\\') and not raw.startswith('['): pending = raw[:-1]; continue
        if raw.startswith('[') and raw.endswith(']'): key = keys.setdefault(raw[1:-1].lower(), {}); continue
        if key is None or not raw.strip(): continue
        if raw.startswith('@='): key[''] = raw[2:]; continue
        if raw.startswith('"'):
            i = 1
            while i < len(raw) and raw[i] != '"': i += 2 if raw[i] == '\\' else 1
            key[raw[1:i].lower()] = raw[i + 2:]
    return keys
def group(k, depth):
    return '\\'.join(k.split('\\')[:depth])
if __name__ == '__main__':
    ref, other = load(sys.argv[1]), load(sys.argv[2])
    rk, ok = set(ref), set(other); both = rk & ok
    rv = {(k, n) for k in ref for n in ref[k]}; ov = {(k, n) for k in other for n in other[k]}; bv = rv & ov
    same = sum(ref[k][n] == other[k][n] for k, n in bv)
    print(f'keys: reference {len(rk)}, other {len(ok)}, in both {len(both)} ({100 * len(both) / max(len(rk), 1):.1f}% of the reference), only other {len(ok - rk)}')
    print(f'values: reference {len(rv)}, other {len(ov)}, same name in both {len(bv)}, of those equal {same} ({100 * same / max(len(rv), 1):.1f}% of the reference), only other {len(ov - rv)}')
    for depth in (2, 3, 4):
        total = collections.Counter(group(k, depth) for k in rk); have = collections.Counter(group(k, depth) for k in both)
        print(f'-- reference keys by the first {depth} parts: missing/total')
        for g, n in sorted(total.items(), key=lambda x: -(x[1] - have[x[0]]))[:14]: print(f'   {n - have[g]:6}/{n:<6} {g}')
    diff = [(k, n) for k, n in bv if ref[k][n] != other[k][n]]
    print('-- values that differ:', len(diff), collections.Counter(group(k, 3) for k, n in diff).most_common(8))
    for k, n in sorted(diff)[:12]: print('   ', k[-70:], '|', n, '|', ref[k][n][:50], '<>', other[k][n][:50])
