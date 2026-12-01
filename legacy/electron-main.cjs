'use strict'

const path = require('node:path')
const fs = require('node:fs')
const { pathToFileURL } = require('node:url')
const { app, BrowserWindow, shell, Menu } = require('electron')

// Keep the Dock icon + single instance for a proper Applications-folder app.
const gotLock = app.requestSingleInstanceLock()
if (!gotLock) {
  app.quit()
} else {
  app.on('second-instance', () => {
    if (mainWindow) {
      if (mainWindow.isMinimized()) mainWindow.restore()
      mainWindow.focus()
    }
  })
}

let mainWindow = null
let serverApi = null
let serverPort = 8080

function userConfigPath () {
  return path.join(app.getPath('userData'), 'config.json')
}

function seedUserConfig () {
  const dest = userConfigPath()
  if (fs.existsSync(dest)) return
  const bundled = path.join(__dirname, 'config.json')
  if (fs.existsSync(bundled)) {
    try {
      fs.copyFileSync(bundled, dest)
      return
    } catch { /* fall through */ }
  }
  fs.writeFileSync(dest, JSON.stringify({
    atemIp: '',
    meIndex: 0,
    cameras: []
  }, null, 2))
}

async function bootServer () {
  seedUserConfig()
  const serverPath = path.join(__dirname, 'server.js')
  serverApi = await import(pathToFileURL(serverPath).href)
  serverApi.setConfigPath(userConfigPath())
  const { port } = await serverApi.startServer({
    host: process.env.HOST || '0.0.0.0',
    port: Number(process.env.PORT) || 8080,
    quiet: false
  })
  serverPort = port
  return port
}

function createWindow (port) {
  mainWindow = new BrowserWindow({
    width: 1180,
    height: 820,
    minWidth: 800,
    minHeight: 560,
    title: 'AdvenTally',
    show: false,
    webPreferences: {
      nodeIntegration: false,
      contextIsolation: true,
      sandbox: true
    }
  })

  mainWindow.once('ready-to-show', () => mainWindow.show())
  mainWindow.loadURL(`http://127.0.0.1:${port}/admin`)

  // External links (if any) open in the system browser.
  mainWindow.webContents.setWindowOpenHandler(({ url }) => {
    shell.openExternal(url)
    return { action: 'deny' }
  })

  mainWindow.on('closed', () => {
    mainWindow = null
  })
}

function buildMenu () {
  const isMac = process.platform === 'darwin'
  const template = [
    ...(isMac
      ? [{
          label: app.name,
          submenu: [
            { role: 'about' },
            { type: 'separator' },
            { role: 'services' },
            { type: 'separator' },
            { role: 'hide' },
            { role: 'hideOthers' },
            { role: 'unhide' },
            { type: 'separator' },
            { role: 'quit' }
          ]
        }]
      : []),
    {
      label: 'View',
      submenu: [
        {
          label: 'Admin Panel',
          accelerator: 'CmdOrCtrl+1',
          click: () => mainWindow?.loadURL(`http://127.0.0.1:${serverPort}/admin`)
        },
        {
          label: 'Tally Display',
          accelerator: 'CmdOrCtrl+2',
          click: () => mainWindow?.loadURL(`http://127.0.0.1:${serverPort}/`)
        },
        { type: 'separator' },
        {
          label: 'Open in Browser',
          click: () => shell.openExternal(`http://127.0.0.1:${serverPort}/admin`)
        },
        { type: 'separator' },
        { role: 'reload' },
        { role: 'toggleDevTools' },
        { type: 'separator' },
        { role: 'togglefullscreen' }
      ]
    },
    {
      label: 'Window',
      submenu: [
        { role: 'minimize' },
        { role: 'zoom' },
        ...(isMac ? [{ type: 'separator' }, { role: 'front' }] : [{ role: 'close' }])
      ]
    }
  ]
  Menu.setApplicationMenu(Menu.buildFromTemplate(template))
}

app.whenReady().then(async () => {
  buildMenu()
  try {
    const port = await bootServer()
    createWindow(port)
  } catch (err) {
    console.error('AdvenTally failed to start:', err)
    app.quit()
  }

  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0 && serverPort) {
      createWindow(serverPort)
    }
  })
})

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') app.quit()
})

let isQuitting = false
app.on('before-quit', (e) => {
  if (isQuitting || !serverApi) return
  e.preventDefault()
  isQuitting = true
  serverApi.stopServer().finally(() => {
    serverApi = null
    app.exit(0)
  })
})
