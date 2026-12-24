// The page's half of omui.host.web (src/js/omui_web.js) under node, with
// a fake DOM (fake_dom.mjs): the library is loaded as Emscripten would link
// it, its helpers stood in for (a "pointer" is the string itself, the
// program's callback a function that records what it is given). What the C++
// side hears and what the page ends up holding are checked, deterministically.
//
//   node --test modules/projects/omui/modules/host/web/tests/js/page.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import vm from 'node:vm';
import { Element, Event, Storage, Window } from './fake_dom.mjs';

// Values made in the library's realm, compared as data.
const plain = (v) => JSON.parse(JSON.stringify(v));
const here = (p) => fileURLToPath(new URL(p, import.meta.url));
const library = readFileSync(here('../../src/js/omui_web.js'), 'utf8');

// A page with a canvas at (100, 50), 200×160 CSS pixels, and the library
// opened on it: what the program was told, in order, in `heard`.
function page({ storage = new Storage(), clipboard = null, permissions = null, activation = undefined, fetch = undefined, modelContext = undefined, media = undefined } = {}) {
  const window = new Window();
  const document = window.document;
  if (modelContext) document.modelContext = modelContext;
  const canvas = document.createElement('canvas');
  canvas.setAttribute('id', 'canvas');
  canvas.box = { left: 100, top: 50, width: 200, height: 160 };
  document.body.appendChild(canvas);
  const written = [];
  const navigator = {
    languages: ['zh-CN', 'en'],
    clipboard: clipboard ?? {
      writeText: (t) => { written.push(t); return Promise.resolve(); },
      readText: () => Promise.resolve('from the system'),
    },
    permissions: permissions ?? { query: () => Promise.resolve({ state: 'granted' }) },
    userActivation: activation,
  };
  const context = {
    window, document, navigator, Module: {}, console,
    HEAPF32: new Float32Array(8),
    UTF8ToString: (s) => s,
    stringToNewUTF8: (s) => s,
    lengthBytesUTF8: (s) => Buffer.byteLength(s, 'utf8'),
    getWasmTableEntry: (f) => f,
    fetch, setTimeout, URL, crypto: globalThis.crypto, location: { href: 'https://example.org/app', origin: 'https://example.org' },
  };
  // The person's settings as media queries: `media` holds what matches now; media.change(query, matches) is the system changing one.
  if (media) {
    const heard = new Map();
    context.matchMedia = (query) => ({ get matches() { return media.matching.has(query); }, addEventListener: (type, fn) => { if (type === 'change') heard.set(query, fn); } });
    media.change = (query, matches) => { if (matches) media.matching.add(query); else media.matching.delete(query); const fn = heard.get(query); if (fn) fn({ matches }); };
  }
  Object.defineProperty(context, 'localStorage', {
    get() {
      if (storage === 'refused') throw Object.assign(new Error('The operation is insecure.'), { name: 'SecurityError' });
      return storage;
    },
  });
  let lib = null;
  context.addToLibrary = (o) => { lib = o; };
  vm.createContext(context);
  vm.runInContext(library, context, { filename: 'omui_web.js' });
  for (const [k, v] of Object.entries(lib)) {
    if (k.endsWith('__deps')) continue;
    context[k.startsWith('$') ? k.slice(1) : k] = v;
  }
  const heard = [];
  context.omui_web_open('#canvas', (kind, a, b, text) => heard.push([kind, a, b, text]));
  const P = context.omuiPage;
  const fire = (target, type, fields = {}, trusted = true) => document.dispatch(target, new Event(type, fields, trusted));
  return { window, document, canvas, context, P, heard, fire, written, storage };
}

test('the C++ side and the page agree on what each kind of event is', () => {
  const cpp = readFileSync(here('../../src/native/browser/html5.cpp'), 'utf8');
  const { P } = page();
  const m = /page_text = (\d+), page_preedit = (\d+), page_key = (\d+), page_activate = (\d+), page_focus = (\d+), page_agent = (\d+), page_link = (\d+), page_scroll = (\d+), page_media = (\d+), page_file = (\d+)/.exec(cpp);
  assert.ok(m, 'html5.cpp names the kinds');
  assert.deepEqual(m.slice(1).map(Number), [P.TEXT, P.PREEDIT, P.KEY, P.ACTIVATE, P.FOCUS, P.AGENT, P.LINK, P.SCROLL, P.MEDIA, P.FILE]);
});

test('opening: the textarea, the mirror\'s layer, the live regions, window.omui', () => {
  const { document, window } = page();
  for (const what of ['input', 'mirror', 'live', 'alert']) assert.ok(document.querySelector(`[data-omui="${what}"]`), what);
  assert.equal(document.querySelector('[data-omui="live"]').getAttribute('aria-live'), 'polite');
  assert.equal(document.querySelector('[data-omui="alert"]').getAttribute('aria-live'), 'assertive');
  const t = document.querySelector('[data-omui="input"]');
  assert.equal(t.tagName, 'TEXTAREA');
  assert.equal(t.style.opacity, '0', 'out of sight, not display:none (still read)');
  assert.ok(Object.isFrozen(window.omui));
  for (const op of ['request', 'describe', 'snapshot', 'changes', 'find', 'act', 'invoke', 'wait', 'capture'])
    assert.equal(typeof window.omui[op], 'function', op);
});

test('only the person\'s own input is input: a script\'s events are marked untrusted', () => {
  const { window, canvas, context, fire } = page();
  fire(canvas, 'mousedown', {}, true);
  assert.equal(context.omui_web_trusted(), 1);
  fire(canvas, 'mousedown', {}, false);
  assert.equal(context.omui_web_trusted(), 0, 'dispatched by the page\'s script');
  window.dispatchEvent(new Event('keydown', { code: 'KeyA' }, false));
  assert.equal(context.omui_web_trusted(), 0, 'at the window itself');
  fire(canvas, 'keydown', { code: 'KeyA' }, true);
  assert.equal(context.omui_web_trusted(), 1);
});

test('an input method composes in the textarea: preedit as it goes, then the text', () => {
  const { P, heard, fire } = page();
  const t = P.textarea;
  fire(t, 'compositionstart', { data: '' });
  t.value = 'ni';
  fire(t, 'compositionupdate', { data: 'ni' });
  t.value = '你好';
  fire(t, 'compositionupdate', { data: '你好' });
  fire(t, 'input', { inputType: 'insertCompositionText', data: '你好', isComposing: true });
  fire(t, 'compositionend', { data: '你好' });
  assert.deepEqual(heard, [
    [P.PREEDIT, 2, 2, 'ni'],
    [P.PREEDIT, 6, 6, '你好'],     // bytes: openmui counts bytes
    [P.PREEDIT, -1, -1, ''],      // the composition over
    [P.TEXT, 0, 0, '你好'],
  ]);
  assert.equal(t.value, '', 'the textarea is emptied for the next');
  heard.length = 0;
  fire(t, 'compositionstart', { data: '' }, false);
  fire(t, 'compositionupdate', { data: 'x' }, false);
  fire(t, 'compositionend', { data: 'x' }, false);
  assert.deepEqual(heard, [], 'a script\'s composition is not the person\'s');
});

test('a phone\'s keyboard: letters and edits as input events', () => {
  const { P, heard, fire } = page();
  const t = P.textarea;
  fire(t, 'input', { inputType: 'insertText', data: 'a' });
  fire(t, 'input', { inputType: 'deleteContentBackward' });
  fire(t, 'input', { inputType: 'insertLineBreak' });
  fire(t, 'input', { inputType: 'insertText', data: 'b' }, false);
  assert.deepEqual(heard, [[P.TEXT, 0, 0, 'a'], [P.KEY, 0, 0, 'Backspace'], [P.KEY, 0, 0, 'Enter']]);
});

test('the textarea goes to the caret, named for the field, and away again', () => {
  const { P, document, context } = page();
  context.omui_web_text_input(10, 20, 1.5, 18, 'Title');
  const t = P.textarea;
  assert.equal(document.activeElement, t);
  assert.equal(t.style.left, '110px');
  assert.equal(t.style.top, '70px');
  assert.equal(t.style.height, '18px');
  assert.equal(t.getAttribute('aria-label'), 'Title');
  context.omui_web_text_input(0, 0, -1, -1, '');
  assert.equal(document.activeElement, document.body, 'put away');
  // The focus elsewhere on the page (a site's own field) is not taken.
  const other = document.createElement('input');
  document.body.appendChild(other);
  other.focus();
  context.omui_web_text_input(10, 20, 1.5, 18, 'Title');
  assert.equal(document.activeElement, other);
});

test('the clipboard: a paste by the chord is the program\'s key; otherwise it is text', async () => {
  const { P, heard, fire, context, written, window } = page();
  const t = P.textarea;
  t.focus();
  const data = (text) => ({ clipboardData: { getData: (type) => (type === 'text/plain' ? text : '') } });
  fire(t, 'keydown', { code: 'KeyV', ctrlKey: true });
  const chord = fire(t, 'paste', data('pasted by keys'));
  assert.ok(chord.defaultPrevented, 'nothing lands in the textarea');
  assert.equal(context.omui_web_clipboard(), 'pasted by keys');
  assert.deepEqual(heard, [], 'the program reads it when it hears Ctrl+V');
  fire(t, 'keydown', { code: 'KeyA' });
  fire(t, 'paste', data('from a menu'));
  assert.deepEqual(heard, [[P.TEXT, 0, 0, 'from a menu']]);
  context.omui_web_set_clipboard('copied');
  assert.equal(context.omui_web_clipboard(), 'copied');
  assert.deepEqual(written, ['copied'], 'through the Async Clipboard API');
  // Back in the page, with reading allowed: what the system holds now.
  window.dispatchEvent(new Event('focus'));
  await new Promise((r) => setTimeout(r, 0));
  assert.equal(context.omui_web_clipboard(), 'from the system');
});

// What DomMirror sends (the C++ test pins its form): made, then changed.
const first = JSON.stringify({
  root: 'app',
  nodes: [
    { id: 'app', children: ['main/title', 'main/save', 'main/status'], box: [0, 0, 200, 160] },
    { id: 'main/title', set: { role: 'none' }, text: 'Notes', box: [10, 10, 180, 22] },
    { id: 'main/save', set: { 'aria-label': 'Save', role: 'button', tabindex: '-1' }, box: [10, 60, 60, 24] },
    { id: 'main/status', set: { 'aria-label': 'Ready', 'aria-live': 'off', role: 'status' }, box: [10, 88, 100, 16] },
  ],
  revision: 17,
});

test('a file given to the person: downloaded under its name, its bytes copied out of the program\'s memory', async () => {
  const p = page();
  const made = [];
  p.context.HEAPU8 = new Uint8Array(32);
  p.context.HEAPU8.set(new TextEncoder().encode('<svg/>'), 4);
  p.context.Blob = Blob;
  p.context.URL = { createObjectURL: (blob) => { made.push(blob); return 'blob:1'; }, revokeObjectURL: () => {} };
  const clicked = [];
  p.document.body.addEventListener('click', (event) => clicked.push([event.target.getAttribute?.('download') ?? event.target.download, event.target.href]));
  const anchors = () => p.document.body.children.filter((c) => c.tagName === 'A').length, before = anchors();
  assert.equal(p.context.omui_web_offer_file('home.svg', 'image/svg+xml', 4, 6), 1);
  p.context.HEAPU8.fill(0);  // the program's memory reused: the download keeps its own copy
  assert.equal(made.length, 1);
  assert.equal(made[0].type, 'image/svg+xml');
  assert.equal(await made[0].text(), '<svg/>');
  assert.deepEqual(plain(clicked), [['home.svg', 'blob:1']]);
  assert.equal(anchors(), before, 'the link is gone again');
  assert.deepEqual(plain(p.context.omuiPage.offered), [{ name: 'home.svg', type: 'image/svg+xml', size: 6 }]);
});

test('an address: a new tab inside the person\'s activation, else this tab; never a script', () => {
  const p = page({ activation: { isActive: true } });
  assert.equal(p.context.omui_web_open_url('https://github.com/openlifa/openmui'), 1);
  assert.deepEqual(plain(p.window.opened), [['https://github.com/openlifa/openmui', '_blank', 'noopener,noreferrer']]);
  assert.equal(p.context.omui_web_open_url('javascript:alert(1)'), 0, 'not an address');
  assert.equal(p.context.omui_web_open_url('data:text/html,hi'), 0);
  const late = page({ activation: { isActive: false } });
  assert.equal(late.context.omui_web_open_url('mailto:speakshen@outlook.com'), 1);
  assert.deepEqual(plain(late.window.opened), [], 'no window without the person\'s activation');
  assert.deepEqual(plain(late.window.assigned), ['mailto:speakshen@outlook.com']);
  // An address without a scheme is the page's own: from where the page is, this tab — whatever the activation.
  const own = page({ activation: { isActive: true } });
  own.document.baseURI = 'https://example.org/docs/start/';
  assert.equal(own.context.omui_web_open_url('../ui/'), 1);
  assert.equal(own.context.omui_web_open_url('#install'), 1);
  assert.equal(own.context.omui_web_open_url('../live/#a-live-example'), 1);
  assert.deepEqual(plain(own.window.assigned), ['https://example.org/docs/ui/', 'https://example.org/docs/start/#install', 'https://example.org/docs/live/#a-live-example']);
  assert.deepEqual(plain(own.window.opened), [], 'no new tab for the site\'s own page');
  const nowhere = page({ activation: { isActive: true } });
  assert.equal(nowhere.context.omui_web_open_url('../ui/'), 0, 'a page that is nowhere has no own addresses');
});

test('the semantic DOM mirror: elements made, then only what changed', () => {
  const { P, document, context, heard } = page();
  context.omui_web_mirror(first);
  const layer = document.querySelector('[data-omui="mirror"]');
  assert.equal(layer.style.left, '100px', 'over the canvas');
  assert.equal(layer.style.width, '200px');
  const app = layer.firstElementChild;
  assert.equal(app.getAttribute('data-omui-id'), 'app');
  assert.deepEqual(app.children.map((c) => c.getAttribute('data-omui-id')), ['main/title', 'main/save', 'main/status']);
  const save = P.nodes.get('main/save');
  assert.equal(save.getAttribute('role'), 'button');
  assert.equal(save.getAttribute('aria-label'), 'Save');
  assert.equal(save.style.left, '10px');
  assert.equal(save.style.width, '60px');
  assert.equal(P.nodes.get('main/title').textContent, 'Notes');
  // Changed: one attribute gone, a text, an order, a node removed, the focus, the live region.
  context.omui_web_mirror(JSON.stringify({
    remove: ['main/status'],
    nodes: [
      { id: 'main/save', set: { 'aria-label': 'Save all' }, unset: ['tabindex'] },
      { id: 'main/title', text: 'Notes (3)' },
      { id: 'main/toast', set: { role: 'none' }, text: 'Saved', box: [10, 120, 80, 20] },
      { id: 'app', children: ['main/save', 'main/title', 'main/toast'] },
    ],
    focus: 'main/save',
    live: 'Saved 3 notes',
  }));
  assert.deepEqual(app.children.map((c) => c.getAttribute('data-omui-id')), ['main/save', 'main/title', 'main/toast']);
  assert.equal(save.getAttribute('aria-label'), 'Save all');
  assert.equal(save.hasAttribute('tabindex'), false);
  assert.equal(P.nodes.get('main/title').textContent, 'Notes (3)');
  assert.equal(P.nodes.has('main/status'), false);
  assert.equal(document.activeElement, save, 'the focus where the program has it');
  assert.deepEqual(heard, [], 'the program\'s own focus move is not reported back');
  assert.equal(document.querySelector('[data-omui="live"]').textContent, 'Saved 3 notes');
  context.omui_web_mirror(JSON.stringify({ focus: null, alert: 'Delete everything?' }));
  assert.equal(document.querySelector('[data-omui="alert"]').textContent, 'Delete everything?');
});

test('the document layer: each node the element it is, its text with the elements its marks make, a link standing in a sentence', () => {
  const { P, document, context } = page();
  context.omui_web_mirror(JSON.stringify({
    root: 'app',
    nodes: [
      { id: 'app', tag: 'div', box: [0, 0, 200, 160], children: ['doc/h', 'doc/p', 'doc/list'] },
      { id: 'doc/h', tag: 'h2', set: { id: 'install' }, text: 'Install', box: [8, 8, 180, 24] },
      { id: 'doc/p', tag: 'p', box: [8, 40, 180, 48],
        content: ['Read ', { tag: 'a', node: 'doc/p/link0', c: ['the ', { tag: 'strong', c: ['guide'] }] }, ' ', { tag: 'em', c: ['first'] }, { tag: 'br' }, 'now.'] },
      { id: 'doc/p/link0', set: { href: 'guide/' }, inline: true },
      { id: 'doc/list', tag: 'ul', box: [8, 96, 180, 40], children: ['doc/list/i0'] },
      { id: 'doc/list/i0', tag: 'li', text: 'One', box: [16, 0, 164, 20] },
    ],
  }));
  const sheet = document.querySelector('[data-omui="layer"]');
  assert.ok(sheet && sheet.textContent.includes('color:transparent') && sheet.textContent.includes('user-select:text'), 'text that is found and selected, drawn by the canvas');
  assert.ok(sheet.textContent.includes('::selection{color:transparent;'), 'selected, it is still the canvas that is read');
  // Printed, the page is its document: the canvas steps aside, the layer's elements flow and their text is seen.
  const print = sheet.textContent.slice(sheet.textContent.indexOf('@media print{'));
  assert.ok(print.includes('#canvas,#status,') && print.includes('{display:none!important}'), 'the canvas is not what is printed');
  assert.ok(print.includes('[data-omui=mirror]{position:static!important;') && print.includes('color:#000'), 'the layer is: in the page\'s flow, its text seen');
  assert.ok(print.includes('[data-omui=mirror] [data-omui-line]{position:static!important;') && print.includes('[data-omui=mirror] [data-omui-word]{margin:0!important;'), 'a paragraph\'s lines are one paragraph again');
  const layer = document.querySelector('[data-omui="mirror"]');
  assert.notEqual(layer.style.opacity, '0', 'the layer is there to be found in');
  const h = P.nodes.get('doc/h'), p = P.nodes.get('doc/p'), link = P.nodes.get('doc/p/link0');
  assert.deepEqual([h.tagName, p.tagName, link.tagName, P.nodes.get('doc/list').tagName, P.nodes.get('doc/list/i0').tagName], ['H2', 'P', 'A', 'UL', 'LI']);
  assert.equal(h.getAttribute('id'), 'install', 'an anchor is an id: the page can be sent to it');
  assert.equal(p.textContent, 'Read the guide firstnow.');
  assert.equal(link.parentNode, p, 'the link stands in the sentence');
  assert.equal(link.getAttribute('href'), 'guide/');
  assert.equal(link.textContent, 'the guide');
  assert.ok(link.hasAttribute('data-omui-inline') && !link.style.left && link.style.position === '', 'placed by the text: no box of its own');
  assert.deepEqual(p.children.map((c) => c.tagName), ['A', 'EM', 'BR', 'BR'], 'its pieces, and a break where its text ends: a selection reads it apart from what follows');
  assert.equal(link.children[0].tagName, 'STRONG');
  assert.equal(p.style.left, '8px');
  assert.deepEqual(P.nodes.get('app').children.map((c) => c.getAttribute('data-omui-id')), ['doc/h', 'doc/p', 'doc/list']);

  // The sentence changes: its pieces again, the same link element in its new place; a child comes after the text.
  context.omui_web_mirror(JSON.stringify({ nodes: [
    { id: 'doc/p', content: [{ tag: 'a', node: 'doc/p/link0', c: ['The guide'] }, ' comes first.'], children: ['doc/p/note'] },
    { id: 'doc/p/note', tag: 'div', text: 'a note', box: [0, 24, 100, 20] },
  ] }));
  assert.equal(P.nodes.get('doc/p/link0'), link, 'the same element');
  assert.equal(p.textContent, 'The guide comes first.a note');
  assert.deepEqual(p.children.map((c) => c.getAttribute('data-omui-id') || c.tagName), ['doc/p/link0', 'BR', 'doc/p/note']);
  assert.equal(P.nodes.get('doc/p/note').style.top, '24px');

  // The link stands in the text no more: an element of its own, with its own text and box.
  context.omui_web_mirror(JSON.stringify({ nodes: [
    { id: 'doc/p', text: 'Plain now.', children: ['doc/p/link0', 'doc/p/note'] },
    { id: 'doc/p/link0', inline: false, tag: 'a', text: 'The guide', box: [0, 48, 80, 20] },
  ] }));
  assert.equal(p.textContent, 'Plain now.The guidea note');
  assert.ok(!link.hasAttribute('data-omui-inline') && link.style.position === 'absolute' && link.style.top === '48px');
  assert.deepEqual(p.children.map((c) => c.getAttribute('data-omui-id') || c.tagName), ['BR', 'doc/p/link0', 'doc/p/note']);

  // Another level: another element in the same place, with what the first had.
  context.omui_web_mirror(JSON.stringify({ nodes: [{ id: 'doc/h', tag: 'h3' }] }));
  const again = P.nodes.get('doc/h');
  assert.notEqual(again, h);
  assert.deepEqual([again.tagName, again.getAttribute('id'), again.textContent, again.style.top, again.parentNode], ['H3', 'install', 'Install', '8px', P.nodes.get('app')]);
  assert.deepEqual(P.nodes.get('app').children.map((c) => c.getAttribute('data-omui-id')), ['doc/h', 'doc/p', 'doc/list']);
});

test('a text the canvas draws line by line: its lines and words one text, each line moved to its box, each word spaced to where the canvas draws it', () => {
  const { P, document, context } = page();
  // No layout here. What a browser would measure: a word's letters are as wide as their count at the line's size,
  // half an em each, and its margins beside them; an element's lines stand one after another in its flow, on one
  // line, each as high as its letters (1.2 em).
  const measured = Element.prototype.getBoundingClientRect;
  const lineOf = (el) => { while (!el.hasAttribute('data-omui-line')) el = el.parentNode; return el; };
  const wide = (word) => word.textContent.length * parseFloat(lineOf(word).style.fontSize) * 0.5;
  const along = (line) => line.omuiWords.reduce((sum, w) => sum + wide(w) + (parseFloat(w.style.marginLeft) || 0) + (parseFloat(w.style.marginRight) || 0), 0);
  Element.prototype.getBoundingClientRect = function () {
    if (this.hasAttribute('data-omui-word')) return { left: 0, top: 0, width: wide(this), height: 0 };
    if (this.hasAttribute('data-omui-line')) {
      const before = this.omuiIn.children.filter((c) => c.hasAttribute && c.hasAttribute('data-omui-line'));
      const from = before.slice(0, before.indexOf(this)).reduce((sum, line) => sum + along(line), 0);
      return { left: 8 + from, top: 8, width: along(this), height: parseFloat(this.style.fontSize) * 1.2 };
    }
    if (this.getAttribute('data-omui-id') === 'doc/p') return { left: 8, top: 8, width: 184, height: 48 };
    return measured.call(this);
  };
  const near = (said, wanted) => Math.abs(parseFloat(said) - wanted) < 1e-9;
  try {
    context.omui_web_mirror(JSON.stringify({ root: 'app', nodes: [
      { id: 'app', tag: 'div', box: [0, 0, 200, 160], children: ['doc/p'] },
      { id: 'doc/p', tag: 'p', box: [8, 8, 184, 48], lines: [
        { box: [0, 0, 180, 24], c: [{ t: 'Read ', x: 0, w: 60 }, { tag: 'a', node: 'doc/p/link0', c: [{ t: 'the ', x: 60, w: 48 }, { t: 'long', x: 108, w: 72 }] }] },
        { box: [0, 24, 96.5, 20], c: [{ tag: 'a', set: { href: 'guide/', 'data-omui-part': 'doc/p/link0' }, c: [{ t: 'guide ', x: 0, w: 48 }] }, { t: 'first.', x: 48, w: 48.5 }] },
      ] },
      { id: 'doc/p/link0', set: { href: 'guide/' }, inline: true },
    ] }));
    const p = P.nodes.get('doc/p'), link = P.nodes.get('doc/p/link0');
    const [first, second, ended] = p.children;
    assert.ok(first.hasAttribute('data-omui-line') && second.hasAttribute('data-omui-line'));
    assert.equal(ended.tagName, 'BR', 'the text ends with a break: read apart from the next element\'s');
    assert.equal(p.textContent, 'Read the longguide first.', 'the text\'s words, line after line, nothing between them but the text');
    assert.equal(link.parentNode, first, 'the link itself on its first line');
    const part = second.children[0];
    assert.deepEqual([part.tagName, part.getAttribute('href'), part.getAttribute('data-omui-part'), part.textContent], ['A', 'guide/', 'doc/p/link0', 'guide '], 'and an element like it where it goes on');
    // A line is a span of the element's text and a word a span of its line: no box of its own, no size of its own —
    // what the browser's find takes for one text.
    const read = first.children[0], the = link.children[0], long = link.children[1];
    assert.ok(read.hasAttribute('data-omui-word') && the.hasAttribute('data-omui-word'));
    assert.deepEqual([first.style.width, first.style.height, first.style.position, read.style.width, read.style.display, long.style.transform].map((v) => v || ''), ['', '', '', '', '', '']);
    assert.equal(first.style.lineHeight, '24px');
    // Fitted. First line: 13 letters, 180 px drawn; at half an em a letter the size at which they are 180 px wide is
    // 27.7 px — over the line's 24, so 24 it is. "Read " is then 60 px and "the " 48: each ends where the next is
    // drawn, and nothing is left between them.
    assert.equal(first.style.fontSize, '24px');
    assert.deepEqual([read.style.marginLeft, read.style.marginRight, the.style.marginRight, long.style.marginRight].map((v) => v || ''), ['', '', '', ''], 'the first word begins where the line begins');
    // Second line: 12 letters, 96.5 px drawn: 16.08 px. "guide " is then 48.25 px and the next word is drawn at 48:
    // a quarter of a pixel taken back.
    assert.ok(near(second.style.fontSize, 96.5 / (12 * 0.5)), second.style.fontSize);
    assert.ok(near(part.children[0].style.marginRight, 48 - 6 * (96.5 / 12)), part.children[0].style.marginRight);
    // Moved from where the flow put it to its box: the first line stands where the element begins, its letters'
    // middle (14.4 px down) brought to the middle of its 24 px; the second followed the first along the same line
    // (156 px on: its 13 letters at 24 px) and goes to the left edge, a line down.
    assert.ok(near(first.style.left, 0) && near(first.style.top, 12 - 24 * 1.2 / 2), first.style.left + ' ' + first.style.top);
    assert.ok(near(second.style.left, -156) && near(second.style.top, 24 + 10 - (96.5 / 6) * 1.2 / 2), second.style.left + ' ' + second.style.top);
    assert.equal(P.fitting.length, 0);

    // A line that ends where the text breaks ends with the break, after its span: lines of code are lines when they
    // are copied, and a phrase does not run across them.
    context.omui_web_mirror(JSON.stringify({ nodes: [{ id: 'doc/p', lines: [
      { box: [0, 0, 60, 24], br: true, c: [{ t: 'one', x: 0, w: 36 }] },
      { box: [0, 24, 60, 24], c: [{ t: 'two', x: 0, w: 36 }] },
    ] }] }));
    assert.deepEqual(p.childNodes.map((c) => c.nodeType === 3 ? JSON.stringify(c.data) : c.tagName), ['SPAN', '"\\n"', 'SPAN', 'BR']);
    assert.equal(p.textContent, 'one\ntwo');

    // The text set again as it flows (its lines unknown): the lines go.
    context.omui_web_mirror(JSON.stringify({ nodes: [{ id: 'doc/p', content: ['Read ', { tag: 'a', node: 'doc/p/link0', c: ['the long guide'] }, ' first.'] }] }));
    assert.deepEqual(p.children.map((c) => c.tagName), ['A', 'BR']);
    assert.equal(p.children[0], link);
    assert.equal(p.textContent, 'Read the long guide first.');
  } finally {
    Element.prototype.getBoundingClientRect = measured;
  }
});

test('the page\'s own projection goes on as the layer: the same elements, placed over the canvas', () => {
  const { P, document, context, heard, fire } = page();
  // What a reader had before the program: the static projection (omui.semantic's static_html, in the page).
  const make = (tag, target, text) => {
    const el = document.createElement(tag);
    el.setAttribute('data-omui-target', target);
    if (text) el.textContent = text;
    return el;
  };
  const projection = document.createElement('div');
  projection.setAttribute('data-omui', 'static');
  const root = make('div', 'app'), title = make('h1', 'doc/title', 'Notes'), para = make('p', 'doc/p', 'Read '), link = make('a', 'doc/p/link0', 'the guide'), save = make('button', 'doc/save', 'Save');
  para.appendChild(link);
  title.setAttribute('style', 'margin:8px 0 0 0;font-size:28px');  // how the page set it before the program (its look)
  root.setAttribute('data-omui-look', 'omui-inter');
  [title, para, save].forEach((el) => root.appendChild(el));
  projection.appendChild(root);
  document.body.appendChild(projection);
  context.omui_web_first_frame();  // the program's frame is shown: the document steps aside, its elements go on

  context.omui_web_mirror(JSON.stringify({
    root: 'app',
    nodes: [
      { id: 'app', tag: 'div', box: [0, 0, 200, 160], children: ['doc/title', 'doc/p', 'doc/save'] },
      { id: 'doc/title', tag: 'h1', text: 'Notes', box: [8, 8, 180, 24] },
      { id: 'doc/p', tag: 'p', box: [8, 40, 180, 24], content: ['Read ', { tag: 'a', node: 'doc/p/link0', c: ['the guide'] }, '.'] },
      { id: 'doc/p/link0', set: { href: 'guide/' }, inline: true },
      { id: 'doc/save', tag: 'div', set: { role: 'button', 'aria-label': 'Save', tabindex: '-1' }, box: [8, 72, 60, 24] },
    ],
  }));
  const layer = document.querySelector('[data-omui="mirror"]');
  assert.equal(P.nodes.get('app'), root);
  assert.equal(P.nodes.get('doc/title'), title, 'the heading a reader had is the layer\'s');
  assert.equal(P.nodes.get('doc/p'), para);
  assert.equal(P.nodes.get('doc/p/link0'), link);
  assert.ok(layer.contains(title) && layer.contains(link) && !projection.contains(title), 'moved over the canvas');
  assert.equal(title.style.left, '8px');
  assert.ok(!String(title.getAttribute('style') || '').includes('margin'), 'the look it had before the program ends where the layer places it');
  assert.ok(!root.hasAttribute('data-omui-look'), 'and the look\'s rules no longer reach what the layer holds');
  assert.equal(para.textContent, 'Read the guide.', 'its text the tree\'s now, once');
  assert.equal(link.getAttribute('href'), 'guide/');
  // What a person operates is the program's over the canvas: the document's button stays behind.
  assert.notEqual(P.nodes.get('doc/save'), save);
  assert.equal(P.nodes.get('doc/save').tagName, 'DIV');
  assert.ok(projection.contains(save) || save.parentNode === null);
  // An adopted element is activated as any: the program answers.
  fire(link, 'click');
  assert.deepEqual(heard, [[P.ACTIVATE, 0, 0, 'doc/p/link0']]);
});

test('a program whose frame is never shown takes nothing of the page\'s document: the reader keeps it whole', () => {
  const { P, document, context } = page();
  const projection = document.createElement('div');
  projection.setAttribute('data-omui', 'static');
  const title = document.createElement('h1');
  title.setAttribute('data-omui-target', 'doc/title');
  title.textContent = 'Notes';
  projection.appendChild(title);
  document.body.appendChild(projection);
  context.omui_web_mirror(JSON.stringify({ root: 'app', nodes: [
    { id: 'app', tag: 'div', box: [0, 0, 200, 160], children: ['doc/title'] },
    { id: 'doc/title', tag: 'h1', text: 'Notes', box: [8, 8, 180, 24] },
  ] }));
  assert.notEqual(P.nodes.get('doc/title'), title);
  assert.ok(projection.contains(title) && title.textContent === 'Notes', 'the document as it was');
  assert.equal(P.nodes.get('doc/title').tagName, 'H1', 'the layer has its own');
});

test('a view that scrolls in the layer\'s first batch: the element is where the program is (it is in the page before it is scrolled)', () => {
  const { P, context } = page();
  context.omui_web_mirror(JSON.stringify({
    root: 'app',
    nodes: [{ id: 'app', tag: 'div', box: [0, 0, 200, 160], children: ['main'] }, { id: 'main', tag: 'div', box: [0, 0, 200, 160], scroll: [0, 421, 0, 900] }],
  }));
  assert.equal(P.nodes.get('main').scrollTop, 421);
});

test('the page\'s own document read back: every written node with its label, address and words, and one node\'s markup — all a program that draws a written page is sent', () => {
  const { P, document } = page();
  assert.deepEqual(JSON.parse(P.projection()).nodes, [], 'a page with no document says none');
  assert.equal(P.projected('main/page/main/doc'), '');
  const made = (tag, id, said = {}, inside = []) => {
    const el = document.createElement(tag);
    el.setAttribute('data-omui-target', id);
    for (const [k, v] of Object.entries(said)) el.setAttribute(k, v);
    for (const one of inside) el.appendChild(typeof one === 'string' ? document.createTextNode(one) : one);
    return el;
  };
  const projection = document.createElement('div');
  projection.setAttribute('data-omui', 'static');
  projection.appendChild(made('div', 'app', {}, [
    made('nav', 'main/page/nav', { 'aria-label': 'The docs' }, [made('a', 'main/page/nav/r0', { href: '../' }, ['Home']), made('a', 'main/page/nav/r1', { href: './' }, ['Start & go'])]),
    made('main', 'main/page/main', {}, [made('div', 'main/page/main/doc', { role: 'document' }, [
      made('p', 'main/page/main/doc/b0', {}, ['Read ', made('a', 'main/page/main/doc/b0/link0', { href: 'guide/' }, ['the guide']), '.']),
    ])]),
  ]));
  document.body.appendChild(projection);
  const said = JSON.parse(P.projection());
  assert.deepEqual(said.nodes.map((n) => n.id), ['app', 'main/page/nav', 'main/page/nav/r0', 'main/page/nav/r1', 'main/page/main', 'main/page/main/doc', 'main/page/main/doc/b0',
                                               'main/page/main/doc/b0/link0'], 'every written node, in the document\'s order');
  assert.deepEqual(said.nodes[1], { id: 'main/page/nav', label: 'The docs', href: '', text: '' }, 'a part: its label');
  assert.deepEqual(said.nodes[3], { id: 'main/page/nav/r1', label: '', href: './', text: 'Start & go' }, 'a link: its address as written, its words');
  assert.equal(said.nodes[6].text, '', 'an element that holds more than words says them through its markup');
  assert.equal(P.projected('main/page/main/doc'),
               '<div data-omui-target="main/page/main/doc" role="document"><p data-omui-target="main/page/main/doc/b0">Read <a data-omui-target="main/page/main/doc/b0/link0" href="guide/">the guide</a>.</p></div>');
  assert.equal(P.projected('main/page/none'), '', 'no such node: nothing');
});

test('a view the reader scrolled in the page\'s own document: the program is told where at its start, and where they went on to when the layer takes it', () => {
  const { P, document, context, heard } = page();
  const projection = document.createElement('div');
  projection.setAttribute('data-omui', 'static');
  const root = document.createElement('div'), view = document.createElement('div');
  root.setAttribute('data-omui-target', 'app');
  view.setAttribute('data-omui-target', 'main/view');
  root.appendChild(view);
  projection.appendChild(root);
  document.body.appendChild(projection);
  view.scrollTop = 240;
  P.reading();  // the program asks before its first frame
  assert.deepEqual(heard, [[P.SCROLL, 0, 240, 'main/view']]);
  view.scrollTop = 300;  // the reader went on while the program drew its first frame
  context.omui_web_first_frame();
  context.omui_web_mirror(JSON.stringify({
    root: 'app',
    nodes: [{ id: 'app', tag: 'div', box: [0, 0, 200, 160], children: ['main/view'] }, { id: 'main/view', tag: 'div', box: [0, 0, 200, 160], scroll: [0, 240, 0, 900] }],
  }));
  assert.equal(P.nodes.get('main/view'), view);
  assert.equal(view.scrollTop, 300, 'where the reader is');
  assert.deepEqual(heard[1], [P.SCROLL, 0, 300, 'main/view']);
  // Where the program is already there, nothing is said again.
  context.omui_web_mirror(JSON.stringify({ nodes: [{ id: 'main/view', scroll: [0, 300, 0, 900] }] }));
  assert.equal(heard.length, 2);
});

test('a view that scrolls scrolls on the page too: as far, to the same place; where the page scrolled it is said, where the program put it is not', () => {
  const { P, context, heard, fire } = page();
  context.omui_web_mirror(JSON.stringify({
    root: 'app',
    nodes: [
      { id: 'app', children: ['main/list'], box: [0, 0, 200, 160] },
      { id: 'main/list', box: [0, 0, 200, 160], scroll: [0, 0, 0, 320], children: ['main/row5'] },
      { id: 'main/row5', text: 'Row 5', box: [0, 200, 200, 40] },
    ],
  }));
  const list = P.nodes.get('main/list');
  assert.ok(list.hasAttribute('data-omui-scroll'));
  const extent = list.children.find((c) => c.hasAttribute('data-omui-extent'));
  assert.equal(extent.style.top, '479px', 'what it scrolls ends 320 px past its box');
  assert.deepEqual([list.scrollLeft, list.scrollTop], [0, 0]);
  assert.equal(P.nodes.get('main/row5').style.top, '200px', 'a place in what scrolls');
  // The browser's find brings a match into view: the page scrolled the element; the program is told where to.
  list.scrollTop = 170;
  fire(list, 'scroll');
  assert.deepEqual(heard, [[P.SCROLL, 0, 170, 'main/list']]);
  // The program is there: said back, and not said again.
  context.omui_web_mirror(JSON.stringify({ nodes: [{ id: 'main/list', scroll: [0, 170, 0, 320] }] }));
  fire(list, 'scroll');
  // The program glides somewhere else: the element follows, and that is not the page's doing.
  context.omui_web_mirror(JSON.stringify({ nodes: [{ id: 'main/list', scroll: [0, 40, 0, 320] }] }));
  assert.equal(list.scrollTop, 40);
  fire(list, 'scroll');
  assert.equal(heard.length, 1, 'only what the page scrolled is said');
  // What only clips does not scroll: a browser that scrolled it (a match brought into view) is put back.
  const row = P.nodes.get('main/row5');
  row.scrollTop = 12;
  fire(row, 'scroll');
  assert.equal(row.scrollTop, 0);
  assert.equal(heard.length, 1);
  // Longer: its end moves.
  context.omui_web_mirror(JSON.stringify({ nodes: [{ id: 'main/list', scroll: [0, 40, 0, 500] }] }));
  assert.equal(extent.style.top, '659px');
  // A view that scrolls no more.
  context.omui_web_mirror(JSON.stringify({ nodes: [{ id: 'main/list', scroll: null }] }));
  assert.equal(list.hasAttribute('data-omui-scroll'), false);
  assert.equal(list.children.some((c) => c.hasAttribute('data-omui-extent')), false);
  list.scrollTop = 90;
  fire(list, 'scroll');
  assert.equal(heard.length, 1);
});

test('what the page\'s document says is at a relation: the address as it says it; a file of the page\'s own site fetched for the program, another\'s not', async () => {
  const asked = [];
  const files = { 'https://example.org/docs/site.search.xdef.json': { ok: true, text: () => Promise.resolve('{"$format":"search@1"}') } };
  const { P, document, context, heard } = page({ fetch: (address) => { asked.push(address); return Promise.resolve(files[address] ?? { ok: false, status: 404 }); } });
  document.baseURI = 'https://example.org/docs/start/';
  for (const [rel, href] of [['alternate', 'index.md'], ['stylesheet search', '../site.search.xdef.json'], ['search', 'second.json'], ['help', null]]) {
    const link = document.createElement('link');
    link.setAttribute('rel', rel);
    if (href) link.setAttribute('href', href);
    document.body.appendChild(link);
  }
  assert.equal(context.omui_web_link('search'), '../site.search.xdef.json', 'the first that has the word, as the document says it');
  assert.equal(context.omui_web_link('alternate'), 'index.md');
  assert.equal(context.omui_web_link('help'), '', 'one without an address is none');
  assert.equal(context.omui_web_link('next'), '');
  const files_said = () => heard.filter((h) => h[0] === P.FILE).map((h) => h.slice(1));
  context.omui_web_fetch(context.omui_web_link('search'), 7);
  context.omui_web_fetch('../missing.json', 8);
  context.omui_web_fetch('https://elsewhere.example/index.json', 9);
  await new Promise((r) => setTimeout(r, 10));
  assert.deepEqual(asked, ['https://example.org/docs/site.search.xdef.json', 'https://example.org/docs/missing.json'], 'only the site\'s own are asked for');
  const said = files_said();
  assert.deepEqual(said.find((s) => s[0] === 7), [7, 1, '{"$format":"search@1"}'], 'its text, under the asking\'s number');
  assert.deepEqual(said.find((s) => s[0] === 8), [8, 0, 'HTTP 404 for /docs/missing.json']);
  assert.deepEqual(said.find((s) => s[0] === 9), [9, 0, 'not of the page\'s own site: https://elsewhere.example']);
});

test('a link takes the pointer: a plain press is the program\'s, one with a modifier or another button the browser\'s', () => {
  const { P, context, heard, fire, document } = page();
  context.omui_web_mirror(JSON.stringify({
    root: 'app',
    nodes: [
      { id: 'app', tag: 'div', children: ['doc/p'], box: [0, 0, 200, 160] },
      { id: 'doc/p', tag: 'p', box: [8, 40, 180, 40], lines: [
        { box: [0, 0, 180, 20], c: [{ t: 'Read ', x: 0, w: 30 }, { tag: 'a', node: 'doc/p/link0', c: [{ t: 'the ', x: 34, w: 20 }] }] },
        { box: [0, 20, 180, 20], c: [{ tag: 'a', set: { href: 'guide/', 'data-omui-part': 'doc/p/link0' }, c: [{ t: 'guide', x: 0, w: 32 }] }, { t: ' first.', x: 32, w: 30 }] },
      ] },
      { id: 'doc/p/link0', tag: 'a', set: { href: 'guide/' } },
    ],
  }));
  const sheet = document.querySelector('[data-omui="layer"]');
  assert.ok(sheet.textContent.includes('a[href]{pointer-events:auto'), 'the pointer is the link\'s; the rest of the layer lets it through');
  const link = P.nodes.get('doc/p/link0'), word = link.children[0];
  const part = P.nodes.get('doc/p').children[1].children[0];
  assert.equal(part.getAttribute('data-omui-part'), 'doc/p/link0');
  // A plain press: passed to the program as the canvas's (its callbacks hear it), and the click after it is not
  // a second activation; the page does not follow the address itself.
  fire(word, 'mousedown', { button: 0 });
  assert.equal(context.omui_web_trusted(), 1);
  fire(word, 'mouseup', { button: 0 });
  assert.equal(context.omui_web_trusted(), 1);
  const plain = fire(word, 'click', { button: 0 });
  assert.equal(plain.defaultPrevented, true);
  assert.deepEqual(heard, []);
  // With a modifier, or the middle button: the browser's — a new tab — and nothing of it is the program's.
  fire(word, 'mousedown', { button: 0, ctrlKey: true });
  assert.equal(context.omui_web_trusted(), 0);
  fire(word, 'mouseup', { button: 0, ctrlKey: true });
  assert.equal(context.omui_web_trusted(), 0);
  const modified = fire(word, 'click', { button: 0, ctrlKey: true });
  assert.equal(modified.defaultPrevented, false, 'the browser follows the address');
  fire(part, 'mousedown', { button: 1 });
  assert.equal(context.omui_web_trusted(), 0);
  fire(part, 'mousedown', { button: 2 });
  assert.equal(context.omui_web_trusted(), 0, 'the link\'s menu');
  assert.deepEqual(heard, []);
  // Moving over it is the program's whatever is held: the canvas's link is hovered.
  fire(word, 'mousemove', { ctrlKey: true });
  assert.equal(context.omui_web_trusted(), 1);
  // Activated without the pointer (assistive technology, the keyboard): the program answers, for the link whichever
  // part of it was activated.
  const pressed = fire(part, 'click', {});
  assert.equal(pressed.defaultPrevented, true);
  fire(word, 'click', {});
  assert.deepEqual(heard, [[P.ACTIVATE, 0, 0, 'doc/p/link0'], [P.ACTIVATE, 0, 0, 'doc/p/link0']]);
  // A press elsewhere is as it was.
  fire(P.nodes.get('doc/p'), 'mousedown', { button: 0, ctrlKey: true });
  assert.equal(context.omui_web_trusted(), 1);
});

test('the person\'s settings: read when asked, and said when one changes while the page is open', () => {
  const media = { matching: new Set(['(prefers-reduced-motion: reduce)']) };
  const { P, context, heard } = page({ media });
  assert.equal(context.omui_web_matches('(prefers-reduced-motion: reduce)'), 1);
  assert.equal(context.omui_web_matches('(prefers-color-scheme: dark)'), 0);
  assert.deepEqual(heard, [], 'nothing is said until something changes');
  media.change('(prefers-color-scheme: dark)', true);
  media.change('(prefers-reduced-motion: reduce)', false);
  media.change('(prefers-reduced-transparency: reduce)', true);
  media.change('(prefers-color-scheme: dark)', false);
  assert.deepEqual(heard, [[P.MEDIA, 0, 1, ''], [P.MEDIA, 1, 0, ''], [P.MEDIA, 2, 1, ''], [P.MEDIA, 0, 0, '']]);
  assert.equal(context.omui_web_matches('(prefers-color-scheme: dark)'), 0);
});

test('a page without media queries starts as any other', () => {
  const { heard } = page();
  assert.deepEqual(heard, []);
});

test('a press made before the program was there is answered once, when it has presented', () => {
  const { P, context, heard, window } = page();
  let taken = 0;
  window.omuiLoad = { takePress: () => (taken++ === 0 ? 'main/save' : null) };
  context.omui_web_mirror(first);
  assert.deepEqual(heard, [], 'not before a frame is shown');
  context.omui_web_first_frame();
  assert.deepEqual(heard, [[P.ACTIVATE, 0, 0, 'main/save']]);
  context.omui_web_mirror(JSON.stringify({ nodes: [{ id: 'main/title', text: 'Notes (1)' }] }));
  context.omui_web_first_frame();
  assert.equal(heard.length, 1, 'once');
});

test('a press kept for a node the layer does not have yet waits for it; none kept, nothing is said', () => {
  const { P, context, heard, window } = page();
  window.omuiLoad = { takePress: () => 'main/later' };
  context.omui_web_first_frame();
  context.omui_web_mirror(first);
  assert.deepEqual(heard, []);
  context.omui_web_mirror(JSON.stringify({ nodes: [{ id: 'main/later', set: { role: 'button' }, box: [0, 0, 10, 10] }, { id: 'app', children: ['main/title', 'main/save', 'main/status', 'main/later'] }] }));
  assert.deepEqual(heard, [[P.ACTIVATE, 0, 0, 'main/later']]);
  const plain = page();
  plain.context.omui_web_first_frame();
  plain.context.omui_web_mirror(first);
  assert.deepEqual(plain.heard, []);
});

test('assistive technology in the mirror: a click activates, a focus moves the program\'s', () => {
  const { P, context, heard, fire, document } = page();
  context.omui_web_mirror(first);
  const save = P.nodes.get('main/save');
  fire(save, 'click');
  save.click();  // a script's: not the person's
  const title = P.nodes.get('main/title');
  document.activeElement = document.body;
  fire(title, 'focus');
  assert.deepEqual(heard, [[P.ACTIVATE, 0, 0, 'main/save'], [P.FOCUS, 0, 0, 'main/title']]);
});

test('the skip link: the first Tab stop, seen while focused, the focus taken to the main landmark', () => {
  const { P, context, heard, fire, document, canvas } = page();
  const skip = document.querySelector('[data-omui="skip"]');
  assert.ok(skip, 'made');
  assert.equal(document.body.firstChild, skip, 'before the canvas: the first stop');
  assert.equal(skip.hidden, true, 'hidden while the page has no main landmark to go to');
  context.omui_web_mirror(JSON.stringify({ skip: { to: 'main/view/more', name: 'The place' } }));
  assert.equal(skip.hidden, false);
  assert.equal(skip.textContent, 'Skip to main content');
  skip.focus();
  assert.equal(skip.style.top, '8px', 'seen once focused');
  const click = new Event('click', {}, true);
  document.dispatch(skip, click);
  assert.ok(click.defaultPrevented, 'no navigation (the hash is the program\'s route)');
  assert.equal(document.activeElement, canvas, 'the page\'s focus on the canvas, the program\'s to move');
  assert.deepEqual(heard, [[P.FOCUS, 0, 0, 'main/view/more']]);
  fire(skip, 'click', {}, false);  // a script's: not the person's
  assert.equal(heard.length, 1);
  context.omui_web_mirror(JSON.stringify({ skip: null }));
  assert.equal(skip.hidden, true, 'nothing to go to: gone');
});

test('the skip link by the keys: the first Tab while the program has no focus, Enter follows it, Tab goes on into the program', () => {
  const { P, context, heard, document, window, canvas } = page();
  const program = [];  // the program's keys, heard on the window after the page's (Emscripten's listener)
  window.addEventListener('keydown', (e) => { program.push(e.key); e.preventDefault(); }, true);
  const skip = document.querySelector('[data-omui="skip"]');
  const press = (target, k, fields = {}) => document.dispatch(target, new Event('keydown', { key: k, ...fields }, true));
  press(canvas, 'Tab');
  assert.deepEqual(program, ['Tab'], 'no skip link yet: the program\'s');
  context.omui_web_mirror(JSON.stringify({ skip: { to: 'main/view/more', name: 'The place' } }));
  canvas.focus();
  const tab = press(canvas, 'Tab');
  assert.equal(document.activeElement, skip, 'the first Tab: the skip link');
  assert.ok(tab.defaultPrevented);
  assert.deepEqual(program, ['Tab'], 'not the program\'s');
  press(skip, 'Enter');
  assert.deepEqual(heard, [[P.FOCUS, 0, 0, 'main/view/more']], 'Enter follows it');
  assert.deepEqual(program, ['Tab'], 'nor its Enter');
  assert.equal(document.activeElement, canvas);
  // Once the program has a focus, Tab is its own.
  context.omui_web_mirror(JSON.stringify({ focus: 'main/view/more' }));
  press(canvas, 'Tab');
  assert.deepEqual(program, ['Tab', 'Tab']);
  // From the link, Tab goes on into the program, which takes it.
  P.focused = null;
  skip.focus();
  press(skip, 'Tab');
  assert.equal(document.activeElement, canvas);
  assert.deepEqual(program, ['Tab', 'Tab', 'Tab']);
});

test('window.omui: requests go to the program, its records settle the promise', async () => {
  const { P, window, context, heard } = page();
  const found = window.omui.find({ role: 'button', name: 'Save*' });
  const acted = window.omui.act('main/save', 'activate', { answer: 'yes', actor: 'agent:helper' });
  assert.equal(heard.length, 2);
  const [kind, , , line] = heard[0];
  assert.equal(kind, P.AGENT);
  assert.deepEqual(JSON.parse(line), { op: 'find', q: { role: 'button', name: 'Save*' }, re: 1 });
  assert.deepEqual(JSON.parse(heard[1][3]), { op: 'act', node: 'main/save', action: 'activate', answer: 'yes', actor: 'agent:helper', re: 2 });
  // Answered out of order, as a wait would be.
  context.omui_web_agent_reply(JSON.stringify({ kind: 'error', code: 'needs-answer', text: '…', re: 2 }));
  context.omui_web_agent_reply(JSON.stringify({ kind: 'result', exitCode: 2, re: 2 }));
  context.omui_web_agent_reply(JSON.stringify({ kind: 'data', data: { nodes: [{ id: 'main/save' }] }, re: 1 }));
  context.omui_web_agent_reply(JSON.stringify({ kind: 'result', exitCode: 0, re: 1 }));
  context.omui_web_agent_reply(JSON.stringify({ kind: 'result', exitCode: 0, re: 99 }));  // no one's: dropped
  const f = await found, a = await acted;
  assert.equal(f.exitCode, 0);
  assert.deepEqual(plain(f.data), { nodes: [{ id: 'main/save' }] });
  assert.equal(a.exitCode, 2);
  assert.equal(a.errors[0].code, 'needs-answer');
  assert.equal(a.records.length, 2);
  assert.equal(P.agents.size, 0);
});

test('WebMCP: where the browser offers it, the page\'s operations are tools — no application code; what needs the person is asked of them', async () => {
  const offered = [];
  const { P, heard, context, window } = page({ modelContext: { registerTool: (t, options) => { offered.push(t); } } });
  assert.ok(offered.length, 'the tools were offered');
  const names = offered.map((t) => t.name);
  for (const n of ['ui_snapshot', 'ui_find', 'ui_act', 'ui_invoke', 'ui_transaction', 'ui_preview', 'ui_undo', 'ui_capture']) assert.ok(names.includes(n), n);
  assert.deepEqual(plain(P.webMcpTools), plain(names));
  const reads = offered.filter((t) => t.annotations.readOnlyHint).map((t) => t.name);
  assert.deepEqual(plain(reads), ['ui_snapshot', 'ui_find', 'ui_preview', 'ui_capture'], 'what only reads says so');
  const act = offered.find((t) => t.name === 'ui_act');
  assert.deepEqual(plain(act.inputSchema.required), ['node', 'action']);
  // An action that runs: the request as window.omui makes it, the agent named (the page's first request asked who is here).
  const done = act.execute({ node: 'main/title', action: 'set_value', args: { value: 'Plan' } }, {});
  assert.deepEqual(JSON.parse(heard.at(-1)[3]), { op: 'act', node: 'main/title', action: 'set_value', args: { value: 'Plan' }, dry_run: false, actor: 'agent:webmcp', re: 2 });
  context.omui_web_agent_reply(JSON.stringify({ kind: 'data', data: { value: 'Plan' }, re: 2 }));
  context.omui_web_agent_reply(JSON.stringify({ kind: 'result', exitCode: 0, re: 2 }));
  const first = await done;
  assert.equal(first.isError, false);
  assert.equal(first.content[0].text, '{"value":"Plan"}');
  // One that asks the person: asked on the page; their yes sends it again as theirs to allow.
  let asked = 0;
  window.confirm = () => { asked++; return true; };
  const publish = act.execute({ node: 'main/publish', action: 'activate' }, {});
  context.omui_web_agent_reply(JSON.stringify({ kind: 'error', code: 'needs-answer', text: 'Publish to the team?', answer: 'yes', re: 3 }));
  context.omui_web_agent_reply(JSON.stringify({ kind: 'result', exitCode: 2, re: 3 }));
  await new Promise((r) => setTimeout(r, 0));
  assert.equal(asked, 1, 'the person was asked once');
  assert.deepEqual(JSON.parse(heard.at(-1)[3]), { op: 'act', node: 'main/publish', action: 'activate', args: {}, dry_run: false, answer: 'yes', actor: 'agent:webmcp;via=person:user', re: 4 });
  context.omui_web_agent_reply(JSON.stringify({ kind: 'result', exitCode: 0, re: 4 }));
  assert.equal((await publish).isError, false);
  // Declined: nothing sent again.
  window.confirm = () => false;
  const declined = act.execute({ node: 'main/publish', action: 'activate' }, {});
  context.omui_web_agent_reply(JSON.stringify({ kind: 'error', code: 'needs-answer', text: 'Publish?', answer: 'yes', re: 5 }));
  context.omui_web_agent_reply(JSON.stringify({ kind: 'result', exitCode: 2, re: 5 }));
  const no = await declined;
  assert.equal(no.isError, true);
  assert.match(no.content[0].text, /declined/);
  assert.equal(JSON.parse(heard.at(-1)[3]).re, 5, 'no request after the person said no');
});

test('WebMCP: the program\'s other subjects — each operation a tool from the subject\'s own listing, asked once when the page begins', async () => {
  const offered = [];
  const { P, heard, context } = page({ modelContext: { registerTool: (t) => { offered.push(t); } } });
  // The page asks who is here, first of all.
  assert.deepEqual(JSON.parse(heard.at(-1)[3]), { op: 'subjects', re: 1 });
  const answer = (re, data, exitCode = 0) => {
    if (data !== undefined) context.omui_web_agent_reply(JSON.stringify({ kind: 'data', data, re }));
    context.omui_web_agent_reply(JSON.stringify({ kind: 'result', exitCode, re }));
  };
  answer(1, { subjects: [{ name: 'ui', interface: 'openmui.tree@0.1' }, { name: 'site', interface: 'oweb.site@1' }] });
  await new Promise((r) => setTimeout(r, 0));
  // The interface's tools are the page's own; every other subject is asked for its listing, whole.
  assert.deepEqual(JSON.parse(heard.at(-1)[3]), { op: 'describe', subject: 'site', detail: 'full', re: 2 });
  answer(2, { kind: 'omui.ops', product: 'site', tools: [
    { name: 'site.describe', description: 'What the site is', effect: 'read', inputSchema: { type: 'object', properties: {}, required: [] } },
    { name: 'site.search', description: 'The sections that hold every word', effect: 'read',
      inputSchema: { type: 'object', properties: { query: { type: 'string', description: 'the words' }, limit: { type: 'string' } }, required: ['query'] } },
    { name: 'notes.add', description: 'Adds a note', effect: 'reversible', inputSchema: { type: 'object', properties: { text: { type: 'string' } }, required: ['text'] } },
    { name: 'ui_find', description: 'a name the page already has', effect: 'read', inputSchema: { type: 'object', properties: {}, required: [] } },
  ] });
  await P.webMcpSubjects;
  const names = offered.map((t) => t.name);
  for (const n of ['site_describe', 'site_search', 'notes_add']) assert.ok(names.includes(n), n);
  assert.equal(names.filter((n) => n === 'ui_find').length, 1, 'a name is offered once');
  assert.deepEqual(plain(P.webMcpTools), plain(names));
  const search = offered.find((t) => t.name === 'site_search');
  assert.equal(search.description, 'The sections that hold every word');
  assert.deepEqual(plain(search.inputSchema), { type: 'object', properties: { query: { type: 'string', description: 'the words' }, limit: { type: 'string' } }, required: ['query'] });
  assert.equal(search.annotations.readOnlyHint, true);
  assert.equal(offered.find((t) => t.name === 'notes_add').annotations.readOnlyHint, false, 'what changes something does not say it only reads');
  // Called: the operation by its whole name with what was given, the agent named; its data the tool's words.
  const found = search.execute({ query: 'install', limit: '2' }, {});
  assert.deepEqual(JSON.parse(heard.at(-1)[3]), { query: 'install', limit: '2', op: 'site.search', actor: 'agent:webmcp', re: 3 });
  answer(3, { ok: true, found: [{ route: '/start/' }] });
  const words = await found;
  assert.equal(words.isError, false);
  assert.equal(words.content[0].text, '{"ok":true,"found":[{"route":"/start/"}]}');
  // An answer that says why not is the tool's error, in its words.
  const none = search.execute({}, {});
  context.omui_web_agent_reply(JSON.stringify({ kind: 'error', code: 'invalid-argument', text: '`site.search` needs `query`', re: 4 }));
  answer(4, undefined, 1);
  const refused = await none;
  assert.equal(refused.isError, true);
  assert.match(refused.content[0].text, /needs `query`/);
});

test('WebMCP: a program with the interface alone offers the interface\'s tools and no more', async () => {
  const offered = [];
  const { P, heard, context } = page({ modelContext: { registerTool: (t) => { offered.push(t); } } });
  const before = offered.length;
  context.omui_web_agent_reply(JSON.stringify({ kind: 'data', data: { subjects: [{ name: 'ui' }] }, re: 1 }));
  context.omui_web_agent_reply(JSON.stringify({ kind: 'result', exitCode: 0, re: 1 }));
  await P.webMcpSubjects;
  assert.equal(offered.length, before);
  assert.equal(JSON.parse(heard.at(-1)[3]).op, 'subjects', 'nothing asked after');
});

test('WebMCP: a browser without it is offered nothing', () => {
  const { P } = page();
  assert.equal(P.webMcpTools, undefined);
});

// A bridge (omui connect) as the page meets it: hello with the code, the next request, the reply.
function bridge(code, requests) {
  const seen = { hellos: [], replies: [] };
  const answer = (status, body) => Promise.resolve({ ok: status === 200, status, json: () => Promise.resolve(body) });
  const fetch = (url, init = {}) => {
    const u = new URL(url);
    if (u.port !== '47111') return Promise.reject(new TypeError('connection refused'));  // the first free port was 47111
    if (u.pathname === '/omui/v1/hello') {
      const hello = JSON.parse(init.body);
      seen.hellos.push(hello);
      return hello.code.replace('-', '') === code.replace('-', '') ? answer(200, { session: 's1', agent: 'Claude Code', bridge: '0.1.0' })
                                                                     : answer(403, { error: 'not the pairing code' });
    }
    if (u.searchParams.get('session') !== 's1') return answer(403, { error: 'not this session' });
    if (u.pathname === '/omui/v1/next') {
      const job = requests.shift();
      return job ? answer(200, job) : new Promise(() => {});  // nothing more: it waits
    }
    if (u.pathname === '/omui/v1/reply') {
      seen.replies.push(JSON.parse(init.body));
      return answer(200, {});
    }
    return answer(404, {});
  };
  return { fetch, seen };
}

test('the agent link: a code made in the page, a bridge found at its port, the agent\'s requests answered through window.omui\'s path', async () => {
  // The bridge is started with the code the page made (the person gave it to their agent): made once the code is known.
  let b = null;
  const { P, window, context, heard } = page({ fetch: (u, i) => (b ? b.fetch(u, i) : Promise.reject(new TypeError('nothing listens yet'))) });
  const code = context.omui_web_link_start('org.example.notes');
  assert.match(code, /^[A-HJ-NP-Z2-9]{4}-[A-HJ-NP-Z2-9]{4}$/, 'eight letters and digits, none easily misread');
  assert.equal(window.omui.link(), code, 'asked again while it looks: the same code');
  assert.equal(window.omui.linkState().code, code, 'its state, read: the code it shows');
  const said = () => heard.filter((h) => h[0] === P.LINK).map((h) => JSON.parse(h[3]));
  assert.equal(said()[0].state, 'waiting');
  b = bridge(code, [{ id: 1, request: { op: 'snapshot', actor: 'agent:Claude Code' } }]);
  await new Promise((r) => setTimeout(r, 1700));  // the page looks again every 1.5 s
  const paired = said().find((x) => x.state === 'paired');
  assert.ok(paired, 'paired');
  assert.equal(paired.agent, 'Claude Code');
  assert.equal(paired.port, 47111);
  assert.equal(b.seen.hellos[0].app, 'org.example.notes');
  // Its request reached the program as window.omui's do; the program's records went back as the reply.
  await new Promise((r) => setTimeout(r, 20));
  const asked = heard.filter((h) => h[0] === P.AGENT);
  assert.equal(asked.length, 1);
  assert.deepEqual(JSON.parse(asked[0][3]), { op: 'snapshot', actor: 'agent:Claude Code', re: 1 });
  context.omui_web_agent_reply(JSON.stringify({ kind: 'data', data: { nodes: [] }, re: 1 }));
  context.omui_web_agent_reply(JSON.stringify({ kind: 'result', exitCode: 0, re: 1 }));
  await new Promise((r) => setTimeout(r, 20));
  assert.equal(b.seen.replies.length, 1);
  assert.equal(b.seen.replies[0].id, 1);
  assert.equal(b.seen.replies[0].reply.exitCode, 0);
  context.omui_web_link_stop();
  assert.equal(said().at(-1).state, 'stopped');
});

test('the agent link refuses nothing itself: a wrong code is the bridge\'s to refuse, and the page keeps looking', async () => {
  const b = bridge('WXYZ-2345', []);
  const { P, context, heard } = page({ fetch: b.fetch });
  context.omui_web_link_start('app');
  await new Promise((r) => setTimeout(r, 50));
  const said = heard.filter((h) => h[0] === P.LINK).map((h) => JSON.parse(h[3]));
  assert.equal(b.seen.hellos.length, 1);
  assert.equal(said.at(-1).state, 'waiting');
  assert.match(said.at(-1).error, /pairing code/);
  context.omui_web_link_stop();
});

test('localStorage: kept, listed by prefix, full, refused', () => {
  const storage = new Storage(64);
  const { context } = page({ storage });
  assert.equal(context.omui_web_store(), 1);
  assert.equal(context.omui_web_store_set('omui/app/best', '1200'), 1);
  assert.equal(context.omui_web_store_set('omui/app/name', 'Kun'), 1);
  assert.equal(context.omui_web_store_set('omui/other/x', '1'), 1);
  assert.equal(context.omui_web_store_get('omui/app/best'), '1200');
  assert.equal(context.omui_web_store_get('omui/app/missing'), 0, 'none: a null pointer');
  assert.deepEqual(JSON.parse(context.omui_web_store_keys('omui/app/')), ['omui/app/best', 'omui/app/name']);
  assert.equal(context.omui_web_store_set('omui/app/big', 'x'.repeat(64)), 0, 'full');
  assert.equal(context.omui_web_store_remove('omui/app/name'), 1);
  assert.equal(context.omui_web_store_remove('omui/app/name'), 0);
  const refused = page({ storage: 'refused' });
  assert.equal(refused.context.omui_web_store(), 0, 'turned off by the person');
  assert.equal(refused.context.omui_web_store_set('k', 'v'), 0);
});

test('a hidden page with a step timed runs a step at once for what it is sent', () => {
  const { context, document } = page();
  let steps = 0;
  const timers = [], posted = [];
  context.setTimeout = (f) => timers.push(f);
  context.MessageChannel = class {
    constructor() { this.port1 = {}; this.port2 = { postMessage: () => posted.push(this.port1.onmessage) }; }
  };
  context.omui_web_background(() => { ++steps; }, 0);
  document.hidden = true;
  context.omui_web_owes(2);  // a condition watched: a step a few times a second
  context.omui_web_owes(2);
  assert.equal(timers.length, 1, 'one timer set');
  context.omui_web_owes(1);  // input still to be given: a step at once
  assert.equal(posted.length, 1, 'a message, not waiting for the timer');
  posted.shift()();
  assert.equal(steps, 1);
  timers.shift()();
  assert.equal(steps, 2);
  context.omui_web_owes(2);
  assert.equal(timers.length, 1, 'the next timer');
});
