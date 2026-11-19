# Debugging

Dev builds (`*-dev` presets) include the debugging tools; release builds compile them out.

## Switches

Set `RELIBERTY_<NAME>` in the environment, or `<NAME>` in a `[Debug]` table of `config.toml`
(the environment wins):

```toml
[Debug]
XENOS_FRAME_SUMMARY = true
```

| Switch | Effect |
|---|---|
| `XENOS_FRAME_SUMMARY` | one summary line per frame (sun draws, exposure, adaptation) |
| `XENOS_TRACE_FRAMES=<n,...>` | full draw trace of these frame numbers |
| `XENOS_TRACE_CONSTANTS=<name,...>` | traced frames (and captures) always log VS/PS float constants, by default for every draw as changes since the previous draw (`tools/trace_constants.py <log> <draw>` rebuilds a draw's full set); with names, only for draws whose shader file name contains one of these, each with all non-zero constants |
| `XENOS_TRACE_VERTICES=<name>` | in traced frames, log every vertex (stream 0, guest words) and the indices of draws whose vertex shader name contains this |
| `XENOS_NO_COLOR_EXP_BIAS` | ignore the RB_COLOR_INFO exponent bias (old behaviour, A/B) |
| `XENOS_CONTIGUOUS_MRT` | old MRT rule: stop binding extra targets at the first one with a zero write mask (A/B) |
| `XENOS_DEBUG_PS_SHADER=<name>` | draw magenta (alpha 1, every target) instead of pixel shaders whose file name contains this, to see where and whether a pass writes |
| `XENOS_DEBUG` | verbose Xenos bridge log |
| `INPUT_RECORD=<file>` / `INPUT_REPLAY=<file>` | record / replay the gamepad, timed from gameplay start (see `test/replays`) |
| `AUTOPRESS=<frames>`, `AUTOSTICK` | press A through the start screens / hold a stick |
| `CAPTURE_AT=<s,...>` | capture (trace + screenshot + shadow and reflection maps) at these seconds |
| `XENOS_EXPOSURE_SCALE=<k>` | override `[Graphics] ExposureScale` |
| `XENOS_FIXED_EXPOSURE=<lum>` | force the adapted luminance |
| `DISPLAY_GAMMA_TYPE=<1-3>` | override `[Graphics] DisplayGammaType` |
| `XENOS_NO_CONSTANT_FETCHES` | old vertex fetch for inputs missing from the declaration |
| `XENOS_CLAMP_BLEND_SOURCE` | old 7e3 blend clamping |
| `XENOS_DUMP_FETCHES=<shader>` | log original and patched vertex fetches of matching shaders |
| `XENOS_NO_TEXTURES`, `XENOS_NO_STENCIL`, `XENOS_NO_CULL`, `XENOS_NO_DEPTH_TEST`, `XENOS_NO_MRT`, `XENOS_NO_ALPHA_TEST`, ... | turn one emulated feature off (A/B tests) |
| `XENOS_NO_TEXTURE_MIPS`, `XENOS_NO_RESOLVE_MIPS`, `XENOS_NO_EDRAM_ALIASING`, `XENOS_NO_DEPTH_AS_COLOR`, `XENOS_NO_INDEX_CACHE`, `XENOS_NO_BUFFER_CACHE` | turn one optimisation or emulation path off |
| `XMA_TRACE`, `XMA_DUMP`, `AUDIO_DUMP=<file>` | audio decoder tracing and dumps |
| `FUNC_TRACE` | guest function call counters (slow) |

`grep -rn 'Debug::Get("' src` lists them all.

## Debug directory

Dev builds keep their debug files in `~/.local/share/reliberty/debug/` (next to the binary in
portable mode), or in `$RELIBERTY_LIVE_DIR` when that is set. It is created when first used.

## Captures (`=` key)

In a dev build, **`=`** (or L3 + R3 together) captures the current view into
`<debug dir>/captures/<date-time>/`:

| File | Content |
|---|---|
| `frame.ppm` (+ `frame.f32`) | the frame as presented |
| `frame-shadow.ppm/.f32` | the sun shadow map |
| `frame-stencil.ppm` | stencil after the shadow sector passes |
| `frame-reflection.ppm` | the reflection map |
| `reliberty.log` | the log up to that point, with a full draw trace of the captured frame (search for `capture N`) |

Dev builds always write the log to `<debug dir>/reliberty.log` as well. Another key can be set
with `[Debug] CAPTURE_KEY = "<SDL key name>"` (e.g. `"F10"`). On a handheld, map a spare button
(L4/R4) to the key, e.g. in Steam Input. `CAPTURE_AT=<s,...>` takes the same capture at
fixed times for scripted tests.

## Live files

While a dev build runs, files in its debug directory trigger actions; outputs are written there
too.

| File | Action |
|---|---|
| `screenshot` (touch) | write the next frame to `screenshot.ppm` (and `.f32` for HDR targets); `screenshot.txt` names the frame number and the final tone mapping pass (`rage_postfx/12` still, `/13` motion blur); 8-bit RGBA resolves (G-buffers) also write their alpha to `screenshot-alpha.pgm` |
| `trace` (touch) | trace the next frame into the log |
| `capture` (touch) | dump the next frame's PM4 command stream to `frame.bin` |
| `exposure_scale` (number) | live exposure override |
| `skip_shader` (patterns) | skip draws whose `vs\|ps` shader names contain one of the comma separated patterns |
| `barrier_shader` (patterns, `*` = all) | global memory barrier before matching draws |
| `pass_barrier` (bit mask) | global memory barrier after internal passes |
| `skip_casters` (`b<n>[-<m>]`, `c<a>-<b>`, `s`) | skip shadow caster batches / casters / skinned casters |
| `no_constant_fetches`, `clamp_blend`, `upload_barrier`, `barrier_split`, `barrier_rebind` (exist) | A/B switches |
| `dump_mem` (`<gpu address hex> <size hex>` lines) | write guest memory to `mem_<address>.bin` |
| `ps_const` (`<ps name substring> c<reg>.<xyzw>=<value>` lines) | override pixel shader constants of matching draws (A/B tests) |

The test scripts in `test/` drive these over ssh on a device, so captures never need button
presses (which change the game's camera).

## Crashes

On aarch64 Linux a crash handler prints the registers, the guest context and a backtrace of image
offsets to the log; symbolize them with `llvm-symbolizer --obj=build/<preset>/src/reliberty`
(unstripped binary).
