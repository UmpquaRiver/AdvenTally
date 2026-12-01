# AdvenTally

Tally lights, operator messaging and push-to-talk for live video production. Phones and tablets act as tally displays in the browser, and the admin app runs natively on Windows, macOS and Linux.

> **Status: 2.0 rewrite in progress (Phase 1 of 5: core).** The working app today is **v1** in [`legacy/`](legacy/) (Node/Electron, ATEM only). See [`docs/overhaul-plan.md`](docs/overhaul-plan.md) for the 2.0 plan.

## Repository layout

| Path | What |
|---|---|
| `src/core/` | `libadventally-core`: switchers, tally, messaging, audio, web gateway (no UI) |
| `src/app/` | native admin app (Qt 6 / QML) |
| `tests/unit/` | C++ unit tests (Qt Test) |
| `tests/contract/` | web-remote protocol tests that run against v1 **and** the C++ core |
| `tools/atem-sim/` | ATEM switcher simulator (UDP) for tests and demos |
| `spikes/` | Phase 0 experiments to run on real devices |
| `packaging/` | icons, Info.plist, desktop file, signing |
| `legacy/` | v1.0.0 Node/Electron app (fallback until 2.0 ships) |
| `docs/` | plan, protocol, testing |

## Building 2.0 (development)

**You need:**

- Qt 6.8 or newer, with *Qt Quick*, *Qt HTTP Server* and *Qt WebSockets*
- CMake 3.24+ and Ninja
- a C++20 compiler: MSVC 2022, Xcode 16, or GCC 13 / Clang 18

Point `CMAKE_PREFIX_PATH` at your Qt install, or put Qt's `bin/` on `PATH`:

```bash
cmake --preset debug -DCMAKE_PREFIX_PATH=~/Qt/6.8.3/gcc_64
cmake --build --preset debug
ctest --preset debug
./build/debug/src/app/AdvenTally          # Windows: AdvenTally.exe, macOS: AdvenTally.app
```

To build a self-contained package (it bundles the Qt runtime):

```bash
cmake --preset release && cmake --build --preset release
cd build/release && cpack                  # .zip (Windows) · .dmg (macOS) · .tar.gz (Linux)
```

Other presets:

- `asan`: AddressSanitizer + UBSan build (Linux/macOS).
- `--smoke-test [--screenshot out.png]`: starts the app, renders one frame and exits. CI uses it on every OS.

## Tests

```bash
ctest --preset debug                       # C++ unit tests
cd legacy && npm install && cd ..          # once, for the v1 server
cd tests/contract && npm test              # protocol contract vs v1 (Node 22+)
```

See [`docs/testing.md`](docs/testing.md).

## Supported platforms (2.0)

- **Desktop:** Windows 11, macOS 14+ (universal), Ubuntu 24.04+ or an equivalent Linux distro.
- **Tally remotes:** iOS/iPadOS 17+ Safari, current Android Chrome, and any current desktop browser.

## License

[GPL-3.0-or-later](LICENSE).
