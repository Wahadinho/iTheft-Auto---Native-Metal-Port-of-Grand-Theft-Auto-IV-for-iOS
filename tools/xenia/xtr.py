#!/usr/bin/env python3
"""Parse a Xenia GPU frame trace (.xtr): replays register writes from the PM4 packets and lists
the resolves (RB_MODECONTROL copy), the render target formats/exponent biases, and the pixel
constants c208-c221 of the draw before the frontbuffer resolve (GTA IV's final tone map).

    tools/xenia/xtr.py <trace.xtr> [frontbuffer resolve address, hex]
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import snappy_lite as snappy
import struct
path = sys.argv[1]
data = open(path, 'rb').read()
pos = 48
regs = [0] * 0x10000
draws = []
snaps = []
def u32le(o): return struct.unpack_from('<I', data, o)[0]
def be(o): return struct.unpack_from('>I', data, o)[0]
def setreg(r, v):
    if 0 <= r < 0x10000: regs[r] = v
def on_draw(kind):
    snaps.append(list(regs[0x4400:0x4400+1024]))
    mode = regs[0x2208] & 7
    draws.append((kind, mode, regs[0x2319], regs[0x231B], regs[0x231A], regs[0x4800 + 0*6 + 1] & 0xFFFFF000,
                  regs[0x2001], regs[0x2180], regs[0x2181]))
def parse_packets(o, count):
    end = o + count * 4
    while o < end:
        h = be(o); t = h >> 30
        if t == 0:
            n = ((h >> 16) & 0x3FFF) + 1; base = h & 0x7FFF; one = (h >> 15) & 1
            for i in range(n):
                setreg(base if one else base + i, be(o + 4 + i * 4))
            o += 4 + n * 4
        elif t == 1:
            setreg(h & 0x7FF, be(o + 4)); setreg((h >> 11) & 0x7FF, be(o + 8)); o += 12
        elif t == 2:
            o += 4
        else:
            n = ((h >> 16) & 0x3FFF) + 1; op = (h >> 8) & 0x7F
            if op in (0x2D, 0x55):  # SET_CONSTANT / SET_CONSTANT2
                ot = be(o + 4); idx = ot & 0x7FF; ty = (ot >> 16) & 0xFF
                base = {0: 0x4000, 1: 0x4800, 2: 0x4900, 3: 0x4908, 4: 0x2000}.get(ty)
                if op == 0x55: base = 0; idx = ot & 0xFFFF
                if base is not None:
                    for i in range(n - 1): setreg(base + idx + i, be(o + 8 + i * 4))
            elif op in (0x22, 0x36):
                on_draw(op)
            o += 4 + n * 4
while pos < len(data):
    t = u32le(pos)
    if t in (0, 2):  # buffer start
        pos += 12
    elif t in (1, 3, 5):
        pos += 4
    elif t == 4:  # packet start
        count = u32le(pos + 8); parse_packets(pos + 12, count); pos += 12 + count * 4
    elif t in (6, 7):  # memory read/write
        enc_len = u32le(pos + 12); pos += 20 + enc_len
    elif t == 8:
        pos += 12 + u32le(pos + 8)
    elif t == 9:
        pos += 8
    elif t == 10:  # registers
        first, cnt, enc, enc_len = u32le(pos + 4), u32le(pos + 8), u32le(pos + 16), u32le(pos + 20)
        raw = data[pos + 24: pos + 24 + enc_len]
        if enc == 1:
            raw = snappy.uncompress(raw) if snappy else None
        if raw:
            for i in range(cnt): setreg(first + i, struct.unpack_from('<I', raw, i * 4)[0])
        pos += 24 + enc_len
    elif t == 11:
        pos += 16 + u32le(pos + 12)
    else:
        print('unknown command', t, 'at', pos); break

for i, d in enumerate(draws):
    kind, mode, dest, info, pitch, tex0, ci, vs, ps = d
    if mode == 6:
        print(f'{i:5d} RESOLVE -> 0x{dest:08X} destinfo {info:08X} edram 0x{ci & 0xFFF:X}')
import struct as st
def f(v): return st.unpack('<f', st.pack('<I', v))[0]
idx=[i for i,d in enumerate(draws) if d[1]==6]
front=[i for i in idx if draws[i][2]==(int(sys.argv[2],16) if len(sys.argv)>2 else draws[idx[-1]][2])][-1]
tm=front-1
while draws[tm][1]==6: tm-=1
print('tone-map draw', tm, 'front resolve', front)
for c in range(208,222):
    print('ps c%d ='%c, ' '.join('%.6g'%f(snaps[tm][c*4+k]) for k in range(4)))
