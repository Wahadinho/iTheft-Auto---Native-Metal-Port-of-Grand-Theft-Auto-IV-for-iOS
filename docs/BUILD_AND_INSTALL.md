# Build & Installation Guide (iOS & iPadOS)

This guide covers building **iTheft Auto (`iTheft_Auto_Lite.ipa`)** on macOS (Apple Silicon) and installing it on an iPhone or iPad.

---

## 1. Prerequisites

- **Mac:** Apple Silicon (M1 / M2 / M3 / M4) running macOS 14+.
- **Xcode:** Installed with the **iOS SDK** and Metal compiler toolchain (`xcode-select --install` and launch Xcode once to accept the license).
- **Build tools:** `cmake`, `ninja`, `git`, `python3`, `zip`, `sips` (built into macOS).
  ~~~bash
  brew install cmake ninja
  ~~~
- **Game files:** A legally owned **Xbox 360** copy of *Grand Theft Auto IV* (this repository contains no game assets or binaries).
- **Sideloading tool:** **Sideloadly**, **AltStore**, **SideStore**, or **TrollStore**.

---

## 2. Option A — Build Directly from This Fork (Recommended)

~~~bash
git clone --recursive https://github.com/Wahadinho/iTheft-Auto---Native-Metal-Port-of-Grand-Theft-Auto-IV-for-iOS.git reliberty
cd reliberty
chmod +x ./build_ios_metal.sh
./build_ios_metal.sh
~~~

When the build finishes, your unsigned package is created at:
~~~text
~/Downloads/iTheft_Auto_Lite.ipa
~~~

---

## 3. Option B — Standalone Build Using `v1.0` Patch on Clean Upstream `reliberty`

If you want to apply the iOS Metal optimizations and touch controls on top of a clean upstream `reliberty` checkout:

~~~bash
git clone --recursive <upstream-reliberty-url> reliberty
cd reliberty

cp ~/Desktop/iTheft-Auto-iOS-Release/patches/new_files/ios_touch.h src/ui/ios_touch.h
cp ~/Desktop/iTheft-Auto-iOS-Release/patches/new_files/ios_touch.cpp src/ui/ios_touch.cpp
cp ~/Desktop/iTheft-Auto-iOS-Release/scripts/build_ios_metal.sh ./build_ios_metal.sh
cp ~/Desktop/iTheft-Auto-iOS-Release/assets/icon.png ./icon.png

git apply ~/Desktop/iTheft-Auto-iOS-Release/patches/itheft_auto_ios_v1.0.patch

chmod +x ./build_ios_metal.sh
./build_ios_metal.sh
~~~

---

## 4. What `build_ios_metal.sh` Configures Automatically

- **Bundle ID:** `www.vrkutak.com.gtaiv`
- **Home Screen Name:** `GTA IV`
- **App Bundle:** `Payload/iTheft_Auto_Lite.app` → `~/Downloads/iTheft_Auto_Lite.ipa`
- **App Icon:** Automatically square-pads `icon.png` onto `#000000` (`sips --padToHeightWidth`) so the logo is never cropped, generating `@2x/@3x` iPhone, iPad, and `1024x1024` icons.
- **iOS Capabilities:** Links `-framework MetalFX`, enables `GCSupportsGameMode`, `LSSupportsGameMode`, `CADisableMinimumFrameDurationOnPhone` (ProMotion), and `UIApplicationSupportsIndirectInputEvents`.

---

## 5. Sideloading & Copying Game Data to iPhone / iPad

1. **Install the `.ipa`:**
   - Open **Sideloadly** (or AltStore / SideStore / TrollStore), drag in `~/Downloads/iTheft_Auto_Lite.ipa`, and install it to your iPhone or iPad.
   - If using a free Apple ID, trust the developer certificate in **Settings → General → VPN & Device Management**.
2. **Launch once & close:**
   - Open **GTA IV** once so iOS creates its Documents folder, then swipe it closed.
3. **Copy your Xbox 360 game files:**
   - Connect your iPhone/iPad via USB (Finder → Files tab) or use the iOS **Files** app.
   - Navigate to **On My iPad / iPhone → GTA IV**.
   - Place your extracted Xbox 360 *Grand Theft Auto IV* `game` data folder inside the app's Documents directory.
   - *Never delete your `game` or `save` folders when updating to a newer `.ipa` build.*

---

## 6. First Launch Checklist (Apple A16 iPad / 4–6 GB RAM)

1. Open **Recomp Settings → Graphics**:
   - **Resolution Scale:** `0.75x` (MetalFX Spatial upscales cleanly to half-Retina)
   - **Draw Distance:** `70% (Fast)`
   - **Car Reflections:** `Off (Fastest)` or `30 Hz (Fast)`
   - **Anti-Aliasing:** `Off`
2. Open **Recomp Settings → Extras**:
   - Enable **Skip intro** (recommended on A15/A16 to bypass the known v1.0 green legal screen).
   - Use **Open Cheats Menu** anytime without a keyboard.
3. Open **Recomp Settings → Touch**:
   - Adjust **Control opacity** (`55%` default) and **Touch scale**.
   - Tap **Customize layout** to drag and position every control for both **On-Foot** and **In-Vehicle** modes, then tap **DONE** (saved to `touch_layout.cfg`).
   - Playing with a DualSense / Xbox / MFi controller? Tap the top-right **`HIDE`** pill twice to enter controller-only mode (`SHOW`).
