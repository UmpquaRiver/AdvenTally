// Minimal Blackmagic ATEM switcher simulator (UDP, port 9910 by default).
//
// Implements just enough of the ATEM protocol for tally clients:
//   - session handshake, ack-request / ack-reply, keep-alive pings
//   - init dump: _ver, _pin, _top, InPr (per input), PrgI, PrvI, TrPs, TlSr, InCm
//   - live updates: program/preview changes, transitions, input renames
//
// Used by the contract tests (driving the v1 Node server through the real
// atem-connection library) and later by the C++ ATEM adapter tests, so both
// implementations are exercised against the same wire bytes.
//
// No dependencies; Node >= 18. Library usage:
//   import { AtemSimulator } from './atem-sim.mjs'
//   const sim = new AtemSimulator({ inputs: [{ id: 1, longName: 'Camera 1' }] })
//   await sim.start()          // binds 127.0.0.1:9910
//   sim.setProgram(1); sim.setPreview(2); sim.cut()
//   await sim.stop()
//
// CLI usage (interactive): node atem-sim.mjs [--host 0.0.0.0] [--port 9910] [--inputs 8]

import dgram from 'node:dgram'
import { EventEmitter } from 'node:events'
import { pathToFileURL } from 'node:url'

const FLAG = {
  AckRequest: 0x01,
  NewSessionId: 0x02,
  IsRetransmit: 0x04,
  RetransmitRequest: 0x08,
  AckReply: 0x10
}

const PROTOCOL_VERSION = 0x0002001e // V8_1_1 (2.30)
const MAX_PACKET_ID = 1 << 15
const MAX_PAYLOAD = 1300 // keep well under the 11-bit (2047 byte) packet length limit
const PING_INTERVAL_MS = 500
const CLIENT_TIMEOUT_MS = 5000

/** Encode one ATEM command: u16 length, u16 reserved, 4-char name, body. */
export function encodeCommand (name, body) {
  const buf = Buffer.alloc(8 + body.length)
  buf.writeUInt16BE(8 + body.length, 0)
  buf.write(name, 4, 4, 'ascii')
  body.copy(buf, 8)
  return buf
}

// Fixed-size, NUL-padded field. Like real switchers, a value that fills the
// whole field (e.g. a 4-character short name) has no terminator.
function fixedString (str, len) {
  const b = Buffer.alloc(len)
  b.write(String(str), 0, len, 'utf8')
  return b
}

export class AtemSimulator extends EventEmitter {
  /**
   * @param {object} [opts]
   * @param {Array<{id:number,longName?:string,shortName?:string}>} [opts.inputs]
   * @param {number} [opts.mixEffects]
   * @param {string} [opts.productName]
   */
  constructor (opts = {}) {
    super()
    this.productName = opts.productName || 'ATEM Simulator'
    this.mixEffects = opts.mixEffects || 1
    this.inputs = new Map()
    for (const inp of opts.inputs || defaultInputs(4)) this._putInput(inp)
    // Per-M/E state
    this.me = Array.from({ length: this.mixEffects }, () => ({
      program: 1000, // Color bars until set
      preview: 1000,
      inTransition: false,
      handlePosition: 0
    }))
    this.sessions = new Map() // "addr:port" -> session
    this.socket = null
    this._pingTimer = null
    this._nextSessionId = 0x8001
  }

  _putInput ({ id, longName, shortName }) {
    this.inputs.set(Number(id), {
      id: Number(id),
      longName: longName || `Camera ${id}`,
      shortName: shortName || `CAM${id}`.slice(0, 4)
    })
  }

  /* ------------------------------ lifecycle ------------------------------ */

  start ({ host = '127.0.0.1', port = 9910 } = {}) {
    return new Promise((resolve, reject) => {
      this.socket = dgram.createSocket('udp4')
      this.socket.once('error', reject)
      this.socket.on('message', (msg, rinfo) => this._onMessage(msg, rinfo))
      this.socket.bind(port, host, () => {
        this.socket.off('error', reject)
        this.socket.on('error', (err) => this.emit('error', err))
        this._pingTimer = setInterval(() => this._tick(), PING_INTERVAL_MS)
        this.address = this.socket.address()
        resolve(this.address)
      })
    })
  }

  stop () {
    clearInterval(this._pingTimer)
    this._pingTimer = null
    this.sessions.clear()
    return new Promise((resolve) => {
      if (!this.socket) return resolve()
      const s = this.socket
      this.socket = null
      s.close(() => resolve())
    })
  }

  /** Number of clients that completed the handshake and are still alive. */
  get clientCount () {
    let n = 0
    for (const s of this.sessions.values()) if (s.established) n++
    return n
  }

  /* --------------------------- switcher control -------------------------- */

  setProgram (source, me = 0) {
    this.me[me].program = Number(source)
    this._broadcast([this._cmdPrgI(me), this._cmdTlSr()])
  }

  setPreview (source, me = 0) {
    this.me[me].preview = Number(source)
    this._broadcast([this._cmdPrvI(me), this._cmdTlSr()])
  }

  /** Swap program and preview (a hard cut). */
  cut (me = 0) {
    const m = this.me[me]
    ;[m.program, m.preview] = [m.preview, m.program]
    this._broadcast([this._cmdPrgI(me), this._cmdPrvI(me), this._cmdTlSr()])
  }

  /** Begin (true) or end (false) an auto transition without completing it. */
  setInTransition (inTransition, me = 0, handlePosition = inTransition ? 5000 : 0) {
    const m = this.me[me]
    m.inTransition = !!inTransition
    m.handlePosition = handlePosition
    this._broadcast([this._cmdTrPs(me), this._cmdTlSr()])
  }

  renameInput (id, longName, shortName) {
    const prev = this.inputs.get(Number(id)) || { id: Number(id) }
    this._putInput({ ...prev, longName, shortName: shortName || prev.shortName })
    this._broadcast([this._cmdInPr(this.inputs.get(Number(id)))])
  }

  /** Simulate the switcher vanishing (stop answering) without closing the port. */
  goSilent () {
    this._silent = true
  }

  resume () {
    this._silent = false
  }

  /* ---------------------------- command bodies --------------------------- */

  _cmdVer () {
    const b = Buffer.alloc(4)
    b.writeUInt32BE(PROTOCOL_VERSION, 0)
    return encodeCommand('_ver', b)
  }

  _cmdPin () {
    const b = Buffer.alloc(44)
    fixedString(this.productName, 40).copy(b, 0)
    b.writeUInt8(0, 40) // model: unknown/generic
    return encodeCommand('_pin', b)
  }

  _cmdTop () {
    const b = Buffer.alloc(24)
    b.writeUInt8(this.mixEffects, 0) // mixEffects
    b.writeUInt8(this.inputs.size, 1) // sources
    return encodeCommand('_top', b)
  }

  _cmdInPr (inp) {
    const b = Buffer.alloc(36)
    b.writeUInt16BE(inp.id, 0)
    fixedString(inp.longName, 20).copy(b, 2)
    fixedString(inp.shortName, 4).copy(b, 22)
    b.writeUInt8(0, 26) // areNamesDefault
    b.writeUInt16BE(1, 28) // externalPorts: SDI
    b.writeUInt16BE(1, 30) // externalPortType: SDI
    b.writeUInt8(0, 32) // internalPortType: External
    b.writeUInt8(0x1f, 34) // sourceAvailability
    b.writeUInt8(0x03, 35) // meAvailability
    return encodeCommand('InPr', b)
  }

  _cmdPrgI (me) {
    const b = Buffer.alloc(4)
    b.writeUInt8(me, 0)
    b.writeUInt16BE(this.me[me].program, 2)
    return encodeCommand('PrgI', b)
  }

  _cmdPrvI (me) {
    const b = Buffer.alloc(8)
    b.writeUInt8(me, 0)
    b.writeUInt16BE(this.me[me].preview, 2)
    return encodeCommand('PrvI', b)
  }

  _cmdTrPs (me) {
    const m = this.me[me]
    const b = Buffer.alloc(8)
    b.writeUInt8(me, 0)
    b.writeUInt8(m.inTransition ? 1 : 0, 1)
    b.writeUInt8(m.inTransition ? 15 : 0, 2) // remaining frames
    b.writeUInt16BE(m.handlePosition, 4)
    return encodeCommand('TrPs', b)
  }

  /** Tally by source, as computed by the switcher itself (M/E 1 program output). */
  _cmdTlSr () {
    const ids = [...this.inputs.keys()].sort((a, b) => a - b)
    const b = Buffer.alloc(2 + ids.length * 3)
    b.writeUInt16BE(ids.length, 0)
    const m = this.me[0]
    ids.forEach((id, i) => {
      // During a background transition the incoming source is already on air.
      const program = id === m.program || (m.inTransition && id === m.preview)
      const preview = id === m.preview
      b.writeUInt16BE(id, 2 + i * 3)
      b.writeUInt8((program ? 0x01 : 0) | (preview ? 0x02 : 0), 4 + i * 3)
    })
    return encodeCommand('TlSr', b)
  }

  _cmdInCm () {
    return encodeCommand('InCm', Buffer.from([0x01, 0x00, 0x00, 0x00]))
  }

  _initDump () {
    const cmds = [this._cmdVer(), this._cmdPin(), this._cmdTop()]
    for (const inp of [...this.inputs.values()].sort((a, b) => a.id - b.id)) cmds.push(this._cmdInPr(inp))
    for (let me = 0; me < this.mixEffects; me++) {
      cmds.push(this._cmdPrgI(me), this._cmdPrvI(me), this._cmdTrPs(me))
    }
    cmds.push(this._cmdTlSr(), this._cmdInCm())
    return cmds
  }

  /* ------------------------------ transport ------------------------------ */

  _onMessage (msg, rinfo) {
    if (this._silent || msg.length < 12) return
    const length = msg.readUInt16BE(0) & 0x07ff
    if (length !== msg.length) return
    const flags = msg.readUInt8(0) >> 3
    const key = `${rinfo.address}:${rinfo.port}`

    if (flags & FLAG.NewSessionId) {
      // Client hello. Reply with our own hello, then wait for its ack.
      const clientSession = msg.readUInt16BE(2)
      const session = {
        key,
        address: rinfo.address,
        port: rinfo.port,
        sessionId: this._nextSessionId++,
        nextPacketId: 1,
        lastRemotePacketId: 0,
        established: false,
        lastHeard: Date.now()
      }
      if (this._nextSessionId > 0xfffe) this._nextSessionId = 0x8001
      this.sessions.set(key, session)
      const reply = Buffer.alloc(20)
      reply.writeUInt16BE((FLAG.NewSessionId << 11) | 20, 0)
      reply.writeUInt16BE(clientSession, 2)
      reply.writeUInt8(0x02, 12) // connection accepted
      this._send(session, reply)
      return
    }

    const session = this.sessions.get(key)
    if (!session) return
    session.lastHeard = Date.now()

    if ((flags & FLAG.AckReply) && !session.established) {
      session.established = true
      this.emit('clientConnected', key)
      this._sendCommands(session, this._initDump())
    }

    if (flags & FLAG.AckRequest) {
      // Ack whatever the client sent (we ignore client commands).
      const remoteId = msg.readUInt16BE(10)
      session.lastRemotePacketId = remoteId
      const ack = Buffer.alloc(12)
      ack.writeUInt16BE((FLAG.AckReply << 11) | 12, 0)
      ack.writeUInt16BE(session.sessionId, 2)
      ack.writeUInt16BE(remoteId, 4)
      this._send(session, ack)
    }
  }

  _tick () {
    const now = Date.now()
    for (const [key, s] of this.sessions) {
      if (now - s.lastHeard > CLIENT_TIMEOUT_MS) {
        this.sessions.delete(key)
        if (s.established) this.emit('clientDisconnected', key)
        continue
      }
      if (s.established && !this._silent) this._sendPacket(s, Buffer.alloc(0)) // keep-alive ping
    }
  }

  _broadcast (cmds) {
    for (const s of this.sessions.values()) {
      if (s.established) this._sendCommands(s, cmds)
    }
  }

  _sendCommands (session, cmds) {
    let batch = []
    let size = 0
    for (const c of cmds) {
      if (size + c.length > MAX_PAYLOAD && batch.length) {
        this._sendPacket(session, Buffer.concat(batch))
        batch = []
        size = 0
      }
      batch.push(c)
      size += c.length
    }
    if (batch.length) this._sendPacket(session, Buffer.concat(batch))
  }

  _sendPacket (session, payload) {
    if (this._silent) return
    const packetId = session.nextPacketId
    session.nextPacketId = (session.nextPacketId + 1) % MAX_PACKET_ID
    const buf = Buffer.alloc(12 + payload.length)
    buf.writeUInt16BE((FLAG.AckRequest << 11) | (12 + payload.length), 0)
    buf.writeUInt16BE(session.sessionId, 2)
    buf.writeUInt16BE(packetId, 10)
    payload.copy(buf, 12)
    this._send(session, buf)
  }

  _send (session, buf) {
    if (!this.socket) return
    this.socket.send(buf, session.port, session.address)
  }
}

export function defaultInputs (n) {
  return Array.from({ length: n }, (_, i) => ({ id: i + 1, longName: `Camera ${i + 1}`, shortName: `CAM${i + 1}` }))
}

/* --------------------------------- CLI ---------------------------------- */

async function cli () {
  const args = process.argv.slice(2)
  const opt = (name, def) => {
    const i = args.indexOf(name)
    return i >= 0 ? args[i + 1] : def
  }
  const sim = new AtemSimulator({ inputs: defaultInputs(Number(opt('--inputs', 4))) })
  const addr = await sim.start({ host: opt('--host', '0.0.0.0'), port: Number(opt('--port', 9910)) })
  sim.setProgram(1)
  sim.setPreview(2)
  console.log(`ATEM simulator listening on ${addr.address}:${addr.port}`)
  console.log('Commands: p <n> (program)  v <n> (preview)  c (cut)  t (toggle transition)  r <n> <name> (rename)  q (quit)')
  sim.on('clientConnected', (k) => console.log(`client connected: ${k}`))
  sim.on('clientDisconnected', (k) => console.log(`client gone: ${k}`))

  const readline = await import('node:readline')
  const rl = readline.createInterface({ input: process.stdin })
  rl.on('line', async (line) => {
    const [cmd, a, ...rest] = line.trim().split(/\s+/)
    switch (cmd) {
      case 'p': sim.setProgram(Number(a)); break
      case 'v': sim.setPreview(Number(a)); break
      case 'c': sim.cut(); break
      case 't': sim.setInTransition(!sim.me[0].inTransition); break
      case 'r': sim.renameInput(Number(a), rest.join(' ')); break
      case 'q': await sim.stop(); process.exit(0)
    }
    const m = sim.me[0]
    console.log(`PGM ${m.program}  PVW ${m.preview}${m.inTransition ? '  (in transition)' : ''}`)
  })
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) cli()
