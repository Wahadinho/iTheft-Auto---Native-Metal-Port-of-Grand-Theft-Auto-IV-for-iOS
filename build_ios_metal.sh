#!/usr/bin/env bash
set -euo pipefail

# AUTO_APPLY_SUBMODULE_PATCHES
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
for pair in \
  "thirdparty/ffmpeg-core:thirdparty_ffmpeg-core.patch" \
  "thirdparty/imgui:thirdparty_imgui.patch" \
  "thirdparty/plume:thirdparty_plume.patch" \
  "tools/XenonRecomp:tools_XenonRecomp.patch" \
  "tools/XenosRecomp:tools_XenosRecomp.patch"; do
  SUB="${pair%%:*}"
  PF="$SCRIPT_DIR/patches/submodules/${pair##*:}"
  if [ -f "$PF" ] && [ -d "$SCRIPT_DIR/$SUB" ]; then
    if git -C "$SCRIPT_DIR/$SUB" apply --check "$PF" 2>/dev/null; then
      echo "Applying submodule patch: $SUB"
      git -C "$SCRIPT_DIR/$SUB" apply "$PF"
    fi
  fi
done


cmake --build build/ios-arm64-prod --target reliberty -j "$(sysctl -n hw.ncpu)"

rm -rf /tmp/ipa_pack
mkdir -p /tmp/ipa_pack
unzip -q /Users/wahad/Downloads/reliberty-ios-arm64.ipa -d /tmp/ipa_pack

mv /tmp/ipa_pack/Payload/reliberty.app /tmp/ipa_pack/Payload/iTheft_Auto_Lite.app
APP_DIR="/tmp/ipa_pack/Payload/iTheft_Auto_Lite.app"
rm -rf "$APP_DIR/_CodeSignature"

cp build/ios-arm64-prod/src/reliberty.app/reliberty "$APP_DIR/reliberty"
chmod +x "$APP_DIR/reliberty"

PLIST="$APP_DIR/Info.plist"

# Identitet i ime aplikacije
/usr/libexec/PlistBuddy -c "Delete :CFBundleIdentifier" "$PLIST" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Add :CFBundleIdentifier string www.vrkutak.com.gtaiv" "$PLIST"
/usr/libexec/PlistBuddy -c "Delete :CFBundleDisplayName" "$PLIST" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Add :CFBundleDisplayName string GTA IV" "$PLIST"
/usr/libexec/PlistBuddy -c "Delete :CFBundleName" "$PLIST" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Add :CFBundleName string GTA IV" "$PLIST"
/usr/libexec/PlistBuddy -c "Delete :UILaunchStoryboardName" "$PLIST" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Delete :UILaunchScreen" "$PLIST" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Add :UILaunchScreen dict" "$PLIST"
/usr/libexec/PlistBuddy -c "Delete :UIRequiresFullScreen" "$PLIST" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Add :UIRequiresFullScreen bool true" "$PLIST"
/usr/libexec/PlistBuddy -c "Delete :UIStatusBarHidden" "$PLIST" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Add :UIStatusBarHidden bool true" "$PLIST"

# Ikonica (center-crop na kvadrat + sve iPhone/iPad dimenzije)
ICON_SRC="/Users/wahad/reliberty/icon.png"
if [ -f "$ICON_SRC" ]; then
  ICON_W=$(sips -g pixelWidth "$ICON_SRC" | awk '/pixelWidth/{print $2}')
  ICON_H=$(sips -g pixelHeight "$ICON_SRC" | awk '/pixelHeight/{print $2}')
  ICON_MAX=$(( ICON_W > ICON_H ? ICON_W : ICON_H ))
  sips --padToHeightWidth "$ICON_MAX" "$ICON_MAX" --padColor 000000 "$ICON_SRC" --out /tmp/ipa_icon_square.png >/dev/null
  sips -z 120 120   /tmp/ipa_icon_square.png --out "$APP_DIR/AppIcon60x60@2x.png" >/dev/null
  sips -z 180 180   /tmp/ipa_icon_square.png --out "$APP_DIR/AppIcon60x60@3x.png" >/dev/null
  sips -z 152 152   /tmp/ipa_icon_square.png --out "$APP_DIR/AppIcon76x76@2x~ipad.png" >/dev/null
  sips -z 167 167   /tmp/ipa_icon_square.png --out "$APP_DIR/AppIcon83.5x83.5@2x~ipad.png" >/dev/null
  sips -z 1024 1024 /tmp/ipa_icon_square.png --out "$APP_DIR/AppIcon1024x1024.png" >/dev/null
  rm -f /tmp/ipa_icon_square.png

  /usr/libexec/PlistBuddy -c "Delete :CFBundleIconName" "$PLIST" 2>/dev/null || true
  /usr/libexec/PlistBuddy -c "Delete :CFBundleIconFiles" "$PLIST" 2>/dev/null || true
  /usr/libexec/PlistBuddy -c "Delete :CFBundleIcons" "$PLIST" 2>/dev/null || true
  /usr/libexec/PlistBuddy -c "Delete :CFBundleIcons~ipad" "$PLIST" 2>/dev/null || true

  /usr/libexec/PlistBuddy -c "Add :CFBundleIcons dict" "$PLIST"
  /usr/libexec/PlistBuddy -c "Add :CFBundleIcons:CFBundlePrimaryIcon dict" "$PLIST"
  /usr/libexec/PlistBuddy -c "Add :CFBundleIcons:CFBundlePrimaryIcon:CFBundleIconFiles array" "$PLIST"
  /usr/libexec/PlistBuddy -c "Add :CFBundleIcons:CFBundlePrimaryIcon:CFBundleIconFiles:0 string AppIcon60x60" "$PLIST"
  /usr/libexec/PlistBuddy -c "Add :CFBundleIcons:CFBundlePrimaryIcon:CFBundleIconFiles:1 string AppIcon1024x1024" "$PLIST"

  /usr/libexec/PlistBuddy -c "Add :CFBundleIcons~ipad dict" "$PLIST"
  /usr/libexec/PlistBuddy -c "Add :CFBundleIcons~ipad:CFBundlePrimaryIcon dict" "$PLIST"
  /usr/libexec/PlistBuddy -c "Add :CFBundleIcons~ipad:CFBundlePrimaryIcon:CFBundleIconFiles array" "$PLIST"
  /usr/libexec/PlistBuddy -c "Add :CFBundleIcons~ipad:CFBundlePrimaryIcon:CFBundleIconFiles:0 string AppIcon60x60" "$PLIST"
  /usr/libexec/PlistBuddy -c "Add :CFBundleIcons~ipad:CFBundlePrimaryIcon:CFBundleIconFiles:1 string AppIcon76x76" "$PLIST"
  /usr/libexec/PlistBuddy -c "Add :CFBundleIcons~ipad:CFBundlePrimaryIcon:CFBundleIconFiles:2 string AppIcon83.5x83.5" "$PLIST"
  /usr/libexec/PlistBuddy -c "Add :CFBundleIcons~ipad:CFBundlePrimaryIcon:CFBundleIconFiles:3 string AppIcon1024x1024" "$PLIST"
fi

# iOS Game Mode i ProMotion
/usr/libexec/PlistBuddy -c "Delete :LSApplicationCategoryType" "$PLIST" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Add :LSApplicationCategoryType string public.app-category.games" "$PLIST"
/usr/libexec/PlistBuddy -c "Delete :GCSupportsGameMode" "$PLIST" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Add :GCSupportsGameMode bool true" "$PLIST"
/usr/libexec/PlistBuddy -c "Delete :LSSupportsGameMode" "$PLIST" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Add :LSSupportsGameMode bool true" "$PLIST"
/usr/libexec/PlistBuddy -c "Delete :CADisableMinimumFrameDurationOnPhone" "$PLIST" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Add :CADisableMinimumFrameDurationOnPhone bool true" "$PLIST"
/usr/libexec/PlistBuddy -c "Delete :UIApplicationSupportsIndirectInputEvents" "$PLIST" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Add :UIApplicationSupportsIndirectInputEvents bool true" "$PLIST"
/usr/libexec/PlistBuddy -c "Delete :MetalCaptureEnabled" "$PLIST" 2>/dev/null || true

OUT_IPA="/Users/wahad/Downloads/iTheft_Auto_Lite.ipa"
rm -f "$OUT_IPA"
(cd /tmp/ipa_pack && zip -qry "$OUT_IPA" Payload)

echo "Gotovo! Novi unsigned IPA:"
ls -lh "$OUT_IPA"
