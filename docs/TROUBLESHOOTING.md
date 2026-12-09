# Troubleshooting Guide

## 1. Green Tint on Legal Screen / Intro Logos (iPhone 13–14 / iPad A16)
- **Cause:** Known Apple8 GPU texture-upload issue affecting startup `BC1`/`BC3` screens only. Gameplay colors are normal.
- **Workaround (v1.0.0):** Open **Recomp Settings → Extras** and enable **Skip intro**. A permanent shader/format fix is planned for v1.1.0.

## 2. Settings Reset After Restarting the App
- This was caused by a duplicate `[Graphics]` section in `config.toml` in early test builds and is **fixed in v1.0.0**.
- If you upgraded from an older build and still see resets, delete only `config.toml` from the app's Documents folder (keep your `game` and `save` folders untouched) so v1.0.0 regenerates a clean config file.

## 3. Touch Controls Overlap or Get in the Way of a Physical Controller
- **Using a DualSense / Xbox / MFi controller:** Tap the top-right **`HIDE`** pill twice (`HIDE` → `HIDE+` → `SHOW`). This hides and disables all touch inputs while leaving a subtle `SHOW` button in the corner.
- **Want a custom button layout:** Open **Recomp Settings → Touch → Customize layout**. Drag any button, stick, D-pad, or top bar to your preferred spot. Use **`EDIT: CAR/FOOT`** to customize both on-foot and driving layouts, then tap **`DONE`**.
- **Resetting a broken layout:** Open **Recomp Settings → Touch → Reset layout** (or delete `touch_layout.cfg` in Documents).

## 4. Frame Drops or Stutters on 4 GB RAM Devices
- Set **Resolution Scale** to `0.75x` (MetalFX Spatial will upscale cleanly).
- Set **Draw Distance** to `70% (Fast)`.
- Set **Car Reflections** to `Off (Fastest)` or `30 Hz (Fast)`.
- Set **Anti-Aliasing** to `Off`.
- Close background apps to give iOS maximum available RAM.
- Brief 1–2 frame hitches when exiting interiors are caused by CPU-side `BC1`/`BC3` texture decoding and are targeted for optimization in v1.1.0.

## 5. How to Open Cheats Menu Without a Keyboard
- Open **Recomp Settings → Extras** and tap **Open Cheats Menu** (replaces the PC `F5` keybind on iOS).

## 6. Sideloading Notes (`iTheft_Auto_Lite.ipa`)
- **Bundle ID:** `www.vrkutak.com.gtaiv`
- **Display Name:** `GTA IV`
- If Sideloadly or AltStore re-signs the app with a personal Apple ID, the Bundle ID will automatically be suffixed with your Team ID — this is normal and does not affect gameplay or saves.
