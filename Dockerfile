ARG GCC_VERSION
FROM gcc:${GCC_VERSION}

# clang-format-22 and not Debian's default (19): .clang-format uses keys that 19 rejects
# (BinPackParameters: OnePerLine, SortIncludes as a map, BinPackLongBracedList).
# Headers for SDL3's X11 and Wayland video backends; SDL loads the libraries at run time.
# ccache: ./spur turns it on in this image, with the cache in build/.ccache; CI keeps that folder between runs (ci.yml).
RUN apt-get update \
  && apt-get install -y --no-install-recommends cmake git python3 linux-perf clang-format-22 ccache ninja-build lld \
    pkg-config libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev \
    libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev libegl-dev libgl-dev libdrm-dev \
    libgbm-dev libvulkan1 mesa-vulkan-drivers glslang-tools \
  && rm -rf /var/lib/apt/lists/* \
  && ln -s /usr/bin/clang-format-22 /usr/local/bin/clang-format

WORKDIR /app
ENV OLY_TOOLCHAIN=dev
