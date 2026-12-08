# AdvenTally

Tally lights, operator messaging and push-to-talk for live video production. Phones and tablets act as tally displays in the browser, and the admin app runs natively on Windows, macOS and Linux.

> **Status: 2.0 rewrite in progress (Phase 4 of 5: push-to-talk).** The working app today is **v1** in [`legacy/`](legacy/) (Node/Electron, ATEM only). See [`docs/overhaul-plan.md`](docs/overhaul-plan.md) for the 2.0 plan.

## Repository layout

| Path | What |
|---|---|
| `src/core/` | `libadventally-core`: switchers, tally, messaging, audio, web gateway (no UI) |
| `src/app/` | native admin app (Qt 6 / QML) |
| `tests/unit/` | C++ unit tests (Qt Test) |
| `tests/qml/` | admin UI tests (Qt Quick Test) against a running core |
| `tests/contract/` | web-remote protocol tests that run against v1 **and** the C++ core |
| `tests/e2e/` | the web remote in real browsers (Playwright) |
| `tests/support/` | in-process vMix, OBS and TSL simulators used by the tests |
| `tests/fuzz/` | fuzz targets for the TSL, vMix and ATEM parsers, with seed corpora |
| `third_party/` | vendored code (qrcodegen, MIT). The push-to-talk libraries are downloaded at pinned versions on the first configure (`cmake/AudioDeps.cmake`): libdatachannel (MPL-2.0), Opus (BSD), Mbed TLS (Apache-2.0), miniaudio (MIT-0) |
| `tools/atem-sim/` | ATEM switcher simulator (UDP) for tests and demos |
| `tools/source-sim/` | pretend to be vMix, OBS or a TSL sender (`source-sim vmix`) |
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

A local build is just the program: run `build/<preset>/src/app/AdvenTally` (it uses the Qt you built with).

Packages bundle the Qt runtime and are normally built by CI:

```bash
cmake --preset release && cmake --build --preset release
cd build/release && cpack                  # Windows: installer + .zip · macOS: .dmg
```

Linux packages are built by CI for the **two newest Ubuntu LTS releases (.deb)** and the **two newest Fedora releases (.rpm)**. `packaging/linux/latest-releases.py` looks these up (Launchpad and Bodhi) on every run, and a weekly run picks up new releases without a push. Each package is built in a container of its release and then installed in a clean one. The app and its Qt go to `/opt/adventally`, with `adventally` in `/usr/bin` and a menu entry. To build one yourself on Ubuntu or Fedora:

```bash
sudo packaging/linux/install-build-deps.sh
cmake --preset release -DADVENTALLY_LINUX_PACKAGE=ON -DADVENTALLY_PACKAGE_DISTRO=ubuntu-24.04
cmake --build --preset release && (cd build/release && cpack)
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
| **Live** (Ctrl+1) | Switcher status, every station's tally, and the chat with operators. Click stations to choose who the next message or talk goes to (none chosen: everyone); hover a station for its remotes and flags. **Hold to talk** (or hold the talk key); a quick click keeps talking until the next click. |
| **Switchers** (Ctrl+2) | Add, edit, enable and remove tally sources: ATEM, vMix, OBS, TSL, simulator. |
| **Stations** (Ctrl+3) | Number, name, tally and comms flags, and which switcher inputs each station follows. |
| **Settings** (Ctrl+4) | QR code for phones, web port, microphone and talk key, light or dark theme, tray behaviour. |

Closing the window keeps AdvenTally running in the tray (menu bar on macOS). Quit from the tray menu or with Ctrl+Q. Starting the app again brings the running window to the front. The log is kept in the `logs/` folder next to `config.json`.

## Push-to-talk

The admin talks, the operators listen; they reply in the chat. On a remote, the operator taps **🔈 Audio** once (browsers only play sound after a tap) and keeps the screen on. A banner shows when the controller is talking to that remote.

- **Who hears it** follows the chat's choice: everyone, or the remotes showing the chosen stations. A remote on the all-cameras view hears only talk to everyone. While talking, the Live screen names chosen stations that have no remote with audio on.
- **The talk key** (default **Pause**; **F13** on macOS) works like the button, also while another app is in front: on Windows, macOS and Linux on X11. On Linux with Wayland it works only while AdvenTally is in front. USB foot pedals that act as a keyboard work too. Change it in *Settings → Talk*.
- **How it travels:** Opus over WebRTC, on the local network only. Phones receive on the web port's number over **UDP** (default 8080), so a firewall must allow UDP as well as TCP on it. If that UDP port is taken (Windows reserves some port ranges for Hyper-V, WSL and Docker), AdvenTally uses other ports and logs a warning; the firewall must then allow the app itself. No internet, STUN or certificates are involved.

## Tally sources

Several sources can run at once, and a station can follow inputs on more than one of them (it is on air if any of them puts it on air).

| Type | Connects to | What a station binds to | Notes |
|---|---|---|---|
| **Blackmagic ATEM** | the switcher, UDP 9910 | an input (camera, HDMI/SDI port) | M/E 1 uses the switcher's own tally, so keyers, DSKs and SuperSource count. |
| **vMix** | vMix's TCP API, port 8099 | an input | Tally is what vMix drives to its own tally lights, overlays included. Bindings follow an input when inputs are reordered. |
| **OBS Studio** | obs-websocket v5 (OBS 28+), port 4455 | a scene, or a source | A source is on air while it is visible in the program scene, including through nested scenes and groups. Preview needs studio mode. Turn the server on in *Tools → WebSocket Server Settings*; copy the password from *Show Connect Info*. |
| **TSL UMD listener** | nothing: senders send to AdvenTally, TSL 3.1 or 5.0 over UDP or TCP (default UDP 8900) | a display address (`3`, or `2:3` for screen 2) | For mixers, routers and control systems that send TSL (Ross, Grass Valley, Sony, Panasonic, Roland, FOR-A, Bitfocus Companion, …). Displays appear as the sender mentions them, named after their text. TSL 5.0: red = program, green = preview, amber = both. |
| **Simulator** | nothing | an input | A pretend switcher for trying AdvenTally without hardware. |

When a source loses its connection, every station bound to it shows *unknown* on the remotes rather than a stale state. Sources reconnect by themselves, backing off up to 10 s between attempts. TSL over UDP has no connection: set *Lost after* if your sender repeats its state regularly.

No vMix, OBS or TSL sender at hand? `source-sim` pretends to be one (built with the tests):

```bash
./build/debug/tools/source-sim/source-sim vmix                 # then add a vMix source at 127.0.0.1
./build/debug/tools/source-sim/source-sim obs --password pw    # OBS at 127.0.0.1, password pw
./build/debug/tools/source-sim/source-sim tsl --target 127.0.0.1:8900 [--tcp] [--v31]
```

## Installing a 2.0 build

Builds come from CI (the *Artifacts* of a run). They are not signed by Microsoft or notarized by Apple, so each OS asks once:

- **Windows:** run `AdvenTally-<version>-windows-x64.exe`. If SmartScreen warns, click **More info → Run anyway**. The installer adds a Windows Defender Firewall rule for AdvenTally, so phones can connect, and the uninstaller removes it. The `.zip` has the same app without an installer; it adds no firewall rule, so Windows asks the first time AdvenTally opens its port.
- **macOS 14+:** open the `.dmg` and drag AdvenTally to Applications. The first launch is blocked: open **System Settings → Privacy & Security**, click **Open Anyway**, and confirm. (Control-click → Open no longer works on macOS 15.) Or run `xattr -dr com.apple.quarantine /Applications/AdvenTally.app` once. When macOS asks to find devices on the local network, click **Allow**: the switcher and phones need it. Allow the microphone too when you first talk.
- **Linux:** pick the package for your release, then `sudo apt install ./AdvenTally-<version>-ubuntu-24.04-amd64.deb` (Ubuntu) or `sudo dnf install ./AdvenTally-<version>-fedora-45-x86_64.rpm` (Fedora). Start *AdvenTally* from the app menu, or run `adventally`. On GNOME, the tray icon needs the *AppIndicator* extension; without a tray, closing the window quits. Fedora's firewall is on by default, so open the web port (default 8080) for phones, TCP for the page and UDP for talk: `sudo firewall-cmd --permanent --add-port=8080/tcp --add-port=8080/udp && sudo firewall-cmd --reload`. On Ubuntu, if you enabled ufw: `sudo ufw allow 8080`.

## Supported platforms (2.0)

- **Desktop:** Windows 11, macOS 14+ (universal), the two newest Ubuntu LTS releases, the two newest Fedora releases (x86-64).
- **Tally remotes:** iOS/iPadOS 17+ Safari, current Android Chrome, and any current desktop browser.

## License

[GPL-3.0-or-later](LICENSE).
