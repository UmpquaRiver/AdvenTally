// 2.0 behaviour: the web remote has no admin powers. v1 allowed any browser
// to reconfigure the server, so these tests are skipped for the legacy target.
import { describe, it, before, after } from 'node:test'
import assert from 'node:assert/strict'
import { startTarget, isLegacy, waitForChat } from './harness.mjs'

describe('web clients cannot perform admin actions', { skip: isLegacy && 'v1 allows admin commands from any client (fixed in 2.0)' }, () => {
  let t, c
  before(async () => {
    t = await startTarget()
    c = await t.client()
    await c.waitFor('tally')
  })
  after(async () => { await t.stop() })

  it('ignores saveCameras / setMe / connectAtem / disconnectAtem / clearChat / controller chat', async () => {
    const before = c.latest('status')
    c.send({ type: 'saveCameras', cameras: [{ input: 2, enabled: false, operated: false }] })
    c.send({ type: 'setMe', meIndex: 3 })
    c.send({ type: 'connectAtem', ip: '203.0.113.9' })
    c.send({ type: 'disconnectAtem' })
    c.send({ type: 'sendChat', from: 'controller', camera: 'all', text: 'spoofed admin' })
    c.send({ type: 'clearChat' })
    c.send({ type: 'sendChat', from: 'operator', operatorCamera: 2, text: 'probe' })
    const m = await waitForChat(c, (chat) => chat.some((x) => x.text === 'probe'))
    assert.ok(!m.chat.some((x) => x.text === 'spoofed admin'))
    const after = c.latest('status')
    assert.deepEqual(after.cameras, before.cameras)
  })

  it('does not serve the old browser admin', async () => {
    const res = await fetch(t.httpUrl + '/admin')
    assert.equal(res.status, 404)
    await res.arrayBuffer()
  })
})
