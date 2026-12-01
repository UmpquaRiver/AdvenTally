// Phase 0 spike: can phones RECEIVE WebRTC audio on a plain-HTTP page?
//
// One sender (stand-in for the C++ core) and any number of receivers.
// Signaling uses Server-Sent Events + POST, so there are no dependencies.
//
//   node spikes/webrtc-recv-http/server.mjs [--port 8099]
//   Sender  : http://localhost:8099/send     (on THIS computer)
//   Phones  : http://<this-computer-LAN-IP>:8099/recv
//
// Results posted by each phone are printed here and saved to results.jsonl.

import http from 'node:http'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const here = path.dirname(fileURLToPath(import.meta.url))
const argPort = process.argv.indexOf('--port')
const PORT = argPort > 0 ? Number(process.argv[argPort + 1]) : 8099

function lanIPv4 () {
  const out = []
  for (const list of Object.values(os.networkInterfaces())) {
    for (const i of list || []) if ((i.family === 'IPv4' || i.family === 4) && !i.internal) out.push(i.address)
  }
  return out
}

// peers: id -> { role, res (SSE response), ua, local }
const peers = new Map()
let nextId = 1

function sse (res, event, data) {
  res.write(`event: ${event}\ndata: ${JSON.stringify(data)}\n\n`)
}

function senderId () {
  for (const [id, p] of peers) if (p.role === 'send') return id
  return null
}

// The real core advertises its actual LAN IP. A browser sender hides its
// address behind an mDNS "*.local" name, so swap that for our LAN IP to make
// the test match production. Only done for a sender on this machine.
function deObfuscate (text, ip) {
  if (!ip || typeof text !== 'string') return text
  return text.replace(/[0-9a-f-]{36}\.local/gi, ip)
}

function readBody (req) {
  return new Promise((resolve, reject) => {
    let body = ''
    req.on('data', (d) => {
      body += d
      if (body.length > 1e6) req.destroy()
    })
    req.on('end', () => {
      try { resolve(JSON.parse(body || '{}')) } catch (e) { reject(e) }
    })
  })
}

const server = http.createServer(async (req, res) => {
  const url = new URL(req.url, 'http://x')
  const isLocal = ['127.0.0.1', '::1', '::ffff:127.0.0.1'].includes(req.socket.remoteAddress)

  if (req.method === 'GET' && (url.pathname === '/send' || url.pathname === '/recv' || url.pathname === '/')) {
    const file = url.pathname === '/send' ? 'send.html' : 'recv.html'
    res.writeHead(200, { 'content-type': 'text/html; charset=utf-8', 'cache-control': 'no-store' })
    res.end(fs.readFileSync(path.join(here, file)))
    return
  }

  if (req.method === 'GET' && url.pathname === '/events') {
    const role = url.searchParams.get('role') === 'send' ? 'send' : 'recv'
    const id = String(nextId++)
    res.writeHead(200, { 'content-type': 'text/event-stream', 'cache-control': 'no-store', connection: 'keep-alive' })
    peers.set(id, { role, res, ua: req.headers['user-agent'] || '', local: isLocal })
    sse(res, 'hello', { id, lanIps: lanIPv4() })
    const ka = setInterval(() => res.write(': ka\n\n'), 15000)
    req.on('close', () => {
      clearInterval(ka)
      peers.delete(id)
      const s = senderId()
      if (s && role === 'recv') sse(peers.get(s).res, 'left', { id })
    })
    if (role === 'recv') {
      const s = senderId()
      if (s) sse(peers.get(s).res, 'joined', { id, ua: req.headers['user-agent'] || '' })
    } else {
      for (const [rid, p] of peers) if (p.role === 'recv') sse(res, 'joined', { id: rid, ua: p.ua })
    }
    console.log(`${role} ${id} connected (${req.socket.remoteAddress})`)
    return
  }

  if (req.method === 'POST' && url.pathname === '/signal') {
    try {
      const msg = await readBody(req)
      const from = peers.get(String(msg.from))
      let data = msg.data
      if (from?.role === 'send' && from.local) {
        const ip = lanIPv4()[0]
        if (data?.sdp) data = { ...data, sdp: deObfuscate(data.sdp, ip) }
        if (data?.candidate?.candidate) data = { ...data, candidate: { ...data.candidate, candidate: deObfuscate(data.candidate.candidate, ip) } }
      }
      const to = msg.to === 'sender' ? senderId() : String(msg.to)
      const target = to && peers.get(to)
      if (target) sse(target.res, 'signal', { from: msg.from, data })
      res.writeHead(target ? 204 : 404).end()
    } catch {
      res.writeHead(400).end()
    }
    return
  }

  if (req.method === 'POST' && url.pathname === '/report') {
    try {
      const report = await readBody(req)
      report.receivedAt = new Date().toISOString()
      report.remoteAddress = req.socket.remoteAddress
      fs.appendFileSync(path.join(here, 'results.jsonl'), JSON.stringify(report) + '\n')
      console.log('\n=== RESULT ===\n' + JSON.stringify(report, null, 2))
      res.writeHead(204).end()
    } catch {
      res.writeHead(400).end()
    }
    return
  }

  res.writeHead(404).end('not found')
})

server.listen(PORT, '0.0.0.0', () => {
  console.log(`WebRTC receive-over-HTTP spike on port ${PORT}`)
  console.log(`  Sender (this computer): http://localhost:${PORT}/send`)
  for (const ip of lanIPv4()) console.log(`  Phones:                 http://${ip}:${PORT}/recv`)
})
