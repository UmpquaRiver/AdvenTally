/* AdvenTally web remote: push-to-talk audio from the controller (protocol v2).
 *
 * One way: the controller talks, this device listens. Receiving WebRTC audio
 * works on a plain-HTTP page (only a microphone would need HTTPS), so no
 * certificates are involved.
 *
 * Browsers only play sound after a tap, so audio starts with the 🔈 button.
 * The device then keeps one receive-only connection open, so talk starts
 * without delay. The screen has to stay on to hear it (the page already
 * asks for a wake lock).
 *
 * heartbeat.js calls the hooks below; this file only adds behaviour.
 *   AdvAudio.onOpen()       socket (re)opened
 *   AdvAudio.onMessage(msg) rtc.offer / talk.state
 *   AdvAudio.onClose()      socket closed
 */
(() => {
  const btn = document.getElementById('audioBtn')
  const banner = document.getElementById('talkBanner')
  const hint = document.getElementById('audioHint')
  const supported = typeof RTCPeerConnection === 'function'
  if (!supported) {
    btn.hidden = true
    return
  }

  const audio = document.createElement('audio')
  audio.autoplay = true
  audio.setAttribute('playsinline', '')
  document.body.appendChild(audio)

  let enabled = false // the operator turned audio on
  let ready = false // connected and playing
  let pc = null
  let retryTimer = null
  let talking = false // the controller is talking to this device

  const send = (obj) => window.AdvV2?.send(obj)

  function render () {
    btn.textContent = !enabled ? '🔈 Audio' : ready ? '🔊 Audio on' : '🔊 Connecting…'
    btn.classList.toggle('on', enabled)
    banner.textContent = enabled ? '🎙 Controller talking' : '🎙 Controller talking – tap 🔈 Audio to listen'
    banner.style.display = talking ? 'block' : 'none'
  }

  function setReady (value) {
    if (value === ready) return
    ready = value
    send({ type: 'audio.ready', ready })
    render()
  }

  function closePeer () {
    clearTimeout(retryTimer)
    if (pc) {
      pc.ontrack = pc.onicecandidate = pc.oniceconnectionstatechange = null
      try { pc.close() } catch { /* ignore */ }
      pc = null
    }
    setReady(false)
  }

  function request () {
    clearTimeout(retryTimer)
    if (enabled) send({ type: 'rtc.start' })
  }

  async function onOffer (sdp) {
    closePeer()
    pc = new RTCPeerConnection({ iceServers: [] })
    const mine = pc
    pc.onicecandidate = (e) => {
      if (e.candidate && e.candidate.candidate) {
        send({ type: 'rtc.ice', candidate: e.candidate.candidate, mid: e.candidate.sdpMid || '' })
      }
    }
    pc.ontrack = (e) => {
      audio.srcObject = e.streams[0] || new MediaStream([e.track])
      audio.play().catch(() => { /* retried on the next tap */ })
    }
    pc.oniceconnectionstatechange = () => {
      if (pc !== mine) return
      const s = pc.iceConnectionState
      if (s === 'connected' || s === 'completed') setReady(true)
      else if (s === 'disconnected') setReady(false)
      else if (s === 'failed' || s === 'closed') {
        setReady(false)
        retryTimer = setTimeout(request, 3000)
      }
    }
    try {
      await pc.setRemoteDescription({ type: 'offer', sdp })
      await pc.setLocalDescription(await pc.createAnswer())
      if (pc === mine) send({ type: 'rtc.answer', sdp: pc.localDescription.sdp })
    } catch (err) {
      console.warn('audio: cannot answer', err)
      closePeer()
      retryTimer = setTimeout(request, 3000)
    }
  }

  let hintTimer = null
  function flashHint () {
    hint.style.display = 'block'
    clearTimeout(hintTimer)
    hintTimer = setTimeout(() => { hint.style.display = 'none' }, 5000)
  }

  btn.addEventListener('click', (e) => {
    e.stopPropagation()
    enabled = !enabled
    if (enabled) {
      // Unlock playback inside the tap (iOS and Android autoplay rules).
      audio.muted = false
      audio.play().catch(() => {})
      flashHint()
      request()
    } else {
      send({ type: 'rtc.stop' })
      closePeer()
      audio.pause()
      audio.srcObject = null
    }
    render()
  })

  window.AdvAudio = {
    supported,
    /** For diagnostics and tests: received audio packets and level. */
    async stats () {
      const out = { ready, packetsReceived: 0, audioLevel: 0 }
      if (!pc) return out
      const report = await pc.getStats()
      report.forEach((s) => {
        if (s.type === 'inbound-rtp' && s.kind === 'audio') {
          out.packetsReceived = s.packetsReceived || 0
          out.audioLevel = s.audioLevel || 0
        }
      })
      return out
    },
    onOpen () {
      // A new socket is a new client on the server: ask again.
      if (enabled) request()
    },
    onMessage (msg) {
      if (msg.type === 'rtc.offer' && enabled && typeof msg.sdp === 'string') onOffer(msg.sdp)
      else if (msg.type === 'talk.state') {
        talking = !!(msg.active && msg.toMe)
        render()
      }
    },
    onClose () {
      ready = false // the server forgot this client: no audio.ready to send
      closePeer()
      talking = false
      render()
    }
  }
  render()
})()
