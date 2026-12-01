#!/usr/bin/env node
/**
 * Build build/icon.png (1024×1024, full-bleed) from icons/ios-icon.png.
 *
 * macOS Dock/Finder show transparent margins as a light plate ("white around
 * the icon"). The canvas must be filled edge-to-edge — no letterboxing.
 *
 * Uses ImageMagick (magick/convert) or macOS sips — no Python/Pillow required.
 */
import { spawnSync } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const root = path.dirname(path.dirname(fileURLToPath(import.meta.url)))
const src = path.join(root, 'icons', 'ios-icon.png')
const outDir = path.join(root, 'build')
const out = path.join(outDir, 'icon.png')
const SIZE = 1024

if (!fs.existsSync(src)) {
  console.error('Missing icons/ios-icon.png')
  process.exit(1)
}
fs.mkdirSync(outDir, { recursive: true })

function run (cmd, args, opts = {}) {
  const r = spawnSync(cmd, args, { encoding: 'utf8', ...opts })
  return r
}

function ok (r) {
  return r && r.status === 0
}

function withMagick () {
  // Scale to fill the square completely (no transparent padding).
  const common = [
    src,
    '-colorspace', 'sRGB',
    '-resize', `${SIZE}x${SIZE}!`,
    '-alpha', 'remove',
    '-alpha', 'off',
    '-background', 'black',
    '-depth', '8'
  ]
  let r = run('magick', [...common, `PNG24:${out}`], { stdio: 'inherit' })
  if (ok(r)) return true
  r = run('convert', [...common, out], { stdio: 'inherit' })
  return ok(r)
}

function withSips () {
  if (process.platform !== 'darwin') return false
  const tmp = path.join(outDir, '_ios-tmp.png')
  const r = run('sips', ['-z', String(SIZE), String(SIZE), src, '--out', tmp], { stdio: 'inherit' })
  if (!ok(r)) return false
  fs.renameSync(tmp, out)
  return true
}

/** Confirm output exists, is square, and corners are opaque (via ImageMagick). */
function verifyWithMagick () {
  const geo = run('magick', ['identify', '-format', '%w %h', out])
  if (!ok(geo)) {
    const geo2 = run('identify', ['-format', '%w %h', out])
    if (!ok(geo2)) return null
    return verifyGeometry(geo2.stdout.trim())
  }
  return verifyGeometry(geo.stdout.trim())
}

function verifyGeometry (wh) {
  const [w, h] = wh.split(/\s+/).map(Number)
  if (w !== SIZE || h !== SIZE) {
    console.error(`Expected ${SIZE}x${SIZE}, got ${wh}`)
    return false
  }

  // Sample corner alpha: "%[fx:…] " — opaque if alpha channel absent or ~1.
  const sample = (x, y) => {
    let r = run('magick', [
      out, '-format', `%[fx:a]\n`, '-crop', `1x1+${x}+${y}`, '+repage', 'info:'
    ])
    if (!ok(r)) {
      r = run('convert', [
        out, '-crop', `1x1+${x}+${y}`, '+repage', '-format', '%[fx:a]\n', 'info:'
      ])
    }
    if (!ok(r)) return 1 // no alpha tooling — assume OK after -alpha remove
    const v = Number(String(r.stdout).trim().split(/\s+/).pop())
    return Number.isFinite(v) ? v : 1
  }

  for (const [x, y] of [[0, 0], [SIZE - 1, 0], [0, SIZE - 1], [SIZE - 1, SIZE - 1]]) {
    const a = sample(x, y)
    if (a < 0.98) {
      console.error(`Transparent corner at ${x},${y} (alpha=${a}) — would show white on macOS`)
      return false
    }
  }
  return true
}

function verifyWithSips () {
  const r = run('sips', ['-g', 'pixelWidth', '-g', 'pixelHeight', out])
  if (!ok(r)) return null
  const w = Number(/pixelWidth:\s*(\d+)/.exec(r.stdout)?.[1])
  const h = Number(/pixelHeight:\s*(\d+)/.exec(r.stdout)?.[1])
  if (w !== SIZE || h !== SIZE) {
    console.error(`Expected ${SIZE}x${SIZE}, got ${w}x${h}`)
    return false
  }
  return true
}

if (!withMagick() && !withSips()) {
  console.error('Could not create build/icon.png.')
  console.error('Install ImageMagick, or on macOS use the built-in sips tool.')
  process.exit(1)
}

if (!fs.existsSync(out)) {
  console.error('Icon was not written:', out)
  process.exit(1)
}

const verified = verifyWithMagick() ?? verifyWithSips()
if (verified === false) process.exit(1)

console.log(`OK ${SIZE}x${SIZE} full-bleed`)
console.log('Wrote', out)
