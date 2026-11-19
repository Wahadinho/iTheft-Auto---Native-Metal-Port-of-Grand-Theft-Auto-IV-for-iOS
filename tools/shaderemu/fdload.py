import numpy as np, os
"""Read a frame dump (<debug dir>/framedump, see docs/debugging.md) item as a float array."""
D='framedump'
def load(label, d=None):
    d=d or D
    w,h,fmt,bpp=open(f'{d}/{label}.txt').read().split()[:4]; w,h=int(w),int(h)
    raw=np.fromfile(f'{d}/{label}.raw',dtype=np.uint8)
    if fmt=='R8G8B8A8_UNORM': return raw.reshape(h,w,4).astype(np.float32)/255
    if fmt=='R16G16B16A16_FLOAT': return raw.view('<f2').reshape(h,w,4).astype(np.float32)
    if fmt=='R32_FLOAT': return raw.view('<f4').reshape(h,w)
    raise ValueError(fmt)
def png(a, path, scale=1.0):
    from PIL import Image
    a=np.nan_to_num(a[...,:3]*scale); Image.fromarray((np.clip(a,0,1)*255+0.5).astype(np.uint8)).save(path)
