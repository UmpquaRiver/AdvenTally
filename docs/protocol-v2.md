# AdvenTally WebSocket protocol, v2 additions

v2 is **additive**. Everything in [`protocol-v1.md`](protocol-v1.md) still applies, and a v1 remote never receives a v2 message. A client opts in by sending `hello`. The server then treats it as a v2 client for the rest of the connection.

Every v2 message carries `"v": 2`. The web remote implements the client side in `web/heartbeat.js`.

## Implemented (2.0 Phase 1)

### `hello` (client → server)

```jsonc
{ "v": 2, "type": "hello", "clientId": "3f9c…", "caps": ["heartbeat", "presence"], "stationNumber": 3 }
```

- **`clientId`:** a random id the remote keeps in `localStorage`, so the admin can recognise the same device after a reconnect. The server truncates it to 64 characters.
- **`stationNumber`:** the station the remote is showing, or `null` for the all-cameras grid.
- **`caps`:** informational for now.

The server replies with an immediate `hb`.

### `hb` (server → client, every 1 s)

```jsonc
{ "v": 2, "type": "hb", "t": 1764600000000 }
```

`t` is the server's clock, in epoch milliseconds.

**Remote behaviour:** once a server has sent at least one `hb`, the remote expects one at least every 3 s. If none arrives:

- the display is greyed out and shows **NO SIGNAL**;
- the socket is closed to force a reconnect, because a half-open Wi-Fi socket never fires `onclose` by itself.

Any message from the server clears NO SIGNAL. Status and tally arrive first after a reconnect, so the display is current again.

### `station` (client → server)

```jsonc
{ "v": 2, "type": "station", "stationNumber": 3 }   // or null
```

Sent when the operator changes the view. It is used for presence in the admin's device list.

### `audio.ready` (client → server)

```jsonc
{ "v": 2, "type": "audio.ready", "ready": true }
```

The remote has unlocked audio playback. The server already accepts it; Phase 4 uses it for the "no listener" warnings.

## Implemented (2.0 Phase 2)

### `station.assign` (server → client)

```jsonc
{ "v": 2, "type": "station.assign", "stationNumber": 3 }   // or null for all cameras
```

The admin points this remote at a station. The remote switches its view and saves the choice, as if the operator had picked it. It then confirms with a `station` message. If the station is not shown on tally, the remote falls back to all cameras.

### `kicked` (server → client)

```jsonc
{ "v": 2, "type": "kicked" }
```

Sent just before the admin closes this remote's connection. The remote does **not** reconnect by itself. It shows *Disconnected by the admin. Tap to reconnect.* and waits for a tap. A v1 remote gets no message and reconnects as usual.

### Round-trip time

The admin shows each remote's round-trip time. It is measured with the existing WebSocket ping frames, and the remote needs no extra messages.

## Also new in 2.0 (visible to v1 remotes)

- **The `unknown` tally state.** It is sent when the switcher behind a station is not connected. The new remote shows a striped **NO TALLY**. An old v1 remote shows it as OFF.
- **Liveness without `hb`.** The server sends WebSocket ping frames every 5 s and drops clients that have sent nothing, not even a pong, for 15 s.

## Limits

- A message larger than **16 KiB** closes the socket.
- A client may send about **20 messages/s**, with bursts up to 40. Extra messages are dropped.
- Malformed JSON, unknown types and invalid fields are ignored, and the socket stays open.
- Admin-only v1 messages are ignored.

## Implemented (2.0 Phase 4: push-to-talk)

One-way audio from the admin to the remotes, over WebRTC on the local network. The server is the offerer and sends; the remote only receives, so it needs no microphone and no HTTPS. The web remote implements the client in `web/audio.js`.

### `rtc.start` / `rtc.stop` (client → server)

```jsonc
{ "v": 2, "type": "rtc.start" }   // the operator turned audio on (after a tap)
{ "v": 2, "type": "rtc.stop" }    // and off again
```

`rtc.start` (re)creates this remote's audio connection: the server answers with `rtc.offer`. The connection stays open while the socket does, so talk starts without setup delay. A new socket is a new client: the remote sends `rtc.start` again after a reconnect.

### `rtc.offer` (server → client) and `rtc.answer` (client → server)

```jsonc
{ "v": 2, "type": "rtc.offer", "sdp": "v=0…" }    // one send-only Opus track
{ "v": 2, "type": "rtc.answer", "sdp": "v=0…" }
```

The offer already carries the server's candidates (host only, no STUN/TURN). All remotes share one UDP port, the same number as the web port.

### `rtc.ice` (client → server)

```jsonc
{ "v": 2, "type": "rtc.ice", "candidate": "candidate:…", "mid": "audio" }
```

Optional. Browsers usually offer `*.local` (mDNS) names, which the server cannot use; it learns the remote's address from the connectivity checks instead.

### `audio.ready` (client → server)

`true` once the connection is up and playing, `false` when it drops or audio is turned off. The admin counts these per station for the "no audio on" warning.

### `talk.state` (server → client)

```jsonc
{ "v": 2, "type": "talk.state", "active": true, "toMe": true }
```

Sent to every v2 remote when talk starts or stops, when its targets change, and when a remote changes station while talk is on. `toMe` is true when this remote hears it: talk to everyone, or to the station the remote shows. The remote shows *Controller talking* while `active && toMe` (with a hint to tap 🔈 Audio when audio is off).

**Audio:** Opus, 48 kHz mono, 20 ms frames, 32 kbit/s, in-band FEC. Encoded once; each remote's track has its own SSRC, sequence numbers and timestamps. Nothing is sent while nobody talks.
