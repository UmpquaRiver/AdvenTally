// E2E: the real web remote (web/) in real browsers, served by the C++ core
// in --test-mode, with the ATEM simulator as the switcher.
//   ADVENTALLY_CORE_BIN  path to the AdvenTally executable (required)
//   E2E_BROWSERS         comma list, default "chromium" (CI adds webkit)
import { defineConfig, devices } from '@playwright/test'

// The harness picks its server from this; E2E always tests the C++ core.
process.env.ADVENTALLY_TARGET ||= 'core'

const wanted = (process.env.E2E_BROWSERS || 'chromium').split(',').map((s) => s.trim())
const all = {
  chromium: { name: 'chromium', use: { ...devices['Pixel 7'] } },
  webkit: { name: 'webkit', use: { ...devices['iPhone 15'] } }
}

export default defineConfig({
  testDir: '.',
  testMatch: '*.spec.mjs',
  // Every test starts its own core + simulator on fixed UDP 9910: one at a time.
  workers: 1,
  fullyParallel: false,
  timeout: 60_000,
  expect: { timeout: 8_000 },
  reporter: process.env.CI ? [['list'], ['html', { open: 'never' }]] : 'list',
  use: { trace: 'retain-on-failure' },
  projects: wanted.map((b) => all[b]).filter(Boolean)
})
