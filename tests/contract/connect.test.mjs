// What a freshly connected web remote receives, and the message shapes it relies on.
import { describe, it, before, after } from 'node:test'
import assert from 'node:assert/strict'
import { startTarget } from './harness.mjs'

describe('on connect', () => {
  let t, c
  before(async () => {
    t = await startTarget()
    c = await t.client()
    await c.waitFor('tally')
  })
  after(async () => { await t.stop() })

  it('sends status first, then tally', () => {
    const types = c.messages.map((m) => m.type)
    assert.ok(types.indexOf('status') >= 0, 'status received')
    assert.ok(types.indexOf('status') < types.indexOf('tally'), 'status before tally')
  })

  it('status lists every configured camera with input/name/enabled/operated', () => {
    const s = c.latest('status')
    assert.ok(Array.isArray(s.cameras))
    const byInput = Object.fromEntries(s.cameras.map((x) => [x.input, x]))
    for (const input of [1, 2, 3, 4]) {
      const cam = byInput[input]
      assert.ok(cam, `camera ${input} present`)
      assert.equal(typeof cam.input, 'number')
      assert.equal(typeof cam.name, 'string')
      assert.equal(typeof cam.enabled, 'boolean')
      assert.equal(typeof cam.operated, 'boolean')
    }
    assert.equal(byInput[1].operated, false)
    assert.equal(byInput[2].operated, true)
    assert.equal(byInput[4].enabled, false)
  })

  it('status carries the chat history array', () => {
    assert.ok(Array.isArray(c.latest('status').chat))
  })

  it('tally lists only cameras shown on tally, each with a valid state', () => {
    const tally = c.latest('tally')
    assert.equal(typeof tally.transition, 'boolean')
    assert.deepEqual(tally.cameras.map((x) => x.input).sort(), [1, 2, 3])
    for (const cam of tally.cameras) {
      assert.equal(typeof cam.name, 'string')
      assert.equal(typeof cam.operated, 'boolean')
      assert.ok(['program', 'preview', 'off', 'unknown'].includes(cam.state), `state ${cam.state}`)
    }
  })

  it('with no mixer connected, no camera is shown as live or preview', () => {
    for (const cam of c.latest('tally').cameras) {
      assert.ok(['off', 'unknown'].includes(cam.state))
    }
  })

  it('ignores malformed JSON and unknown message types without dropping the socket', async () => {
    c.send('this is not json')
    c.send({ type: 'noSuchMessageType', x: 1 })
    c.send({ notEvenAType: true })
    // Socket still works: a valid operator message is processed afterwards.
    c.send({ type: 'sendChat', from: 'operator', operatorCamera: 2, text: 'still alive' })
    await c.waitFor('chat', (m) => m.chat.some((x) => x.text === 'still alive'))
    assert.equal(c.closed, undefined)
  })
})
