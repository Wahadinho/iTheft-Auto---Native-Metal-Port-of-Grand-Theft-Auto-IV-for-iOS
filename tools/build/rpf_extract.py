#!/usr/bin/env python3
"""Extract files (or just the shaders) from GTA IV RPF2 archives (Xbox 360).

Usage:
  rpf_extract.py <rpf.key> <archive.rpf> <output dir> [name filter substring]
  rpf_extract.py --shaders <rpf.key> <common.rpf> <output dir>

The table of contents is AES-256-ECB encrypted (16 rounds) with the key from default.xex
(the build writes it to build/generated/rpf.key with `xex_tool aes-key`). File data is stored raw, or
raw-deflate-compressed when bit 30 of the size-in-archive field is set. Resource files are
written as stored (their RSC header is kept).

--shaders writes every Xbox 360 shader container found in shaders/fxl_final/*.fxc to its own
file (<output dir>/<effect>/<index>.xsh). In RAGE's .fxc files each container follows a 16-bit
size at an arbitrary byte offset, while XenosRecomp only looks at 4-byte aligned offsets.
"""
import os
import re
import struct
import sys
import zlib

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes


def decrypt_toc(key, data):
    usable = len(data) & ~15
    block = data[:usable]
    for _ in range(16):
        decryptor = Cipher(algorithms.AES(key), modes.ECB()).decryptor()
        block = decryptor.update(block) + decryptor.finalize()
    return block + data[usable:]


def read_archive(key, archive_path):
    """Yields (path inside the archive, file data) for every file."""
    archive = open(archive_path, "rb").read()
    magic, toc_size, entry_count, _, encrypted = struct.unpack_from("<4sIIII", archive, 0)
    if magic != b"RPF2":
        sys.exit(f"{archive_path}: not an RPF2 archive ({magic!r})")
    toc = archive[0x800:0x800 + toc_size]
    if encrypted:
        toc = decrypt_toc(key, toc)

    names = toc[entry_count * 16:]
    entries = [struct.unpack_from("<IIII", toc, i * 16) for i in range(entry_count)]

    def name_at(offset):
        return names[offset:names.index(b"\0", offset)].decode("latin-1")

    def walk(index, path):
        name_offset, _, word2, word3 = entries[index]
        name = name_at(name_offset) if index != 0 else ""
        full = f"{path}/{name}" if path else name
        if word2 & 0x80000000:  # directory: (flag | first child index), child count
            first = word2 & 0x7FFFFFFF
            for child in range(first, first + word3):
                yield from walk(child, full if index != 0 else "")
            return
        offset, stored = word2, word3
        if (stored & 0xC0000000) == 0xC0000000:  # resource file
            offset &= 0x7FFFFF00
            data = archive[offset:offset + (stored & 0x1FFFFFFF)]
        else:
            data = archive[offset:offset + (stored & 0xBFFFFFFF)]
            if stored & 0x40000000:
                data = zlib.decompress(data, -15)  # raw deflate
        yield full, data

    yield from walk(0, "")


def shader_containers(data):
    """Yields each Xbox 360 shader container (flags 0x102A11xx) in a RAGE .fxc file."""
    for match in re.finditer(rb"\x10\x2a\x11", data):
        start = match.start()
        if start < 2:
            continue
        virtual_size, physical_size = struct.unpack_from(">II", data, start + 4)
        size = virtual_size + physical_size
        field1c, field20 = struct.unpack_from(">II", data, start + 0x1C)
        prefix = struct.unpack_from("<H", data, start - 2)[0]
        if size == prefix and field1c == 0 and field20 == 0 and start + size <= len(data):
            yield data[start:start + size]


def main():
    args = sys.argv[1:]
    shaders_only = args[:1] == ["--shaders"]
    if shaders_only:
        args = args[1:]
    key_path, archive_path, out_dir = args[:3]
    name_filter = args[3].lower() if len(args) > 3 else None
    key = open(key_path, "rb").read()

    written = 0
    for path, data in read_archive(key, archive_path):
        if shaders_only:
            if not (path.startswith("shaders/fxl_final/") and path.endswith(".fxc")):
                continue
            effect = os.path.splitext(os.path.basename(path))[0]
            for index, container in enumerate(shader_containers(data)):
                target = os.path.join(out_dir, effect, f"{index}.xsh")
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with open(target, "wb") as f:
                    f.write(container)
                written += 1
            continue
        if name_filter and name_filter not in path.lower():
            continue
        target = os.path.join(out_dir, path)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        with open(target, "wb") as f:
            f.write(data)
        written += 1

    kind = "shaders" if shaders_only else "files"
    print(f"{archive_path}: {written} {kind} written to {out_dir}")


if __name__ == "__main__":
    main()
