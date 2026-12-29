// Copyright (c) 2019 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// you can obtain one at https://mozilla.org/MPL/2.0/.

// growser#503: moved here from brave_extension, which is compiled out. The
// labels come from GROWSER_WEBSTORE_LABELS (labels.js, generated at build time
// from brave_extension's translations), because this extension has no
// _locales of its own.

const config = { attributes: true, childList: true, subtree: true }

// The row for the browser's language: exact, then the language alone, then
// English.
const labelsFor = (language) => {
  const table = globalThis.GROWSER_WEBSTORE_LABELS
  const name = language.replace('-', '_')
  return table[name] || table[name.split('_')[0]] || table.en_US
}
const labels = labelsFor(chrome.i18n.getUILanguage())

// Growser-366: the translated labels name Brave; the button names this browser.
const rebrand = (label) => label.replace(/\bBrave\b/g, 'Growser')

const callback = () => {
  const buttonQueries = [
    'div.webstore-test-button-label', // https://chrome.google.com/webstore
    'button span[jsname]:not(:empty)' // https://chromewebstore.google.com/
  ]
  for (const button of document.querySelectorAll(buttonQueries.join(','))) {
    const text = button.textContent || ''
    if (text === labels.addToChrome) {
      button.textContent = rebrand(  // Growser-366
        labels.addToBrave || text.replace('Chrome', 'Brave'))
    } else if (text === labels.removeFromChrome) {
      button.textContent = rebrand(  // Growser-366
        labels.removeFromBrave || text.replace('Chrome', 'Brave'))
    }
  }
}

const observer = new MutationObserver(callback)

// At https://chromewebstore.google.com, "*Chrome" buttons are displayed
// shortly after the first paint, and long before either `DOMContentLoaded` or
// `window.load` fire, so we must start watching for document mutations as soon
// as possible. The performance impact of observing mutations prior to `onload`
// is non-trivial but small (measured at 60ms on a development build).
observer.observe(document, config)
