// The web remote is served from the same host:port as the WebSocket.
import { describe, it, before, after } from 'node:test'
import assert from 'node:assert/strict'
import { startTarget } from './harness.mjs'

describe('static web remote', () => {
  let t
  before(async () => { t = await startTarget() })
  after(async () => { await t.stop() })

  it('serves the tally page at /', async () => {
    const res = await fetch(t.httpUrl + '/')
    assert.equal(res.status, 200)
    assert.match(res.headers.get('content-type'), /text\/html/)
    const html = await res.text()
    assert.match(html, /id="view"/, 'camera selector present')
    assert.match(html, /src="tally\.js"/, 'loads tally.js')
  })

  const assets = [
    ['/tally.js', /javascript/],
    ['/style.css', /text\/css/],
    ['/site.webmanifest', /(manifest\+json|application\/json|octet-stream)/],
    ['/icons/icon-192.png', /image\/png/],
    ['/icons/apple-touch-icon.png', /image\/png/],
    ['/icons/favicon.ico', /(icon|octet-stream)/]
  ]
  for (const [p, type] of assets) {
    it(`serves ${p}`, async () => {
      const res = await fetch(t.httpUrl + p)
      assert.equal(res.status, 200)
      assert.match(res.headers.get('content-type') || '', type)
      await res.arrayBuffer()
    })
  }

  it('returns 404 for unknown paths', async () => {
    const res = await fetch(t.httpUrl + '/definitely-not-here.txt')
    assert.equal(res.status, 404)
    await res.arrayBuffer()
  })
})
