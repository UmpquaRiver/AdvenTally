/* Admin panel logic for AdvenTally. */
(() => {
  const $ = (id) => document.getElementById(id)

  let state = {
    atemStatus: 'disconnected',
    atemModel: '',
    atemError: '',
    atemIp: '',
    meIndex: 0,
    cameras: [],
    inputs: [],
    chat: [],
    lanIps: [],
    port: 0
  }

  /* ---------------- WebSocket ---------------- */
  let ws = null
  function connect () {
    const proto = location.protocol === 'https:' ? 'wss' : 'ws'
    ws = new WebSocket(`${proto}://${location.host}`)
    ws.onmessage = (ev) => {
      let msg
      try { msg = JSON.parse(ev.data) } catch { return }
      if (msg.type === 'status') {
        state = { ...state, ...msg }
        if (!Array.isArray(state.chat)) state.chat = []
        if (!Array.isArray(state.lanIps)) state.lanIps = []
        renderAll()
      } else if (msg.type === 'chat') {
        state.chat = msg.chat || []
        renderChat()
      }
    }
    ws.onclose = () => setTimeout(connect, 1500)
  }
  function send (obj) {
    if (ws && ws.readyState === 1) ws.send(JSON.stringify(obj))
  }

  /* ---------------- Rendering ---------------- */
  function renderAll () {
    renderStatus()
    renderCameras()
    renderTargets()
    renderChat()
    renderConnect()
  }

  function renderStatus () {
    const pill = $('statusPill')
    pill.className = 'status ' + state.atemStatus
    pill.textContent = ({
      connected: 'Connected',
      connecting: 'Connecting…',
      disconnected: 'Disconnected'
    })[state.atemStatus] || state.atemStatus

    $('modelInfo').textContent = state.atemModel ? '(' + state.atemModel + ')' : ''

    if (state.atemIp && document.activeElement !== $('ip')) {
      $('ip').value = state.atemIp
      try { localStorage.setItem('atemIp', state.atemIp) } catch { /* ignore */ }
    }
    $('meIndex').value = String(state.meIndex || 0)

    if (state.atemError) {
      $('errorRow').style.display = ''
      $('errorText').textContent = state.atemError
    } else {
      $('errorRow').style.display = 'none'
    }
  }

  function isOperated (cam) {
    if (cam.operated === undefined) return cam.enabled !== false
    return cam.operated !== false
  }

  function renderCameras () {
    const body = $('camBody')
    body.innerHTML = ''

    // Prefer the synced camera list; fall back to discovered inputs.
    const rows = (state.cameras && state.cameras.length)
      ? [...state.cameras].sort((a, b) => a.input - b.input)
      : (state.inputs || []).map((i) => ({
          input: i.input,
          name: i.longName,
          enabled: false,
          operated: false
        }))

    if (!rows.length) {
      body.innerHTML = '<tr><td colspan="4" class="muted">No inputs yet - connect to a mixer.</td></tr>'
      return
    }

    for (const cam of rows) {
      const tr = document.createElement('tr')
      tr.dataset.input = cam.input

      const tdShow = document.createElement('td')
      const cb = document.createElement('input')
      cb.type = 'checkbox'
      cb.className = 'cam-enabled'
      cb.checked = cam.enabled !== false
      cb.title = 'Include on tally displays'
      tdShow.appendChild(cb)

      const tdOp = document.createElement('td')
      const cbOp = document.createElement('input')
      cbOp.type = 'checkbox'
      cbOp.className = 'cam-operated'
      cbOp.checked = isOperated(cam)
      cbOp.title = 'Actively operated - messaging and acknowledgements'
      tdOp.appendChild(cbOp)

      const tdInput = document.createElement('td')
      tdInput.textContent = cam.input

      const tdName = document.createElement('td')
      tdName.textContent = cam.name || ('Input ' + cam.input)

      tr.append(tdShow, tdOp, tdInput, tdName)
      body.appendChild(tr)
    }
  }

  function collectCameras () {
    const rows = $('camBody').querySelectorAll('tr[data-input]')
    const cams = []
    for (const tr of rows) {
      cams.push({
        input: Number(tr.dataset.input),
        enabled: tr.querySelector('.cam-enabled').checked,
        operated: tr.querySelector('.cam-operated').checked
      })
    }
    return cams
  }

  function operatedCameras () {
    return (state.cameras || []).filter((c) => isOperated(c))
  }

  function renderTargets () {
    const sel = $('msgTarget')
    const prev = sel.value
    sel.innerHTML = ''

    const opts = [{ value: 'all', label: '0 · All cameras' }]
    for (const c of operatedCameras()) {
      opts.push({ value: String(c.input), label: `${c.input} · ${c.name}` })
    }

    for (const o of opts) {
      const opt = document.createElement('option')
      opt.value = o.value
      opt.textContent = o.label
      sel.appendChild(opt)
    }

    if (prev) sel.value = prev
  }

  let flashTimer = null
  function flashTarget () {
    const sel = $('msgTarget')
    sel.style.boxShadow = '0 0 0 2px #5a86b8'
    clearTimeout(flashTimer)
    flashTimer = setTimeout(() => { sel.style.boxShadow = '' }, 300)
  }
  function isTyping (el) {
    if (!el) return false
    const tag = el.tagName
    return tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT' || el.isContentEditable
  }

  const CAPTURE_DEBOUNCE_MS = 400
  let captureActive = false
  let captureBuf = ''
  let captureTimer = null

  function cancelCapture () {
    captureActive = false
    captureBuf = ''
    clearTimeout(captureTimer)
    captureTimer = null
  }

  function findOperatedByInput (n) {
    return operatedCameras().find((c) => Number(c.input) === n)
  }

  function selectTargetByInput (n) {
    const sel = $('msgTarget')
    if (n === 0) {
      sel.value = 'all'
      showTab('comms')
      flashTarget()
      return true
    }
    if (!findOperatedByInput(n)) return false
    sel.value = String(n)
    if (sel.value !== String(n)) return false
    showTab('comms')
    flashTarget()
    return true
  }

  function commitCapture () {
    const buf = captureBuf
    cancelCapture()
    if (!buf) return
    const n = Number(buf)
    if (!Number.isFinite(n)) return
    selectTargetByInput(n)
  }

  function scheduleCaptureCommit () {
    clearTimeout(captureTimer)
    captureTimer = setTimeout(commitCapture, CAPTURE_DEBOUNCE_MS)
  }

  document.addEventListener('keydown', (e) => {
    if (e.altKey || e.ctrlKey || e.metaKey || e.shiftKey) return

    if (e.code === 'Backquote') {
      e.preventDefault()
      if (captureActive) {
        cancelCapture()
      } else {
        captureActive = true
        captureBuf = ''
        clearTimeout(captureTimer)
        captureTimer = null
      }
      return
    }

    if (captureActive) {
      if (e.code === 'Escape') {
        e.preventDefault()
        cancelCapture()
        return
      }
      const m = /^(?:Digit|Numpad)([0-9])$/.exec(e.code)
      if (m) {
        e.preventDefault()
        captureBuf += m[1]
        scheduleCaptureCommit()
        return
      }
      cancelCapture()
      return
    }

    if (isTyping(document.activeElement)) return

    if (e.code === 'KeyC') {
      e.preventDefault()
      send({ type: 'clearChat' })
      showTab('comms')
    }
  })

  function nameFor (key) {
    if (key === 'all' || key == null) return 'All cameras'
    const c = state.cameras.find((c) => String(c.input) === String(key))
    return c ? c.name : ('Input ' + key)
  }

  function formatTime (ts) {
    try {
      return new Date(ts).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', second: '2-digit' })
    } catch {
      return ''
    }
  }

  function ackLabel (m) {
    const acked = m.ackedBy || []
    if (m.camera === 'all') {
      const operated = operatedCameras().map((c) => Number(c.input))
      const done = operated.filter((id) => acked.includes(id))
      const waiting = operated.filter((id) => !acked.includes(id))
      const total = operated.length
      const count = done.length
      const pending = total === 0 ? acked.length === 0 : count < total
      const text = total === 0
        ? (acked.length ? `✓ ${acked.length}` : '0/0')
        : (pending ? `${count}/${total}` : `✓ ${count}/${total}`)
      const tipParts = []
      if (waiting.length) tipParts.push('Waiting: ' + waiting.map(nameFor).join(', '))
      if (done.length) tipParts.push('Acked: ' + done.map(nameFor).join(', '))
      return {
        text,
        pending,
        title: tipParts.join(' · ') || 'No operated cameras',
        waiting: waiting.map(nameFor),
        ackedNames: done.map(nameFor)
      }
    }
    if (acked.length) {
      return { text: '✓ Acknowledged', pending: false, title: 'Acknowledged', waiting: [], ackedNames: [] }
    }
    return { text: 'Waiting…', pending: true, title: 'Waiting for acknowledgement', waiting: [], ackedNames: [] }
  }

  function renderChat () {
    const log = $('adminChatLog')
    const list = state.chat || []

    log.innerHTML = ''
    if (!list.length) {
      const empty = document.createElement('div')
      empty.className = 'empty'
      empty.textContent = 'No messages yet. Send one below.'
      log.appendChild(empty)
      return
    }

    for (const m of list) {
      const el = document.createElement('div')
      const fromOp = m.from === 'operator'
      el.className = 'chatline ' + (fromOp ? 'operator' : 'controller')

      const meta = document.createElement('div')
      meta.className = 'meta'

      const who = document.createElement('span')
      who.className = 'who'
      if (fromOp) {
        who.textContent = nameFor(m.operatorCamera)
      } else {
        const target = m.camera === 'all' ? 'Everyone' : ('→ ' + nameFor(m.camera))
        who.textContent = 'Controller · ' + target
      }
      meta.appendChild(who)

      const time = document.createElement('span')
      time.textContent = formatTime(m.createdAt)
      meta.appendChild(time)

      if (!fromOp) {
        const ack = ackLabel(m)
        const badge = document.createElement('span')
        badge.className = 'ack-badge' + (ack.pending ? ' pending-ack' : '')
        badge.textContent = ack.text
        if (ack.title) badge.title = ack.title
        meta.appendChild(badge)
        if (ack.pending) el.classList.add('pending')

        if (m.camera === 'all' && (ack.waiting.length || ack.ackedNames.length)) {
          const details = document.createElement('details')
          details.className = 'ack-details'
          const summary = document.createElement('summary')
          summary.textContent = 'Who'
          details.appendChild(summary)

          if (ack.waiting.length) {
            const wait = document.createElement('div')
            wait.className = 'ack-list waiting'
            wait.innerHTML = '<strong>Waiting</strong>'
            const ul = document.createElement('ul')
            for (const n of ack.waiting) {
              const li = document.createElement('li')
              li.textContent = n
              ul.appendChild(li)
            }
            wait.appendChild(ul)
            details.appendChild(wait)
          }
          if (ack.ackedNames.length) {
            const done = document.createElement('div')
            done.className = 'ack-list acked'
            done.innerHTML = '<strong>Acknowledged</strong>'
            const ul = document.createElement('ul')
            for (const n of ack.ackedNames) {
              const li = document.createElement('li')
              li.textContent = n
              ul.appendChild(li)
            }
            done.appendChild(ul)
            details.appendChild(done)
          }
          meta.appendChild(details)
        }
      }

      el.appendChild(meta)

      const body = document.createElement('div')
      body.className = 'body'
      body.textContent = m.text
      el.appendChild(body)

      log.appendChild(el)
    }

    requestAnimationFrame(() => { log.scrollTop = log.scrollHeight })
  }

  /* ---------------- Connect (LAN IPs + QR) ---------------- */
  let lastConnectKey = ''
  function renderConnect () {
    const host = $('connectAddresses')
    if (!host) return

    const ips = Array.isArray(state.lanIps) ? state.lanIps : []
    const port = Number(state.port) || (location.port ? Number(location.port) : (location.protocol === 'https:' ? 443 : 80))
    const key = ips.join(',') + ':' + port
    if (key === lastConnectKey) return
    lastConnectKey = key

    host.innerHTML = ''
    if (!ips.length) {
      const empty = document.createElement('p')
      empty.className = 'muted'
      empty.textContent = 'No LAN IPv4 addresses found. Other devices may not be able to reach this host.'
      host.appendChild(empty)
      return
    }

    if (typeof QRCode !== 'function') {
      const warn = document.createElement('p')
      warn.className = 'muted'
      warn.textContent = 'QR library failed to load. Admin URLs are listed below.'
      host.appendChild(warn)
    }

    for (const ip of ips) {
      const url = `http://${ip}:${port}/admin`
      const row = document.createElement('div')
      row.className = 'connect-item'

      const qrWrap = document.createElement('div')
      qrWrap.className = 'connect-qr'
      row.appendChild(qrWrap)

      const info = document.createElement('div')
      info.className = 'connect-info'

      const ipLabel = document.createElement('div')
      ipLabel.className = 'connect-ip'
      ipLabel.textContent = ip
      info.appendChild(ipLabel)

      const link = document.createElement('a')
      link.className = 'connect-url'
      link.href = url
      link.target = '_blank'
      link.rel = 'noopener'
      link.textContent = url
      info.appendChild(link)

      row.appendChild(info)
      host.appendChild(row)

      if (typeof QRCode === 'function') {
        new QRCode(qrWrap, {
          text: url,
          width: 148,
          height: 148,
          colorDark: '#1a1a1a',
          colorLight: '#ffffff',
          correctLevel: QRCode.CorrectLevel.M
        })
      }
    }
  }

  /* ---------------- Tabs ---------------- */
  function showTab (name) {
    document.querySelectorAll('.tab-link').forEach((a) => {
      a.classList.toggle('active', a.dataset.tab === name)
    })
    document.querySelectorAll('.tab-panel').forEach((p) => {
      p.classList.toggle('is-active', p.id === 'tab-' + name)
    })
    try { localStorage.setItem('adminTab', name) } catch { /* ignore */ }
  }
  document.querySelectorAll('.tab-link').forEach((a) => {
    a.onclick = (e) => { e.preventDefault(); showTab(a.dataset.tab) }
  })
  try {
    const savedTab = localStorage.getItem('adminTab')
    if (savedTab) showTab(savedTab)
  } catch { /* ignore */ }

  /* ---------------- Theme toggle ---------------- */
  function applyThemeLabel () {
    const dark = document.documentElement.classList.contains('dark')
    $('themeToggle').textContent = dark ? '☀ Light' : '🌙 Dark'
  }
  $('themeToggle').onclick = (e) => {
    e.preventDefault()
    const dark = document.documentElement.classList.toggle('dark')
    try { localStorage.setItem('adminTheme', dark ? 'dark' : 'light') } catch { /* ignore */ }
    applyThemeLabel()
  }
  applyThemeLabel()

  /* ---------------- Events ---------------- */
  try {
    const savedIp = localStorage.getItem('atemIp')
    if (savedIp && !$('ip').value) $('ip').value = savedIp
  } catch { /* ignore */ }

  function doConnect () {
    const ip = $('ip').value.trim()
    try { localStorage.setItem('atemIp', ip) } catch { /* ignore */ }
    send({ type: 'connectAtem', ip })
  }

  $('connectBtn').onclick = doConnect
  $('disconnectBtn').onclick = () => send({ type: 'disconnectAtem' })
  $('ip').addEventListener('keydown', (e) => { if (e.key === 'Enter') doConnect() })
  $('ip').addEventListener('change', () => {
    try { localStorage.setItem('atemIp', $('ip').value.trim()) } catch { /* ignore */ }
  })
  $('meIndex').onchange = () => send({ type: 'setMe', meIndex: Number($('meIndex').value) })

  $('saveCamsBtn').onclick = () => send({ type: 'saveCameras', cameras: collectCameras() })

  function doSend () {
    const text = $('msgText').value.trim()
    if (!text) return
    send({ type: 'sendChat', from: 'controller', camera: $('msgTarget').value, text })
    $('msgText').value = ''
  }
  $('sendMsgBtn').onclick = doSend
  $('msgText').addEventListener('keydown', (e) => { if (e.key === 'Enter') doSend() })
  $('clearAllBtn').onclick = () => send({ type: 'clearChat' })

  connect()
})()
