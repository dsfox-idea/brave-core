/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#366: the Chrome Web Store button names this browser.
// growser#503: the labels reach the script through labels.js, which
// make_labels.py writes at build time; the test runs that generator on the
// shipped translations, then the script, the way the manifest loads them.

import * as childProcess from 'child_process'
import * as fs from 'fs'
import * as os from 'os'
import * as path from 'path'

const COMPONENT = path.join(__dirname, '../../growser_webstore')
const LOCALES = path.join(__dirname,
  '../../brave_extension/extension/brave_extension/_locales')

const generateLabels = (): string => {
  const output = path.join(
    fs.mkdtempSync(path.join(os.tmpdir(), 'growser-webstore-')), 'labels.js')
  childProcess.execFileSync(
    process.platform === 'win32' ? 'python' : 'python3',
    [path.join(COMPONENT, 'make_labels.py'), '--locales', LOCALES,
     '--output', output])
  return fs.readFileSync(output, 'utf8')
}
const LABELS_JS = generateLabels()

const messagesFor = (locale: string): Record<string, string> => {
  const raw = JSON.parse(
    fs.readFileSync(path.join(LOCALES, locale, 'messages.json'), 'utf8'))
  return Object.fromEntries(
    Object.entries(raw).map(([key, value]: [string, any]) => [key, value.message]))
}

// The script observes the whole document. Each case loads it again, so every
// observer is disconnected after its case: one left over would relabel the
// next case's buttons with its own language and hide a broken fallback.
const observers: MutationObserver[] = []
const NativeObserver = globalThis.MutationObserver
class TrackedObserver extends NativeObserver {
  constructor(callback: MutationCallback) {
    super(callback)
    observers.push(this)
  }
}

const relabel = async (language: string, html: string) => {
  (chrome.i18n as any).getUILanguage = () => language
  document.body.innerHTML = html
  // eslint-disable-next-line no-new-func
  new Function(LABELS_JS)()
  jest.isolateModules(() => {
    require('../../growser_webstore/webstore')
  })
  document.body.appendChild(document.createElement('i'))
  await new Promise((resolve) => setTimeout(resolve, 0))
}

const labels = () =>
  [...document.querySelectorAll('span')].map((s) => s.textContent)

describe('Web Store button', () => {
  beforeAll(() => {
    globalThis.MutationObserver = TrackedObserver
  })
  afterAll(() => {
    globalThis.MutationObserver = NativeObserver
  })
  afterEach(() => {
    observers.splice(0).forEach((observer) => observer.disconnect())
    delete (chrome.i18n as any).getUILanguage
    delete (globalThis as any).GROWSER_WEBSTORE_LABELS
    document.body.innerHTML = ''
  })

  it.each([['en-US', 'en_US'], ['ru', 'ru'], ['ru-RU', 'ru'],
           ['pt-BR', 'pt_BR'], ['nb', 'no']])(
    'reads "Growser" for %s', async (language, locale) => {
      const messages = messagesFor(locale)
      await relabel(language,
        `<button><span jsname="a">${messages.addToChrome}</span></button>` +
        `<button><span jsname="b">${messages.removeFromChrome}</span></button>`)
      // Every "Brave" goes: pt_BR reads "Remover do Brave Software Brave".
      expect(labels()).toEqual([
        messages.addToBrave.replace(/\bBrave\b/g, 'Growser'),
        messages.removeFromBrave.replace(/\bBrave\b/g, 'Growser'),
      ])
      expect(labels().join(' ')).not.toMatch(/\bBrave\b/)
    })

  it('falls back to English for a language with no translation',
    async () => {
      const messages = messagesFor('en_US')
      await relabel('xx-YY',
        `<button><span jsname="a">${messages.addToChrome}</span></button>`)
      expect(labels()).toEqual([
        messages.addToBrave.replace('Brave', 'Growser')])
    })

  it('leaves other buttons alone', async () => {
    await relabel('en-US', '<button><span jsname="a">Share</span></button>')
    expect(labels()).toEqual(['Share'])
  })
})
