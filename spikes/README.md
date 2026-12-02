# Phase 0 spikes: real-device checks

The plan's one-way audio design (`docs/overhaul-plan.md` §5) depends on **phones playing WebRTC audio on a plain-HTTP page**, with no HTTPS and no certificates. Desktop Chromium already passes. Phones must be tested by hand.

## Spike (a): audio on phones over HTTP

### Already verified (desktop Chromium, headless, 2026-12-01)

The receiver was loaded from `http://<LAN-IP>:8099/recv`, a real insecure origin: `isSecureContext = false` and no `getUserMedia`.

| Check | Result |
|---|---|
| `RTCPeerConnection` available on HTTP | ✅ |
| ICE connected using only host candidates (no STUN) | ✅ `host/udp → 10.0.5.105` |
| Packets during a 3 s talk | 216 received, 0 lost |
| Jitter / jitter-buffer delay | 3 ms / 30 ms |
| Audio played without a second tap | ✅ |

### Run it on phones (about 10 minutes)

The test pages are in `spikes/webrtc-recv-http/`.

On the computer:

```bash
node spikes/webrtc-recv-http/server.mjs        # no npm install needed (Node 18+)
```

1. **Start the sender.** On the computer, open **http://localhost:8099/send** and click **Test tone**. (Microphone also works; the page is on localhost, so the browser allows it.)
2. **Open the receiver on each phone** (same Wi-Fi), using the `http://<LAN-IP>:8099/recv` address the server printed. Tap **Tap to enable audio**.
3. **Talk.** On the computer, hold **Hold to talk** (or the space bar). Each phone should beep once per second.
4. **Try the real-world cases:**
   - lock the screen and unlock it;
   - switch to another app and back;
   - plug in or remove headphones;
   - connect a Bluetooth headset;
   - flip iPhone's silent switch.
5. **Send the result.** On each phone, add notes and tap **Send result**. Results print in the server terminal and are saved to `spikes/webrtc-recv-http/results.jsonl`.

### Devices to cover

| Device | Browser | Result | Notes |
|---|---|---|---|
| iPhone (iOS 17+) | Safari | | |
| iPad (iPadOS 17+) | Safari | | |
| Android phone | Chrome | | |
| Any | Firefox (optional) | | |

### What counts as a pass

A device passes if all of these hold:

- ICE reaches `connected`;
- the beeps are audible;
- at most **one** tap was needed;
- the jitter-buffer delay stays under about 100 ms.

Audio stopping while the screen is locked is **expected and accepted** (decision 6 in the plan).

**If iOS fails,** fall back to Plan B (§5.2 of the plan): PCM audio over the existing WebSocket.

### How the spike mirrors production

- **The computer's browser stands in for the C++ core.** It is the offerer with a send-only Opus track, one peer connection per phone, no STUN/TURN, and push-to-talk done by enabling and disabling the track.
- **mDNS names are replaced with the real LAN IP.** Desktop browsers hide their IP behind a `*.local` mDNS name, so the spike server swaps it for the computer's real LAN IP, which is what the core will advertise.
- **Not covered here:** whether **libdatachannel** works with Safari. That is checked at the start of Phase 4.

## Spike (b): C++ ATEM client against real switchers

**Built:** the C++ client is in `src/core/adapters/atem/`.

**Already verified (2026-12-01):**

- Unit tests (`tst_atemprotocol`) cover packet framing and every decoded command, including malformed input.
- The integration test (`tst_atemconnection`) runs against `tools/atem-sim` and covers:
  - handshake and initial state;
  - cut, transition and rename;
  - leaving *Connected* within 5 s when the switcher vanishes;
  - automatic reconnection.

**Still to do:** confirm it with real hardware. With a debug build:

```bash
./build/debug/tools/atem-probe/atem-probe 10.1.10.12 --seconds 60
```

While it runs, cut, auto-transition and rename an input on the switcher. Every change should print within a frame or two. Then unplug the switcher's network cable for about 10 s and reconnect it: the probe should print `Connecting`, then `Connected` again.

Please record:

- the model;
- the firmware/protocol version the probe prints;
- whether `switcher tally` matches what the switcher's own tally outputs show.

| Model | Firmware | Connects | Tally correct | Recovers after unplug |
|---|---|---|---|---|
| | | | | |

## Spike (c): macOS keeps permissions across updates

This uses unsigned-by-Apple builds signed with a free self-made certificate (plan §7.2). It needs a Mac and two CI builds.

### One-time setup: create a self-signed signing certificate

1. On the Mac, open **Keychain Access → Certificate Assistant → Create a Certificate…**.
   - Name: `AdvenTally Self-Signed`
   - Identity Type: *Self Signed Root*
   - Certificate Type: **Code Signing**
2. Export it, with its private key, as a `.p12` file with a password.
3. In the GitHub repository settings, add three secrets:
   - `MACOS_CERT_P12`: the `.p12` file encoded with `base64 -i cert.p12`
   - `MACOS_CERT_PASSWORD`: the export password
   - `MACOS_SIGN_IDENTITY`: `AdvenTally Self-Signed`

CI then signs the DMG with this certificate. Without the secrets, CI falls back to ad-hoc signing.

### Test

The **Check permissions** button this test used was removed from Settings once the spike was done; to repeat it, build an older commit (before the Settings clean-up on the `ui-overhaul` branch).

1. Install the DMG from CI build **N**. Open it via *System Settings → Privacy & Security → Open Anyway*.
2. Click **Check permissions** and allow both the **Microphone** and **Local Network** prompts.
3. Install the DMG from a later build **N+1** (any newer commit), replacing the app.
4. Open the app and click **Check permissions** again.
   - **Pass:** both show *granted/allowed* and **no prompts appear**.
   - **Fail:** macOS asks again, meaning the identity changed. Report the result; the fix is to keep the same certificate across releases.
5. **Control experiment (optional):** repeat with two ad-hoc-signed builds (no secrets set). macOS is expected to ask again.
