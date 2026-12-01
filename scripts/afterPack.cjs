'use strict'

const fs = require('node:fs')
const path = require('node:path')

/**
 * electron-builder sometimes leaves Resources/icon.icns while Info.plist
 * references CFBundleIconFile = productName. Ensure both names exist.
 */
exports.default = async function afterPack (context) {
  if (context.electronPlatformName !== 'darwin') return

  const productName = context.packager.appInfo.productFilename
  const res = path.join(context.appOutDir, `${productName}.app`, 'Contents', 'Resources')
  const from = path.join(res, 'icon.icns')
  const to = path.join(res, `${productName}.icns`)

  if (fs.existsSync(from) && !fs.existsSync(to)) {
    fs.copyFileSync(from, to)
  }
}
