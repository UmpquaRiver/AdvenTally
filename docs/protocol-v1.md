# AdvenTally WebSocket protocol, v1

This is the protocol between the server and the **web remote** (`index.html` + `tally.js`) as shipped in v1.0.0. AdvenTally 2.0 must keep it working unchanged. `tests/contract/` enforces it, and the C++ core must pass that suite.

## Transport

- **Same host and port as the web page.** HTTP and WebSocket share one port, 8080 by default. The remote connects to `ws://<location.host>/`, or to `wss://` when the page itself was served over HTTPS.
- **One JSON object per text frame**, always with a `type` field.
- **Reconnects:** the remote reconnects 1.5 s after the socket closes. Every new connection gets a full state snapshot (see "Connect sequence").
- **Bad input:** the server ignores malformed JSON, unknown `type`s and invalid fields without closing the socket. The remote likewise ignores unknown `type`s, so new server → client message types can be added safely.

## Static files served

| Path | Content |
|---|---|
| `/` | `index.html`, the tally remote |
| `/tally.js`, `/style.css`, `/site.webmanifest` | remote assets |
| `/icons/*` | favicons, touch icons, PWA icons |
| anything else | `404` |

`/admin`, `/admin.js` and `/lib/qrcode.min.js` belong to the v1 browser admin. **2.0 removes them.**

## Connect sequence

When a client connects, the server immediately sends:

1. `status`
2. `tally`

## Server → client

### `tally`

Sent on connect, and whenever any visible camera's state or the transition flag changes. Duplicates are suppressed.

```jsonc
{
  "type": "tally",
  "transition": false,             // true while the M/E is mid-transition
  "cameras": [                     // only cameras with enabled (showOnTally) = true
    { "input": 2, "name": "Camera 1", "state": "program", "operated": true }
  ]
}
```

- **`state`** is one of `"program"` (red, LIVE), `"preview"` (green, STANDBY) or `"off"`.
- **`unknown` (2.0 only):** 2.0 may also send `"unknown"` when no mixer is connected. The v1 remote renders an unrecognized state as dark with the label OFF, so `"unknown"` is safe to send.
- **During a transition** the incoming source already counts as `program`. A camera goes red when the transition *starts*.
- **When the mixer connection is lost,** no camera may stay `program` or `preview`.

### `status`

Sent on connect, and whenever configuration or connection state changes.

```jsonc
{
  "type": "status",
  "cameras": [ { "input": 2, "name": "Camera 1", "enabled": true, "operated": true } ],
  "chat": [ /* full chat history, see "Chat entry" */ ],

  // v1 admin-only fields. The remote does not read them; 2.0 may omit them.
  "atemStatus": "connected", "atemError": "", "atemModel": "ATEM Mini",
  "atemIp": "10.0.0.5", "meIndex": 0, "inputs": [], "lanIps": [], "port": 8080
}
```

The remote uses only `cameras` (all configured cameras, including hidden ones) and `chat`.

- **`enabled`:** the camera is shown on tally displays. 2.0 calls this `Station.showOnTally`.
- **`operated`:** the camera can send, receive and acknowledge messages. 2.0 calls this `Station.commsEnabled`.
- **`input`:** the camera's identity. In v1 it is the mixer input number. **In 2.0 it is `Station.number`.**

### `chat`

Sent whenever the chat list changes: a new message, an acknowledgement, or a clear.

```jsonc
{ "type": "chat", "chat": [ /* full list, oldest first, capped at 100 */ ] }
```

### Chat entry

```jsonc
{
  "id": 7,                 // integer, unique for the server's lifetime
  "text": "pan left",      // trimmed, 1–200 characters
  "from": "controller",    // "controller" (admin) | "operator"
  "camera": 3,             // controller messages: target input number, or "all"; operator messages: null
  "operatorCamera": null,  // operator messages: sender's input number; controller messages: null
  "createdAt": 1764600000000, // epoch milliseconds
  "ackedBy": [3]           // input numbers that acknowledged (controller messages only)
}
```

The remote treats a controller message as stale after 60 s.

## Client → server (web remote)

### `sendChat` (operator)

```jsonc
{ "type": "sendChat", "from": "operator", "operatorCamera": 2, "text": "need a battery" }
```

The server accepts the message only if:

- `operatorCamera` is a camera with `operated = true` (a hidden camera can still be operated), and
- `text` is non-empty after trimming.

The text is truncated to 200 characters.

### `ackMessage`

```jsonc
{ "type": "ackMessage", "id": 7, "operatorCamera": 3 }
```

The server accepts the acknowledgement only if:

- the message exists and is from the controller;
- `operatorCamera` is operated;
- the message targets that camera or `"all"`; and
- that camera has not already acknowledged it.

## Client → server (v1 admin only: removed from the web socket in 2.0)

v1 accepted these from **any** client, so any phone on the network could reconfigure the show. In 2.0 they exist only as native-app commands, and the WebSocket gateway ignores them (see `tests/contract/security.test.mjs`).

| Message | Purpose |
|---|---|
| `{ "type":"connectAtem", "ip":"…" }` | connect to the mixer |
| `{ "type":"disconnectAtem" }` | disconnect from the mixer |
| `{ "type":"setMe", "meIndex":0 }` | choose the M/E bus |
| `{ "type":"saveCameras", "cameras":[{ "input", "enabled", "operated" }] }` | set camera flags |
| `{ "type":"sendChat", "from":"controller", "camera":"all"\|"3", "text":"…" }` | send an admin message |
| `{ "type":"clearChat" }` | clear chat history |

## Planned v2 additions

v2 is negotiated by the client sending `hello`, and is fully additive. See `docs/overhaul-plan.md` §4.2 for the planned messages:

- `hello`
- `hb` (heartbeat)
- `station`
- `audio.ready`
- `talk.state`
- `rtc.offer`, `rtc.answer`, `rtc.ice`
