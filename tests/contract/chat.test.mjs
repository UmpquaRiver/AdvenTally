// Text messaging between the admin and operated cameras, including acknowledgements.
import { describe, it, before, after, beforeEach } from 'node:test'
import assert from 'node:assert/strict'
import { startTarget, currentChat, waitForChat } from './harness.mjs'

const has = (text) => (chat) => chat.some((x) => x.text === text)
const find = (chat, text) => chat.find((x) => x.text === text)

describe('chat', () => {
  let t, op2, op3, viewer, all
  // Per-client message index taken after the beforeEach clear, so a test only
  // ever looks at broadcasts caused by its own actions.
  const since = new Map()
  const after_ = (c) => ({ since: since.get(c) })

  before(async () => {
    t = await startTarget()
    op2 = await t.client() // operator on Camera 1 (input 2, operated)
    op3 = await t.client() // operator on Camera 2 (input 3, operated)
    viewer = await t.client() // "All cameras" view
    all = [op2, op3, viewer]
    await Promise.all(all.map((c) => c.waitFor('tally')))
  })
  after(async () => { await t.stop() })

  beforeEach(async () => {
    const marks = all.map((c) => c.mark())
    t.admin.clearChat()
    await Promise.all(all.map((c, i) => c.waitFor('chat', (m) => m.chat.length === 0, { since: marks[i] })))
    for (const c of all) since.set(c, c.mark())
  })

  describe('operator → admin', () => {
    it('an operated camera can send; everyone receives the full entry', async () => {
      op2.send({ type: 'sendChat', from: 'operator', operatorCamera: 2, text: '  need a battery  ' })
      const m = await waitForChat(viewer, has('need a battery'), after_(viewer))
      const e = find(m.chat, 'need a battery')
      assert.equal(e.text, 'need a battery', 'text is trimmed')
      assert.equal(e.from, 'operator')
      assert.equal(e.operatorCamera, 2)
      assert.equal(e.camera, null)
      assert.equal(typeof e.id, 'number')
      assert.equal(typeof e.createdAt, 'number')
      assert.ok(Math.abs(e.createdAt - Date.now()) < 60_000, 'createdAt is epoch ms')
      assert.deepEqual(e.ackedBy, [])
      await waitForChat(op3, has('need a battery'), after_(op3))
    })

    it('text is limited to 200 characters', async () => {
      op2.send({ type: 'sendChat', from: 'operator', operatorCamera: 2, text: 'x'.repeat(500) })
      const m = await waitForChat(viewer, (chat) => chat.length === 1, after_(viewer))
      assert.equal(m.chat[0].text.length, 200)
    })

    it('rejects empty text, non-operated and unknown cameras; hidden-but-operated may send', async () => {
      op2.send({ type: 'sendChat', from: 'operator', operatorCamera: 2, text: '   ' })
      op2.send({ type: 'sendChat', from: 'operator', operatorCamera: 1, text: 'from not-operated' })
      op2.send({ type: 'sendChat', from: 'operator', operatorCamera: 99, text: 'from unknown camera' })
      op2.send({ type: 'sendChat', from: 'operator', text: 'no camera' })
      // Input 4 is hidden from tally but operated: messaging is allowed.
      op2.send({ type: 'sendChat', from: 'operator', operatorCamera: 4, text: 'probe' })
      const m = await waitForChat(viewer, has('probe'), after_(viewer))
      assert.deepEqual(m.chat.map((x) => x.text), ['probe'])
    })
  })

  describe('admin → operators', () => {
    it('a targeted message reaches every client with its target', async () => {
      t.admin.sendChat(3, 'pan left')
      const m = await waitForChat(op3, has('pan left'), after_(op3))
      const e = find(m.chat, 'pan left')
      assert.equal(e.from, 'controller')
      assert.equal(Number(e.camera), 3)
      assert.equal(e.operatorCamera, null)
      assert.deepEqual(e.ackedBy, [])
      await waitForChat(op2, has('pan left'), after_(op2))
    })

    it('a message to everyone has camera "all"', async () => {
      t.admin.sendChat('all', 'standby')
      const m = await waitForChat(viewer, has('standby'), after_(viewer))
      assert.equal(find(m.chat, 'standby').camera, 'all')
    })

    it('history is included in status for newly connected clients', async () => {
      t.admin.sendChat('all', 'history check')
      await waitForChat(viewer, has('history check'), after_(viewer))
      const late = await t.client()
      const s = await late.waitFor('status')
      assert.ok(has('history check')(s.chat))
    })
  })

  describe('acknowledgements', () => {
    it('only the targeted camera can acknowledge a targeted message', async () => {
      t.admin.sendChat(3, 'ack me')
      const { chat } = await waitForChat(viewer, has('ack me'), after_(viewer))
      const id = find(chat, 'ack me').id

      op2.send({ type: 'ackMessage', id, operatorCamera: 2 }) // wrong camera
      op3.send({ type: 'ackMessage', id, operatorCamera: 3 }) // right camera
      const m = await waitForChat(viewer, (chat) => find(chat, 'ack me')?.ackedBy.length > 0, after_(viewer))
      assert.deepEqual(find(m.chat, 'ack me').ackedBy, [3])
    })

    it('any operated camera can acknowledge an "all" message, once each', async () => {
      t.admin.sendChat('all', 'everyone ack')
      const { chat } = await waitForChat(viewer, has('everyone ack'), after_(viewer))
      const id = find(chat, 'everyone ack').id

      op2.send({ type: 'ackMessage', id, operatorCamera: 1 }) // not operated: ignored
      op2.send({ type: 'ackMessage', id, operatorCamera: 2 })
      op2.send({ type: 'ackMessage', id, operatorCamera: 2 }) // duplicate: ignored
      op3.send({ type: 'ackMessage', id, operatorCamera: 3 })
      const m = await waitForChat(viewer, (chat) => find(chat, 'everyone ack')?.ackedBy.length === 2, after_(viewer))
      assert.deepEqual([...find(m.chat, 'everyone ack').ackedBy].sort(), [2, 3])
    })

    it('operator messages and unknown ids cannot be acknowledged', async () => {
      op2.send({ type: 'sendChat', from: 'operator', operatorCamera: 2, text: 'from op' })
      const { chat } = await waitForChat(op3, has('from op'), after_(op3))
      op3.send({ type: 'ackMessage', id: find(chat, 'from op').id, operatorCamera: 3 })
      op3.send({ type: 'ackMessage', id: 987654, operatorCamera: 3 })
      // Probe: a valid ack sent by the same socket after the invalid ones.
      t.admin.sendChat('all', 'probe')
      const { chat: c2 } = await waitForChat(op3, has('probe'), after_(op3))
      op3.send({ type: 'ackMessage', id: find(c2, 'probe').id, operatorCamera: 3 })
      const m = await waitForChat(op3, (chat) => find(chat, 'probe')?.ackedBy.length === 1, after_(op3))
      assert.deepEqual(find(m.chat, 'from op').ackedBy, [], 'operator message stays un-acked')
    })
  })

  it('clearing chat empties it for everyone', async () => {
    t.admin.sendChat('all', 'soon gone')
    await Promise.all(all.map((c) => waitForChat(c, has('soon gone'), after_(c))))
    const marks = all.map((c) => c.mark())
    t.admin.clearChat()
    await Promise.all(all.map((c, i) => c.waitFor('chat', (m) => m.chat.length === 0, { since: marks[i] })))
    for (const c of all) assert.deepEqual(currentChat(c), [])
  })
})
