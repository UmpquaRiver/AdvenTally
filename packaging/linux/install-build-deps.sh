#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Install what building and packaging AdvenTally needs in a fresh Ubuntu or
# Fedora container (CI). Qt itself is not included: CI installs a pinned Qt
# and bundles it. The runtime libraries are the system libraries the bundled
# Qt links against; they must be present so that the deploy step and the
# package's dependency scan (dpkg-shlibdeps / rpm's find-requires) resolve.
set -eu

. /etc/os-release
case "$ID" in
ubuntu|debian)
    export DEBIAN_FRONTEND=noninteractive
    apt-get update
    apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build git ca-certificates python3 \
        dpkg-dev file zstd fonts-dejavu-core \
        libgl-dev libegl-dev libopengl-dev libxkbcommon-dev libfontconfig-dev \
        libvulkan-dev libglib2.0-dev libxcb1-dev \
        libdbus-1-3 libdrm2 libegl1 libfontconfig1 libfreetype6 libgbm1 libgl1 libglx0 \
        libgssapi-krb5-2 libopengl0 libwayland-client0 libwayland-cursor0 libwayland-egl1 \
        libx11-6 libx11-xcb1 libxcb1 libxcb-cursor0 libxcb-glx0 libxcb-icccm4 libxcb-image0 \
        libxcb-keysyms1 libxcb-randr0 libxcb-render0 libxcb-render-util0 libxcb-shape0 \
        libxcb-shm0 libxcb-sync1 libxcb-xfixes0 libxcb-xkb1 libxkbcommon0 libxkbcommon-x11-0 \
        libzstd1 zlib1g
    ;;
fedora)
    # Runtime libraries by soname, so package renames between releases
    # do not matter.
    libs=""
    for so in libdbus-1.so.3 libdrm.so.2 libEGL.so.1 libfontconfig.so.1 libfreetype.so.6 \
              libgbm.so.1 libGL.so.1 libGLX.so.0 libgssapi_krb5.so.2 libOpenGL.so.0 \
              libwayland-client.so.0 libwayland-cursor.so.0 libwayland-egl.so.1 libX11.so.6 \
              libX11-xcb.so.1 libxcb.so.1 libxcb-cursor.so.0 libxcb-glx.so.0 libxcb-icccm.so.4 \
              libxcb-image.so.0 libxcb-keysyms.so.1 libxcb-randr.so.0 libxcb-render.so.0 \
              libxcb-render-util.so.0 libxcb-shape.so.0 libxcb-shm.so.0 libxcb-sync.so.1 \
              libxcb-xfixes.so.0 libxcb-xkb.so.1 libxkbcommon.so.0 libxkbcommon-x11.so.0 \
              libzstd.so.1 libz.so.1 libglib-2.0.so.0 libgobject-2.0.so.0 libgio-2.0.so.0; do
        libs="$libs $so()(64bit)"
    done
    # shellcheck disable=SC2086
    dnf install -y --setopt=install_weak_deps=False \
        gcc-c++ cmake ninja-build git python3 rpm-build file zstd tar gzip findutils \
        dejavu-sans-fonts mesa-libGL-devel mesa-libEGL-devel libglvnd-devel \
        libxkbcommon-devel fontconfig-devel vulkan-headers glib2-devel libxcb-devel \
        $libs
    ;;
*)
    echo "install-build-deps.sh: unsupported distribution '$ID'" >&2
    exit 1
    ;;
esac
