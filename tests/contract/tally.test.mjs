// Tally follows the switcher (driven through the ATEM simulator).
import { describe, it, before, after } from 'node:test'
import assert from 'node:assert/strict'
import { startTarget, tallyStates } from './harness.mjs'

describe('tally', () => {
  let t, a, b
  before(async () => {
    t = await startTarget({ withMixer: true })
    a = await t.client()
    b = await t.client()
  })
  after(async () => { await t.stop() })

  it('shows program and preview from the mixer', async () => {
    // Simulator starts with PGM 2, PVW 3.
    const m = await a.waitFor('tally', (m) => tallyStates(m)[2] === 'program', { timeout: 8000 })
    assert.deepEqual(tallyStates(m), { 1: 'off', 2: 'program', 3: 'preview' })
    assert.equal(m.transition, false)
  })

  it('a cut reaches every connected client', async () => {
    const sa = a.mark()
    const sb = b.mark()
    t.sim.cut()
    const want = (m) => tallyStates(m)[3] === 'program' && tallyStates(m)[2] === 'preview'
    await a.waitFor('tally', want, { since: sa })
    await b.waitFor('tally', want, { since: sb })
  })

  it('a camera goes live the moment a transition starts', async () => {
    // PGM 3, PVW 2. Start an auto transition towards 2.
    const s = a.mark()
    t.sim.setInTransition(true)
    const m = await a.waitFor('tally', (m) => m.transition === true, { since: s })
    assert.equal(tallyStates(m)[2], 'program', 'incoming source is already live')
    assert.equal(tallyStates(m)[3], 'program', 'outgoing source is still live')

    const s2 = a.mark()
    t.sim.setInTransition(false)
    await a.waitFor('tally', (m) => m.transition === false, { since: s2 })
  })

  it('hidden cameras never appear, even when live', async () => {
    const s = a.mark()
    t.sim.setProgram(4) // "Camera 3" is configured hidden
    t.sim.setPreview(1)
    const m = await a.waitFor('tally', (m) => tallyStates(m)[1] === 'preview', { since: s })
    assert.equal(tallyStates(m)[4], undefined)
    assert.ok(Object.values(tallyStates(m)).every((st) => st !== 'program'))
  })

  it('a newly discovered mixer input is not shown on tally until enabled', async () => {
    const s = a.mark()
    t.sim.setProgram(5) // "Spare" exists on the mixer but not in config
    t.sim.setPreview(2)
    const m = await a.waitFor('tally', (m) => tallyStates(m)[2] === 'preview', { since: s })
    assert.equal(tallyStates(m)[5], undefined)
    assert.ok(Object.values(tallyStates(m)).every((st) => st !== 'program'))
  })

  it('enabling a camera adds it to tally for everyone', async () => {
    const s = b.mark()
    t.admin.setCameras([
      { input: 1, enabled: true, operated: false },
      { input: 2, enabled: true, operated: true },
      { input: 3, enabled: true, operated: true },
      { input: 4, enabled: true, operated: true },
      { input: 5, enabled: false, operated: false }
    ])
    const m = await b.waitFor('tally', (m) => tallyStates(m)[4] !== undefined, { since: s })
    assert.equal(tallyStates(m)[4], 'off')
    await b.waitFor('status', (st) => st.cameras.find((c) => c.input === 4)?.enabled === true, { since: s })
  })

  it('renaming an input on the mixer renames it on tally', async () => {
    const s = a.mark()
    t.sim.renameInput(2, 'Jib')
    await a.waitFor('status', (st) => st.cameras.find((c) => c.input === 2)?.name === 'Jib', { since: s, timeout: 6000 })
  })

  it('when the mixer is lost no camera stays red or green, and tally recovers', { timeout: 30000 }, async () => {
    const s0 = a.mark()
    t.sim.setProgram(2)
    t.sim.setPreview(3)
    await a.waitFor('tally', (m) => tallyStates(m)[2] === 'program' && tallyStates(m)[3] === 'preview', { since: s0 })

    const s = a.mark()
    t.sim.goSilent()
    const lost = await a.waitFor('tally',
      (m) => m.cameras.every((c) => c.state === 'off' || c.state === 'unknown'),
      { since: s, timeout: 12000 })
    assert.ok(lost.cameras.every((c) => c.state !== 'program' && c.state !== 'preview'))

    const s2 = a.mark()
    t.sim.resume()
    await a.waitFor('tally', (m) => tallyStates(m)[2] === 'program', { since: s2, timeout: 15000 })
  })
})
