/* Mobile/tablet tally display logic for AdvenTally. */
(() => {
  const $ = (id) => document.getElementById(id)

  const STATE_LABEL = { program: 'LIVE', preview: 'STANDBY', off: 'OFF', unknown: 'NO TALLY' }
  const STALE_MS = 60_000

  let cameras = []        // [{ input, name, state }]
  let chat = []           // group chat messages
  let transition = false
  let selection = localStorage.getItem('tallyView') || 'all'
  let sheetOpen = false
  let staleTimer = null

  /* ---------------- WebSocket with auto-reconnect ---------------- */
  let ws = null
  function connect () {
    const proto = location.protocol === 'https:' ? 'wss' : 'ws'
    ws = new WebSocket(`${proto}://${location.host}`)
    ws.onopen = () => {
      $('offline').style.display = 'none'
      window.AdvV2?.onOpen(ws)
    }
    ws.onmessage = (ev) => {
      let msg
      try { msg = JSON.parse(ev.data) } catch { return }
      if (window.AdvV2?.onMessage(msg)) return
      if (msg.type === 'tally') {
        cameras = msg.cameras
        transition = !!msg.transition
        renderViewSelector()
        render()
      } else if (msg.type === 'status') {
        if (Array.isArray(msg.cameras)) {
          const enabled = msg.cameras.filter((c) => c.enabled !== false)
          if (!cameras.length) {
            cameras = enabled.map((c) => ({
              input: c.input,
              name: c.name,
              state: 'off',
              operated: c.operated !== false
            }))
          } else {
            // Keep live tally state; refresh operated flags from status.
            const byInput = new Map(enabled.map((c) => [Number(c.input), c]))
            cameras = cameras.map((c) => {
              const meta = byInput.get(Number(c.input))
              if (!meta) return c
              return {
                ...c,
                name: meta.name || c.name,
                operated: meta.operated !== false
              }
            })
          }
        }
        if (Array.isArray(msg.chat)) chat = msg.chat
        renderViewSelector()
        render()
      } else if (msg.type === 'chat') {
        chat = msg.chat || []
        render()
      }
    }
    ws.onclose = () => {
      $('offline').style.display = 'block'
      if (window.AdvV2?.onClose(connect) === 'hold') return
      setTimeout(connect, 1500)
    }
    ws.onerror = () => { try { ws.close() } catch { /* ignore */ } }
  }

  function send (obj) {
    if (ws && ws.readyState === 1) ws.send(JSON.stringify(obj))
  }

  /* ---------------- View selector ---------------- */
  function renderViewSelector () {
    const sel = $('view')
    const want = selection
    sel.innerHTML = ''

    const all = document.createElement('option')
    all.value = 'all'
    all.textContent = 'All cameras'
    sel.appendChild(all)

    for (const c of cameras) {
      const opt = document.createElement('option')
      opt.value = String(c.input)
      opt.textContent = c.name
      sel.appendChild(opt)
    }

    const valid = want === 'all' || cameras.some((c) => String(c.input) === want)
    selection = valid ? want : 'all'
    sel.value = selection
  }

  function selectView (value) {
    selection = value
    renderViewSelector() // falls back to 'all' for a station not shown
    localStorage.setItem('tallyView', selection)
    window.AdvV2?.setStation(selection)
    render()
  }

  $('view').onchange = (e) => selectView(e.target.value)
  // v2: the admin can point this remote at a station.
  if (window.AdvV2) window.AdvV2.onAssign = (value) => selectView(value)

  /* ---------------- Chat helpers ---------------- */
  function operatorCamera () {
    if (selection === 'all') return null
    const n = Number(selection)
    return Number.isFinite(n) ? n : null
  }

  function isCameraOperated (camOrInput) {
    if (camOrInput == null) return false
    if (typeof camOrInput === 'object') return camOrInput.operated !== false
    const c = cameras.find((cam) => Number(cam.input) === Number(camOrInput))
    return c ? c.operated !== false : false
  }

  function canMessage () {
    const cam = operatorCamera()
    return cam != null && isCameraOperated(cam)
  }

  function nameForInput (input) {
    if (input === 'all') return 'All cameras'
    const c = cameras.find((c) => Number(c.input) === Number(input))
    return c ? c.name : ('Cam ' + input)
  }

  function isStale (m) {
    return Date.now() - (m.createdAt || 0) > STALE_MS
  }

  function needsAckFrom (m, camInput) {
    if (!m || m.from !== 'controller') return false
    if (!isCameraOperated(camInput)) return false
    if (m.camera !== 'all' && Number(m.camera) !== Number(camInput)) return false
    return !(m.ackedBy || []).includes(Number(camInput))
  }

  // Unacked controller messages relevant to a camera, oldest first.
  function unackedFor (camInput) {
    return chat
      .filter((m) => needsAckFrom(m, camInput))
      .sort((a, b) => (a.createdAt || 0) - (b.createdAt || 0) || a.id - b.id)
  }

  function ackMessage (id, camInput) {
    send({ type: 'ackMessage', id, operatorCamera: Number(camInput) })
  }

  function formatTime (ts) {
    try {
      return new Date(ts).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' })
    } catch {
      return ''
    }
  }

  /* ---------------- Overlay cards ---------------- */
  function buildOverlayEl (m, camInput, cls) {
    const el = document.createElement('div')
    const stale = isStale(m)
    el.className = cls + (stale ? ' stale' : '')
    el.dataset.id = String(m.id)

    const text = document.createElement('div')
    text.className = 'msgtext'
    text.textContent = m.text
    el.appendChild(text)

    const hint = document.createElement('div')
    hint.className = 'msghint'
    if (stale) hint.textContent = 'Old message - tap to acknowledge'
    else hint.textContent = 'Tap to acknowledge'
    el.appendChild(hint)

    el.addEventListener('click', (e) => {
      e.stopPropagation()
      ackMessage(m.id, camInput)
    })
    return el
  }

  /* ---------------- Chat sheet ---------------- */
  function setSheetOpen (open) {
    sheetOpen = !!open
    document.body.classList.toggle('sheet-open', sheetOpen)
    $('chatHandle').setAttribute('aria-expanded', sheetOpen ? 'true' : 'false')
    render()
    if (sheetOpen) {
      const log = $('chatLog')
      requestAnimationFrame(() => { log.scrollTop = log.scrollHeight })
    }
  }

  $('chatHandle').addEventListener('click', () => setSheetOpen(!sheetOpen))

  // Drag handle: pull up / down
  ;(() => {
    const handle = $('chatHandle')
    const sheet = $('chatSheet')
    let startY = 0
    let dragging = false

    function onStart (y) {
      dragging = true
      startY = y
    }
    function onMove (y) {
      if (!dragging) return
      const dy = startY - y
      if (!sheetOpen && dy > 40) {
        dragging = false
        setSheetOpen(true)
      } else if (sheetOpen && dy < -40) {
        dragging = false
        setSheetOpen(false)
      }
    }
    function onEnd () { dragging = false }

    handle.addEventListener('touchstart', (e) => onStart(e.touches[0].clientY), { passive: true })
    handle.addEventListener('touchmove', (e) => onMove(e.touches[0].clientY), { passive: true })
    handle.addEventListener('touchend', onEnd)
    handle.addEventListener('mousedown', (e) => onStart(e.clientY))
    window.addEventListener('mousemove', (e) => onMove(e.clientY))
    window.addEventListener('mouseup', onEnd)

    // Prevent sheet clicks from toggling immersive controls
    sheet.addEventListener('click', (e) => e.stopPropagation())
  })()

  function updateBadge () {
    const badge = $('chatBadge')
    const cam = operatorCamera()
    let count = 0
    if (cam != null) {
      count = canMessage() ? unackedFor(cam).length : 0
    } else {
      // All-cameras view: count unique unacked messages across operated tiles
      const seen = new Set()
      for (const c of cameras) {
        if (!isCameraOperated(c)) continue
        for (const m of unackedFor(c.input)) seen.add(m.id)
      }
      count = seen.size
    }
    if (count > 0) {
      badge.textContent = String(count)
      badge.classList.add('show')
    } else {
      badge.textContent = ''
      badge.classList.remove('show')
    }
  }

  function renderChatLog () {
    const log = $('chatLog')
    const cam = operatorCamera()
    const messaging = canMessage()
    const stickBottom = log.scrollHeight - log.scrollTop - log.clientHeight < 40

    log.innerHTML = ''
    if (!chat.length) {
      const empty = document.createElement('div')
      empty.className = 'empty'
      empty.textContent = 'No messages yet.'
      log.appendChild(empty)
    } else {
      for (const m of chat) {
        log.appendChild(buildChatLine(m, messaging ? cam : null))
      }
    }

    if (stickBottom || sheetOpen) {
      requestAnimationFrame(() => { log.scrollTop = log.scrollHeight })
    }

    const compose = $('chatCompose')
    const input = $('chatInput')
    const sendBtn = $('chatSend')
    if (cam == null) {
      compose.classList.add('disabled')
      input.disabled = true
      sendBtn.disabled = true
      input.placeholder = 'Select your camera to chat…'
    } else if (!messaging) {
      compose.classList.add('disabled')
      input.disabled = true
      sendBtn.disabled = true
      input.placeholder = 'Camera not actively operated…'
    } else {
      compose.classList.remove('disabled')
      input.disabled = false
      sendBtn.disabled = false
      input.placeholder = 'Message the controller…'
    }
  }

  function buildChatLine (m, cam) {
    const el = document.createElement('div')
    const fromOp = m.from === 'operator'
    el.className = 'chatline ' + (fromOp ? 'operator' : 'controller')

    const meta = document.createElement('div')
    meta.className = 'meta'

    const who = document.createElement('span')
    who.className = 'who'
    if (fromOp) {
      who.textContent = nameForInput(m.operatorCamera)
    } else {
      const target = m.camera === 'all' ? 'Everyone' : ('→ ' + nameForInput(m.camera))
      who.textContent = 'Controller · ' + target
    }
    meta.appendChild(who)

    const time = document.createElement('span')
    time.textContent = formatTime(m.createdAt)
    meta.appendChild(time)

    const needsMe = cam != null && needsAckFrom(m, cam)
    if (needsMe && isStale(m)) {
      const stale = document.createElement('span')
      stale.className = 'stale-tag'
      stale.textContent = 'Old message'
      meta.appendChild(stale)
    }
    el.appendChild(meta)

    const body = document.createElement('div')
    body.className = 'body'
    body.textContent = m.text
    el.appendChild(body)

    if (!fromOp) {
      const ackrow = document.createElement('div')
      ackrow.className = 'ackrow'

      if (needsMe) {
        el.classList.add('needs-ack')
        const btn = document.createElement('button')
        btn.type = 'button'
        btn.textContent = 'Acknowledge'
        btn.onclick = (e) => {
          e.stopPropagation()
          ackMessage(m.id, cam)
        }
        ackrow.appendChild(btn)
      } else if (cam != null && (m.camera === 'all' || Number(m.camera) === cam)) {
        if ((m.ackedBy || []).includes(cam)) {
          const status = document.createElement('span')
          status.className = 'ack-status'
          status.textContent = '✓ Acknowledged'
          ackrow.appendChild(status)
        }
      } else if ((m.ackedBy || []).length) {
        const status = document.createElement('span')
        status.className = 'ack-status'
        if (m.camera === 'all') {
          status.textContent = 'Acked by ' + (m.ackedBy || []).map(nameForInput).join(', ')
        } else {
          status.textContent = '✓ Acknowledged'
        }
        ackrow.appendChild(status)
      }

      if (ackrow.childNodes.length) el.appendChild(ackrow)
    }

    return el
  }

  function doSendChat () {
    const cam = operatorCamera()
    const text = $('chatInput').value.trim()
    if (!cam || !canMessage() || !text) return
    send({ type: 'sendChat', from: 'operator', operatorCamera: cam, text })
    $('chatInput').value = ''
  }
  $('chatSend').onclick = doSendChat
  $('chatInput').addEventListener('keydown', (e) => {
    if (e.key === 'Enter') {
      e.preventDefault()
      doSendChat()
    }
  })

  /* ---------------- Main render ---------------- */
  let lastMode = null
  function render () {
    document.body.classList.toggle('transitioning', transition)
    const mode = selection === 'all' ? 'all' : 'single'
    if (mode === 'all') {
      document.body.classList.remove('immersive', 'controls-shown')
      renderGrid()
    } else {
      document.body.classList.add('immersive')
      if (lastMode !== 'single') { hideControls(); flashHint() }
      renderSingle()
    }
    lastMode = mode
    renderChatLog()
    updateBadge()
    scheduleStaleRefresh()
  }

  function scheduleStaleRefresh () {
    clearTimeout(staleTimer)
    // Re-render when the oldest unacked message crosses the 1-minute mark.
    let nextAt = Infinity
    const now = Date.now()
    for (const m of chat) {
      if (m.from !== 'controller') continue
      const ageLeft = STALE_MS - (now - (m.createdAt || 0))
      if (ageLeft > 0 && ageLeft < nextAt) nextAt = ageLeft
    }
    if (nextAt < Infinity) {
      staleTimer = setTimeout(() => render(), nextAt + 50)
    }
  }

  function renderSingle () {
    $('grid').style.display = 'none'
    const single = $('single')
    single.style.display = 'flex'

    const sMsg = $('sMsg')
    const cam = cameras.find((c) => String(c.input) === selection)
    if (!cam) {
      single.className = 'off'
      $('sName').textContent = 'Camera not available'
      $('sState').textContent = 'OFF'
      sMsg.innerHTML = ''
      document.querySelector('meta[name=theme-color]').content = '#111111'
      return
    }

    single.className = cam.state
    $('sName').textContent = cam.name
    $('sState').textContent = STATE_LABEL[cam.state] || 'OFF'

    sMsg.innerHTML = ''
    if (!sheetOpen && isCameraOperated(cam)) {
      const queue = unackedFor(cam.input)
      if (queue.length) sMsg.appendChild(buildOverlayEl(queue[0], cam.input, 'msgcard'))
    }

    const themeColor = { program: '#d40000', preview: '#119a11', off: '#1b1b1b', unknown: '#2a2a2a' }[cam.state] || '#1b1b1b'
    document.querySelector('meta[name=theme-color]').content = themeColor
  }

  function renderGrid () {
    $('single').style.display = 'none'
    const grid = $('grid')
    grid.style.display = 'grid'

    const n = cameras.length || 1
    const cols = n <= 2 ? 1 : n <= 6 ? 2 : 3
    grid.style.gridTemplateColumns = `repeat(${cols}, 1fr)`

    grid.innerHTML = ''
    if (!cameras.length) {
      const empty = document.createElement('div')
      empty.className = 'tile off'
      empty.innerHTML = '<div class="tname">No cameras configured</div>'
      grid.appendChild(empty)
      document.querySelector('meta[name=theme-color]').content = '#111111'
      return
    }

    let anyLive = false
    for (const c of cameras) {
      if (c.state === 'program') anyLive = true
      const tile = document.createElement('div')
      tile.className = 'tile ' + c.state

      const tname = document.createElement('div')
      tname.className = 'tname'
      tname.textContent = c.name
      const tstate = document.createElement('div')
      tstate.className = 'tstate'
      tstate.textContent = STATE_LABEL[c.state] || 'OFF'
      tile.append(tname, tstate)

      if (!sheetOpen && isCameraOperated(c)) {
        const queue = unackedFor(c.input)
        if (queue.length) tile.appendChild(buildOverlayEl(queue[0], c.input, 'tmsg'))
      }
      grid.appendChild(tile)
    }
    document.querySelector('meta[name=theme-color]').content = anyLive ? '#3a0000' : '#111111'
  }

  /* ---------------- Immersive-view controls ---------------- */
  let hideTimer = null
  function showControls () {
    document.body.classList.add('controls-shown')
    clearTimeout(hideTimer)
    hideTimer = setTimeout(hideControls, 4000)
  }
  function hideControls () {
    document.body.classList.remove('controls-shown')
    clearTimeout(hideTimer)
  }

  let hintTimer = null
  function flashHint () {
    const h = $('tapHint')
    h.style.display = 'block'
    h.style.opacity = '1'
    clearTimeout(hintTimer)
    hintTimer = setTimeout(() => {
      h.style.opacity = '0'
      setTimeout(() => { h.style.display = 'none' }, 450)
    }, 3500)
  }

  $('single').addEventListener('click', () => {
    if (sheetOpen) return
    if (document.body.classList.contains('controls-shown')) hideControls()
    else { showControls(); $('tapHint').style.display = 'none' }
  })

  /* ---------------- Device fullscreen + keep-awake ---------------- */
  function isFullscreen () {
    return !!(document.fullscreenElement || document.webkitFullscreenElement)
  }
  function updateFsBtn () {
    $('fsBtn').textContent = isFullscreen() ? '⛶ Exit Fullscreen' : '⛶ Fullscreen'
  }
  $('fsBtn').onclick = () => {
    const el = document.documentElement
    if (!isFullscreen()) {
      (el.requestFullscreen || el.webkitRequestFullscreen || (() => {})).call(el)
    } else {
      (document.exitFullscreen || document.webkitExitFullscreen || (() => {})).call(document)
    }
  }
  document.addEventListener('fullscreenchange', updateFsBtn)
  document.addEventListener('webkitfullscreenchange', updateFsBtn)

  let wakeLock = null
  async function requestWake () {
    try {
      if ('wakeLock' in navigator) wakeLock = await navigator.wakeLock.request('screen')
    } catch { /* not supported / denied - ignore */ }
  }
  document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'visible') requestWake()
  })
  requestWake()

  connect()
})()
