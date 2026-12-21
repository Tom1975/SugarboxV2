[← SugarboxV2](../README.md)

# Build

**Requirements:** CMake ≥ 3.16, Qt 6.5+ (Core, Widgets, WebSockets, OpenGLWidgets), a C++17 compiler.

The SDL frontend is off by default. Add `-DSUGARBOX_BUILD_SDL=ON` to build it: SDL3 and Dear ImGui are downloaded when
CMake configures. `-DSUGARBOX_BUILD_QT=OFF` leaves the Qt one out (Qt is then not needed). With
both, only the Qt one is installed and packaged. On Linux, SDL3 needs the
development packages listed in [`.github/workflows/ubuntu.yml`](../.github/workflows/ubuntu.yml).

## Clone

```bash
git clone https://github.com/Tom1975/SugarboxV2.git
cd SugarboxV2
git submodule update --init --recursive
```

## Linux

```bash
# Install dependencies (Ubuntu/Debian)
sudo apt-get install qt6-base-dev libqt6websockets6-dev \
    libgl1-mesa-dev libx11-dev libxrandr-dev libfreetype6-dev \
    libglew-dev libjpeg-dev libudev-dev freeglut3-dev xvfb libopenal1

mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
```

Binaries: `build/Sugarbox/Sugarbox` (Qt), `build/SugarboxSDL/Sugarbox` (SDL)

## Windows

Install Qt 6.6+ via the [Qt Online Installer](https://www.qt.io/download) (select MSVC 2019 64-bit + WebSockets module).

```powershell
cmake -DCMAKE_BUILD_TYPE=Release -B build
cmake --build build --config Release
cmake --install build
```

Binaries: `build\Sugarbox\Release\Sugarbox.exe` (Qt), `build\SugarboxSDL\Release\Sugarbox.exe` (SDL)

## macOS

```bash
brew install openal-soft
# Install Qt 6 via Qt Online Installer or: brew install qt@6

mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(sysctl -n hw.logicalcpu)
```

With Homebrew, packages installed in `/opt/homebrew` can conflict with the copies bundled with the dependencies (for
example, openal-soft picks up Homebrew's fmt and fails in `hrtf_loader.cpp`). If this happens, add
`-DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew` to the `cmake` command line.
