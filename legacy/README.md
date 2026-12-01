# AdvenTally

A cross-platform **tally light system for Blackmagic ATEM** switchers.

Run the server on any machine on your network (Windows, macOS, or Linux). Point
it at your ATEM in the admin panel, then open the tally display on any
smartphone or tablet's web browser. Each camera shows **red = live** /
**green = preview/standby**, and you can push messages like
_"Camera 1, turn left"_ straight to an operator's screen.

```
┌────────────┐     network      ┌──────────────┐   Wi-Fi   ┌─────────────┐
│ ATEM mixer │ ───────────────► │  AdvenTally  │ ────────► │ phones/     │
│            │   ATEM protocol  │   server     │ WebSocket │ tablets     │
└────────────┘                  └──────────────┘           └─────────────┘
```

## Requirements

- [Node.js](https://nodejs.org/) **18 or newer** (LTS recommended)
- The server machine and all tally devices on the **same LAN** as the ATEM

Native ATEM helpers ship prebuilt binaries for Windows, macOS, and Linux
(x64/arm64 and more) — no C++ toolchain is required for a normal install.

## macOS app (Applications folder)

Build on a Mac to produce **AdvenTally.app** (with the iOS icon) that you can
drag into `/Applications`.

```bash
cd source
npm install
npm run icon:mac    # refreshes build/icon.png from icons/ios-icon.png
npm run dist:mac    # writes dist/AdvenTally.app and a .dmg
```

- **App:** `dist/mac/AdvenTally.app` (or `dist/mac-arm64` / `dist/mac-x64`)
- **Installer:** `dist/AdvenTally-1.0.0-*.dmg` — open it and drag to Applications
- **Icon:** `npm run icon:mac` builds a full-bleed 1024×1024 PNG from
  `icons/ios-icon.png`. Do not letterbox with transparency — macOS shows that
  as a white margin around the icon.

Unsigned local builds: first launch may need **Right-click → Open** (Gatekeeper).
Settings are stored in `~/Library/Application Support/AdvenTally/` (not inside
the `.app`), so the app stays writable when installed under Applications.

Dev run without packaging:

```bash
npm run electron
```

## Install & run (Node / any OS)

### Windows

1. Install Node.js LTS from https://nodejs.org/ (include “Add to PATH”).
2. Open the `source` folder in File Explorer.
3. Double-click **`start.bat`**  
   (or in Command Prompt / PowerShell: `npm install` then `npm start`).

### macOS / Linux

```bash
cd source
chmod +x start.sh   # once
./start.sh
```

Or manually:

```bash
cd source
npm install
npm start
```

### Custom port

Works the same on every OS (preferred over `PORT=…`, which differs by shell):

```bash
npm start -- --port 9000
# or
node server.js --port 9000
```

Optional: bind address via `HOST` (default `0.0.0.0` = all interfaces).

### URLs

On startup the server prints localhost **and** LAN addresses. Typical links:

- **Admin panel:**  `http://localhost:8080/admin`
- **Tally display:** `http://localhost:8080/`
- **Phones/tablets:** `http://<server-lan-ip>:8080/` (printed at startup)

## Using it

1. **Connect to the mixer.** In the admin panel, enter the ATEM's IP address
   (the same one you'd use in ATEM Software Control) and click **Connect**.
   The status pill turns green when connected.
2. **Configure cameras.** Inputs are auto-discovered from the mixer. Tick the
   ones you want shown, rename them for operators, and click **Save Cameras**.
3. **Open tally displays.** On each device, pick a camera from the dropdown for
   a fullscreen red/green view (great mounted on a camera), or choose
   **All cameras** for a grid.
4. **Send messages.** Choose a target (a specific camera or all), type a note,
   and click **Send**. It stays on the operator's screen until you **Clear** it.

## Platform notes

- **Windows Firewall:** the first time phones cannot connect, allow **Node.js**
  (or TCP port 8080) on private networks when Windows prompts you — or add an
  inbound rule for the port you chose.
- **macOS:** if Local Network permission is requested for Terminal/Node, allow it
  so devices on Wi‑Fi can reach the server.
- **Linux:** ensure the port is open in your firewall (`firewalld`/`ufw`) if
  enabled; no special Node privileges are required for ports ≥ 1024.
- Paths and config use Node’s portable APIs; settings live in `config.json`
  next to `server.js` on every OS.

## Notes

- Tally follows **M/E 1** by default; change the Mix Effect bus in the admin
  panel for multi-M/E productions.
- The server stores its settings in `config.json` and reconnects to the last
  ATEM automatically on startup.
- The tally page requests a screen wake-lock where supported so devices don't
  sleep mid-shoot. For best results, also disable auto-lock on the device.
- This runs over plain HTTP on a trusted local network and has no login. Don't
  expose it directly to the public internet.
