"""Tiny vectorized interpreter for XenosRecomp pixel shader HLSL (the subset GTA IV's deferred
passes use): every pixel is one lane, `if (p0)` blocks are per-lane masks."""
import re, struct
import numpy as np

class V:
    """A (N, k) float32 vector register value with HLSL swizzles."""
    __slots__ = ('a',)
    def __init__(self, a):
        a = np.asarray(a, dtype=np.float32)
        self.a = a[:, None] if a.ndim == 1 else a
    def __getattr__(self, s):
        if s and all(c in 'xyzw' for c in s):
            return V(self.a[:, ['xyzw'.index(c) for c in s]])
        raise AttributeError(s)
    @staticmethod
    def _b(x):
        return x.a if isinstance(x, V) else np.float32(x)
    def __add__(s, o): return V(s.a + V._b(o))
    __radd__ = __add__
    def __sub__(s, o): return V(s.a - V._b(o))
    def __rsub__(s, o): return V(V._b(o) - s.a)
    def __mul__(s, o): return V(s.a * V._b(o))
    __rmul__ = __mul__
    def __truediv__(s, o): return V(s.a / V._b(o))
    def __neg__(s): return V(-s.a)
    def __abs__(s): return V(np.abs(s.a))
    def __gt__(s, o): return V((s.a > V._b(o)).astype(np.float32))
    def __ge__(s, o): return V((s.a >= V._b(o)).astype(np.float32))
    def __lt__(s, o): return V((s.a < V._b(o)).astype(np.float32))
    def __le__(s, o): return V((s.a <= V._b(o)).astype(np.float32))
    def __eq__(s, o): return V((s.a == V._b(o)).astype(np.float32))
    def __ne__(s, o): return V((s.a != V._b(o)).astype(np.float32))

def _a(x): return x.a if isinstance(x, V) else np.float32(x)
def saturate(x): return V(np.clip(_a(x), 0, 1))
def frac(x): a = _a(x); return V(a - np.floor(a))
def rcp(x):
    with np.errstate(divide='ignore'): return V(1.0 / _a(x))
def rsqrt(x):
    with np.errstate(divide='ignore'): return V(1.0 / np.sqrt(_a(x)))
def dot(a, b): return V((_a(a) * _a(b)).sum(-1))
def hmax(a, b): return V(np.maximum(_a(a), _a(b)))
def hmin(a, b): return V(np.minimum(_a(a), _a(b)))
def clamp(x, lo, hi): return V(np.clip(_a(x), lo, hi))
def sel(c, a, b): return V(np.where(_a(c) != 0, _a(a), _a(b)))
def float2(*v): return v
def float4(*v): return v
FLT_MAX = np.float32(3.4e38)

def body(path):
    """The shaderMain statements of the non-Metal branch, one statement per entry."""
    lines, out, keep, depth = open(path).read().split('\n'), [], [True], 0
    started = False
    for line in lines:
        t = line.strip()
        if t.startswith('#if'):
            keep.append(keep[-1] and '__air__' not in t); continue
        if t.startswith('#else'):
            keep[-1] = not keep[-1] and all(keep[:-1]); continue
        if t.startswith('#endif'):
            keep.pop(); continue
        if not keep[-1]:
            continue
        if 'shaderMain(' in t:
            started = True
        if started:
            out.append(t)
    text = ' '.join(out)
    text = text[text.index('{') + 1:]
    # split into statements and braces
    toks = re.findall(r'[^;{}]+;|[^;{}]+(?=\{)|\{|\}', text)
    return [t.strip() for t in toks if t.strip()]

def literals(path):
    out = {}
    for m in re.finditer(r'float4 (c\d+) = asfloat\(uint4\(([^)]*)\)\)', open(path).read()):
        out[m.group(1)] = [struct.unpack('<f', struct.pack('<I', int(x.strip(), 16)))[0] for x in m.group(2).split(',')]
    return out

def run(path, n, env, textures, exp_bias=1.0):
    """env: name -> V (interpolators r0.., constants by name or cN). textures: sampler name ->
    f(uv (N,2), lod or None) -> (N,4). Returns dict of output registers."""
    regs = {f'r{i}': V(np.zeros((n, 4), np.float32)) for i in range(32)}
    regs.update({'ps': V(np.zeros(n, np.float32)), 'p0': V(np.zeros(n, np.float32)), 'texLod': V(np.zeros(n, np.float32))})
    regs.update({k: V(np.tile(np.float32(v), (n, 1))) for k, v in literals(path).items()})
    regs.update(env)
    out = {f'oC{i}': V(np.zeros((n, 4), np.float32)) for i in range(4)}
    def tfetch2D(tex, samp, uv, off):
        return V(textures[tex](_a(uv), None))
    def tfetch2DLevel(tex, samp, uv, off, lod):
        return V(textures[tex](_a(uv), _a(lod)[:, 0]))
    ns = dict(V=V, saturate=saturate, frac=frac, rcp=rcp, rsqrt=rsqrt, dot=dot, max=hmax, min=hmin,
              clamp=clamp, sel=sel, float2=float2, float4=float4, FLT_MAX=FLT_MAX, abs=abs,
              tfetch2D=tfetch2D, tfetch2DLevel=tfetch2DLevel)
    masks = [np.ones(n, bool)]
    pending_if = None
    stmts = body(path)
    for s in stmts:
        if s == '{':
            masks.append(masks[-1] & pending_if if pending_if is not None else masks[-1]); pending_if = None; continue
        if s == '}':
            masks.pop(); continue
        m = re.match(r'(?:BRANCH )?if \((!?)p0\)\s*(.*)$', s)
        if m and not m.group(2).rstrip(';'):
            p = _a(regs['p0'])[:, 0] != 0
            pending_if = ~p if m.group(1) else p
            continue
        if s.startswith(('BRANCH', 'if (g_SpecConstants', 'clip(', 'return', 'output.oC0 *= g_ColorExpBias',
                         'output.oC1 *= g_ColorExpBias', 'output.oC2 *= g_ColorExpBias', 'output.oC3 *= g_ColorExpBias',
                         'else if', 'Interpolators', 'PixelShaderOutput', 'float4 r', 'int ', 'bool ', 'float ps',
                         'float texLod', 'float4 c2')):
            continue
        if re.match(r'float4 r\d+ = input', s):
            continue
        m = re.match(r'([\w.]+?)(?:\.([xyzw]+))?\s*=\s*(.*);$', s)
        if not m:
            raise ValueError('unparsed: ' + s)
        lhs, mask, rhs = m.group(1), m.group(2), m.group(3)
        rhs = re.sub(r'\((?:float|float2|float3|float4)\)', '', rhs)
        rhs = re.sub(r'(\w+)_Texture2DDescriptorIndex', r"'\1'", rhs)
        rhs = re.sub(r'\w+_SamplerDescriptorIndex', 'None', rhs)
        rhs = re.sub(r'(\S+) \? (\S+) : (\S+)$', r'sel(\1, \2, \3)', rhs)
        rhs = re.sub(r'\bp0 = ', '', rhs)
        rhs = rhs.replace('output.', 'O_')
        local = dict(ns); local.update(regs); local.update({'O_' + k: v for k, v in out.items()})
        val = eval(rhs, {'__builtins__': {}}, local)
        if lhs.startswith('output.'):
            target, name = out, lhs[7:]
        else:
            target, name = regs, lhs
        cur = target[name].a.copy()
        comps = ['xyzw'.index(c) for c in mask] if mask else list(range(cur.shape[1]))
        v = _a(val)
        v = np.broadcast_to(v if np.ndim(v) == 2 else np.full((n, 1), v, np.float32), (n, max(len(comps), 1)) if (np.ndim(v) == 2 and v.shape[1] == 1) or np.ndim(v) == 0 else v.shape)
        sel_mask = masks[-1]
        for i, c in enumerate(comps):
            col = v[:, i] if v.shape[1] > 1 else v[:, 0]
            cur[sel_mask, c] = col[sel_mask]
        target[name] = V(cur)
    for k in out:
        out[k] = V(_a(out[k]) * exp_bias)
    return out, regs

def set_gpu_nan():
    """GPU-like NaN rules: saturate(NaN) = 0, max/min return the non-NaN operand, clamp = min(max())."""
    global saturate, hmax, hmin, clamp
    np.seterr(all='ignore')
    saturate = lambda x: V(np.nan_to_num(np.clip(_a(x), 0, 1), nan=0.0))
    hmax = lambda a, b: V(np.fmax(_a(a), _a(b)))
    hmin = lambda a, b: V(np.fmin(_a(a), _a(b)))
    clamp = lambda x, lo, hi: V(np.fmin(np.fmax(_a(x), lo), hi))



def _ternary(e):
    """Rewrite `c ? a : b` (condition and branches up to the enclosing parenthesis or comma,
    nesting in the else branch) as sel(c, a, b)."""
    q = e.find('?')
    if q < 0:
        return e
    depth, j = 0, q - 1
    while j >= 0:
        ch = e[j]
        if ch == ')':
            depth += 1
        elif ch == '(':
            if depth == 0:
                break
            depth -= 1
        elif ch in ',:' and depth == 0:
            break
        j -= 1
    cond = e[j + 1:q].strip()
    depth, k = 0, q + 1
    while k < len(e):
        ch = e[k]
        if ch == '(':
            depth += 1
        elif ch == ')':
            depth -= 1
        elif ch == ':' and depth == 0:
            break
        k += 1
    a = e[q + 1:k]
    depth, m = 0, k + 1
    while m < len(e):
        ch = e[m]
        if ch == '(':
            depth += 1
        elif ch == ')':
            if depth == 0:
                break
            depth -= 1
        elif ch == ',' and depth == 0:
            break
        m += 1
    b = _ternary(e[k + 1:m])
    return e[:j + 1] + f'sel({cond}, ({a}), ({b}))' + _ternary(e[m:])

def run_vs(path, n, env, textures):
    """Vertex shader variant of run(): env provides I_<input> registers and constant accessors
    (callables for indexed constants such as gWorldViewProj(i)); returns (outputs, registers)."""
    import collections
    regs = {f'r{i}': V(np.zeros((n, 4), np.float32)) for i in range(32)}
    regs.update({'ps': V(np.zeros(n, np.float32)), 'p0': V(np.zeros(n, np.float32)), 'texLod': V(np.zeros(n, np.float32))})
    regs.update({k: V(np.tile(np.float32(v), (n, 1))) for k, v in literals(path).items()})
    out = collections.defaultdict(lambda: V(np.zeros((n, 4), np.float32)))
    def tfetch2D(tex, samp, uv, off): return V(textures[tex](_a(uv), None))
    def tfetch2DLevel(tex, samp, uv, off, lod): return V(textures[tex](_a(uv), _a(lod)[:, 0]))
    ns = dict(V=V, saturate=saturate, frac=frac, rcp=rcp, rsqrt=rsqrt, dot=dot, max=hmax, min=hmin, clamp=clamp, sel=sel,
              selectWrapper=sel, float2=float2, float4=float4, FLT_MAX=FLT_MAX, abs=abs, sqrt=lambda x: V(np.sqrt(_a(x))),
              swapFloats=lambda flags, v, i: v, tfetch2D=tfetch2D, tfetch2DLevel=tfetch2DLevel)
    ns.update(env)
    masks = [np.ones(n, bool)]; pending_if = None
    for s in body(path):
        if s == '{':
            masks.append(masks[-1] & pending_if if pending_if is not None else masks[-1]); pending_if = None; continue
        if s == '}':
            masks.pop(); continue
        m = re.match(r'if \((!?)p0\)\s*$', s)
        if m:
            p = _a(regs['p0'])[:, 0] != 0; pending_if = ~p if m.group(1) else p; continue
        if s.startswith(('BRANCH', 'if (g_', 'clip(', 'return', 'Interpolators', 'float4 r', 'int ', 'bool ', 'float ps', 'float texLod', 'float4 c2', 'float4 c1', 'float4 c0')) or '+=' in s:
            continue
        m = re.match(r'([\w.]+?)(?:\.([xyzw]+))?\s*=\s*(.*);$', s)
        if not m:
            raise ValueError('unparsed: ' + s)
        lhs, mask, rhs = m.groups()
        rhs = re.sub(r'\((?:float|float2|float3|float4)\)', '', rhs)
        rhs = re.sub(r'(\w+)_Texture2DDescriptorIndex', r"'\1'", rhs)
        rhs = re.sub(r'\w+_SamplerDescriptorIndex', 'None', rhs)
        rhs = _ternary(rhs)
        rhs = rhs.replace(' && ', ' * ').replace('input.', 'I_').replace('output.', 'O_')
        if ' || ' in rhs:
            rhs = 'saturate(' + rhs.replace(' || ', ' + ') + ')'
        local = dict(ns); local.update(regs); local.update({'O_' + k: v for k, v in out.items()})
        val = eval(rhs, {'__builtins__': {}}, local)
        target, name = (out, lhs[7:]) if lhs.startswith('output.') else (regs, lhs)
        cur = target[name].a.copy()
        comps = ['xyzw'.index(ch) for ch in mask] if mask else list(range(cur.shape[1]))
        v = _a(val)
        if np.ndim(v) == 0: v = np.full((n, 1), v, np.float32)
        for i, ch in enumerate(comps):
            col = v[:, i] if v.shape[1] > 1 else v[:, 0]
            cur[masks[-1], ch] = col[masks[-1]]
        target[name] = V(cur)
    return out, regs
