# AdvenTally 2.0 — Overhaul Plan

**Goals**

1. Rewrite the admin as a native **C++ / Qt 6 / QML** desktop application, replacing Electron, Node and the browser admin.
2. Keep the **web remote** (`index.html` / `tally.js`) at the same URL, with the same look and the same protocol. Every change to it adds something and changes nothing that exists.
3. Support **multiple switcher types** (ATEM, OBS, vMix, TSL-speaking hardware, …), including several connected at once.
4. Add **one-way push-to-talk audio from the admin to the remotes.** The admin can target everyone, one station or any chosen group. Remotes reply by text, as they do today.
5. Run on **Windows, macOS and Linux** from one codebase.
6. Make the whole system **more robust**: a clean architecture, real tests, failures that are safe for a live show, and repeatable builds.

## Decisions log

| # | Decision | Consequence |
|---|---|---|
| 1 | **Open source** | License under **GPL-3.0-or-later**. All Qt modules, including Qt HTTP Server, are available. Every dependency below is GPL-3-compatible. |
| 2 | **The native app is the only admin** | Delete `admin.html`/`admin.js`. The WebSocket gateway accepts **no admin commands at all**. QR codes point to the tally remote. |
| 3 | **No web talkback.** Audio goes admin → remotes only; remotes reply by text | No browser microphone, so **no HTTPS or certificates**. No server mixer and no echo cancellation. Audio is "encode once, send to the targeted devices". |
| 4 | Operator talk scope: N/A | Removed. |
| 5 | **Cross-platform: Linux, macOS, Windows** | CI and packaging for all three from day one. Platform-specific concerns are listed in section 7. A headless/server mode is deferred, but the separation between core and UI keeps it possible later. |
| 6 | **Remotes must keep the screen on to hear audio** | Matches normal tally use, where the wake lock is already requested. The remote shows "Keep this screen on to hear the controller" when audio is enabled, and the operator guide repeats it. No background-audio work is needed. |
| 7 | **No paid Apple signing** | macOS builds are **ad-hoc signed and not notarized**. Users approve the app once in *System Settings → Privacy & Security → Open Anyway*. Details in 7.2. |
| 8 | **Modern OS baselines** | **Windows 11, macOS 14 Sonoma, Ubuntu 24.04 LTS** (or another distro of the same generation). This enables full C++20 on every compiler, the newest Qt LTS, and less legacy platform code. Details in 7.1. |
| 9 | **Linux ships as .deb and .rpm, not AppImage** | Built in CI for the two newest Ubuntu LTS and two newest Fedora releases, found automatically each run. Qt 6.8 is bundled under `/opt/adventally` (Ubuntu 24.04's own Qt is 6.4); everything else comes from the distro. |

---

## 1. Where we are today (and what to fix along the way)

| Area | Current state | Problem to fix in the rewrite |
|---|---|---|
| Server | One 600-line `server.js` with global mutable state | No module boundaries and no tests. Switcher logic, chat and transport are tangled together. |
| Identity | "Camera" **is** the ATEM input number | Can't bind a camera to OBS + ATEM together. Renaming or re-patching on the switcher changes the identity. |
| Security | Any WebSocket client can send `connectAtem`, `saveCameras`, `setMe`, `clearChat` | Any phone on the Wi-Fi can reconfigure the show. |
| Liveness | No heartbeat. The client reconnects only on `close` | A half-open Wi-Fi socket leaves a phone showing **stale red/green**. That is the worst possible tally failure. |
| Persistence | `fs.writeFileSync` on every change. Chat lives only in memory | A crash mid-write can corrupt `config.json`. Chat and acks vanish on restart. |
| Switcher status | `disconnected` → cameras silently go "off" | "Off" and "unknown" look the same to the operator. |
| Packaging | Electron + Node + native helpers, unsigned, macOS only | Large, slow to start, and many moving parts. |
| Repo | Not under git. `dist/` and `node_modules/` sit next to source | Can't bisect, branch or review. |

**Day-one action:** `git init`, commit the current app as-is, and tag it `v1.0.0`. It remains the production build until 2.0 reaches parity.

---

## 2. Target architecture

### 2.1 Process and layer layout

One desktop application with a strict line between a **core library** (no GUI) and a **QML UI shell**. They run in the same process on separate threads.

```
┌──────────────────────────── AdvenTally (desktop app) ───────────────────────┐
│                                                                              │
│  UI shell (QtQuick/QML)                ── GUI thread only ──                 │
│   ├─ ViewModels (QAbstractListModel / Q_PROPERTY)                            │
│   └─ talks to the core ONLY through CoreApi (signals + commands)             │
│                     ▲                         │                              │
│                     │ queued signals          │ commands                     │
│  ───────────────────┼─────────────────────────┼─────────── CoreApi ───────── │
│                     │                         ▼                              │
│  Core (libadventally-core: QtCore + QtNetwork + QtHttpServer, no GUI)        │
│   ├─ SourceManager ── adapters: ATEM │ OBS │ vMix │ TSL │ Sim   (threads)    │
│   ├─ TallyEngine      bindings → per-station state                           │
│   ├─ MessageService   text chat, targets, acks, persistence                  │
│   ├─ TalkService      admin mic → Opus → targeted WebRTC peers               │
│   ├─ ClientRegistry   presence, devices, audio-ready state                   │
│   ├─ ConfigStore      versioned schema, migrations, atomic writes            │
│   └─ Gateway          HTTP static + WebSocket (v1 + v2) + WebRTC signaling   │
│                                                                              │
└──────────────────────────────────────────────────────────────────────────────┘
        ▲ ATEM UDP / OBS WS / vMix TCP / TSL           ▲ HTTP :8080 + WS + WebRTC (UDP)
    switchers                                       phones / tablets
```

**Design rules**

- **The domain is plain values.** `Station`, `Source`, `TallyState`, `Message` and `TalkSession` are plain C++ structs with no I/O, so they're trivial to unit-test.
- **One writer per piece of state.** Each service owns its state and publishes immutable snapshots plus change signals. The UI and the gateway only read snapshots.
- **Threads have a job:**
  - GUI thread: QML only.
  - Core thread: services and gateway, on a Qt event loop.
  - One thread per source adapter, so a hung switcher can't stall others.
  - One real-time audio thread: no locks, no allocation, lock-free SPSC queue into the encoder.
- **Adapters sit behind an interface** and are statically registered factories. A `QPluginLoader` ABI can come later for community adapters.
- **The UI never touches the network.** If the main window is closed, the core keeps serving tally from the tray or menu-bar icon.

### 2.2 Domain model (the key change)

Separate **who operates** from **what the switcher calls it**:

```
Source        { id, type: atem|obs|vmix|tsl|sim, params, status, inputs[] }
Input         { sourceId, key, longName, shortName }            // discovered
Station       { id(uuid), number(1..99), name,
                showOnTally, commsEnabled,
                bindings: [ { sourceId, inputKey, bus? } ] }
Client        { clientId (persisted token), stationNumber?, audioReady, lastSeen, rtt, ip }
Message       { id, from: admin|station, targets, text, createdAt, acks{} }
TalkSession   { targets: all | [stationNumber…], startedAt }
```

- A station's tally is the **highest priority across its bindings**: `program > preview > off`. It is `unknown` if every bound source is disconnected.
- `Station.number` is the stable integer that **v1 clients see as `input`**. That keeps the existing web remote working unchanged.
- First launch **migrates** the old `config.json`. The ATEM IP becomes one Source, each camera becomes a Station bound to `(atem, input)`, and `enabled`/`operated` map to `showOnTally`/`commsEnabled`.

---

## 3. Switcher support

### 3.1 Adapter interface

```cpp
class ISourceAdapter : public QObject {
  Q_OBJECT
public:
  virtual SourceCaps caps() const = 0;          // hasPreview, hasMEs, namesInputs, …
  virtual void connectTo(const SourceParams&) = 0;
  virtual void disconnectFrom() = 0;
signals:
  void statusChanged(SourceStatus, QString detail);
  void inputsChanged(QList<Input>);
  void tallyChanged(TallySnapshot);             // full snapshot, never deltas
};
```

Every adapter must:

- reconnect with **exponential backoff and jitter**;
- emit full snapshots, which makes them idempotent and lets them recover from missed events;
- report `unknown` when it loses its connection;
- pass a shared **adapter conformance test suite**.

### 3.2 Adapter roadmap

| Priority | Target | Protocol | Notes |
|---|---|---|---|
| P0 | **Blackmagic ATEM** | UDP 9910 | Native C++ implementation (see 3.3). |
| P0 | **Simulator** | in-process | Scriptable fake switcher for tests, demos and UI work without hardware. |
| P1 | **OBS Studio** | obs-websocket v5 (built into OBS 28+) | Program/preview scene (studio mode). Stations bind to a *source* (recursive scene/group visibility) or to a *scene*. Supports SHA-256 auth. |
| P1 | **vMix** | TCP API :8099, `SUBSCRIBE TALLY` + `XML` | Simple and reliable. Input names come from the XML. |
| P1 | **TSL UMD v3.1 / v5.0 listener** (UDP/TCP) | Industry standard | **Highest-leverage single adapter.** Ross, Grass Valley, Sony, Panasonic, Roland, FOR-A, many routers and Companion can all *send* TSL. |

**Status (Phase 3):** ATEM, Simulator, OBS, vMix and the TSL listener are implemented. Each is registered in `src/core/sources/sourcetypes.cpp` with a settings schema, from which the admin builds its "Add switcher" form, so a new adapter needs no UI code. All of them pass the conformance suite in `tests/unit/tst_adapters.cpp` against in-process simulators (`tests/support/`). The TSL, vMix and ATEM parsers are fuzzed with libFuzzer in CI. Still to do: testing against real OBS, vMix and TSL senders.
| P2 | Roland V-series LAN, TriCaster, Panasonic AV-HLC/UHS | Vendor APIs | Add only where documented. Verify each against real hardware. |
| P2 | Generic HTTP/OSC tally input | REST/OSC | Lets Bitfocus Companion, scripts or Stream Deck drive tally. |
| P3 | TSL **output** / GPIO devices | TSL, serial/USB | AdvenTally becomes a tally *router* for hardware lamps. |

### 3.3 ATEM in C++ (the biggest porting risk)

`atem-connection` (MIT) has no C++ equivalent. AdvenTally needs only a small part of the protocol:

- Handshake, ACK/resend and keep-alive state machine (~1 s heartbeat; reconnect after a 2–3 s timeout).
- Parse `_ver`, `_pin`, `_top`, `InPr` (input names), `PrgI`/`PrvI`, `TrPs`/`TrSS`, `KeOn`/`KeBS`, `DskS`/`DskP`, `SSrc`/`SSBP`, and **`TlIn`/`TlSr`** (the switcher's own computed tally).
- **Strategy:** use `TlSr` as the authoritative tally for the main program output. It is exactly what the ATEM drives to its own tally outputs. For a non-default M/E, port `listVisibleInputs` (keyers, DSKs, SuperSource, nested M/E, in-transition) and test it against fixtures taken from atem-connection's MIT test data.
- Record real packet captures from your ATEM, store them as test fixtures, and **fuzz** the parser (libFuzzer) because it reads untrusted network bytes.

---

## 4. Web remote: same page, additive protocol

### 4.1 Freeze v1 as a contract

The current messages become a documented, **contract-tested** API:

- **Server → client:** `status`, `tally`, `chat`
- **Client → server:** `sendChat`, `ackMessage`

`tally.js` ignores unknown message types, so new types are safe to add.

**Phase 0 deliverable:** a contract test suite (Node + Playwright) that runs against the **current** `server.js` and passes. The same suite must then pass against the C++ core. That is the objective proof that the web remote still works.

**Removed from the gateway:** `connectAtem`, `disconnectAtem`, `saveCameras`, `setMe` and `clearChat`. These are now native-UI commands only. The web remote never sends them.

### 4.2 v2 additions (opt-in by the client sending `hello`)

```jsonc
{ "v":2, "type":"hello", "clientId":"…", "caps":["heartbeat","presence","audio"], "stationNumber":3 }
{ "v":2, "type":"hb", "t":… }                                   // server → client, every 1 s
{ "v":2, "type":"station", "stationNumber":3|null }             // client: which view is selected
{ "v":2, "type":"audio.ready", "ready":true }                   // client: audio unlocked & playing
{ "v":2, "type":"talk.state", "active":true, "toMe":true }      // server: admin talking to you
{ "v":2, "type":"rtc.offer"|"rtc.answer"|"rtc.ice", … }         // WebRTC signaling
```

### 4.3 Web-remote additions

These go in new files (`heartbeat.js`, `audio.js`), so `tally.js` gets only a few hook lines:

1. **Heartbeat watchdog.** If no `hb` arrives for 3 s, show "NO SIGNAL" and grey out tally. This fixes the stale-red safety bug.
2. **`unknown` tally state.** Show a striped grey "NO TALLY" when the switcher is disconnected.
3. **Audio receive:**
   - A speaker toggle in the top bar ("Tap to enable audio"); one tap is required by browser autoplay rules.
   - A volume control.
   - When the admin talks to this device, a "🔊 Controller" banner with a pulsing border that never hides tally colour, plus an optional short chime.
4. **Persistent `clientId`** in `localStorage`, so the admin sees *which device* is on which station, and whether its audio is enabled.

The URL and port stay the same (`http://<ip>:8080/`), and the WebSocket stays on `location.host` at `/`. **No HTTPS required.**

---

## 5. One-way audio: admin → remotes

### 5.1 Why this is now simple

- **Only the admin has a microphone, captured natively.** Browsers need HTTPS only for *microphone* access. **Receiving** WebRTC audio works on plain-HTTP pages. This must still be confirmed on real iOS and Android devices in Phase 0.
- **One talker** means no mixing, no echo cancellation and no server-side decoding.

### 5.2 Pipeline

```
admin mic ─► miniaudio capture (RT thread, 48 kHz mono)
         ─► high-pass + limiter (+ optional noise gate)
         ─► Opus encode ONCE (20 ms frames, 32 kbps, FEC on)
         ─► fan-out: for each peer whose station ∈ current targets
                 └─► per-peer RTP packetizer (own SSRC/seq/timestamp) ─► SRTP ─► phone
phone:  recvonly RTCPeerConnection ─► <audio autoplay playsinline> (browser jitter buffer + PLC)
```

- **WebRTC library:** **libdatachannel** (C++17, MPL-2.0, GPL-compatible). It provides ICE, DTLS-SRTP and the RTP/Opus packetizer.
- **Persistent peer connections.** Each remote with audio enabled keeps one receive-only peer connection open while it's connected, so pressing PTT has **zero setup delay**. Silence costs almost nothing.
- **Single UDP port.** All WebRTC traffic is multiplexed on one UDP port (libdatachannel's ICE UDP mux), defaulting to **UDP 8080** next to TCP 8080. That gives one easy firewall rule per OS.
- **LAN only:** host candidates only, no STUN/TURN. Browsers hide their own addresses behind mDNS names (`*.local`), and that is fine: the core advertises its real LAN IPs and learns each phone's address from incoming packets.
- **Latency target:** under 150 ms mouth-to-ear, measured in CI with a loopback test.

**Plan B, if a browser refuses receive-only WebRTC over HTTP** (decided by the Phase 0 spike):

- Send 16 kHz PCM over the existing WebSocket and schedule `AudioBufferSourceNode`s.
- AudioContext works without HTTPS; AudioWorklet and WebCodecs don't.
- Costs about 256 kbps per listener. Latency is higher (~200 ms) but fine for one-way cueing.

### 5.3 Admin push-to-talk behavior

- **Targets mirror text messaging:** **All**, **one station** or **any multi-select group**. Every device assigned to a targeted station hears it. Devices on "All cameras" view hear only *All* talks.
- **Hold to talk, tap to latch.** Hold = momentary; a quick tap latches on until tapped again.
- **Controls:**
  - Per-station talk buttons on the Live screen.
  - A master "Talk to selected" button.
  - Hotkeys: `` ` `` + digits picks a target (existing behavior), then a PTT key.
  - USB foot pedals appear as keyboards, so they work.
- **Who will hear this.** While talking, the UI lists the targeted stations and flags any with **no audio-ready device**, e.g. "Camera 3: no listener". This is driven by presence and `audio.ready`.
- **Feedback:**
  - Input level meter and talk-active light in the admin UI.
  - The admin can pick the input device and set input gain.
  - Optional local sidetone.
- **Later (2.x):** recorded voice clips in the chat log that can be replayed and acknowledged like text.

---

## 6. Native admin UI

**Stack:** Qt 6 (6.8 LTS or newer), QtQuick + QtQuick.Controls, C++20 ViewModels, and `qt_add_qml_module` with compiled QML.

**Screens:**

1. **Live.**
   - One tile per station showing tally colour, connected devices (presence dots, 🔊 if audio-ready), unacked message count, and a **hold-to-talk** button.
   - A checkbox on each tile for group talk or text.
   - The primary screen during a show.
2. **Comms.** Text chat (parity with today, plus multi-select targets), ack tracking, and talk history.
3. **Sources.** Add, edit and remove switchers of any type. Each shows status, latency and last error.
4. **Stations.** Name, number and colour; bindings to one or more `(source, input)`; tally and comms flags.
5. **Devices.**
   - Every connected remote, with station, IP, RTT and audio state.
   - Assign a station remotely, or disconnect a device.
   - **QR codes for the tally URL** (replaces the old admin QR).
6. **Settings.** Audio input device and gain, PTT hotkeys, ports, theme, logs and **export diagnostics bundle**.

**Desktop behavior:**

- Single instance (`QLocalServer`).
- Tray or menu-bar icon (closing the window keeps serving; quit is explicit).
- Remembers window state.
- Light and dark themes.
- Full keyboard control.

---

## 7. Cross-platform plan (Windows / macOS / Linux)

### 7.1 Supported platforms

| | Minimum | Why this baseline helps |
|---|---|---|
| **Windows** | Windows 11 (x64) | Windows 10 is out of support. Win 11 always has WebView-free modern WASAPI, the current MSVC runtime and current firewall APIs. |
| **macOS** | macOS 14 Sonoma (Apple Silicon + Intel, universal binary) | Current Xcode/AppleClang with full C++20 support; matches the newest Qt LTS support matrix; one Gatekeeper behavior to document (7.2). |
| **Linux** | The two newest Ubuntu LTS releases and the two newest Fedora releases (x64), looked up automatically by CI | GCC 13+ and full C++20 support; PipeWire everywhere. One package per release, built on that release, so each links against the libraries it actually ships. |
| **Web remote** | iOS/iPadOS 17+ Safari, current Android Chrome, current desktop Chrome/Firefox/Safari/Edge | Mature receive-only WebRTC and Wake Lock support. |

**What this buys in development:**

- **C++20 without workarounds:** `std::format`, `std::span`, concepts, `std::jthread` and ranges on all three compilers.
- **One Qt LTS (the newest at project start, 6.8 or later)** with no fallbacks for older OS versions.
- **One audio-backend path per OS:** WASAPI, CoreAudio, PipeWire (with Pulse as the compatibility layer).
- **Fewer permission edge cases** on macOS and Windows.

| Concern | Windows | macOS | Linux |
|---|---|---|---|
| **Toolchain** | MSVC 2022 (17.10+) | AppleClang (Xcode 16+) | GCC 13+ or Clang 18+ |
| **Architectures** | x64 (arm64 later) | Universal (arm64 + x86_64) | x64; arm64 best-effort |
| **Qt** | install-qt-action / aqtinstall, newest Qt 6 LTS | same | same |
| **Other deps** | vcpkg manifest: libdatachannel, opus, OpenSSL 3, Catch2 (miniaudio vendored) | same | same |
| **Audio backend (miniaudio)** | WASAPI | CoreAudio | PipeWire/PulseAudio, ALSA fallback |
| **Mic permission** | Privacy setting (show guidance on failure) | `NSMicrophoneUsageDescription` + TCC prompt | none / portal under Flatpak |
| **Network permission** | **Firewall rule for TCP 8080 + UDP 8080, added by the installer** | `NSLocalNetworkUsageDescription` (Local Network prompt) | Document `ufw`/`firewalld` commands |
| **Global PTT hotkey** | `RegisterHotKey` | Carbon `RegisterEventHotKey` (no Accessibility permission needed) | X11: `XGrabKey`. **Wayland:** XDG GlobalShortcuts portal where the desktop supports it; otherwise in-app hotkeys only (documented limitation). |
| **Tray icon** | QSystemTrayIcon | menu-bar extra | QSystemTrayIcon (GNOME needs the AppIndicator extension; document it) |
| **Config/data paths** | `QStandardPaths::AppConfigLocation` everywhere | same | same |
| **Package** | `windeployqt` → MSI/NSIS installer. Optionally signed via SignPath's free open-source program; otherwise users click *More info → Run anyway* in SmartScreen. | `macdeployqt` → **ad-hoc signed, not notarized** `.dmg` (see 7.2) | `.deb` (Ubuntu LTS) and `.rpm` (Fedora), Qt bundled in `/opt/adventally`, dependencies on system libraries generated from the binaries (decision: no AppImage) |

**Rule:** no `#ifdef` outside a small `platform/` folder (hotkeys, firewall helper, permissions). Everything else is portable Qt/C++.

### 7.2 Unsigned macOS distribution

- **Signing is still required, but it can be free.** Apple Silicon refuses to run unsigned arm64 code at all. CI therefore signs every build with a **free, self-created code-signing certificate**, stored as a CI secret. This needs no Apple account.
- **Why a stable certificate and not ad-hoc signing:** with ad-hoc signing (`codesign -s -`), each update looks like a new app to macOS. It would forget the **microphone** and **Local Network** permissions after every update. A stable self-signed certificate keeps the same identity across versions, so permissions persist.
  - **Verify in Phase 0:** that the permissions survive an update.
- **Opening the app the first time:** the app is not notarized, so on macOS 14 and 15 the first launch is blocked.
  - The user opens *System Settings → Privacy & Security*, clicks **Open Anyway**, and confirms.
  - The Control-click → Open shortcut no longer works on macOS 15.
  - The README and the `.dmg` background include screenshots of these steps.
- **Alternative for power users:** `xattr -dr com.apple.quarantine /Applications/AdvenTally.app`, documented in the README.
- **Also offer a Homebrew cask (optional).** It handles the quarantine step and makes updates easy.

---

## 8. Robustness and engineering practices

**Failing safe**

- Tally states are `program | preview | off | unknown`. Never show `off` when the truth is "don't know".
- WebSocket ping frames detect dead clients server-side. The app-level `hb` lets clients detect a dead server.
- `SourceManager` supervises adapters. A hang or crash in one adapter restarts only that adapter.

**Persistence**

- Config is JSON with `schemaVersion` and migrations, written atomically (`QSaveFile`), with backups of the last N versions.
- Chat and acks are saved to `chat.json` (atomic, debounced) next to the config, so they survive a restart. Chat is capped at 100 messages, so a database is not needed.

**Security**

- The gateway has no admin surface.
- Size and rate limits on every inbound message.
- Strict schema validation; malformed input is dropped and logged, never crashes the app.

**Observability**

- Structured, categorized logging (Qt logging categories → rotating files).
- In-app health panel.
- Diagnostics bundle export.

**Code quality**

- C++20, `-Wall -Wextra -Werror` (or `/W4 /WX`), clang-format, clang-tidy.
- ASan/UBSan and TSan builds on Linux CI.

**Testing pyramid**

- *Unit* (Catch2 or Qt Test): domain, TallyEngine, migrations, protocol codecs, talk-target resolution.
- *Adapter conformance:* every adapter is run against recorded fixtures plus a mock server (ATEM UDP simulator, fake obs-websocket, fake vMix TCP, TSL sender).
- *Contract:* the v1/v2 WebSocket suite from Phase 0.
- *E2E:* Playwright (Chromium + WebKit) drives the real web remote against the core with the simulator source. Covers tally flips, chat, acks, reconnect, heartbeat loss and audio receive.
- *Audio:* loopback latency/quality test; packet-loss and jitter injection (`tc netem` on Linux CI).
- *Fuzzing:* ATEM, TSL and WS parsers.
- *Soak:* 24 h run with 30 simulated clients and a source that toggles constantly. Assert no memory growth and no missed tally edges.

**CI**

- GitHub Actions matrix: `windows-latest`, `macos-latest` (universal) and `ubuntu-latest`.
- Every pull request builds, runs the tests and produces installable artifacts for all three OSes.

---

## 9. Proposed repository layout

```
adventally/
├─ CMakeLists.txt · vcpkg.json · cmake/ · LICENSE (GPL-3.0-or-later)
├─ src/
│  ├─ core/        domain/ tally/ comms/ talk/ persistence/ net/ rtc/ api/
│  ├─ adapters/    atem/ obs/ vmix/ tsl/ sim/
│  ├─ platform/    hotkeys/ permissions/ firewall/   (only place for #ifdef)
│  └─ app/         main.cpp  viewmodels/  qml/  resources/
├─ web/            ← today's index.html, tally.js, style.css, icons moved verbatim
│                    + heartbeat.js, audio.js   (admin.html/admin.js deleted)
├─ tests/          unit/ adapters/ contract/ e2e/ audio/ fuzz/ fixtures/
├─ tools/          atem-sim/  pcap-to-fixture/  loadgen/
├─ packaging/      windows/ macos/ linux/ (release lookup, build dependencies, desktop entry)
├─ legacy/         v1 Node/Electron app (reference until removal)
└─ docs/           architecture.md  protocol-v1.md  protocol-v2.md  operator-guide.md
```

---

## 10. Phased delivery

Week ranges are rough estimates for one experienced developer. Each phase ends in something that can ship or be demonstrated.

| Phase | Scope | Exit criteria | Est. |
|---|---|---|---|
| **0. Foundations** | Put the project under git and tag v1.0.0. Document v1 protocol. Write the contract suite against the **current** `server.js`. CMake/vcpkg skeleton with a "hello QML" app built by CI on all 3 OSes. **Spikes:** (a) receive-only WebRTC audio over **plain HTTP** on a real iPhone, iPad and Android phone; (b) a minimal C++ ATEM handshake; (c) a self-signed macOS build that keeps its mic and Local Network permissions after an update. | Contract suite is green on v1. Installable hello-world builds exist for all 3 OSes. All spikes have a yes/no answer (if (a) is no, use Plan B in 5.2). | 2–3 wk |
| **1. Core** | Domain, ConfigStore + migration, TallyEngine, MessageService, gateway (Qt HTTP Server + WS v1/v2), heartbeat, ATEM and Simulator adapters, web remote heartbeat and `unknown` state. Uses a temporary debug window as the UI. | **The unchanged web remote passes the contract and E2E suites** against the C++ core on all 3 OSes. | 6–8 wk |
| **2. Native admin** | QML app at parity with today's admin (sources, stations, comms, devices/QR, hotkeys), tray, presence, installers with firewall and permission handling. | Ran a real show on 2.0 alongside v1 as a fallback. | 5–7 wk |
| **3. Multi-source** ✅ code | Adapter framework hardening; OBS, vMix and TSL adapters; multiple bindings per station; Sources UI. | Each adapter passes conformance and has been tested on real software or hardware. *(Conformance: done. Real software/hardware: pending.)* | 4–6 wk |
| **4. Admin → remote audio** ✅ code | miniaudio capture, Opus, libdatachannel fan-out, signaling, web `audio.js`, Live-screen PTT, targeting, "no listener" warnings, global hotkeys per OS. | Under 150 ms measured latency. 20 devices for 2 h on show Wi-Fi with no dropouts. Verified on iOS Safari, Android Chrome and desktop browsers. *(Desktop Chromium and WebKit: done, in E2E. Phones, latency and the Wi-Fi run: pending.)* | 4–6 wk |
| **5. Hardening and 2.0 release** | Soak and fault-injection runs, fuzzing, diagnostics bundle, signed installers for all 3 OSes, operator guide, retire `legacy/`. | 24 h soak is clean. Release candidate used on two real productions. | 3–4 wk |

**Total: roughly 6–8 months for one person.** Phases 3 and 4 are independent once Phase 1's interfaces are stable, so a second contributor could take one of them.

---

## 11. Top risks

| Risk | Impact | Mitigation |
|---|---|---|
| A browser won't receive WebRTC audio on a plain-HTTP page, or iOS autoplay/lock-screen behavior | No audio on some phones | **Phase 0 spike on real devices**; Plan B (PCM over WebSocket); one-tap audio unlock; document "keep screen on" (wake lock already used). |
| ATEM protocol edge cases across models and firmware | Wrong tally on some switchers | Use `TlSr` where possible; packet-capture fixtures from several models; keep v1 as a fallback until proven. |
| Linux Wayland global hotkeys | PTT only while the app has focus | XDG GlobalShortcuts portal where available; documented limitation; foot pedal still works while focused. |
| Unsigned macOS builds | Gatekeeper blocks the first launch. Permissions could reset on update. | A stable self-signed certificate keeps permissions across updates. Step-by-step "Open Anyway" guide with screenshots. Optional Homebrew cask. |
| Unsigned Windows builds | SmartScreen warning on first run | Apply to SignPath's free open-source program; document *More info → Run anyway* until then. |
| Venue Wi-Fi quality | Audio dropouts, tally lag | Opus FEC + browser jitter buffer; per-device RTT shown in Devices; guide recommending 5 GHz and a dedicated SSID. |
| Scope creep (vendor list, voice clips, hardware outputs) | Release slips | P0/P1/P2 tiers. 2.0 = ATEM + OBS + vMix + TSL + one-way audio; the rest goes in 2.x. |

---

## 12. Open questions

None right now. All earlier questions are settled in the decisions log at the top.
