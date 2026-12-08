// Contract-test harness: starts a server implementation, connects web-remote
// clients, and drives "admin" actions in an implementation-specific way.
//
// Targets (env ADVENTALLY_TARGET):
//   legacy (default)  node legacy/server.js — admin actions over WebSocket,
//                     exactly as the v1 browser admin sent them.
//   core              the C++ core, binary from env ADVENTALLY_CORE_BIN.
//                     Started as:  <bin> --test-mode --port <p> --config <file>
//                     Admin actions are JSON lines on its stdin (see
//                     docs/testing.md, "Test-control interface").
//
// Requires Node >= 22 (global WebSocket and fetch).

import { spawn } from 'node:child_process'
import fs from 'node:fs'
import net from 'node:net'
import os from 'node:os'
import path from 'node:path'
import { fileURLToPath } from 'node:url'
import { AtemSimulator } from '../../tools/atem-sim/atem-sim.mjs'

const here = path.dirname(fileURLToPath(import.meta.url))
export const repoRoot = path.resolve(here, '..', '..')
export const TARGET = process.env.ADVENTALLY_TARGET || 'legacy'
export const isLegacy = TARGET === 'legacy'

/** Mixer inputs the simulator exposes. Input 5 is NOT in the saved config. */
export const SIM_INPUTS = [
  { id: 1, longName: 'Computer', shortName: 'COMP' },
  { id: 2, longName: 'Camera 1', shortName: 'CAM1' },
  { id: 3, longName: 'Camera 2', shortName: 'CAM2' },
  { id: 4, longName: 'Camera 3', shortName: 'CAM3' },
  { id: 5, longName: 'Spare', shortName: 'SPR' }
]

/**
 * Saved camera config used by every test:
 *   1 Computer  shown on tally, not operated (no chat)
 *   2 Camera 1  shown, operated
 *   3 Camera 2  shown, operated
 *   4 Camera 3  hidden from tally, operated
 */
export const FIXTURE_CAMERAS = [
  { input: 1, name: 'Computer', enabled: true, operated: false },
  { input: 2, name: 'Camera 1', enabled: true, operated: true },
  { input: 3, name: 'Camera 2', enabled: true, operated: true },
  { input: 4, name: 'Camera 3', enabled: false, operated: true }
]

export const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))

async function freePort () {
  return new Promise((resolve, reject) => {
    const srv = net.createServer()
    srv.once('error', reject)
    srv.listen(0, '127.0.0.1', () => {
      const { port } = srv.address()
      srv.close(() => resolve(port))
    })
  })
}

async function waitForHttp (url, child, timeoutMs = 15000) {
  const deadline = Date.now() + timeoutMs
  while (Date.now() < deadline) {
    if (child.exitCode !== null) throw new Error(`server exited early with code ${child.exitCode}`)
    try {
      const res = await fetch(url)
      if (res.ok) return
    } catch { /* not up yet */ }
    await sleep(100)
  }
  throw new Error(`server did not answer ${url} within ${timeoutMs} ms`)
}

/**
 * Start a server (and optionally the ATEM simulator).
 * @param {{ withMixer?: boolean }} [opts]
 */
export async function startTarget ({ withMixer = false } = {}) {
  let sim = null
  if (withMixer) {
    sim = new AtemSimulator({ inputs: SIM_INPUTS, productName: 'ATEM Contract Sim' })
    await sim.start({ host: '127.0.0.1', port: 9910 })
    sim.setProgram(2)
    sim.setPreview(3)
  }

  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'adventally-contract-'))
  const configPath = path.join(tmp, 'config.json')
  fs.writeFileSync(configPath, JSON.stringify({
    atemIp: withMixer ? '127.0.0.1' : '',
    meIndex: 0,
    cameras: FIXTURE_CAMERAS
  }, null, 2))

  const port = await freePort()
  let child
  if (isLegacy) {
    child = spawn(process.execPath, [path.join(repoRoot, 'legacy', 'server.js'), '--port', String(port)], {
      cwd: path.join(repoRoot, 'legacy'),
      env: { ...process.env, ADVENTALLY_CONFIG: configPath, HOST: '127.0.0.1' },
      stdio: ['ignore', 'pipe', 'pipe']
    })
  } else if (TARGET === 'core') {
    const bin = process.env.ADVENTALLY_CORE_BIN
    if (!bin) throw new Error('ADVENTALLY_TARGET=core requires ADVENTALLY_CORE_BIN')
    child = spawn(bin, ['--test-mode', '--port', String(port), '--config', configPath], {
      stdio: ['pipe', 'pipe', 'pipe']
    })
  } else {
    throw new Error(`unknown ADVENTALLY_TARGET "${TARGET}"`)
  }

  let output = ''
  child.stdout.on('data', (d) => { output += d })
  child.stderr.on('data', (d) => { output += d })

  const httpUrl = `http://127.0.0.1:${port}`
  const wsUrl = `ws://127.0.0.1:${port}/`
  try {
    await waitForHttp(httpUrl + '/', child)
  } catch (err) {
    child.kill()
    await sim?.stop()
    err.message += `\n--- server output ---\n${output}`
    throw err
  }

  const clients = []
  const target = {
    httpUrl,
    wsUrl,
    sim,
    configPath,
    get output () { return output },
    /** Server process id (E2E freezes it with SIGSTOP). */
    get pid () { return child.pid },

    /** Open a web-remote-style client (records every message it receives). */
    async client () {
      const c = await Client.open(wsUrl)
      clients.push(c)
      return c
    },

    admin: null,

    async stop () {
      for (const c of clients) c.close()
      await target.admin?.close()
      await new Promise((resolve) => {
        if (child.exitCode !== null) return resolve()
        child.once('exit', resolve)
        child.kill('SIGTERM')
        setTimeout(() => { child.kill('SIGKILL'); resolve() }, 3000).unref()
      })
      await sim?.stop()
      fs.rmSync(tmp, { recursive: true, force: true })
    }
  }

  target.admin = isLegacy ? await LegacyAdmin.open(wsUrl) : new CoreAdmin(child)
  return target
}

/* ------------------------------------------------------------------------ *
 * Admin drivers — the only implementation-specific part of the suite.
 * ------------------------------------------------------------------------ */

/** v1: the browser admin's WebSocket messages. */
class LegacyAdmin {
  static async open (wsUrl) {
    const a = new LegacyAdmin()
    a.ws = await Client.open(wsUrl)
    return a
  }

  /** @param {'all'|number} target */
  sendChat (target, text) {
    this.ws.send({ type: 'sendChat', from: 'controller', camera: target === 'all' ? 'all' : String(target), text })
  }

  clearChat () { this.ws.send({ type: 'clearChat' }) }

  /** @param {Array<{input:number, enabled:boolean, operated:boolean}>} cameras */
  setCameras (cameras) { this.ws.send({ type: 'saveCameras', cameras }) }

  disconnectMixer () { this.ws.send({ type: 'disconnectAtem' }) }

  async close () { this.ws.close() }
}

/** v2: JSON lines on the core's stdin (test-mode only). */
class CoreAdmin {
  constructor (child) { this.child = child }
  _cmd (obj) { this.child.stdin.write(JSON.stringify(obj) + '\n') }
  sendChat (target, text) { this._cmd({ cmd: 'sendChat', targets: target === 'all' ? 'all' : [Number(target)], text }) }
  clearChat () { this._cmd({ cmd: 'clearChat' }) }
  setCameras (cameras) {
    this._cmd({
      cmd: 'setStations',
      stations: cameras.map((c) => ({ number: c.input, showOnTally: c.enabled, commsEnabled: c.operated }))
    })
  }

  disconnectMixer () { this._cmd({ cmd: 'disconnectSources' }) }
  /** v2 remotes, by clientId. @param {number|null} station */
  assignStation (clientId, station) { this._cmd({ cmd: 'assignStation', clientId, station }) }
  kick (clientId) { this._cmd({ cmd: 'kick', clientId }) }
  /** Push-to-talk with a test tone; targets: station numbers, or omitted for everyone. */
  talk (on, targets) { this._cmd({ cmd: 'talk', on, targets }) }
  async close () { try { this.child.stdin.end() } catch { /* ignore */ } }
}

/* ------------------------------------------------------------------------ *
 * WebSocket client that records everything it receives.
 * ------------------------------------------------------------------------ */

export class Client {
  static open (url) {
    return new Promise((resolve, reject) => {
      const c = new Client()
      c.messages = []
      c.raw = []
      c._waiters = new Set()
      c.ws = new WebSocket(url)
      // Never hang the suite on a connection that neither opens nor fails.
      const timer = setTimeout(() => {
        try { c.ws.close() } catch { /* ignore */ }
        reject(new Error(`WebSocket to ${url} did not open within 5 s`))
      }, 5000)
      c.ws.onopen = () => { clearTimeout(timer); resolve(c) }
      c.ws.onerror = (e) => { clearTimeout(timer); reject(new Error(`WebSocket error: ${e.message || 'connect failed'}`)) }
      c.ws.onclose = () => { c.closed = true; c._notify() }
      c.ws.onmessage = (ev) => {
        c.raw.push(ev.data)
        let msg
        try { msg = JSON.parse(ev.data) } catch { return }
        c.messages.push(msg)
        c._notify()
      }
    })
  }

  _notify () { for (const w of this._waiters) w() }

  send (obj) { this.ws.send(typeof obj === 'string' ? obj : JSON.stringify(obj)) }

  close () { try { this.ws.close() } catch { /* ignore */ } }

  /** Index to pass as `since` to only consider later messages. */
  mark () { return this.messages.length }

  /** Most recent message of a type, or undefined. */
  latest (type) {
    for (let i = this.messages.length - 1; i >= 0; i--) if (this.messages[i].type === type) return this.messages[i]
    return undefined
  }

  /**
   * Resolve with the first message (at index >= since) of `type` matching `pred`.
   * @returns {Promise<any>}
   */
  waitFor (type, pred = () => true, { since = 0, timeout = 4000 } = {}) {
    return new Promise((resolve, reject) => {
      const check = () => {
        for (let i = since; i < this.messages.length; i++) {
          const m = this.messages[i]
          if (m.type === type && pred(m)) {
            cleanup()
            resolve(m)
            return true
          }
        }
        if (this.closed) {
          cleanup()
          reject(new Error(`socket closed while waiting for "${type}"`))
          return true
        }
        return false
      }
      const timer = setTimeout(() => {
        cleanup()
        const seen = this.messages.slice(since).map((m) => m.type).join(', ') || 'nothing'
        reject(new Error(`timed out after ${timeout} ms waiting for "${type}" (saw: ${seen}); last ${type}: ${JSON.stringify(this.latest(type))}`))
      }, timeout)
      const cleanup = () => { clearTimeout(timer); this._waiters.delete(check) }
      if (!check()) this._waiters.add(check)
    })
  }
}

/* ------------------------------------------------------------------------ *
 * Small helpers for assertions.
 * ------------------------------------------------------------------------ */

export function tallyStates (msg) {
  return Object.fromEntries(msg.cameras.map((c) => [c.input, c.state]))
}

/** The last chat array the client knows about (from `chat` or `status`). */
export function currentChat (client) {
  for (let i = client.messages.length - 1; i >= 0; i--) {
    const m = client.messages[i]
    if (m.type === 'chat' || (m.type === 'status' && Array.isArray(m.chat))) return m.chat
  }
  return []
}

/**
 * Wait for a `chat` broadcast whose list satisfies `pred`.
 * Use with a probe message to prove that something was NOT accepted:
 * the server handles one socket's messages in order, so once the probe
 * shows up, any earlier (rejected) message would already have appeared.
 */
export function waitForChat (client, pred, opts) {
  return client.waitFor('chat', (m) => pred(m.chat), opts)
}
