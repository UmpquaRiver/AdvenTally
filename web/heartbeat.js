/* AdvenTally web remote: protocol v2 (heartbeat, presence; audio.js adds talk).
 *
 * Loaded before tally.js, which calls these hooks:
 *   AdvV2.onOpen(ws)        socket opened: say hello
 *   AdvV2.onMessage(msg)    returns true if the message was a v2 message
 *   AdvV2.onClose(reconnect) socket closed; returns 'hold' when the remote
 *                           must not reconnect by itself (kicked by the admin)
 *   AdvV2.setStation(sel)   the operator picked a view ("all" or a number)
 *   AdvV2.send(obj)         send a v2 message (used by audio.js)
 * and tally.js sets:
 *   AdvV2.onAssign(sel)     the admin assigned a view ("all" or a number)
 *
 * Safety: a tally light that keeps showing red after the server is gone is
 * the worst failure a tally system can have. Once the server has proven it
 * sends heartbeats, losing them for 3 s greys out the display and shows
 * NO SIGNAL until heartbeats return. A v1 server never sends `hb`, so
 * nothing changes there.
 */
(() => {
  const HB_TIMEOUT_MS = 3000

  function makeId () {
    // crypto.randomUUID needs a secure context, and remotes use plain HTTP.
    const bytes = new Uint8Array(16)
    crypto.getRandomValues(bytes)
    return Array.from(bytes, (b) => b.toString(16).padStart(2, '0')).join('')
  }

  function clientId () {
    try {
      let id = localStorage.getItem('adventallyClientId')
      if (!id) {
        id = makeId()
        localStorage.setItem('adventallyClientId', id)
      }
      return id
    } catch {
      return makeId()
    }
  }

  function stationNumber (sel) {
    const n = Number(sel)
    return Number.isInteger(n) && n > 0 ? n : null
  }

  let ws = null
  let lastHb = 0
  let serverHasHb = false
  let station = stationNumber(localStorage.getItem('tallyView'))
  let kicked = false

  function send (obj) {
    if (ws && ws.readyState === 1) ws.send(JSON.stringify({ v: 2, ...obj }))
  }

  function setNoSignal (on) {
    document.body.classList.toggle('no-signal', on)
  }

  setInterval(() => {
    if (!serverHasHb || !ws || ws.readyState !== 1) return
    if (Date.now() - lastHb > HB_TIMEOUT_MS) {
      setNoSignal(true)
      // A half-open socket never fires onclose by itself: force a reconnect.
      try { ws.close() } catch { /* ignore */ }
    }
  }, 500)

  window.AdvV2 = {
    onOpen (socket) {
      ws = socket
      lastHb = Date.now()
      const caps = ['heartbeat', 'presence']
      if (window.AdvAudio?.supported) caps.push('audio')
      send({ type: 'hello', clientId: clientId(), caps, stationNumber: station })
      window.AdvAudio?.onOpen()
    },
    onMessage (msg) {
      // Any message proves the link is alive (status + tally arrive first
      // after a reconnect, so the display is fresh again).
      lastHb = Date.now()
      setNoSignal(false)
      if (msg.v !== 2) return false
      if (msg.type === 'hb') serverHasHb = true
      else if (msg.type === 'station.assign') {
        const n = stationNumber(msg.stationNumber)
        window.AdvV2.onAssign?.(n == null ? 'all' : String(n))
      } else if (msg.type === 'kicked') kicked = true
      else if (msg.type.startsWith('rtc.') || msg.type.startsWith('talk.')) window.AdvAudio?.onMessage(msg)
      return true
    },
    onClose (reconnect) {
      ws = null
      window.AdvAudio?.onClose()
      if (!kicked) {
        setNoSignal(true)
        return undefined
      }
      // Disconnected by the admin: wait for the operator, then reconnect.
      kicked = false
      serverHasHb = false
      setNoSignal(false)
      const banner = document.getElementById('offline')
      const previous = banner.textContent
      banner.textContent = 'Disconnected by the admin. Tap to reconnect.'
      document.body.classList.add('kicked')
      document.addEventListener('click', () => {
        document.body.classList.remove('kicked')
        banner.textContent = previous
        reconnect()
      }, { once: true })
      return 'hold'
    },
    send,
    setStation (sel) {
      station = stationNumber(sel)
      send({ type: 'station', stationNumber: station })
    }
  }
})()
