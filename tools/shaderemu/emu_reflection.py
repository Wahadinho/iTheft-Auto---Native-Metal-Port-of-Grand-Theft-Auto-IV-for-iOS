"""Emulate deferred_lighting/23 (deferred reflection + ambient) for every pixel of a frame dump and
compare with the GPU's output (the light buffer right after the pass).

    emu_reflection.py <reliberty.log> <draw> <framedump dir> [dReflectionParams.x override]

The log is a traced frame matching the dump (`touch trace` together with the framedump request);
<draw> is the deferred_lighting/0 + /23 draw in it. Needs the HLSL of the pass in the current directory as
d23.hlsl (XenosRecomp build/generated/shaders/deferred_lighting/23.xsh d23.hlsl shader_common.h).
Framedump request:
    1B116000 1B4AE000 1B846000 1AD7E001 19471000 194F1000 19511000 19519000
    after deferred_lighting/23
"""
import os, sys, re, subprocess
import numpy as np
from hlslemu import V, run

def consts(log, draw, stage, regs):
    out = subprocess.run(['python3', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'trace_constants.py'), log, str(draw), stage, f'{min(regs)}-{max(regs)}'],
                         capture_output=True, text=True).stdout
    vals = {}
    for m in re.finditer(r'(vs|ps) c(\d+) = (.*)', out):
        vals[int(m.group(2))] = [float(x) for x in m.group(3).split()]
    return {r: vals.get(r, [0, 0, 0, 0]) for r in regs}

def decode20e4(d24):
    e = (d24 >> 20) & 0xF; m = (d24 & 0xFFFFF).astype(np.float64)
    return np.where(e == 0, m * 2.0**-34, (1 + m / 2**20) * np.exp2(e.astype(np.float64) - 15)).astype(np.float32)

def point(img):
    h, w = img.shape[:2]
    def f(uv, lod):
        x = np.clip((uv[:, 0] * w).astype(int), 0, w - 1); y = np.clip((uv[:, 1] * h).astype(int), 0, h - 1)
        return img[y, x]
    return f

def bilinear(img, u, v):
    h, w = img.shape[:2]
    x = u * w - 0.5; y = v * h - 0.5
    x0 = np.floor(x).astype(int); y0 = np.floor(y).astype(int); fx = (x - x0)[:, None]; fy = (y - y0)[:, None]
    def t(xx, yy): return img[np.clip(yy, 0, h - 1), np.clip(xx, 0, w - 1)]
    return (t(x0, y0) * (1 - fx) + t(x0 + 1, y0) * fx) * (1 - fy) + (t(x0, y0 + 1) * (1 - fx) + t(x0 + 1, y0 + 1) * fx) * fy

def trilinear(levels):
    def f(uv, lod):
        lod = np.clip(np.zeros(len(uv)) if lod is None else lod, 0, len(levels) - 1)
        l0 = np.floor(lod).astype(int); l1 = np.minimum(l0 + 1, len(levels) - 1); t = (lod - l0)[:, None]
        res = np.zeros((len(uv), 4), np.float32)
        for l in range(len(levels)):
            s = bilinear(levels[l], uv[:, 0], uv[:, 1])
            w = np.where(l0 == l, 1 - t[:, 0], 0) + np.where(l1 == l, t[:, 0], 0)
            w = np.where((l0 == l) & (l1 == l), 1.0, w)
            res += s * w[:, None]
        return res
    return f

def inputs(fd_load, gb, dac, parab, W=1280, H=720):
    """fd_load(label) for our dumps; returns textures dict."""
    return {'GBufferTextureSampler0': point(gb[0]), 'GBufferTextureSampler1': point(gb[1]),
            'GBufferTextureSampler2': point(gb[2]), 'GBufferTextureSampler3': point(dac['depth'][..., None].repeat(4, -1)),
            'GBufferStencilTextureSampler': point(dac['stencil_tex']), 'ParabSampler': trilinear(parab)}

def interpolators(vs, W=1280, H=720):
    px, py = np.meshgrid(np.arange(W), np.arange(H))
    posx = (px / W).ravel().astype(np.float32); posy = (1 - py / H).ravel().astype(np.float32)
    P = vs[209]; V0, V1, V2 = (np.array(vs[c][:3], np.float32) for c in (12, 13, 14))
    u = posx + 0.5 / W; v = 1 - posy + 0.5 / H
    ray = -((2 * posx - 1) * P[0])[:, None] * V0 - ((2 * posy - 1) * P[1])[:, None] * V1 + V2
    r0 = np.stack([u, v, np.zeros_like(u), np.zeros_like(u)], 1)
    r1 = np.concatenate([ray, np.ones((len(u), 1), np.float32)], 1)
    return V(r0), V(r1)

if __name__ == '__main__':
    log, draw = sys.argv[1], int(sys.argv[2])
    import fdload, functools
    fddir = sys.argv[3] if len(sys.argv) > 3 else None
    load = functools.partial(fdload.load, d=fddir) if fddir else fdload.load
    vs = consts(log, draw, 'vs', [12, 13, 14, 15, 208, 209])
    ps = consts(log, draw, 'ps', [37, 38, 39, 208, 209])
    gb = [load('1B116000'), load('1B4AE000'), load('1B846000')]
    raw = (load('1AD7E001') * 255 + 0.5).astype(np.uint32)
    word = raw[..., 0] | (raw[..., 1] << 8) | (raw[..., 2] << 16) | (raw[..., 3] << 24)
    # the depth-as-color copy as fetched: swizzle zyxw over its raw RGBA (R = stencil)
    dac = {'depth': decode20e4(word >> 8), 'stencil_tex': (raw.astype(np.float32) / 255)[..., [2, 1, 0, 3]]}
    parab = [load(a) for a in ('19471000', '194F1000', '19511000', '19519000')]
    r0, r1 = interpolators(vs)
    env = {'r0': r0, 'r1': r1}
    names = {'gDeferredProjParams': 208, 'dReflectionParams': 209, 'gLightAmbient0': 37, 'gLightAmbient1': 38, 'globalScalars': 39}
    n = 1280 * 720
    if len(sys.argv) > 4:
        ps[209][0] = float(sys.argv[4])
    for k, c in names.items():
        env[k] = V(np.tile(np.float32(ps[c]), (n, 1)))
    out, regs = run('d23.hlsl', n, env, inputs(load, gb, dac, parab), exp_bias=0.5)
    emu = out['oC0'].a.reshape(720, 1280, 4)
    np.save('emu23.npy', emu)
    act = load('after_deferred_lighting_23')[:720]
    drawn = np.abs(act[..., :3]).sum(-1) > 0
    print('pixels drawn by /23:', drawn.sum())
    e, a = emu[drawn][:, :3], act[drawn][:, :3]
    print('emulated mean', e.mean(0).round(4), 'actual mean', a.mean(0).round(4), 'ratio', (a.mean(0) / e.mean(0)).round(4))
    rel = np.abs(e - a).sum(-1) / (np.abs(a).sum(-1) + 1e-3)
    print('per-pixel relative error: median', np.median(rel).round(4), 'p90', np.percentile(rel, 90).round(4), 'p99', np.percentile(rel, 99).round(4))
    p0 = (regs['p0'].a[:, 0] != 0).reshape(720, 1280)
    print('branch p0 (stencil!=3) share among drawn', p0[drawn].mean().round(3))
    tex0 = inputs(load, gb, dac, parab); tex0['ParabSampler'] = lambda uv, lod: np.zeros((len(uv), 4), np.float32)
    amb = run('d23.hlsl', n, dict(env, r0=r0, r1=r1), tex0, exp_bias=0.5)[0]['oC0'].a.reshape(720, 1280, 4)
    refl = (emu - amb)[..., :3].sum(-1); m = refl > 0.003
    gpu = (act - amb)[..., :3].sum(-1)
    print('reflection pixels', m.sum(), 'emulated refl mean', refl[m].mean().round(4), 'GPU refl mean', gpu[m].mean().round(4),
          'GPU/emulated median', np.median(gpu[m] / refl[m]).round(3) if m.any() else None)
