def uncompress(src):
    i = 0; n = 0; shift = 0
    while True:
        b = src[i]; i += 1; n |= (b & 0x7F) << shift; shift += 7
        if b < 0x80: break
    out = bytearray()
    while i < len(src):
        tag = src[i]; i += 1; t = tag & 3
        if t == 0:
            ln = tag >> 2
            if ln >= 60:
                nb = ln - 59; ln = int.from_bytes(src[i:i + nb], 'little'); i += nb
            ln += 1; out += src[i:i + ln]; i += ln
        else:
            if t == 1:
                ln = ((tag >> 2) & 7) + 4; off = ((tag >> 5) << 8) | src[i]; i += 1
            elif t == 2:
                ln = (tag >> 2) + 1; off = int.from_bytes(src[i:i + 2], 'little'); i += 2
            else:
                ln = (tag >> 2) + 1; off = int.from_bytes(src[i:i + 4], 'little'); i += 4
            for _ in range(ln): out.append(out[-off])
    assert len(out) == n
    return bytes(out)
