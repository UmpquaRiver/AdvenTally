# AdvenTally

Tally lights, operator messaging and push-to-talk for live video production. Phones and tablets act as tally displays in the browser, and the admin app runs natively on Windows, macOS and Linux.

> **Status: 2.0 rewrite in progress (Phase 2 of 5: native admin).** The working app today is **v1** in [`legacy/`](legacy/) (Node/Electron, ATEM only). See [`docs/overhaul-plan.md`](docs/overhaul-plan.md) for the 2.0 plan.

## Repository layout

| Path | What |
|---|---|
| `src/core/` | `libadventally-core`: switchers, tally, messaging, audio, web gateway (no UI) |
| `src/app/` | native admin app (Qt 6 / QML) |
| `tests/unit/` | C++ unit tests (Qt Test) |
| `tests/qml/` | admin UI tests (Qt Quick Test) against a running core |
| `tests/contract/` | web-remote protocol tests that run against v1 **and** the C++ core |
| `tests/e2e/` | the web remote in real browsers (Playwright) |
| `third_party/` | vendored code (qrcodegen, MIT) |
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
cd build/release && cpack                  # installer + .zip (Windows) · .dmg (macOS) · .tar.gz (Linux)
packaging/linux/make-appimage.sh build/release   # Linux AppImage
```

Other presets:

- `asan`: AddressSanitizer + UBSan build (Linux/macOS).
- `--smoke-test [--screenshot out.png] [--page sources] [--theme dark]`: starts the app, renders one frame and exits. CI uses it on every OS and keeps a screenshot of every screen.

## Tests

```bash
ctest --preset debug                       # C++ unit tests and the QML UI tests
cd legacy && npm install && cd ..          # once, for the v1 server
cd tests/contract && npm test              # protocol contract vs v1 (Node 22+)
```

See [`docs/testing.md`](docs/testing.md).

## The admin app

| Screen | What it does |
|---|---|
| **Live** (Ctrl+1) | Every station's tally, which remotes watch it, and unacknowledged messages. Click stations to message a group. |
| **Comms** (Ctrl+2) | Message history with acknowledgements; message everyone or any set of stations. |
| **Switchers** (Ctrl+3) | Add, edit, enable and remove switchers (ATEM, simulator). |
| **Stations** (Ctrl+4) | Number, name, colour, tally and comms flags, and which switcher inputs each station follows. |
| **Devices** (Ctrl+5) | Connected remotes: assign a station, disconnect, round-trip time. QR codes for phones. |
| **Settings** (Ctrl+6) | Web port, theme, tray behaviour, logs, diagnostics export. |

Closing the window keeps AdvenTally running in the tray (menu bar on macOS). Quit from the tray menu or with Ctrl+Q. Starting the app again brings the running window to the front. The log is kept in the `logs/` folder next to `config.json`.

## Installing a 2.0 build

Builds come from CI (the *Artifacts* of a run). They are not signed by Microsoft or notarized by Apple, so each OS asks once:

- **Windows:** run `AdvenTally-<version>-windows-x64.exe`. If SmartScreen warns, click **More info → Run anyway**. The installer adds a Windows Defender Firewall rule for AdvenTally, so phones can connect, and the uninstaller removes it. The `.zip` has the same app without an installer; it adds no firewall rule, so Windows asks the first time AdvenTally opens its port.
- **macOS 14+:** open the `.dmg` and drag AdvenTally to Applications. The first launch is blocked: open **System Settings → Privacy & Security**, click **Open Anyway**, and confirm. (Control-click → Open no longer works on macOS 15.) Or run `xattr -dr com.apple.quarantine /Applications/AdvenTally.app` once. When macOS asks to find devices on the local network, click **Allow**: the switcher and phones need it.
- **Linux:** `chmod +x AdvenTally-<version>-linux-x86_64.AppImage` and run it. The `.tar.gz` has the same files. On GNOME, the tray icon needs the *AppIndicator* extension; without a tray, closing the window quits. If a firewall is active, open the web port (default 8080): `sudo ufw allow 8080/tcp`, or `sudo firewall-cmd --permanent --add-port=8080/tcp && sudo firewall-cmd --reload`.

## Supported platforms (2.0)

- **Desktop:** Windows 11, macOS 14+ (universal), Ubuntu 24.04+ or an equivalent Linux distro.
- **Tally remotes:** iOS/iPadOS 17+ Safari, current Android Chrome, and any current desktop browser.

## License

[GPL-3.0-or-later](LICENSE).
