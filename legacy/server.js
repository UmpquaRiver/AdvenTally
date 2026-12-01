import path from 'node:path'
import fs from 'node:fs'
import http from 'node:http'
import os from 'node:os'
import { fileURLToPath } from 'node:url'
import express from 'express'
import { WebSocketServer } from 'ws'
import { Atem, Enums, listVisibleInputs } from 'atem-connection'
import { ThreadedClassManager, RegisterExitHandlers } from 'threadedclass'

// atem-connection runs its socket in a threadedclass worker. Default AUTO mode
// skips exit-handler registration (and logs a warning) when the process has no
// exit/uncaughtException/unhandledRejection listeners yet. Opt in so workers
// are cleaned up on SIGINT/SIGTERM/etc.
ThreadedClassManager.handleExit = RegisterExitHandlers.YES

const __dirname = path.dirname(fileURLToPath(import.meta.url))

function parsePort () {
  // CLI --port / -p works the same on Windows, macOS, and Linux (unlike PORT=).
  const args = process.argv.slice(2)
  for (let i = 0; i < args.length; i++) {
    const a = args[i]
    if (a === '--port' || a === '-p') {
      const n = Number(args[i + 1])
      if (Number.isFinite(n) && n > 0 && n < 65536) return n
    }
    const m = /^--port=(\d+)$/.exec(a)
    if (m) {
      const n = Number(m[1])
      if (Number.isFinite(n) && n > 0 && n < 65536) return n
    }
  }
  const fromEnv = Number(process.env.PORT)
  if (Number.isFinite(fromEnv) && fromEnv > 0 && fromEnv < 65536) return fromEnv
  return 8080
}

// Bind all interfaces so phones/tablets on the LAN can reach the server.
// (Omitting host can be IPv6-only on some Windows/macOS setups.)
let HOST = process.env.HOST || '0.0.0.0'
let PORT = parsePort()
// ADVENTALLY_CONFIG lets the contract tests point at a throwaway config file.
let CONFIG_PATH = process.env.ADVENTALLY_CONFIG || path.join(__dirname, 'config.json')

/** Allow Electron (or tests) to store config outside a read-only .app bundle. */
export function setConfigPath (configPath) {
  CONFIG_PATH = configPath
}

function lanIPv4Addresses () {
  const out = []
  const ifaces = os.networkInterfaces()
  for (const name of Object.keys(ifaces)) {
    for (const iface of ifaces[name] || []) {
      if (iface.family !== 'IPv4' && iface.family !== 4) continue
      if (iface.internal) continue
      out.push(iface.address)
    }
  }
  return out
}

/* ------------------------------------------------------------------ *
 * Persistent configuration
 * ------------------------------------------------------------------ */
let config = {
  atemIp: '',
  meIndex: 0,
  // cameras: { input, name, enabled (tally), operated (messaging) }
  cameras: []
}

function isCameraOperated (c) {
  // Missing operated (older configs) inherits the tally enabled flag.
  if (c.operated === undefined) return c.enabled !== false
  return c.operated !== false
}

function normalizeCameras (list) {
  return (list || []).map((c) => ({
    input: Number(c.input),
    name: c.name || `Camera ${c.input}`,
    enabled: c.enabled !== false,
    operated: isCameraOperated(c)
  }))
}

function loadConfig () {
  try {
    if (fs.existsSync(CONFIG_PATH)) {
      config = { ...config, ...JSON.parse(fs.readFileSync(CONFIG_PATH, 'utf8')) }
      config.cameras = normalizeCameras(config.cameras)
    }
  } catch (err) {
    console.error('Could not read config.json:', err.message)
  }
}

function saveConfig () {
  try {
    config.cameras = normalizeCameras(config.cameras)
    fs.writeFileSync(CONFIG_PATH, JSON.stringify(config, null, 2))
  } catch (err) {
    console.error('Could not write config.json:', err.message)
  }
}

loadConfig()

/* ------------------------------------------------------------------ *
 * Runtime state
 * ------------------------------------------------------------------ */
let atem = null
let atemStatus = 'disconnected' // disconnected | connecting | connected
let atemError = ''
let atemModel = ''
let discoveredInputs = [] // { input, longName, shortName }
// Group chat: append-only list (capped). Controller lines may require ack.
// { id, text, from, camera, operatorCamera, createdAt, ackedBy }
let chat = []
let nextChatId = 1
const CHAT_MAX = 100

/* ------------------------------------------------------------------ *
 * HTTP + WebSocket servers
 * ------------------------------------------------------------------ */
const app = express()
app.use(express.static(path.join(__dirname, 'public')))
app.get('/admin', (_req, res) => {
  res.sendFile(path.join(__dirname, 'public', 'admin.html'))
})

const server = http.createServer(app)
const wss = new WebSocketServer({ server })

function broadcast (obj) {
  const data = JSON.stringify(obj)
  for (const client of wss.clients) {
    if (client.readyState === 1) client.send(data)
  }
}

/* ------------------------------------------------------------------ *
 * Tally computation
 * ------------------------------------------------------------------ */
function computeTally () {
  let programInputs = new Set()
  let previewInputs = new Set()
  let inTransition = false

  if (atem && atemStatus === 'connected' && atem.state?.video?.mixEffects) {
    const me = config.meIndex
    try {
      // listVisibleInputs emulates the ATEM's own multiviewer tally: it
      // accounts for upstream keyers, downstream keyers, SuperSources,
      // nested M/Es and - crucially - transitions. During a transition the
      // incoming source already counts as "program", so a camera goes red
      // the instant the transition begins, not when it finishes.
      programInputs = new Set(listVisibleInputs('program', atem.state, me))
      previewInputs = new Set(listVisibleInputs('preview', atem.state, me))
      const meState = atem.state.video.mixEffects[me]
      inTransition = !!meState?.transitionPosition?.inTransition
    } catch (err) {
      // If the helper can't run (state not yet hydrated, or M/E out of
      // range) fall back to a plain program/preview comparison.
      const meState = atem.state.video.mixEffects[me] || atem.state.video.mixEffects[0]
      if (meState) {
        if (meState.programInput != null) programInputs.add(meState.programInput)
        if (meState.previewInput != null) previewInputs.add(meState.previewInput)
        inTransition = !!meState.transitionPosition?.inTransition
      }
    }
  }

  const cameras = config.cameras
    .filter((c) => c.enabled !== false)
    .map((c) => {
      let state = 'off'
      if (programInputs.has(c.input)) state = 'program'
      else if (previewInputs.has(c.input)) state = 'preview'
      return { input: c.input, name: c.name, state, operated: isCameraOperated(c) }
    })

  return { cameras, transition: inTransition }
}

const tallyMessage = () => {
  const { cameras, transition } = computeTally()
  return { type: 'tally', cameras, transition }
}

const statusMessage = () => ({
  type: 'status',
  atemStatus,
  atemError,
  atemModel,
  atemIp: config.atemIp,
  meIndex: config.meIndex,
  cameras: config.cameras,
  inputs: discoveredInputs,
  chat,
  lanIps: lanIPv4Addresses(),
  port: PORT
})

// Tally is recomputed on every ATEM state change, which during a transition
// fires many times a second as the handle position moves. Only push to
// clients when the resulting red/green/transition state actually changes.
let lastTallyJSON = ''
function broadcastTally (force = false) {
  const payload = tallyMessage()
  const json = JSON.stringify(payload)
  if (!force && json === lastTallyJSON) return
  lastTallyJSON = json
  broadcast(payload)
}
const broadcastStatus = () => broadcast(statusMessage())

/* ------------------------------------------------------------------ *
 * ATEM connection management
 * ------------------------------------------------------------------ */
function refreshInputs () {
  if (!atem?.state?.inputs) return
  const inputs = atem.state.inputs
  const list = []

  for (const key of Object.keys(inputs)) {
    const inp = inputs[key]
    const id = Number(key)
    if (!inp || Number.isNaN(id)) continue

    // Physical camera inputs live in the 1..40 source-id range. We also
    // keep anything the mixer flags as an external port.
    const isExternal = Enums?.InternalPortType
      ? inp.internalPortType === Enums.InternalPortType.External
      : false
    if (isExternal || (id >= 1 && id <= 40)) {
      list.push({
        input: id,
        longName: inp.longName || `Input ${id}`,
        shortName: inp.shortName || String(id)
      })
    }
  }

  list.sort((a, b) => a.input - b.input)
  discoveredInputs = list

  if (!list.length) return

  const nameOf = (i) => i.longName || `Input ${i.input}`

  // First-time setup: seed the camera list from the mixer's inputs.
  if (config.cameras.length === 0) {
    config.cameras = list.map((i) => ({
      input: i.input,
      name: nameOf(i),
      enabled: true,
      operated: true
    }))
    saveConfig()
    return
  }

  // Mirror the mixer: drop ghosts, add new inputs (disabled), always take
  // names from the ATEM. Preserve the user's Tally / Operated flags.
  const prevByInput = new Map(config.cameras.map((c) => [c.input, c]))
  const next = list.map((i) => {
    const prev = prevByInput.get(i.input)
    return {
      input: i.input,
      name: nameOf(i),
      enabled: prev ? prev.enabled !== false : false,
      operated: prev ? isCameraOperated(prev) : false
    }
  })

  const changed = next.length !== config.cameras.length ||
    next.some((c, idx) => {
      const prev = config.cameras[idx]
      return !prev ||
        prev.input !== c.input ||
        prev.name !== c.name ||
        (prev.enabled !== false) !== (c.enabled !== false) ||
        isCameraOperated(prev) !== (c.operated !== false)
    })

  if (changed) {
    config.cameras = next
    saveConfig()
    broadcastStatus()
    broadcastTally(true)
  }
}

function disconnectAtem () {
  if (atem) {
    try { atem.disconnect() } catch { /* ignore */ }
    try { atem.removeAllListeners() } catch { /* ignore */ }
    atem = null
  }
}

function connectAtem (ip) {
  disconnectAtem()
  config.atemIp = ip
  saveConfig()

  if (!ip) {
    atemStatus = 'disconnected'
    atemError = ''
    broadcastStatus()
    broadcastTally(true)
    return
  }

  atemStatus = 'connecting'
  atemError = ''
  atemModel = ''
  broadcastStatus()

  atem = new Atem()

  atem.on('connected', () => {
    atemStatus = 'connected'
    atemError = ''
    atemModel = atem.state?.info?.productIdentifier || ''
    refreshInputs()
    broadcastStatus()
    broadcastTally(true)
    console.log(`Connected to ATEM at ${ip} (${atemModel || 'unknown model'})`)
  })

  atem.on('disconnected', () => {
    atemStatus = 'connecting' // library auto-retries; reflect that
    broadcastStatus()
    broadcastTally(true)
  })

  atem.on('error', (err) => {
    atemError = String(err?.message || err)
    console.error('ATEM error:', atemError)
    broadcastStatus()
  })

  atem.on('stateChanged', () => {
    // Inputs can be renamed live; keep our list fresh and cheap.
    refreshInputs()
    broadcastTally()
  })

  try {
    atem.connect(ip)
  } catch (err) {
    atemStatus = 'disconnected'
    atemError = String(err?.message || err)
    broadcastStatus()
  }
}

/* ------------------------------------------------------------------ *
 * Client messages
 * ------------------------------------------------------------------ */
function operatedCameraInputs () {
  return config.cameras
    .filter((c) => isCameraOperated(c))
    .map((c) => Number(c.input))
}

function normalizeTarget (camera) {
  if (camera === 'all' || camera == null || camera === '') return 'all'
  const n = Number(camera)
  return Number.isFinite(n) ? n : 'all'
}

function appendChat (entry) {
  chat.push(entry)
  if (chat.length > CHAT_MAX) chat = chat.slice(-CHAT_MAX)
  broadcastChat()
}

function broadcastChat () {
  broadcast({ type: 'chat', chat })
}

function handleClientMessage (msg) {
  switch (msg?.type) {
    case 'connectAtem':
      connectAtem(String(msg.ip || '').trim())
      break

    case 'disconnectAtem':
      disconnectAtem()
      atemStatus = 'disconnected'
      atemError = ''
      broadcastStatus()
      broadcastTally(true)
      break

    case 'saveCameras':
      if (Array.isArray(msg.cameras)) {
        const nameByInput = new Map(
          discoveredInputs.map((i) => [i.input, i.longName || `Input ${i.input}`])
        )
        const prevName = new Map(config.cameras.map((c) => [c.input, c.name]))
        config.cameras = msg.cameras.map((c) => {
          const input = Number(c.input)
          return {
            input,
            name: nameByInput.get(input) || prevName.get(input) || `Camera ${input}`,
            enabled: c.enabled !== false,
            operated: c.operated !== false
          }
        })
        saveConfig()
        broadcastStatus()
        broadcastTally(true)
      }
      break

    case 'setMe':
      config.meIndex = Math.max(0, Number(msg.meIndex) || 0)
      saveConfig()
      broadcastStatus()
      broadcastTally(true)
      break

    case 'sendChat': {
      const text = String(msg.text || '').slice(0, 200).trim()
      if (!text) break
      const from = msg.from === 'operator' ? 'operator' : 'controller'
      if (from === 'controller') {
        appendChat({
          id: nextChatId++,
          text,
          from: 'controller',
          camera: normalizeTarget(msg.camera),
          operatorCamera: null,
          createdAt: Date.now(),
          ackedBy: []
        })
      } else {
        const opCam = Number(msg.operatorCamera)
        if (!Number.isFinite(opCam)) break
        // Only actively operated cameras may send.
        if (!operatedCameraInputs().includes(opCam)) break
        appendChat({
          id: nextChatId++,
          text,
          from: 'operator',
          camera: null,
          operatorCamera: opCam,
          createdAt: Date.now(),
          ackedBy: []
        })
      }
      break
    }

    case 'ackMessage': {
      const id = Number(msg.id)
      const opCam = Number(msg.operatorCamera)
      if (!Number.isFinite(id) || !Number.isFinite(opCam)) break
      const m = chat.find((c) => c.id === id)
      if (!m || m.from !== 'controller') break
      // Only actively operated cameras may ack.
      if (!operatedCameraInputs().includes(opCam)) break
      // Only the targeted camera (or any operated cam for "all") may ack.
      if (m.camera !== 'all' && Number(m.camera) !== opCam) break
      if (m.ackedBy.includes(opCam)) break
      m.ackedBy.push(opCam)
      broadcastChat()
      break
    }

    case 'clearChat':
      chat = []
      broadcastChat()
      break

    default:
      break
  }
}

wss.on('connection', (ws) => {
  ws.send(JSON.stringify(statusMessage()))
  ws.send(JSON.stringify(tallyMessage()))
  ws.on('message', (raw) => {
    let msg
    try { msg = JSON.parse(raw) } catch { return }
    handleClientMessage(msg)
  })
})

/* ------------------------------------------------------------------ *
 * Go
 * ------------------------------------------------------------------ */
function printStartupBanner () {
  const lan = lanIPv4Addresses()
  console.log(`AdvenTally server running on ${HOST}:${PORT}`)
  console.log(`  On this machine:`)
  console.log(`    Tally display : http://localhost:${PORT}/`)
  console.log(`    Admin panel   : http://localhost:${PORT}/admin`)
  if (lan.length) {
    console.log(`  On phones/tablets (same Wi-Fi/LAN):`)
    for (const ip of lan) {
      console.log(`    Tally display : http://${ip}:${PORT}/`)
      console.log(`    Admin panel   : http://${ip}:${PORT}/admin`)
    }
  } else {
    console.log(`  (No LAN IPv4 address detected — check Wi-Fi/Ethernet.)`)
  }
  if (process.platform === 'win32') {
    console.log(`  Tip: allow Node.js through Windows Firewall if phones cannot connect.`)
  }
}

let listening = false

/**
 * Start the HTTP/WebSocket server. Safe to call once.
 * @param {{ host?: string, port?: number, quiet?: boolean }} [opts]
 * @returns {Promise<{ host: string, port: number }>}
 */
export function startServer (opts = {}) {
  if (opts.host) HOST = opts.host
  if (opts.port) PORT = Number(opts.port) || PORT

  if (listening) return Promise.resolve({ host: HOST, port: PORT })

  // Reload config in case setConfigPath() was called after module load.
  loadConfig()

  return new Promise((resolve, reject) => {
    const onError = (err) => {
      server.off('listening', onListening)
      reject(err)
    }
    const onListening = () => {
      server.off('error', onError)
      listening = true
      if (!opts.quiet) printStartupBanner()
      if (config.atemIp) connectAtem(config.atemIp)
      resolve({ host: HOST, port: PORT })
    }
    server.once('error', onError)
    server.once('listening', onListening)
    server.listen(PORT, HOST)
  })
}

/** Stop ATEM + HTTP server without exiting the process (Electron quit). */
export function stopServer () {
  try { disconnectAtem() } catch { /* ignore */ }
  try { wss.close() } catch { /* ignore */ }
  return new Promise((resolve) => {
    if (!listening) {
      resolve()
      return
    }
    server.close(() => {
      listening = false
      resolve()
    })
    setTimeout(() => {
      listening = false
      resolve()
    }, 1500).unref()
  })
}

function shutdown (signal) {
  console.log(`\nShutting down (${signal})…`)
  stopServer().then(() => process.exit(0))
}

const isDirectRun = process.argv[1] &&
  path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)

if (isDirectRun) {
  for (const sig of ['SIGINT', 'SIGTERM', 'SIGBREAK']) {
    try {
      process.on(sig, () => shutdown(sig))
    } catch {
      // SIGBREAK is Windows-only; ignore if unsupported.
    }
  }
  startServer().catch((err) => {
    console.error('Failed to start server:', err.message || err)
    process.exit(1)
  })
}
