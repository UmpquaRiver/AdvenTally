// The unchanged web remote, in a real browser, against the C++ core.
// Uses the contract-test harness to start the core (--test-mode) and the
// ATEM simulator, and to act as the admin.
import { test, expect } from '@playwright/test'
import { startTarget } from '../contract/harness.mjs'

/** Grid tile for a station, located by its name. */
const tile = (page, name) => page.locator('.tile', { has: page.locator('.tname', { hasText: name }) })

test.describe('with a switcher', () => {
  let t
  test.beforeEach(async () => { t = await startTarget({ withMixer: true }) })
  test.afterEach(async () => { await t.stop() })

  test('tally colours follow cuts and transitions', async ({ page }) => {
    await page.goto(t.httpUrl + '/')
    // Simulator: PGM 2 ("Camera 1"), PVW 3 ("Camera 2").
    await expect(tile(page, 'Camera 1')).toHaveClass(/program/)
    await expect(tile(page, 'Camera 2')).toHaveClass(/preview/)
    await expect(tile(page, 'Computer')).toHaveClass(/off/)
    await expect(page.locator('.tile', { hasText: 'Camera 3' })).toHaveCount(0) // hidden station

    t.sim.cut()
    await expect(tile(page, 'Camera 2')).toHaveClass(/program/)
    await expect(tile(page, 'Camera 1')).toHaveClass(/preview/)

    t.sim.setInTransition(true)
    await expect(page.locator('body')).toHaveClass(/transitioning/)
    await expect(tile(page, 'Camera 1')).toHaveClass(/program/) // incoming is live at once
    t.sim.setInTransition(false)
    await expect(page.locator('body')).not.toHaveClass(/transitioning/)
  })

  test('single-camera view: admin message is shown and acknowledged', async ({ page }) => {
    await page.goto(t.httpUrl + '/')
    await page.selectOption('#view', '2')
    await expect(page.locator('#single')).toHaveClass(/program/)
    await expect(page.locator('#sState')).toHaveText('LIVE')

    const observer = await t.client()
    await observer.waitFor('tally')
    t.admin.sendChat(2, 'Pan left')
    const card = page.locator('#sMsg .msgcard', { hasText: 'Pan left' })
    await expect(card).toBeVisible()
    await card.click()
    await observer.waitFor('chat', (m) => m.chat.some((x) => x.text === 'Pan left' && x.ackedBy.includes(2)))
    await expect(card).toHaveCount(0)
  })

  test('operator sends a message from the chat sheet', async ({ page }) => {
    await page.goto(t.httpUrl + '/')
    await page.selectOption('#view', '3')
    const observer = await t.client()
    await observer.waitFor('tally')
    await page.locator('#chatHandle').click()
    await page.locator('#chatInput').fill('Need a battery')
    await page.locator('#chatSend').click()
    const m = await observer.waitFor('chat', (m) => m.chat.some((x) => x.text === 'Need a battery'))
    const entry = m.chat.find((x) => x.text === 'Need a battery')
    expect(entry.from).toBe('operator')
    expect(entry.operatorCamera).toBe(3)
  })

  test('the admin assigns a station, then disconnects the remote until tapped', async ({ page }) => {
    await page.goto(t.httpUrl + '/')
    await expect(tile(page, 'Camera 1')).toHaveClass(/program/)
    const clientId = await page.evaluate(() => localStorage.getItem('adventallyClientId'))
    expect(clientId).toBeTruthy()

    t.admin.assignStation(clientId, 2)
    await expect(page.locator('#view')).toHaveValue('2')
    await expect(page.locator('#sState')).toHaveText('LIVE')
    t.admin.assignStation(clientId, null)
    await expect(page.locator('#view')).toHaveValue('all')

    t.admin.kick(clientId)
    await expect(page.locator('body')).toHaveClass(/kicked/)
    await expect(page.locator('#offline')).toHaveText(/Disconnected by the admin/)
    await page.waitForTimeout(2500) // it must not reconnect by itself
    await expect(page.locator('body')).toHaveClass(/kicked/)

    await page.locator('#offline').click()
    await expect(page.locator('body')).not.toHaveClass(/kicked/)
    await expect(page.locator('#offline')).toBeHidden()
    await expect(tile(page, 'Camera 1')).toHaveClass(/program/)
  })

  test('switcher lost: NO TALLY instead of stale colours, then recovery', async ({ page }) => {
    test.setTimeout(45_000)
    await page.goto(t.httpUrl + '/')
    await expect(tile(page, 'Camera 1')).toHaveClass(/program/)
    t.sim.goSilent()
    await expect(tile(page, 'Camera 1')).toHaveClass(/unknown/, { timeout: 12_000 })
    await expect(tile(page, 'Camera 1').locator('.tstate')).toHaveText('NO TALLY')
    t.sim.resume()
    await expect(tile(page, 'Camera 1')).toHaveClass(/program/, { timeout: 15_000 })
  })
})

test.describe('server liveness', () => {
  test.skip(process.platform === 'win32', 'needs SIGSTOP to freeze the server')
  let t
  test.beforeEach(async () => { t = await startTarget() })
  test.afterEach(async () => {
    try { process.kill(t.pid, 'SIGCONT') } catch { /* already running or gone */ }
    await t.stop()
  })

  test('a frozen server turns the display grey with NO SIGNAL, and it recovers', async ({ page }) => {
    await page.goto(t.httpUrl + '/')
    await expect(page.locator('.tile').first()).toBeVisible()
    await expect(page.locator('body')).not.toHaveClass(/no-signal/)
    // Wait for the first heartbeats, so the remote knows this server sends them.
    await page.waitForTimeout(1500)

    // Freeze the core: the TCP connection stays open but nothing arrives,
    // exactly like a half-open Wi-Fi link.
    process.kill(t.pid, 'SIGSTOP')
    await expect(page.locator('body')).toHaveClass(/no-signal/, { timeout: 6_000 })
    await expect(page.locator('#offline')).toBeVisible()

    process.kill(t.pid, 'SIGCONT')
    await expect(page.locator('body')).not.toHaveClass(/no-signal/, { timeout: 10_000 })
  })
})
