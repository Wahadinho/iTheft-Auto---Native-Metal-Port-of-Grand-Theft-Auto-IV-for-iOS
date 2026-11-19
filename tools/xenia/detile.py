import numpy as np, sys
def tiled_offset(x, y, pitch, log2bpp):
    macro = ((x >> 5) + (y >> 5) * (pitch >> 5)) << (log2bpp + 7)
    micro = ((x & 7) + ((y & 0xE) << 2)) << log2bpp
    offset = macro + ((micro & ~0xF) << 1) + (micro & 0xF) + ((y & 1) << 4)
    return ((offset & ~0x1FF) << 3) + ((y & 16) << 7) + ((offset & 0x1C0) << 2) + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (offset & 0x3F)
def detile(raw, w, h, bpp=4):
    pitch = (w + 31) & ~31
    ys, xs = np.mgrid[0:h, 0:w]
    off = tiled_offset(xs, ys, pitch, {1:0,2:1,4:2,8:3}[bpp])
    data = np.frombuffer(raw, dtype=np.uint8)
    idx = off[..., None] + np.arange(bpp)
    return data[np.clip(idx, 0, len(data) - 1)]
if __name__ == '__main__':
    from PIL import Image
    raw = open(sys.argv[1], 'rb').read()
    img = detile(raw, 1280, 720)[..., ::-1]   # 8in32 endian: reverse bytes in each dword
    np.save(sys.argv[2] + '.npy', img)
    Image.fromarray(img[..., 1:4] if len(sys.argv) < 4 else img[..., :3]).save(sys.argv[2] + '.png')
