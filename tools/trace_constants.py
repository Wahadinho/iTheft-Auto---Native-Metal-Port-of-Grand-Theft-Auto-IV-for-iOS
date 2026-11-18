#!/usr/bin/env python3
"""Rebuild the shader float constants of a traced draw from a reliberty log.

Traced frames (XENOS_TRACE_FRAMES, captures) log the VS/PS float constants of every draw: the
first draw of the frame all non-zero ones, later draws only the registers that changed. This
replays those lines up to the given draw and prints that draw's full constant set.

    tools/trace_constants.py <reliberty.log> <draw> [vs|ps] [first-last]

The optional range limits the printed registers, e.g. `ps 64-80`.
"""
import re
import sys

LINE = re.compile(r"trace f(\d+) draw (\d+) (vs|ps) constants( changed)?:(.*)")
VALUE = re.compile(r"c(\d+)=\(([^)]*)\)")


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    path, draw = sys.argv[1], int(sys.argv[2])
    stages = ("vs", "ps")
    first, last = 0, 255
    for arg in sys.argv[3:]:
        if arg in stages:
            stages = (arg,)
        elif "-" in arg:
            first, last = map(int, arg.split("-"))

    state = {"vs": {}, "ps": {}}
    shaders = None
    found = False
    with open(path, errors="replace") as log:
        for line in log:
            if f"draw {draw} shaders " in line:
                shaders = line.split("shaders ", 1)[1].strip()
            m = LINE.search(line)
            if not m:
                continue
            number, stage, changed = int(m.group(2)), m.group(3), m.group(4) is not None
            if number > draw:
                break
            if not changed:
                state[stage] = {}
            for c, values in VALUE.findall(m.group(5)):
                state[stage][int(c)] = values
            found = found or number == draw

    if not found and not any(state.values()):
        sys.exit(f"no constants logged up to draw {draw} (was it in a traced frame?)")
    print(f"draw {draw}: {shaders or '(shaders not logged)'}")
    for stage in stages:
        for c in sorted(state[stage]):
            if first <= c <= last:
                print(f"{stage} c{c} = {state[stage][c]}")


if __name__ == "__main__":
    main()
