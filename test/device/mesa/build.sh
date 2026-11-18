#!/bin/bash
# Run on the device, in <device dir>/mesa: builds Turnip (Mesa main, with the TU_FLUSH_MASK
# patch from flushmask.py) and the freedreno tools (crashdec, cffdump) in a fedora:44 container
# (match the device's distribution), installs to ./install and writes turnip-main.json. Use it with
#   VK_DRIVER_FILES=<device dir>/mesa/turnip-main.json [TU_FLUSH_MASK=<hex>]
set -euo pipefail
cd "$(dirname "$0")"
[ -d src ] || git clone --depth 50 https://gitlab.freedesktop.org/mesa/mesa.git src
python3 flushmask.py src
podman run --rm -v "$PWD:/w:z" -w /w docker.io/library/fedora:44 bash -ec "
  dnf -y -q install gcc gcc-c++ meson ninja-build python3-mako python3-pyyaml python3-packaging python3-ply \
    bison flex glslang libdrm-devel wayland-devel wayland-protocols-devel libxcb-devel libX11-devel \
    libXext-devel libxshmfence-devel libXrandr-devel elfutils-libelf-devel zlib-devel expat-devel \
    spirv-tools-devel libzstd-devel libudev-devel systemd-devel git pkgconf >/dev/null
  meson setup build src --reconfigure --prefix=/w/install -Dbuildtype=release \
    -Dvulkan-drivers=freedreno -Dgallium-drivers= -Dfreedreno-kmds=msm -Dplatforms=x11,wayland \
    -Dllvm=disabled -Dglx=disabled -Degl=disabled -Dgles1=disabled -Dgles2=disabled -Dopengl=false \
    -Dgbm=disabled -Dvideo-codecs= -Dtools=freedreno >/dev/null || meson setup build src --prefix=/w/install -Dbuildtype=release \
    -Dvulkan-drivers=freedreno -Dgallium-drivers= -Dfreedreno-kmds=msm -Dplatforms=x11,wayland \
    -Dllvm=disabled -Dglx=disabled -Degl=disabled -Dgles1=disabled -Dgles2=disabled -Dopengl=false -Dgbm=disabled -Dtools=freedreno
  ninja -C build install
  chown -R $(id -u):$(id -g) /w/build /w/install
"
sed "s|/w/install|$PWD/install|" install/share/vulkan/icd.d/freedreno_icd.aarch64.json > turnip-main.json
git -C src log --oneline -1
