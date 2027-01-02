// node firmware/preview.mjs  shows the page of the starting light without one, ?state= picks a state
import { createServer } from 'node:http'
import { readFileSync } from 'node:fs'

const page = new URL('starting-light/page.html', import.meta.url)
const base = {
  version: '3.0.0',
  ssid: 'Rennbahn',
  websocket: 'ws://192.168.178.20:8080',
  ip: '192.168.178.57',
  wifi: true,
  setup: false,
  race: true,
  bluetooth: true,
  remote: false,
  sdCard: true,
  rotated: false,
  brightness: 80,
  interval: 10
}
const states = {
  ok: {},
  ready: { bluetooth: false },
  race: { race: false },
  plain: { websocket: '', race: false },
  wifi: { wifi: false, ssid: '', ip: '', setup: true, race: false, bluetooth: false },
  card: { sdCard: false },
  update: { update: { version: '3.1.0', state: 'offered', progress: 0 } },
  loading: { update: { version: '3.1.0', state: 'loading', progress: 42 } },
  failed: { update: { version: '3.1.0', state: 'failed', progress: 0 } }
}
const networks = [
  { ssid: 'Rennbahn', rssi: -48, secure: true },
  { ssid: 'Werkstatt', rssi: -66, secure: true },
  { ssid: 'Gast', rssi: -80, secure: false }
]

createServer((request, response) => {
  const state = new URL(request.headers.referer ?? 'http://x/', 'http://x').searchParams.get('state')
  if (request.url.startsWith('/status')) {
    if (state === 'down') return response.writeHead(503).end()
    response.setHeader('Content-Type', 'application/json')
    return response.end(JSON.stringify({ ...base, ...states[state ?? 'ok'] }))
  }
  if (request.url === '/scan') {
    return setTimeout(() => response.end(JSON.stringify(networks)), 1500)
  }
  if (request.method === 'POST') return response.end('ok')
  response.setHeader('Content-Type', 'text/html; charset=utf-8')
  response.end(readFileSync(page))
}).listen(Number(process.env.PORT ?? 4752), '127.0.0.1')
