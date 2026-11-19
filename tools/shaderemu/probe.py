"""Write an instrumented copy of a recompiled shader: probe.py <in.hlsl> <out.hlsl> <spec> ...
spec: '<channel>@<after-text>=><expr>' sets dbg.<channel> = <expr> right after the first statement
whose line contains <after-text> (or at the start with 'start'); the pixel outputs dbg.xyz."""
import sys
src, dst, specs = sys.argv[1], sys.argv[2], sys.argv[3:]
lines = open(src).read().split('\n')
start = next(i for i, l in enumerate(lines) if 'float texLod = 0.0;' in l and i > 0)
# the last texLod declaration is in the pixel shader body (one per branch would be fine too)
starts = [i for i, l in enumerate(lines) if l.strip() == 'float texLod = 0.0;']
ins = {}
for s in specs:
    ch, rest = s.split('@', 1); after, expr = rest.split('=>', 1)
    if after == 'start':
        idx = starts[-1]
    else:
        idx = next(i for i in range(starts[-1], len(lines)) if after in lines[i])
        while not lines[idx].rstrip().endswith(';'):
            idx += 1
    ins.setdefault(idx, []).append(f'\tdbg.{ch} = {expr};')
out = []
for i, l in enumerate(lines):
    if l.strip() == 'return output;' and i > starts[-1]:
        out.append('\toutput.oC0 = float4(dbg.xyz, 1.0);')
    out.append(l)
    if i == starts[-1]:
        out.append('\tfloat4 dbg = 0.0;')
    out.extend(ins.get(i, []))
open(dst, 'w').write('\n'.join(out))
