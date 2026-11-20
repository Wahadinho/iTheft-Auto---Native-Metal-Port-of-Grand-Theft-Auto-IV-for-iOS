# Notes for coding agents

## Building

- **Build server: the HTPC** (`user@htpc`, 16 threads). Build there; if it does not
  respond (`ssh -o ConnectTimeout=5 user@htpc true` fails), build on localhost.
- Command, on either machine: `JOBS=11 tools/build/build.sh <x64-dev|x64-release|arm64-dev|arm64-release>`
  (podman images `localhost/reliberty-x64`, `localhost/reliberty-cross`). The binary ends up in
  `build/<preset>/dist/reliberty`.
- One-time HTPC setup (not done yet as of 2026-11-21): `sudo pacman -S podman`, a checkout of
  this repo, and `gamefiles` (the code generator needs the game's executable; the HTPC has the
  disc files in `~/Games/reliberty/gamefiles`).
- Never commit game data or binaries.

## Running and testing

- Never stop or run alongside the user's game: check `pgrep -x reliberty` first (locally and on
  the HTPC). `test/desktop/run-headless.sh` refuses to start while it is running.
- Headless tests: `test/desktop/run-headless.sh` with input replays from `test/replays`
  (see `test/README.md`, `docs/debugging.md`). High resolution scales (4K) are tested on the
  HTPC (`~/Projects/reliberty` mirrors the test layout there); the laptop runs out of VRAM.
- Deploying to the HTPC install: copy to `~/Games/reliberty/reliberty.new`, then `mv -f` over
  `~/Games/reliberty/reliberty` (safe while the game runs; it picks up the new build on restart).
- Scratch data (dumps, screenshots, logs) goes to `~/.cache/reliberty-scratch/<topic>/`, never
  `/tmp` (RAM-backed).
- Live problems are captured without asking the user to press buttons: debug trigger files and
  `=` / L3+R3 captures (`docs/debugging.md`).

## Repository

- Changes to submodules are kept as patches in `tools/patches/` (regenerate with `git diff`
  in the submodule after editing).
- Findings go to `docs/engine-notes.md`; debug switches to `docs/debugging.md`.
- Commit and push after each change.
