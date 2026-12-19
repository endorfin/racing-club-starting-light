import { ESPLoader, Transport } from './esptool.js'

// The places of the firmware's partitions.csv. Between KEEP_FROM and KEEP_TO the starting light
// keeps its WLAN and its settings.
const KEEP_FROM = 0x9000
const KEEP_TO = 0xe000
const APP = 0x10000
const FLASH_SIZE = 4 * 1024 * 1024

const USB_VENDORS = [0x303a, 0x10c4, 0x1a86, 0x0403]
const sleep = (ms) => new Promise((done) => setTimeout(done, ms))

export class Problem extends Error {
  constructor(kind, detail) {
    super(kind)
    this.kind = kind
    this.detail = detail
  }
}

export const supported = () => 'serial' in navigator

const CHIP = 'ESP32-C6'

export async function loadVersion() {
  const version = await fetch('firmware/version.txt')
  if (!version.ok) throw new Problem('firmware')
  return (await version.text()).trim()
}

async function loadImage() {
  const image = await fetch('firmware/starting-light-setup.bin').catch(() => null)
  return image?.ok ? new Uint8Array(await image.arrayBuffer()) : null
}

export const choosePort = () =>
  navigator.serial.requestPort({
    filters: USB_VENDORS.map((usbVendorId) => ({ usbVendorId }))
  })

// The image is mostly empty; writing the gap behind the app would take half a minute.
function pieces(image, erase) {
  let end = image.length
  while (end > APP && image[end - 1] === 0xff) end--
  const ranges = erase
    ? [[0, end]]
    : [
        [0, KEEP_FROM],
        [KEEP_TO, end]
      ]
  return ranges.map(([from, to]) => ({ address: from, data: image.slice(from, to) }))
}

// "4MB" or "512KB", as esptool names it
const bytes = (size) => parseInt(size) * (size.endsWith('MB') ? 1024 * 1024 : 1024)

async function restart(loader) {
  await loader.transport.setDTR(false)
  await loader.transport.setRTS(true)
  await sleep(100)
  return loader.transport.setRTS(false)
}

export async function flash(port, { erase, onStart, onProgress }) {
  const transport = new Transport(port, false)
  const silent = { clean() {}, write() {}, writeLine() {} }
  const loader = new ESPLoader({ transport, baudrate: 460800, terminal: silent })
  try {
    try {
      await loader.main()
    } catch (error) {
      const busy = error.name === 'NetworkError' || error.name === 'InvalidStateError'
      throw new Problem(busy ? 'busy' : 'silent')
    }
    const refuse = async (kind, detail) => {
      await restart(loader).catch(() => {})
      throw new Problem(kind, detail)
    }
    const chip = loader.chip.CHIP_NAME
    if (chip !== CHIP) await refuse('chip', chip)
    const image = await loadImage()
    if (!image) await refuse('firmware')
    const size = await loader.detectFlashSize()
    if (size && bytes(size) < FLASH_SIZE) await refuse('size', size.replace(/\D/, ' $&'))

    const parts = pieces(image, erase)
    const total = parts.reduce((sum, { data }) => sum + data.length, 0)
    const before = parts.map((_, i) =>
      parts.slice(0, i).reduce((sum, { data }) => sum + data.length, 0)
    )
    onStart()
    try {
      await loader.writeFlash({
        fileArray: parts,
        flashMode: 'keep',
        flashFreq: 'keep',
        flashSize: 'keep',
        eraseAll: false,
        compress: true,
        reportProgress: (index, written, size) =>
          onProgress(((before[index] + (written / size) * parts[index].data.length) / total) * 100)
      })
      await restart(loader)
    } catch {
      throw new Problem('lost')
    }
  } finally {
    await transport.disconnect().catch(() => {})
  }
}

// A restart may bring the ESP back as a new port, the one from before stays lost.
async function returned(port) {
  if (port.connected !== false) return port
  const { usbVendorId, usbProductId } = port.getInfo()
  const ports = await navigator.serial.getPorts()
  const same = (other) =>
    other.connected &&
    other.getInfo().usbVendorId === usbVendorId &&
    other.getInfo().usbProductId === usbProductId
  return ports.find(same) ?? port
}

let followed

function parsed(text) {
  try {
    return JSON.parse(text)
  } catch {
    return null
  }
}

async function send(line) {
  const writer = followed.writable.getWriter()
  try {
    await writer.write(new TextEncoder().encode(line + '\n'))
  } finally {
    writer.releaseLock()
  }
}

// The starting light reads this line over USB, tries the WLAN and keeps it once it is in.
export const configure = (values) => send('CONFIG ' + JSON.stringify(values))

// The starting light answers with a line `NETWORKS [{ssid, rssi, secure}]`, the strongest first.
export const scan = () => send('SCAN')

// Follows what the starting light reports over USB until it is in the WLAN.
export async function follow(port, { onSetup, onConfig, onNetworks, onOnline, stopped }) {
  let reset = true
  while (!stopped()) {
    let reader
    try {
      port = followed = await returned(port)
      await port.open({ baudRate: 115200 })
      if (reset) {
        await port.setSignals({ dataTerminalReady: false, requestToSend: true })
        await sleep(100)
        await port.setSignals({ dataTerminalReady: false, requestToSend: false })
        reset = false
      }
      reader = port.readable.getReader()
      const decoder = new TextDecoder()
      let text = ''
      while (!stopped()) {
        const { value, done } = await reader.read()
        if (done) break
        text += decoder.decode(value, { stream: true })
        const lines = text.split('\n')
        text = lines.pop()
        for (const line of lines) {
          const setup = line.match(/SETUP: join "([^"]+)" with password (\d+)/)
          const config = line.match(/CONFIG: (trying|saved|failed)(?: (\w+))?/)
          const online = line.match(/ONLINE http:\/\/([\d.]+)/)
          const networks = line.match(/NETWORKS (\[.*\])/)
          if (networks) onNetworks(parsed(networks[1]))
          if (setup) onSetup({ name: setup[1], password: setup[2] })
          if (config) onConfig(config[1], config[2])
          if (online) return onOnline('http://' + online[1])
        }
      }
    } catch {
      await sleep(500)
    } finally {
      reader?.releaseLock()
      await port.close().catch(() => {})
    }
  }
}
