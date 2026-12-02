// Protocol v2 (2.0 only): additive messages a v1 remote never sees.
import { describe, it, before, after } from 'node:test'
import assert from 'node:assert/strict'
import { startTarget, isLegacy, sleep } from './harness.mjs'

describe('protocol v2', { skip: isLegacy && 'v2 is new in 2.0' }, () => {
  let t
  before(async () => { t = await startTarget() })
  after(async () => { await t.stop() })

  it('serves heartbeat.js and the page loads it', async () => {
    const res = await fetch(t.httpUrl + '/heartbeat.js')
    assert.equal(res.status, 200)
    assert.match(res.headers.get('content-type'), /javascript/)
    await res.arrayBuffer()
    const html = await (await fetch(t.httpUrl + '/')).text()
    assert.ok(html.indexOf('src="heartbeat.js"') < html.indexOf('src="tally.js"'), 'heartbeat.js loads first')
  })

  it('after hello the server sends hb about once a second', async () => {
    const c = await t.client()
    await c.waitFor('tally')
    c.send({ v: 2, type: 'hello', clientId: 'contract-test', caps: ['heartbeat'], stationNumber: 2 })
    const first = await c.waitFor('hb', () => true, { timeout: 1500 })
    assert.equal(first.v, 2)
    assert.equal(typeof first.t, 'number')
    await sleep(2200)
    const count = c.messages.filter((m) => m.type === 'hb').length
    assert.ok(count >= 3 && count <= 5, `got ${count} heartbeats in ~2.2 s`)
  })

  it('v1 clients (no hello) never receive v2 messages', async () => {
    const c = await t.client()
    await c.waitFor('tally')
    await sleep(1500)
    assert.ok(c.messages.every((m) => m.v === undefined), 'only v1 messages')
  })

  it('station and audio.ready are accepted without side effects for others', async () => {
    const watcher = await t.client()
    await watcher.waitFor('tally')
    const s = watcher.mark()
    const c = await t.client()
    await c.waitFor('tally')
    c.send({ v: 2, type: 'hello', clientId: 'x' })
    c.send({ v: 2, type: 'station', stationNumber: 3 })
    c.send({ v: 2, type: 'audio.ready', ready: true })
    c.send({ type: 'sendChat', from: 'operator', operatorCamera: 3, text: 'probe v2' })
    await watcher.waitFor('chat', (m) => m.chat.some((x) => x.text === 'probe v2'), { since: s })
    assert.equal(c.closed, undefined)
  })

  it('the admin can assign a station to a v2 remote', async () => {
    const c = await t.client()
    await c.waitFor('tally')
    c.send({ v: 2, type: 'hello', clientId: 'assign-me', stationNumber: null })
    await c.waitFor('hb')
    await sleep(100) // let the core register the hello
    t.admin.assignStation('assign-me', 2)
    const m = await c.waitFor('station.assign')
    assert.equal(m.v, 2)
    assert.equal(m.stationNumber, 2)
    t.admin.assignStation('assign-me', null)
    const back = await c.waitFor('station.assign', (x) => x.stationNumber === null, { since: c.messages.indexOf(m) + 1 })
    assert.equal(back.stationNumber, null)
  })

  it('a kicked v2 remote is told before the socket closes', async () => {
    const c = await t.client()
    await c.waitFor('tally')
    c.send({ v: 2, type: 'hello', clientId: 'kick-me' })
    await c.waitFor('hb')
    await sleep(100)
    t.admin.kick('kick-me')
    await c.waitFor('kicked')
    const deadline = Date.now() + 4000
    while (!c.closed && Date.now() < deadline) await sleep(50)
    assert.equal(c.closed, true)
  })

  it('with no switcher, stations bound to it show "unknown", never "off"', async () => {
    const c = await t.client()
    const m = await c.waitFor('tally')
    assert.ok(m.cameras.length > 0)
    for (const cam of m.cameras) assert.equal(cam.state, 'unknown')
  })
})
