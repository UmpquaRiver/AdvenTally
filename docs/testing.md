# Testing

## Contract tests (web-remote protocol)

`tests/contract/` checks everything the web remote depends on (`docs/protocol-v1.md`). It runs against any server implementation and needs Node 22 or newer. It has no npm dependencies.

```bash
# v1 Node server (needs `npm install` in legacy/ once)
cd tests/contract && npm test

# C++ core
ADVENTALLY_TARGET=core ADVENTALLY_CORE_BIN=/path/to/adventally npm test
```

Tests run one at a time. The tally tests start the ATEM simulator on `127.0.0.1:9910`, the port that v1 always uses for the ATEM.

### Test-control interface (C++ core)

The suite needs a way to perform admin actions on the server under test:

- **legacy target:** the harness sends the old browser-admin WebSocket messages.
- **core target:** the browser admin no longer exists, so the core has a **test mode** instead:

```
adventally --test-mode --port <port> --config <config.json>
```

In test mode the core:

- serves HTTP and WebSocket on `127.0.0.1:<port>`;
- loads the v1-format `config.json` at `<config>`, using the normal v1 → v2 migration path;
- connects to the ATEM at `atemIp`, if one is set;
- shows no UI;
- reads **one JSON command per line on stdin**:

| Command | Effect |
|---|---|
| `{"cmd":"sendChat","targets":"all"\|[3],"text":"…"}` | admin text message |
| `{"cmd":"clearChat"}` | clear chat |
| `{"cmd":"setStations","stations":[{"number":2,"showOnTally":true,"commsEnabled":true}]}` | set station flags |
| `{"cmd":"disconnectSources"}` | disconnect all mixers |
| `{"cmd":"assignStation","clientId":"…","station":3\|null}` | ask a v2 remote to show a station (`null`: all cameras) |
| `{"cmd":"kick","clientId":"…"}` | disconnect a remote (a v2 remote waits for a tap before reconnecting) |

When stdin closes, the core exits cleanly.

### Running the app by hand

```bash
# Desktop app (core on its own thread, admin UI)
./build/debug/src/app/AdvenTally --config /tmp/adv/config.json --port 18080

# Screenshot one screen, e.g. for a bug report or a UI review
QT_QPA_PLATFORM=offscreen ./build/debug/src/app/AdvenTally --config /tmp/adv/config.json \
  --smoke-test --smoke-delay 1500 --page stations --theme dark --screenshot stations.png

# Core only, no UI (prints the remote URLs)
./build/debug/src/app/AdvenTally --headless --config /tmp/adv/config.json
```

`--config` keeps your real settings untouched. Without it the app uses the per-user config directory and, on first run, imports the v1 (Electron) `config.json` if one exists. A v1 file is migrated on load and kept as `config.v1.json`.

## QML tests (the admin UI)

`tests/qml/` drives the real admin screens with Qt Quick Test. Each `tst_*.qml` file gets a fresh running core with a simulated switcher (`testCore`, `testDesktop`), so the tests cover the whole path: QML → `CoreHost` → core thread → snapshot → models → QML. They run offscreen as part of `ctest`.

```bash
ctest --preset debug -R tst_qml --output-on-failure
./build/debug/tests/qml/tst_qml -platform offscreen Stations::test_addEditDelete   # one test
```

Rows returned by `RowModel.at()` and `get()` are copies. Poll them with `tryVerify(() => …)`, not `tryCompare(row, …)`.

## E2E tests (the web remote in real browsers)

`tests/e2e/` uses Playwright to load the real web remote from the C++ core (in `--test-mode`, with the ATEM simulator) and check what an operator sees and does:

- tally colours through cuts and transitions;
- acknowledging an admin message;
- sending a message from the chat sheet;
- the admin assigning a station, and disconnecting the remote until it is tapped;
- **NO TALLY** when the switcher is lost;
- **NO SIGNAL** when the server freezes (the server is frozen with `SIGSTOP`, so this test is skipped on Windows).

```bash
cd tests/e2e && npm ci && npx playwright install chromium
ADVENTALLY_CORE_BIN=$PWD/../../build/debug/src/app/AdvenTally npx playwright test
E2E_BROWSERS=chromium,webkit ...   # CI runs both on Linux
```

## ATEM simulator

`tools/atem-sim/atem-sim.mjs` is an ATEM switcher simulated over UDP. It has no dependencies. You can use it as a library (see the header comment in the file) or interactively:

```bash
node tools/atem-sim/atem-sim.mjs --port 9910 --inputs 6
# then type: p 2 (program) · v 3 (preview) · c (cut) · t (transition) · r 2 Jib (rename) · q
```

Point AdvenTally at the simulator machine's IP to run the full tally flow without hardware.

## C++ unit and integration tests

```bash
ctest --preset debug                      # all
ctest --preset debug -L integration       # only tests that need Node (ATEM simulator)
```

`tst_atemconnection` runs the C++ ATEM client against `tools/atem-sim` over UDP on `127.0.0.1:19910`. It is skipped at configure time if `node` is not installed.

`tst_sourcemanager` runs adapters on real threads, including one that hangs, to check the watchdog. `tst_gateway` runs a real HTTP/WebSocket server on a free local port.

`tst_adapters` is the **adapter conformance suite**. Every source type (simulator, vMix, OBS, TSL 3.1 and 5.0 over UDP and TCP) goes through the same story against an in-process simulator from `tests/support/`: connect, report named inputs, send full tally snapshots, change, lose the connection (report *connecting*), recover, and stay silent after stop. Type-specific cases follow it: vMix inputs being reordered and renamed, OBS nested scenes, groups, transitions and passwords, TSL broadcasts, screens and lamp mapping. A new adapter must be added to the suite with a `Harness` of its own.

`tst_protocols` covers the byte-level TSL, vMix and OBS code: round trips, input split at every byte, DLE/STX stuffing, malformed packets and size limits.

## Fuzzing

`tests/fuzz/` has a target for each parser that reads bytes from the network: TSL (3.1, 5.0, both TCP framings), vMix (the stream splitter and the XML parser) and ATEM (headers, commands, state). In an ordinary build each target links a small driver that replays `tests/fuzz/corpus/<target>/` plus a few thousand random and mutated inputs, and runs as a test. With Clang it is a real libFuzzer binary:

```bash
cmake -B build/fuzz -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DADVENTALLY_FUZZ=ON \
      -DADVENTALLY_BUILD_TESTS=OFF -DCMAKE_PREFIX_PATH=~/Qt/6.8.3/gcc_64
cmake --build build/fuzz --target fuzz_tsl
build/fuzz/tests/fuzz/fuzz_tsl /tmp/tsl-corpus tests/fuzz/corpus/tsl -max_total_time=300
```

CI fuzzes each target for a minute on every push and keeps any crashing input as an artifact. To keep a crash as a regression test, add the input to the target's corpus folder.

## vMix, OBS and TSL simulators

`tools/source-sim` uses the same simulators as the tests. Program and preview step through the cameras every few seconds:

```bash
build/debug/tools/source-sim/source-sim vmix [--port 8099] [--cameras 4] [--interval 3]
build/debug/tools/source-sim/source-sim obs [--port 4455] [--password secret]
build/debug/tools/source-sim/source-sim tsl --target 127.0.0.1:8900 [--tcp] [--v31]
```

## Real-device spikes (Phase 0)

See `spikes/README.md` for:

- (a) WebRTC audio on phones over HTTP;
- (b) the C++ ATEM client against real switchers (`atem-probe`);
- (c) macOS permissions across updates.
