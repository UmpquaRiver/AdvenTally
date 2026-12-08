// Push-to-talk on the real web remote: the operator turns audio on, the
// core talks with a test tone over WebRTC, and only the targeted remotes
// receive it and show the talk banner.
import { test, expect } from '@playwright/test'
import { startTarget } from '../contract/harness.mjs'

const packets = (page) => page.evaluate(async () => (await window.AdvAudio.stats()).packetsReceived)

test.describe('push-to-talk', () => {
  let t
  test.beforeEach(async () => { t = await startTarget({ withMixer: true }) })
  test.afterEach(async () => { await t.stop() })

  test('audio on, talk to everyone, then to one station', async ({ page }) => {
    await page.goto(t.httpUrl + '/')
    await expect(page.locator('#grid .tile').first()).toBeVisible()
    const banner = page.locator('#talkBanner')

    await page.locator('#audioBtn').click()
    await expect(page.locator('#audioBtn')).toHaveText(/Audio on/, { timeout: 15_000 })
    await expect(page.locator('#audioHint')).toBeVisible()

    // Everyone: the all-cameras view hears it.
    t.admin.talk(true)
    await expect(banner).toBeVisible()
    await expect(banner).toHaveText(/Controller talking/)
    await expect.poll(() => packets(page), { timeout: 10_000 }).toBeGreaterThan(25)
    t.admin.talk(false)
    await expect(banner).toBeHidden()

    // Station 2 only: not this remote while it shows all cameras...
    t.admin.talk(true, [2])
    await page.waitForTimeout(800)
    const before = await packets(page)
    await page.waitForTimeout(800)
    expect(await packets(page)).toBe(before)
    await expect(banner).toBeHidden()

    // ...but as soon as it shows station 2.
    await page.locator('#view').selectOption('2')
    await expect(banner).toBeVisible()
    await expect.poll(() => packets(page), { timeout: 10_000 }).toBeGreaterThan(before + 25)
    t.admin.talk(false)
    await expect(banner).toBeHidden()
  })

  test('talk without audio on shows the banner with a hint', async ({ page }) => {
    await page.goto(t.httpUrl + '/')
    await expect(page.locator('#grid .tile').first()).toBeVisible()
    t.admin.talk(true)
    await expect(page.locator('#talkBanner')).toHaveText(/tap 🔈 Audio to listen/)
    t.admin.talk(false)
    await expect(page.locator('#talkBanner')).toBeHidden()
  })
})
