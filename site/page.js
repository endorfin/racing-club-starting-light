import {
  choosePort,
  configure,
  flash,
  follow,
  loadVersion,
  Problem,
  scan,
  supported
} from './flash.js'

const PROBLEMS = {
  busy: 'Der Anschluss ist belegt. Schließ andere Programme, die den ESP benutzen.',
  silent:
    'Der ESP antwortet nicht. Halt BOOT gedrückt, drück kurz RESET, lass BOOT los und versuch es nochmal.',
  chip: 'Die Startampel braucht einen ESP32-C6. Angeschlossen ist ein anderer Chip: ',
  size: 'Die Startampel braucht 4 MB Speicher. Der angeschlossene ESP hat nur ',
  lost: 'Die Verbindung ist abgebrochen. Prüf das Kabel und versuch es nochmal.',
  firmware: 'Die Firmware ließ sich nicht laden. Prüf dein Internet.'
}

const WIFI_PROBLEMS = {
  password: 'Das Kennwort stimmt nicht.',
  network: 'Die Startampel findet dieses WLAN nicht. Prüf den Namen.',
  other: 'Die Startampel kam nicht ins WLAN. Versuch es nochmal.'
}

const TEXTS = {
  start: ['ESP anschließen', 'Steck ihn per USB an und wähl ihn im nächsten Fenster aus.'],
  unsupported: [
    'Öffne die Seite in Chrome oder Edge',
    'Nur diese Browser erreichen den ESP über USB, und nur am Computer.'
  ],
  connecting: ['Verbinde mit dem ESP', ''],
  writing: ['Firmware wird aufgespielt', 'Lass das Kabel stecken.'],
  booting: ['Der ESP startet', 'Passiert nichts, drück am ESP kurz auf RESET.'],
  wifi: ['WLAN eintragen', 'Die Startampel bekommt die Daten über das USB-Kabel.'],
  joining: ['Die Startampel verbindet sich', 'Das dauert bis zu einer halben Minute.'],
  setup: ['Mit diesem WLAN verbinden', 'Die Startampel hat dafür ein eigenes WLAN geöffnet.'],
  online: [
    'Die Startampel läuft',
    'Das Kabel brauchst du nur noch für Strom. Für Werbebilder im Leerlauf kopier sie auf eine SD-Karte (FAT32).'
  ],
  failed: ['Das hat nicht geklappt', '']
}

const STEP = { connecting: 0, writing: 1, booting: 1, wifi: 2, joining: 2, setup: 2, online: 3 }

const at = (id) => document.getElementById(id)
const icons = ['usb', 'load', 'wifi', 'card']
let step = 0
let run = 0
let now = 'start'
let waiting
// False once the starting light did not answer over USB: then only its own WLAN is left.
let usbAnswers = true

function offered(part, where) {
  if (!part.dataset.at.split(' ').includes(where)) return false
  return usbAnswers || !part.classList.contains('choice')
}

function show(where) {
  now = where
  // A failure leaves the steps where they were.
  step = where === 'start' ? 0 : (STEP[where] ?? step)
  const [title, note] = TEXTS[where]
  at('title').textContent = title
  at('note').textContent = note
  at('go').textContent = where === 'failed' ? 'Nochmal versuchen' : 'Aufspielen'
  for (const part of document.querySelectorAll('[data-at]')) {
    part.hidden = !offered(part, where)
  }
  at('wifi-name').required = where === 'wifi'
  for (const way of document.querySelectorAll('[data-way]')) {
    way.setAttribute('aria-pressed', String(way.dataset.way === where))
  }
  document.querySelectorAll('.step').forEach((item, index) => {
    const done = index < step
    item.classList.toggle('done', done)
    item.classList.toggle('now', index === step)
    item.classList.toggle('reached', index <= step)
    item.toggleAttribute('aria-current', index === step)
    item.querySelector('use').setAttribute('href', '#' + (done ? 'check' : icons[index]))
  })
}

let searching

function networksNote(text) {
  const line = document.createElement('p')
  line.textContent = text
  at('wifi-networks').replaceChildren(line)
}

function stopSearching(note) {
  clearTimeout(searching)
  searching = null
  at('wifi-scan').disabled = false
  if (note) networksNote(note)
}

function networkRow({ ssid, rssi, secure }) {
  const row = at('network').content.firstElementChild.cloneNode(true)
  const strength = rssi > -60 ? 3 : rssi > -72 ? 2 : 1
  row.querySelector('span').textContent = ssid
  row.querySelector('.lock').toggleAttribute('hidden', !secure)
  row.querySelector('.signal').setAttribute('href', '#signal-' + strength)
  row.setAttribute(
    'aria-label',
    ssid + ', Signal ' + ['schwach', 'mittel', 'stark'][strength - 1] + (secure ? ', mit Kennwort' : '')
  )
  row.onclick = () => {
    at('wifi-name').value = ssid
    at('wifi-networks').hidden = true
    at('wifi-password').focus()
  }
  return row
}

function listNetworks(networks) {
  if (!searching) return
  stopSearching()
  if (!networks) return networksNote('Suche hat nicht geklappt')
  if (!networks.length) return networksNote('Kein WLAN gefunden')
  at('wifi-networks').replaceChildren(...networks.map(networkRow))
}

async function search() {
  at('wifi-scan').disabled = true
  at('wifi-networks').hidden = false
  networksNote('Suche WLANs …')
  searching = setTimeout(() => stopSearching('Suche hat nicht geklappt'), 15000)
  try {
    await scan()
  } catch {
    stopSearching('Suche hat nicht geklappt')
  }
}

function refuse(reason) {
  clearTimeout(waiting)
  at('wifi-problem').textContent = WIFI_PROBLEMS[reason] ?? WIFI_PROBLEMS.other
  at('wifi-problem').hidden = false
  show('wifi')
}

function unanswered() {
  usbAnswers = false
  show('setup')
}

async function join() {
  at('wifi-problem').hidden = true
  show('joining')
  clearTimeout(waiting)
  try {
    await configure({
      ssid: at('wifi-name').value.trim(),
      password: at('wifi-password').value
    })
    waiting = setTimeout(unanswered, 4000)
  } catch {
    unanswered()
  }
}

async function go() {
  const mine = ++run
  const erase = at('erase').checked
  usbAnswers = true
  let port
  try {
    port = await choosePort()
  } catch {
    return
  }
  try {
    show('connecting')
    at('progress').value = 0
    await flash(port, {
      erase,
      onStart: () => show('writing'),
      onProgress: (percent) => (at('progress').value = percent)
    })
    show('booting')
    await follow(port, {
      onSetup({ name, password }) {
        at('ssid').textContent = name
        at('password').textContent = password
        if (now !== 'booting') return
        show(usbAnswers ? 'wifi' : 'setup')
      },
      onConfig(state, reason) {
        usbAnswers = true
        clearTimeout(waiting)
        if (state === 'trying') waiting = setTimeout(() => refuse('other'), 50000)
        if (state === 'failed') refuse(reason)
      },
      onNetworks: listNetworks,
      onOnline(url) {
        at('page').href = url
        at('address').textContent = new URL(url).hostname
        show('online')
      },
      stopped: () => mine !== run
    })
  } catch (error) {
    console.error(error)
    const kind = error instanceof Problem ? error.kind : 'lost'
    at('problem').textContent = PROBLEMS[kind] + (error.detail ?? '')
    show('failed')
  }
}

at('go').onclick = go
at('wifi-form').onsubmit = (event) => {
  event.preventDefault()
  if (now === 'wifi') join()
}
at('wifi-scan').onclick = search
at('wifi-reveal').onchange = () =>
  (at('wifi-password').type = at('wifi-reveal').checked ? 'text' : 'password')
for (const way of document.querySelectorAll('[data-way]')) way.onclick = () => show(way.dataset.way)
show(supported() ? 'start' : 'unsupported')
loadVersion()
  .then((version) => (at('version').textContent = version))
  .catch(() => {})
