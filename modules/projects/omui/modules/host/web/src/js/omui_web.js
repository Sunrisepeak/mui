// omui.host.web's half in the page: what the C++ side cannot do through
// Emscripten's HTML5 API. An Emscripten library (--js-library): each
// function is linked into the program's JavaScript by name.
//
// $omuiPage holds the page's state: the hidden textarea input methods
// compose in, the semantic DOM mirror and its live regions, window.omui's
// pending requests, the clipboard as last known. What it hears goes to the
// program at once through the callback omui_web_open was given — on_page
// (kind, a, b, text) — so it keeps its order with the canvas's events:
//   1 text      a committed text (the textarea's: an input method's result,
//               a phone keyboard's letters, a paste not by the keys)
//   2 preedit   the composition so far; a, b the caret's byte offsets in it
//   3 key       a key a phone's keyboard gave only as an edit (Backspace)
//   4 activate  assistive technology activated a mirrored node (text: its id)
//   5 focus     assistive technology moved the focus to a mirrored node
//   6 agent     a request of window.omui's (text: one JSON line)
//   7 link      the agent link's state (text: JSON — state, code, port, agent, error)
//   8 scroll    the page scrolled a view's element (the browser's find, an anchor); a, b where to; text: its id
//   9 media     a setting of the person's changed: a which (0 a dark appearance, 1 reduced motion, 2 reduced
//               transparency), b whether it holds now
// Only the person's own input counts (openas §2.7): an event a script made
// (isTrusted false) is never passed on, and window.omui's requests are the
// program's to decide as any agent's.
addToLibrary({
  // The canvas the program draws on: Module.canvas when the page gave one,
  // else the element the selector names.
  $omuiCanvas: function (selector) {
    if (Module['canvas']) return Module['canvas'];
    return document.querySelector(selector) || document.getElementById('canvas');
  },

  $omuiPage__deps: ['$omuiCanvas', '$stringToNewUTF8', '$lengthBytesUTF8', '$getWasmTableEntry'],
  $omuiPage: {
    TEXT: 1, PREEDIT: 2, KEY: 3, ACTIVATE: 4, FOCUS: 5, AGENT: 6, LINK: 7, SCROLL: 8, MEDIA: 9, FILE: 10,
    LINK_PORTS: [47110, 47111, 47112, 47113],  // where a bridge (omui connect) listens, the first free of them
    callback: 0,
    selector: '#canvas',
    trusted: true,        // the event being dispatched now (window, capturing: before the canvas's)
    // Whether an event is the person's: the browser's own, or one of theirs the page's loader held and gives on.
    persons: function (e) { return e.isTrusted || (typeof omuiPage.given === 'function' && omuiPage.given(e)); },
    given: null,          // the loader's word on it, taken once as the program starts: one defined later says nothing
    pasteKey: false,      // the last key down was the paste chord: its paste is the program's key's
    textarea: null,
    layer: null,          // the mirror's elements, over the canvas
    polite: null,         // live regions
    assertive: null,
    nodes: null,          // id -> element
    adoptable: null,      // the page's own projection: id -> its element, until the layer takes it
    fitting: [],          // the lines a batch made, their words to be fitted to their widths
    lining: null,         // the line being made: its words are noted on it
    focused: null,        // the mirror's focus
    skip: null,           // the skip link, and the node it goes to
    skipTo: null,
    focusing: false,      // the program moving the focus (not the person)
    composing: false,
    clipboard: '',
    agents: null,         // re -> {records, resolve}
    nextAgent: 1,

    send: function (kind, a, b, text) {
      if (!omuiPage.callback) return;
      // While a large second half is on its way (the page's loader), nothing calls into the program: given on after it.
      if (window.omuiHeld) return window.omuiHeld(function () { omuiPage.send(kind, a, b, text); });
      getWasmTableEntry(omuiPage.callback)(kind, a, b, stringToNewUTF8(text || ''));
      omuiPage.wake(0);
    },

    // A hidden tab's frames stop (requestAnimationFrame is not called), and what an agent asks would wait for a person
    // to look. While the page is hidden, what it is sent runs a step of its own, and steps go on while the program owes
    // something: at once for input's frames (a message, which no background throttling holds), a few times a second
    // for a condition waited for.
    step: 0,
    user: 0,
    due: false,           // a message for a step is on its way
    timed: false,         // a timer for a step is set: a step asked at once does not wait for it
    channel: null,
    wake: function (delay) {
      var P = omuiPage;
      if (!document.hidden || !P.step) return;
      if (delay) {
        if (!P.timed) { P.timed = true; setTimeout(P.timedStep, delay); }
        return;
      }
      if (P.due) return;
      P.due = true;
      if (!P.channel) { P.channel = new MessageChannel(); P.channel.port1.onmessage = P.messagedStep; }
      P.channel.port2.postMessage(0);
    },
    messagedStep: function () { omuiPage.due = false; omuiPage.hiddenStep(); },
    timedStep: function () { omuiPage.timed = false; omuiPage.hiddenStep(); },
    hiddenStep: function () {
      var P = omuiPage;
      if (document.hidden && P.step) getWasmTableEntry(P.step)(P.user);
    },

    // A press made before the program was there (the page kept the node pressed): answered once, as an activation,
    // when the program has presented and the node is in the layer.
    press: null,
    answerPress: function () {
      var P = omuiPage;
      if (!P.press || window.omuiHasPresented !== true || !P.nodes || !P.nodes.has(P.press)) return;
      var node = P.press;
      P.press = null;
      P.send(P.ACTIVATE, 0, 0, node);
    },

    // The link of the layer an event is on (its element, or the part of it a line holds), if any.
    linkAt: function (target) {
      var P = omuiPage, link = null;
      for (var n = target; n; n = n.parentNode) {
        if (n === P.layer) return link;
        if (!link && n.tagName === 'A' && n.hasAttribute && n.hasAttribute('href')) link = n;
      }
      return null;
    },

    // Whether a press is the browser's to answer, not the program's: on a link, with a modifier or a button other
    // than the first — a new tab, a new window, a download, the link's menu, as on any page. A plain press on a
    // link is the program's (remembered: the click that follows it is not a second activation).
    browsers: function (type, e) {
      var P = omuiPage;
      if (type !== 'mousedown' && type !== 'mouseup') return false;
      var link = P.linkAt(e.target);
      if (type === 'mousedown') P.pressed = null;
      if (!link) return false;
      var its = !!(e.button || e.ctrlKey || e.metaKey || e.shiftKey || e.altKey);
      if (type === 'mousedown' && !its) P.pressed = link;
      return its;
    },

    hidden: function (el) {
      // Out of sight, not out of the accessibility tree (no display:none).
      var s = el.style;
      s.position = 'fixed';
      s.opacity = '0';
      s.pointerEvents = 'none';
      s.overflow = 'hidden';
      s.margin = '0';
      s.padding = '0';
      s.border = '0';
      return el;
    },

    open: function (selector, callback) {
      var P = omuiPage;
      P.selector = selector;
      P.callback = callback;
      P.given = window.omuiGiven;
      P.nodes = new Map();
      P.agents = new Map();
      // Whether the event under way is the person's, before any other listener hears it.
      ['keydown', 'keyup', 'mousedown', 'mouseup', 'mousemove', 'mouseenter', 'mouseleave', 'wheel',
       'touchstart', 'touchend', 'touchmove', 'touchcancel'].forEach(function (type) {
        window.addEventListener(type, function (e) {
          P.trusted = P.persons(e) && !P.browsers(type, e);
          if (type === 'keydown') P.pasteKey = P.persons(e) && (e.ctrlKey || e.metaKey) && e.code === 'KeyV';
        }, true);
      });
      // A button pressed on the canvas is the canvas's until it is let go, wherever that is: its moves and its release.
      window.addEventListener('pointerdown', function (e) {
        if (e.pointerType !== 'mouse' || e.target !== omuiCanvas(P.selector)) return;
        try { e.target.setPointerCapture(e.pointerId); } catch (_) {}
      }, true);
      // The person's settings the page can say, when one changes while it is open (the program read them as it
      // started): the system turned dark, motion was reduced.
      ['(prefers-color-scheme: dark)', '(prefers-reduced-motion: reduce)', '(prefers-reduced-transparency: reduce)'].forEach(function (media, which) {
        try {
          var query = typeof matchMedia === 'function' ? matchMedia(media) : null;
          var said = function (e) { P.send(P.MEDIA, which, e.matches ? 1 : 0, ''); };
          if (query && query.addEventListener) query.addEventListener('change', said);
          else if (query && query.addListener) query.addListener(said);
        } catch (e) {}
      });
      var body = document.body;
      // The textarea input methods compose in; put where the caret is while a field is edited.
      var t = P.hidden(document.createElement('textarea'));
      t.setAttribute('data-omui', 'input');
      t.setAttribute('autocomplete', 'off');
      t.setAttribute('autocapitalize', 'off');
      t.setAttribute('spellcheck', 'false');
      t.style.width = '1px';
      t.style.height = '1px';
      t.style.fontSize = '16px';   // a phone does not zoom to it
      t.style.resize = 'none';
      t.addEventListener('compositionstart', P.onCompositionStart);
      t.addEventListener('compositionupdate', P.onCompositionUpdate);
      t.addEventListener('compositionend', P.onCompositionEnd);
      t.addEventListener('input', P.onInput);
      body.appendChild(t);
      P.textarea = t;
      // The skip link: the page's first stop for the Tab key, seen only while
      // focused, past what comes before the main landmark (WCAG 2.4.1).
      var skip = document.createElement('a');
      skip.setAttribute('data-omui', 'skip');
      skip.href = '#';
      skip.hidden = true;
      skip.style.cssText = 'position:fixed;left:8px;top:-60px;z-index:10;padding:10px 16px;border-radius:6px;' +
        'background:#fff;color:#0b0f16;font:600 15px system-ui,sans-serif;text-decoration:none;outline:2px solid #4c8dff';
      skip.addEventListener('focus', function () { skip.style.top = '8px'; });
      skip.addEventListener('blur', function () { skip.style.top = '-60px'; });
      skip.addEventListener('click', function (e) {
        e.preventDefault();
        if (e.isTrusted) P.followSkip();
      });
      body.insertBefore(skip, body.firstChild);
      P.skip = skip;
      // The program hears the keys on the window, before the page's elements
      // do: the skip link's keys are taken first. The first Tab while nothing
      // in the program is focused goes to the link; on it, Enter (or Space)
      // follows it, Tab goes on into the program (which takes that Tab).
      window.addEventListener('keydown', function (e) {
        if (!P.persons(e) || e.ctrlKey || e.altKey || e.metaKey) return;
        if (document.activeElement === skip) {
          if (e.key === 'Enter' || e.key === ' ') {
            e.preventDefault();
            P.followSkip();
          } else if (e.key === 'Tab' && !e.shiftKey) {
            omuiCanvas(P.selector).focus({ preventScroll: true });
            return;
          }
          e.stopImmediatePropagation();
          return;
        }
        if (e.key === 'Tab' && !e.shiftKey && P.skipTo && !P.focused && P.ours(document.activeElement)) {
          e.preventDefault();
          e.stopImmediatePropagation();
          skip.focus();
        }
      }, true);
      // The document layer over the canvas (D-286): the tree's elements, each where the canvas draws it. Its text is
      // transparent — the canvas draws what is seen — and it is text all the same: the browser's find-in-page finds
      // it, a selection takes it, a link is a link. The pointer passes through to the canvas.
      var sheet = document.createElement('style');
      sheet.setAttribute('data-omui', 'layer');
      sheet.textContent =
        '[data-omui=mirror]{position:fixed;overflow:hidden;margin:0;padding:0;border:0;pointer-events:none;color:transparent;' +
        'font:16px/1.5 system-ui,sans-serif;-webkit-user-select:text;user-select:text}' +
        '[data-omui=mirror] *{margin:0;padding:0;border:0;background:none;color:transparent;font:inherit;text-decoration:none;' +
        'list-style:none;outline:none}' +
        '[data-omui=mirror] [data-omui-id]{position:absolute;display:block;box-sizing:border-box;overflow:hidden;white-space:pre-wrap}' +
        '[data-omui=mirror] [data-omui-inline]{position:static;display:inline;overflow:visible}' +
        // A link is a link to the pointer too: the browser shows where it goes, opens it in a new tab, offers its
        // menu. What the pointer does on it is passed to the program as what it does on the canvas (the layer's
        // listeners, in the program), so the canvas's link is hovered and pressed all the same.
        '[data-omui=mirror] a[href]{pointer-events:auto;cursor:pointer}' +
        // A view that scrolls scrolls here too (the browser's find brings a match into view); the canvas shows its bar.
        '[data-omui=mirror] [data-omui-scroll]{overflow:auto;scrollbar-width:none}' +
        '[data-omui=mirror] [data-omui-scroll]::-webkit-scrollbar{display:none}' +
        '[data-omui=mirror] pre,[data-omui=mirror] pre code{white-space:pre}' +
        // An element's lines are one text: each line a span in the element's flow, moved to where the canvas draws
        // it, and each word a span in its line, spaced to where the canvas draws it — nothing between two words of a
        // text but the text. A phrase is then found whole by the browser's find, on one line or across a line's end
        // (a box around a word, a line set as a block or placed by itself ends the text for it: red 167), and a
        // selection copies a paragraph as the one line of text it is.
        '[data-omui=mirror] [data-omui-line]{position:relative;display:inline;white-space:pre;text-align:left}' +
        '[data-omui=mirror] [data-omui-word]{display:inline;white-space:pre}' +
        // Selected, the layer's text stays unseen and the canvas's words show through the highlight.
        '[data-omui=mirror] ::selection{color:transparent;background:color-mix(in srgb,Highlight 40%,transparent)}' +
        // Printed, the page is its document: the canvas steps aside and the layer's elements flow as the document
        // they are — its text seen, in the order read, over as many sheets as it takes; a paragraph's lines are
        // one paragraph again at the paper's width, a link keeps its address, code keeps its lines.
        '@media print{' +
        'html,body{height:auto!important;overflow:visible!important;background:#fff!important}' +
        selector + ',#status,[data-omui=input],[data-omui=live],[data-omui=alert],[data-omui=skip]{display:none!important}' +
        '[data-omui=mirror]{position:static!important;width:auto!important;height:auto!important;overflow:visible!important;' +
        'color:#000;font:11pt/1.5 system-ui,sans-serif}' +
        '[data-omui=mirror] *{color:inherit}' +
        '[data-omui=mirror] [data-omui-id]{position:static!important;width:auto!important;height:auto!important;overflow:visible!important}' +
        '[data-omui=mirror] [data-omui-line]{position:static!important;font-size:inherit!important;line-height:inherit!important;white-space:inherit}' +
        '[data-omui=mirror] [data-omui-word]{margin:0!important;white-space:inherit}' +
        '[data-omui=mirror] [data-omui-extent]{display:none}' +
        '[data-omui=mirror] h1,[data-omui=mirror] h2,[data-omui=mirror] h3,[data-omui=mirror] h4,[data-omui=mirror] h5,[data-omui=mirror] h6' +
        '{font-weight:700;margin:1.2em 0 .5em;break-after:avoid}' +
        '[data-omui=mirror] h1{font-size:1.8em}[data-omui=mirror] h2{font-size:1.4em}[data-omui=mirror] h3{font-size:1.15em}' +
        '[data-omui=mirror] p,[data-omui=mirror] ul,[data-omui=mirror] ol,[data-omui=mirror] pre,[data-omui=mirror] blockquote,' +
        '[data-omui=mirror] table{margin:0 0 .8em}' +
        '[data-omui=mirror] ul,[data-omui=mirror] ol{padding-left:1.6em}' +
        '[data-omui=mirror] li[data-omui-id]{display:list-item}[data-omui=mirror] ul>li{list-style:disc}[data-omui=mirror] ol>li{list-style:decimal}' +
        '[data-omui=mirror] li p{margin:0}' +
        '[data-omui=mirror] pre,[data-omui=mirror] code{font-family:ui-monospace,monospace;font-size:.92em}' +
        '[data-omui=mirror] pre{white-space:pre-wrap;border:1px solid #ccc;padding:.6em;break-inside:avoid}' +
        '[data-omui=mirror] a[href]{text-decoration:underline}' +
        '[data-omui=mirror] strong,[data-omui=mirror] b,[data-omui=mirror] th{font-weight:700}[data-omui=mirror] em,[data-omui=mirror] i{font-style:italic}' +
        '[data-omui=mirror] blockquote{border-left:3px solid #ccc;padding-left:1em}' +
        '[data-omui=mirror] table[data-omui-id]{display:table;border-collapse:collapse}' +
        '[data-omui=mirror] thead[data-omui-id]{display:table-header-group}[data-omui=mirror] tbody[data-omui-id]{display:table-row-group}' +
        '[data-omui=mirror] tr[data-omui-id]{display:table-row}' +
        '[data-omui=mirror] td[data-omui-id],[data-omui=mirror] th[data-omui-id]{display:table-cell;border:1px solid #999;padding:.2em .5em}' +
        '}';
      (document.head || body).appendChild(sheet);
      var layer = document.createElement('div');
      layer.style.position = 'fixed';
      layer.setAttribute('data-omui', 'mirror');
      body.appendChild(layer);
      P.layer = layer;
      // Only a view that scrolls scrolls. Bringing a match into view, a browser scrolls whatever clips it — the
      // layer, an element that only clips — and that would leave it off the canvas: put back.
      layer.addEventListener('scroll', function (e) {
        var t = e.target;
        if (!t || !t.hasAttribute || t.hasAttribute('data-omui-scroll')) return;
        if (t.scrollTop) t.scrollTop = 0;
        if (t.scrollLeft) t.scrollLeft = 0;
      }, true);
      P.polite = P.hidden(document.createElement('div'));
      P.polite.setAttribute('data-omui', 'live');
      P.polite.setAttribute('aria-live', 'polite');
      body.appendChild(P.polite);
      P.assertive = P.hidden(document.createElement('div'));
      P.assertive.setAttribute('data-omui', 'alert');
      P.assertive.setAttribute('aria-live', 'assertive');
      body.appendChild(P.assertive);
      document.addEventListener('paste', P.onPaste, true);
      document.addEventListener('copy', P.onCopy, true);
      document.addEventListener('cut', P.onCopy, true);
      window.addEventListener('focus', P.refreshClipboard);
      // window.omui: the page's agents, as the desktop's (openmui.tree@0.1).
      var omui = {
        request: P.request,
        describe: function () { return P.request({ op: 'describe' }); },
        snapshot: function (o) { return P.request(Object.assign({ op: 'snapshot' }, o || {})); },
        changes: function () { return P.request({ op: 'changes' }); },
        find: function (q) { return P.request({ op: 'find', q: q }); },
        act: function (node, action, o) { return P.request(Object.assign({ op: 'act', node: node, action: action }, o || {})); },
        invoke: function (verb, args, o) { return P.request(Object.assign({ op: 'invoke', verb: verb, args: args || {} }, o || {})); },
        wait: function (condition, o) { return P.request(Object.assign({ op: 'wait' }, condition || {}, o || {})); },
        capture: function (o) { return P.request(Object.assign({ op: 'capture' }, o || {})); },
        // The person's own agent, through a bridge on this machine (D-95): the pairing code to give it, and the end of it.
        link: function () { return P.linkStart(P.LINK_PORTS, P.link ? P.link.app : ''); },
        unlink: function () { P.linkStop(); },
        // How it stands (what the program shows: waiting, paired with whom, lost, expired, stopped); null before one began.
        linkState: function () {
          var l = P.link;
          return l ? { state: l.state, code: l.code, agent: l.agent, version: l.version || '', platform: l.platform || '', port: l.port, error: l.error || '' } : null;
        },
      };
      window.omui = Object.freeze(omui);
      P.offerWebMcp(window.omui);
    },

    // Where the reader is in the page's own document (the views they scrolled there, by node): the program asks
    // before each frame until its first is shown, so that frame is drawn at the same place; where they went on to
    // meanwhile is kept as the first frame is shown (`read`) and said when the layer takes the view (`scrolls`).
    read: null,
    places: function () {
      var at = new Map(), page = document.querySelector('[data-omui="static"]');
      if (!page || !page.querySelectorAll) return at;
      page.querySelectorAll('[data-omui-target]').forEach(function (el) {
        var x = Math.round(el.scrollLeft || 0), y = Math.round(el.scrollTop || 0);
        if (x || y) at.set(el.getAttribute('data-omui-target'), [x, y]);
      });
      return at;
    },
    reading: function () {
      var P = omuiPage;
      P.places().forEach(function (at, id) { P.send(P.SCROLL, at[0], at[1], id); });
    },
    // The page's own document read back (D-284: what was written is the page's data): every written node in order
    // — its id, its element's label and address, the words of an element that holds only words — and one node's
    // element as markup.
    projection: function () {
      var page = document.querySelector('[data-omui="static"]'), nodes = [];
      // Words only: no element in it but the look's own — a span that sets white space in the face the canvas set it
      // in (omui.semantic's look), neither a node nor a mark.
      var words = function (el) {
        for (var child = el.firstElementChild; child; child = child.nextElementSibling)
          if (child.tagName !== 'SPAN' || !child.hasAttribute('style') || child.hasAttribute('data-omui-target') || child.hasAttribute('data-omui-mark') || child.firstElementChild) return false;
        return true;
      };
      if (page && page.querySelectorAll) page.querySelectorAll('[data-omui-target]').forEach(function (el) {
        nodes.push({ id: el.getAttribute('data-omui-target'), label: el.getAttribute('aria-label') || '', href: el.getAttribute('href') || '',
                     text: words(el) ? el.textContent : '' });
      });
      return JSON.stringify({ lang: (document.documentElement && document.documentElement.lang) || '', nodes: nodes });
    },
    // What the page's document says is at a relation to it: `<link rel="search" href>` — the address as the
    // document says it (from where the page is: what a link of the page's own is written with, and what `file` takes).
    related: function (relation) {
      var all = document.querySelectorAll ? document.querySelectorAll('link') : [];
      for (var i = 0; i < all.length; i++)
        if (all[i].getAttribute('href') && (' ' + String(all[i].getAttribute('rel') || '').toLowerCase() + ' ').indexOf(' ' + relation + ' ') >= 0)
          return all[i].getAttribute('href');
      return '';
    },
    // A file of the page's own site, fetched for the program: its text, or why it did not come, said as the page's
    // events are (FILE, the asking's number). An address of another origin is not the page's to hand over.
    file: function (address, number) {
      var P = omuiPage, failed = function (why) { P.send(P.FILE, number, 0, String((why && why.message) || why)); };
      try {
        var resolved = new URL(address, document.baseURI);
        if (resolved.origin !== location.origin) return failed('not of the page\'s own site: ' + resolved.origin);
        fetch(resolved.href, { credentials: 'same-origin' })
          .then(function (response) { if (!response.ok) throw new Error('HTTP ' + response.status + ' for ' + resolved.pathname); return response.text(); })
          .then(function (text) { P.send(P.FILE, number, 1, text); }, failed);
      } catch (e) { failed(e); }
    },
    projected: function (id) {
      var page = document.querySelector('[data-omui="static"]'), all = page && page.querySelectorAll ? page.querySelectorAll('[data-omui-target]') : [];
      for (var i = 0; i < all.length; i++) if (all[i].getAttribute('data-omui-target') === id) return all[i].outerHTML;
      return '';
    },

    // WebMCP (Part 2 §4.1, C; the W3C WebML community group's draft of
    // 2 November 2026): where the browser lets a page offer tools to the
    // person's agent (document.modelContext), the page offers its operations
    // — the same ones window.omui and omui connect give, decided the same way
    // (openas) — with no line of the application's own; those that only read
    // say so (readOnlyHint). What needs the person's answer: the draft gives
    // the page no way to ask through the browser, so the page asks the person
    // itself and, if they say yes, sends it again as theirs to allow.
    //
    // Beside the interface, what else the program holds (a site's pages, a
    // game in a viewport — the runtime's other subjects): each operation of
    // each is a tool too, named as an MCP server names it (`site.describe`:
    // `site_describe`), its description, input schema and whether it only
    // reads taken from the subject's own listing — asked of the program once,
    // when the page begins, again with no line of the application's.
    offerWebMcp: function (omui) {
      var mc = typeof document !== 'undefined' && document.modelContext;
      if (!mc || typeof mc.registerTool !== 'function') return false;
      var actor = 'agent:webmcp';
      var words = function (answer) {
        var text = answer.exitCode === 0 ? JSON.stringify(answer.data) : (answer.errors[0] && answer.errors[0].text) || ('exit ' + answer.exitCode);
        return { content: [{ type: 'text', text: text }], isError: answer.exitCode !== 0 };
      };
      var withPictures = function (answer) {
        var out = words(answer);
        ['before', 'after'].forEach(function (when) {
          var p = answer.data && answer.data[when];
          if (p && p.base64) out.content.push({ type: 'image', data: p.base64, mimeType: 'image/png' });
        });
        return out;
      };
      // An answer the person must give: asked on the page, then the request again as theirs to allow.
      var decided = function (request, answer) {
        var asks = answer.errors.filter(function (e) { return e.code === 'needs-answer'; })[0];
        if (answer.exitCode !== 2 || !asks) return Promise.resolve(words(answer));
        var yes = typeof window.confirm === 'function' && window.confirm(asks.text || 'An agent asks to do this. Allow it?');
        if (!yes) return Promise.resolve({ content: [{ type: 'text', text: 'the person declined: nothing was done' }], isError: true });
        return omui.request(Object.assign({}, request, { answer: asks.answer || 'yes', actor: actor + ';via=person:user' })).then(words);
      };
      var tool = function (name, description, properties, required, reads, run) {
        return { name: name, description: description,
                 inputSchema: { type: 'object', properties: properties, required: required || [] },
                 annotations: { readOnlyHint: reads }, execute: run };
      };
      var str = { type: 'string' }, obj = { type: 'object' }, arr = { type: 'array' }, bool = { type: 'boolean' };
      // What an agent gives a tool: the members the tool declares, and no others. Whether a person agrees is never among
      // them (`answer`, `approval`): that is asked on the page.
      var given = function (i, properties) {
        var out = {};
        Object.keys(properties || {}).forEach(function (name) { if (i && name !== 'answer' && name !== 'approval' && i[name] !== undefined) out[name] = i[name]; });
        return out;
      };
      var steps = function (i) {
        return (Array.isArray(i && i.steps) ? i.steps : []).map(function (step) {
          var one = Object.assign({}, step);
          delete one.answer; delete one.approval; delete one.actor;
          return one;
        });
      };
      var tools = [
        tool('ui_snapshot', 'The interface as a tree of semantic nodes: role, name, value, state, actions, bounds.',
             { root: str, depth: { type: 'number' } }, [], true, function (i) { return omui.snapshot({ root: (i && i.root) || undefined, depth: (i && i.depth) || undefined }).then(words); }),
        tool('ui_find', 'Nodes matching a query: {role, name (wildcards), id, state}.', { q: obj }, ['q'], true,
             function (i) { return omui.find(i.q).then(words); }),
        tool('ui_act', 'Performs an action a node offers (activate, toggle, set_value…); dry_run says what it would do.',
             { node: str, action: str, args: obj, dry_run: bool }, ['node', 'action'], false, function (i) {
               var request = { op: 'act', node: i.node, action: i.action, args: i.args || {}, dry_run: !!i.dry_run, actor: actor };
               return omui.request(request).then(function (a) { return decided(request, a); });
             }),
        tool('ui_invoke', 'Invokes an application verb (ui_snapshot of the app lists none; describe does).', { verb: str, args: obj }, ['verb'], false,
             function (i) {
               var request = { op: 'invoke', verb: i.verb, args: i.args || {}, actor: actor };
               return omui.request(request).then(function (a) { return decided(request, a); });
             }),
        tool('ui_transaction', 'Steps performed as one: all done, or all taken back.', { steps: arr, label: str }, ['steps'], false,
             function (i) { return omui.request({ op: 'transaction', steps: steps(i), label: i.label || '', actor: actor }).then(words); }),
        tool('ui_preview', 'What steps would make, shown before anything is allowed: the pictures before and after and the changes; nothing stays.',
             { steps: arr }, ['steps'], true, function (i) { return omui.request({ op: 'preview', steps: steps(i), actor: actor }).then(withPictures); }),
        tool('ui_undo', 'Takes back the last step of the history (redo: puts it forward again).', { redo: bool, scope: str }, [], false,
             function (i) { return omui.request({ op: i && i.redo ? 'redo' : 'undo', scope: (i && i.scope) || undefined, actor: actor }).then(words); }),
        tool('ui_capture', 'The pixels of the page, or of a node, as a PNG.', { node: str }, [], true, function (i) {
          return omui.capture(i && i.node ? { node: i.node } : {}).then(function (a) {
            if (a.exitCode !== 0 || !a.data || !a.data.base64) return words(a);
            return { content: [{ type: 'image', data: a.data.base64, mimeType: 'image/png' }] };
          });
        }),
      ];
      tools.forEach(function (t) { mc.registerTool(t); });
      omuiPage.webMcpTools = tools.map(function (t) { return t.name; });
      // The other subjects' operations, from their listings (`describe` a subject, whole).
      var offered = function (listed) {
        return tool(String(listed.name).replace(/[^A-Za-z0-9_-]/g, '_').slice(0, 64), listed.description || '',
                    (listed.inputSchema && listed.inputSchema.properties) || {}, (listed.inputSchema && listed.inputSchema.required) || [],
                    listed.effect === 'read', function (i) {
                      var request = Object.assign(given(i, listed.inputSchema && listed.inputSchema.properties), { op: listed.name, actor: actor });
                      return omui.request(request).then(function (a) { return decided(request, a); });
                    });
      };
      omuiPage.webMcpSubjects = omui.request({ op: 'subjects' }).then(function (here) {
        var others = ((here.data && here.data.subjects) || []).filter(function (s) { return s && s.name && s.name !== 'ui'; });
        return Promise.all(others.map(function (s) {
          return omui.request({ op: 'describe', subject: s.name, detail: 'full' }).then(function (whole) {
            ((whole.data && whole.data.tools) || []).forEach(function (listed) {
              var t = offered(listed);
              if (omuiPage.webMcpTools.indexOf(t.name) >= 0) return;  // a name once
              mc.registerTool(t);
              omuiPage.webMcpTools.push(t.name);
            });
          });
        }));
      });
      return true;
    },

    // The canvas's box on the page, for what is placed over it; the mirror's
    // layer follows it (set only when it moved: this runs every frame).
    over: function (r) {
      var P = omuiPage, l = P.layer;
      if (!r) {
        var canvas = omuiCanvas(P.selector);
        r = canvas ? canvas.getBoundingClientRect() : { left: 0, top: 0, width: 0, height: 0 };
      }
      var key = r.left + ',' + r.top + ',' + r.width + ',' + r.height;
      if (l && l.omuiBox !== key) {
        l.omuiBox = key;
        l.style.left = r.left + 'px';
        l.style.top = r.top + 'px';
        l.style.width = r.width + 'px';
        l.style.height = r.height + 'px';
      }
      return r;
    },

    // Whether the focus is the program's to move: on nothing, the canvas,
    // the textarea or the mirror (never off another part of the page).
    ours: function (el) {
      var P = omuiPage;
      return !el || el === document.body || el === omuiCanvas(P.selector) || el === P.textarea || P.layer.contains(el);
    },

    // ── input methods ──

    onCompositionStart: function (e) {
      if (!e.isTrusted) return;
      omuiPage.composing = true;
    },
    onCompositionUpdate: function (e) {
      if (!e.isTrusted) return;
      // The caret at the composition's end, as a byte offset (openmui counts
      // bytes; the textarea's own selection lags the event).
      var data = e.data || '', at = lengthBytesUTF8(data);
      omuiPage.send(omuiPage.PREEDIT, at, at, data);
    },
    onCompositionEnd: function (e) {
      if (!e.isTrusted) return;
      var P = omuiPage;
      P.composing = false;
      P.send(P.PREEDIT, -1, -1, '');
      if (e.data) P.send(P.TEXT, 0, 0, e.data);
      P.textarea.value = '';
    },
    onInput: function (e) {
      var P = omuiPage;
      if (!e.isTrusted || e.isComposing || P.composing) return;
      var type = e.inputType || '';
      if ((type === 'insertText' || type === 'insertReplacementText') && e.data) P.send(P.TEXT, 0, 0, e.data);
      else if (type === 'insertLineBreak' || type === 'insertParagraph') P.send(P.KEY, 0, 0, 'Enter');
      else if (type === 'deleteContentBackward') P.send(P.KEY, 0, 0, 'Backspace');
      else if (type === 'deleteContentForward') P.send(P.KEY, 0, 0, 'Delete');
      P.textarea.value = '';
    },

    textInput: function (x, y, width, height, label) {
      var P = omuiPage, t = P.textarea;
      if (!t) return;
      if (width < 0) {
        if (document.activeElement === t) {
          t.blur();
          P.focusTo(P.focused);
        }
        return;
      }
      var r = P.over();
      t.style.left = (r.left + x) + 'px';
      t.style.top = (r.top + y) + 'px';
      t.style.height = Math.max(1, height) + 'px';
      if (label) t.setAttribute('aria-label', label);
      else t.removeAttribute('aria-label');
      if (document.activeElement !== t && P.ours(document.activeElement)) t.focus({ preventScroll: true });
    },

    // ── the clipboard ──

    onPaste: function (e) {
      var P = omuiPage;
      if (!e.isTrusted || !e.clipboardData) return;
      var text = e.clipboardData.getData('text/plain') || '';
      P.clipboard = text;
      if (e.target !== P.textarea) return;
      e.preventDefault();
      // The paste chord is the program's key (it reads the clipboard then);
      // a paste otherwise (a phone's menu) is text typed.
      if (!P.pasteKey && text) P.send(P.TEXT, 0, 0, text);
      P.pasteKey = false;
    },
    onCopy: function (e) {
      // The program copies when it hears the chord; the textarea has nothing to give.
      if (e.isTrusted && e.target === omuiPage.textarea) e.preventDefault();
    },
    // Back in the page: what the clipboard holds now, where the person allowed reading it.
    refreshClipboard: function () {
      var c = typeof navigator !== 'undefined' && navigator.clipboard;
      if (!c || !c.readText || !navigator.permissions) return;
      navigator.permissions.query({ name: 'clipboard-read' }).then(function (p) {
        if (p.state !== 'granted') return;
        return c.readText().then(function (t) { omuiPage.clipboard = t; });
      }).catch(function () {});
    },
    writeClipboard: function (text) {
      omuiPage.clipboard = text;
      var c = typeof navigator !== 'undefined' && navigator.clipboard;
      if (c && c.writeText) c.writeText(text).catch(function () {});
    },
    // An address outside the program: a new tab while the person's last
    // input still allows one (the program answers it a frame later, inside
    // the browser's transient activation), else this tab. Only http, https
    // and mailto (never javascript:). An address without a scheme is one of
    // the page's own site (`../guide/`, `#install`): from where the page is,
    // in this tab — the browser's own step, its history and its way back.
    openUrl: function (url) {
      if (!/^[a-z][a-z0-9+.-]*:/i.test(url)) {
        var own;
        try { own = new URL(url, document.baseURI); } catch (e) { return false; }
        if (!/^https?:$/i.test(own.protocol)) return false;
        window.location.assign(own.href);
        return true;
      }
      if (!/^(https?:\/\/|mailto:)/i.test(url)) return false;
      var a = typeof navigator !== 'undefined' && navigator.userActivation;
      if (!a || a.isActive) {
        window.open(url, '_blank', 'noopener,noreferrer');
        return true;
      }
      window.location.assign(url);
      return true;
    },
    // A file given to the person: downloaded under its name (the bytes
    // copied out of the program's memory first).
    offerFile: function (name, type, bytes) {
      if (typeof document === 'undefined' || typeof Blob === 'undefined' || typeof URL === 'undefined' || !URL.createObjectURL) return false;
      var url = URL.createObjectURL(new Blob([bytes.slice()], { type: type || 'application/octet-stream' }));
      var a = document.createElement('a');
      a.href = url; a.download = name; a.style.display = 'none';
      document.body.appendChild(a); a.click(); document.body.removeChild(a);
      setTimeout(function () { URL.revokeObjectURL(url); }, 60000);
      omuiPage.offered = (omuiPage.offered || []).concat([{ name: name, type: type, size: bytes.length }]);
      return true;
    },

    // ── the semantic DOM mirror ──

    // The element a node is. `tag` says which (a batch gives it when the element is made, a text for what stands in
    // it); an element of another tag is another element: what the first had goes with it.
    element: function (id, tag) {
      var P = omuiPage, el = P.nodes.get(id);
      if (el && (!tag || el.tagName.toLowerCase() === tag)) return el;
      var made = P.make(id, tag || 'div');
      if (el) {
        Object.keys(el.omuiSet).forEach(function (k) { made.setAttribute(k, el.omuiSet[k]); });
        made.omuiSet = el.omuiSet;
        while (el.firstChild) made.appendChild(el.firstChild);
        made.omuiContent = el.omuiContent;
        ['left', 'top', 'width', 'height'].forEach(function (k) { if (el.style[k]) made.style[k] = el.style[k]; });
        if (el.omuiInline) P.inline(made, true);
        if (el.parentNode) {
          el.parentNode.insertBefore(made, el);
          el.parentNode.removeChild(el);
        }
      }
      P.nodes.set(id, made);
      return made;
    },

    make: function (id, tag) {
      var P = omuiPage, el = null;
      // The page's own document (the static projection), where it has this node as this element: the same element
      // goes on — placed over the canvas, its text the tree's now.
      var had = P.adoptable && P.adoptable.get(id);
      if (had) {
        P.adoptable.delete(id);
        if (had.tagName.toLowerCase() === tag) {
          el = had;
          while (el.firstChild) el.removeChild(el.firstChild);
          // How the page set it before the program (its look: margins, a face, a size) ends here: the layer places
          // it by the frame.
          el.removeAttribute('style');
          el.removeAttribute('data-omui-look');
        }
      }
      if (!el) el = document.createElement(tag);
      el.setAttribute('data-omui-id', id);
      el.style.position = 'absolute';
      el.omuiNode = true;
      el.omuiSet = {};
      el.omuiContent = [];
      el.addEventListener('click', function (e) {
        // The element activated, not each it lies in; the program answers for it (a link's address too) — but a
        // link clicked with a modifier is the browser's (a new tab), and one the pointer pressed was the program's
        // already, by the press itself. A part of a link on a later line is its link.
        e.stopPropagation();
        var link = P.linkAt(e.target);
        if (link && (e.button || e.ctrlKey || e.metaKey || e.shiftKey || e.altKey)) return;
        if (e.preventDefault) e.preventDefault();
        var pressed = P.pressed;
        P.pressed = null;
        if (link && pressed === link) return;
        if (e.isTrusted) P.send(P.ACTIVATE, 0, 0, (link && (link.getAttribute('data-omui-part') || link.getAttribute('data-omui-id'))) || id);
      });
      el.addEventListener('focus', function (e) {
        if (e.isTrusted && !P.focusing) {
          P.focused = id;
          P.send(P.FOCUS, 0, 0, id);
        }
      });
      return el;
    },

    // What the page had before the program: its projection's elements by the node each is. Only once the program's
    // frame is shown: where it never is (no device drew it), the page's document stays whole, the reader's still.
    adopt: function () {
      var P = omuiPage;
      P.adoptable = new Map();
      var page = document.querySelector('[data-omui="static"]');
      if (!page || !page.querySelectorAll || window.omuiHasPresented !== true) return;
      page.querySelectorAll('[data-omui-target]').forEach(function (el) { P.adoptable.set(el.getAttribute('data-omui-target'), el); });
    },

    // Whether an element stands in its parent's text (a link in a sentence): placed by the text, no box of its own.
    inline: function (el, on) {
      el.omuiInline = !!on;
      if (on) {
        el.setAttribute('data-omui-inline', '');
        el.style.position = '';
        el.style.left = el.style.top = el.style.width = el.style.height = '';
      } else {
        el.removeAttribute('data-omui-inline');
        el.style.position = 'absolute';
      }
    },

    // A view that scrolls: its element scrolls on the page too, as far and to the same place. What the page itself
    // scrolls it to — the browser's find-in-page bringing a match into view, an anchor followed — is said to the
    // program, which goes there; what the program set is not said back.
    scrolls: function (el, id, s) {
      var P = omuiPage;
      if (!s) {
        el.removeAttribute('data-omui-scroll');
        if (el.omuiSpacer && el.omuiSpacer.parentNode === el) el.removeChild(el.omuiSpacer);
        el.omuiSpacer = null;
        return;
      }
      if (!el.omuiAt) {
        el.addEventListener('scroll', function () {
          if (!el.omuiAt || !el.hasAttribute('data-omui-scroll')) return;
          var x = Math.round(el.scrollLeft), y = Math.round(el.scrollTop);
          if (Math.abs(x - el.omuiAt[0]) < 1 && Math.abs(y - el.omuiAt[1]) < 1) return;
          el.omuiAt = [x, y];
          P.send(P.SCROLL, x, y, id);
        });
      }
      el.setAttribute('data-omui-scroll', '');
      // As far as the view goes: a mark at the end of what it scrolls (its children may end before it).
      if (!el.omuiSpacer) {
        el.omuiSpacer = document.createElement('span');
        el.omuiSpacer.setAttribute('data-omui-extent', '');
        el.omuiSpacer.style.position = 'absolute';
        el.omuiSpacer.style.width = el.omuiSpacer.style.height = '1px';
      }
      el.omuiSpacer.style.left = (s[2] + (parseFloat(el.style.width) || 0) - 1) + 'px';
      el.omuiSpacer.style.top = (s[3] + (parseFloat(el.style.height) || 0) - 1) + 'px';
      if (el.omuiSpacer.parentNode !== el) el.appendChild(el.omuiSpacer);
      el.omuiAt = [s[0], s[1]];
      el.scrollLeft = s[0];
      el.scrollTop = s[1];
      // The reader's own place in it before the program (where they were in the page's document as the first frame
      // was shown), where the program is not there: the element is where they were, and the program is told.
      var had = P.read && P.read.get(id);
      if (had) P.read.delete(id);
      if (had && (Math.abs(had[0] - s[0]) >= 1 || Math.abs(had[1] - s[1]) >= 1)) {
        el.scrollLeft = had[0];
        el.scrollTop = had[1];
        el.omuiAt = [Math.round(el.scrollLeft), Math.round(el.scrollTop)];
        if (Math.abs(el.omuiAt[0] - s[0]) >= 1 || Math.abs(el.omuiAt[1] - s[1]) >= 1) P.send(P.SCROLL, el.omuiAt[0], el.omuiAt[1], id);
      }
    },

    // A piece of an element's own text: a run, an element a mark makes ({tag, set, c}), a child node standing in
    // the text ({tag, node, c}).
    piece: function (p) {
      var P = omuiPage;
      if (typeof p === 'string') return document.createTextNode(p);
      if ('t' in p) return P.word(p);
      var el;
      if (p.node) {
        el = P.element(p.node, p.tag);
        P.inline(el, true);
        el.omuiContent.forEach(function (n) { if (n.parentNode === el) el.removeChild(n); });
      } else {
        el = document.createElement(p.tag);
        Object.keys(p.set || {}).forEach(function (k) { el.setAttribute(k, p.set[k]); });
      }
      var inner = (p.c || []).map(P.piece);
      inner.forEach(function (n) { el.appendChild(n); });
      if (p.node) el.omuiContent = inner;
      return el;
    },

    // An element's own text: its pieces before its children.
    setContent: function (el, pieces) {
      var P = omuiPage;
      el.omuiContent.forEach(function (n) { if (n.parentNode === el) el.removeChild(n); });
      var before = el.firstChild;  // what is left is its children
      el.omuiContent = pieces.map(function (p) { return el.insertBefore(P.piece(p), before); });
      P.ended(el, before);
    },

    // An element's own text ends where it ends: a line's break after it, so that a selection across elements reads
    // them apart ("…tests." and "Install", not "…tests.Install") in every browser — an element placed over the
    // canvas is out of the page's flow, and not every browser parts such elements' words itself.
    ended: function (el, before) {
      if (!el.omuiContent.length || el.omuiInline) return;
      el.omuiContent.push(el.insertBefore(document.createElement('br'), before));
    },

    // An element's own text as the canvas draws it, line by line: a line ({box, c, br}) is a span of the element's
    // text, and in it each word ({t, x, w}) is a span — so what the browser finds and what a person selects is on the
    // word seen, and a phrase is one text across its words and its lines. A line that ends where the text breaks
    // (`br`: a line of code, a break written in a paragraph) ends with the break. Where each line and each word
    // stands is set with the batch's others, from what the page measures of them (fit).
    setLines: function (el, lines) {
      var P = omuiPage;
      el.omuiContent.forEach(function (n) { if (n.parentNode === el) el.removeChild(n); });
      var before = el.firstChild;
      el.omuiContent = [];
      lines.forEach(function (line) {
        var span = document.createElement('span'), s = span.style, b = line.box;
        span.setAttribute('data-omui-line', '');
        span.omuiBox = b;
        span.omuiIn = el;
        s.lineHeight = b[3] + 'px';
        s.fontSize = Math.max(4, b[3] * 0.72) + 'px';
        span.omuiWords = [];
        P.lining = span;
        line.c.map(P.piece).forEach(function (n) { span.appendChild(n); });
        P.lining = null;
        P.fitting.push(span);
        el.omuiContent.push(el.insertBefore(span, before));
        // The break after the line, not in it: the line's span is one piece, as high as its letters.
        if (line.br) el.omuiContent.push(el.insertBefore(document.createTextNode('\n'), before));
      });
      P.ended(el, before);
    },

    // A word of a line: its letters (and the white space after them) at the place the canvas draws them.
    word: function (p) {
      var P = omuiPage, span = document.createElement('span');
      span.setAttribute('data-omui-word', '');
      span.omuiX = p.x;
      span.omuiWidth = p.w;
      span.appendChild(document.createTextNode(p.t));
      if (P.lining) P.lining.omuiWords.push(span);
      return span;
    },

    // The lines a batch made, set where the canvas drew them: measured together, then set together (three layouts
    // of the page for a batch, not three a word). First a line's letters take the size at which its words are as
    // wide as drawn, taken together — so the letters' shapes stay their own. Then each word is spaced from the next
    // by what is left of the way to it (a margin: the words stay one text). Last each line, a span in its element's
    // flow, is moved from where the flow put it to its box.
    fit: function () {
      var P = omuiPage, lines = P.fitting;
      if (!lines.length) return;
      P.fitting = [];
      // A word's letters, and the white space after them, as wide as the page's font makes them.
      var letters = function (w) { return w.getBoundingClientRect().width; };
      var measure = function () { return lines.map(function (line) { return line.omuiWords.map(letters); }); };
      var wide = measure();
      lines.forEach(function (line, i) {
        var drawn = 0, natural = 0;
        line.omuiWords.forEach(function (w, j) { if (wide[i][j] > 0 && w.omuiWidth > 0) { drawn += w.omuiWidth; natural += wide[i][j]; } });
        if (natural > 0) line.style.fontSize = Math.min(parseFloat(line.style.fontSize) * drawn / natural, line.omuiBox[3]) + 'px';
      });
      wide = measure();
      lines.forEach(function (line, i) {
        line.omuiWords.forEach(function (w, j, all) {
          // The first word begins where it is drawn in its line; each goes on to where the next begins.
          if (j === 0 && w.omuiX) w.style.marginLeft = w.omuiX + 'px';
          if (j + 1 === all.length || !(wide[i][j] > 0)) return;
          var left = all[j + 1].omuiX - w.omuiX - wide[i][j];
          if (Math.abs(left) > 0.05) w.style.marginRight = left + 'px';
        });
      });
      // Where the flow put each line (its first piece: a line that ends with a break goes on below), in its element.
      var boxes = new Map();
      var placed = lines.map(function (line) {
        var el = line.omuiIn;
        if (!boxes.has(el)) boxes.set(el, el.getBoundingClientRect());
        var pieces = line.getClientRects ? line.getClientRects() : null;
        return [boxes.get(el), pieces && pieces.length ? pieces[0] : line.getBoundingClientRect()];
      });
      lines.forEach(function (line, i) {
        var el = placed[i][0], at = placed[i][1], b = line.omuiBox;
        // The line's left edge at its box's; its letters' middle at the middle of the box (a line's box stands
        // evenly about its letters).
        line.style.left = (b[0] - (at.left - el.left)) + 'px';
        line.style.top = (b[1] + b[3] / 2 - (at.top + at.height / 2 - el.top)) + 'px';
      });
    },

    // The skip link followed: the page's focus back on the canvas, the
    // program's on the main landmark's first focusable node.
    followSkip: function () {
      var P = omuiPage;
      if (!P.skipTo) return;
      omuiCanvas(P.selector).focus({ preventScroll: true });
      P.send(P.FOCUS, 0, 0, P.skipTo);
    },

    focusTo: function (id) {
      var P = omuiPage;
      P.focused = id;
      var el = id ? P.nodes.get(id) : null;
      if (!el || document.activeElement === P.textarea || !P.ours(document.activeElement)) return;
      P.focusing = true;
      el.focus({ preventScroll: true });
      P.focusing = false;
    },

    announce: function (region, text) {
      // The same words again are still news: emptied, then said.
      region.textContent = '';
      region.textContent = text;
    },

    mirror: function (batch) {
      var P = omuiPage, b = JSON.parse(batch);
      P.over();
      (b.remove || []).forEach(function (id) {
        var el = P.nodes.get(id);
        if (!el) return;
        if (el.parentNode) el.parentNode.removeChild(el);
        P.nodes.delete(id);
      });
      if (!P.adoptable) P.adopt();
      var nodes = b.nodes || [];
      nodes.forEach(function (n) {
        var el = P.element(n.id, n.tag);
        var set = n.set || {};
        Object.keys(set).forEach(function (k) { el.setAttribute(k, set[k]); el.omuiSet[k] = set[k]; });
        (n.unset || []).forEach(function (k) { el.removeAttribute(k); delete el.omuiSet[k]; });
        if ('inline' in n) P.inline(el, n.inline);
        if ('text' in n) P.setContent(el, n.text ? [n.text] : []);
        if (n.content) P.setContent(el, n.content);
        if (n.lines) P.setLines(el, n.lines);
        if (n.box && !el.omuiInline) {
          el.style.left = n.box[0] + 'px';
          el.style.top = n.box[1] + 'px';
          el.style.width = n.box[2] + 'px';
          el.style.height = n.box[3] + 'px';
        }
      });
      // Children in order after the element's own text, once every element exists: only what is out of place moves.
      // What stands in the text is the text's.
      nodes.forEach(function (n) {
        if (!n.children) return;
        var el = P.nodes.get(n.id), want = [], held = [];
        n.children.forEach(function (c) {
          var child = P.nodes.get(c);
          if (child) want.push(child);
        });
        for (var c = el.firstElementChild; c; c = c.nextElementSibling) if (c.omuiNode && !c.omuiInline) held.push(c);
        var current = [];
        held.forEach(function (c) {
          if (want.indexOf(c) < 0) el.removeChild(c);
          else current.push(c);
        });
        want.forEach(function (child, i) {
          if (current[i] === child) return;
          var from = current.indexOf(child);
          if (from >= 0) current.splice(from, 1);
          el.insertBefore(child, current[i] || null);
          current.splice(i, 0, child);
        });
      });
      // In the page before anything is measured or scrolled: an element outside it has no size and stays where it is
      // (the first batch's views would be left at their tops, the canvas elsewhere).
      if (b.root) {
        var root = P.nodes.get(b.root);
        if (root && root.parentNode !== P.layer) P.layer.appendChild(root);
      }
      P.fit();
      // Where each view that scrolls is, once what it scrolls is in place.
      nodes.forEach(function (n) { if ('scroll' in n) P.scrolls(P.nodes.get(n.id), n.id, n.scroll); });
      P.answerPress();
      if ('focus' in b) P.focusTo(b.focus);
      if ('skip' in b) {
        P.skipTo = b.skip ? b.skip.to : null;
        P.skip.hidden = !b.skip;
        var zh = /^zh/.test((document.documentElement && document.documentElement.lang) || '');
        P.skip.textContent = zh ? '跳到主要内容' : 'Skip to main content';
        if (b.skip && b.skip.name) P.skip.title = b.skip.name;
      }
      if (b.live) P.announce(P.polite, b.live);
      if (b.alert) P.announce(P.assertive, b.alert);
    },

    // ── the agent link (D-95): the person's own agent, through a bridge on 127.0.0.1 ──
    //
    // Started by the program (omui_web_link_start: a "copy the prompt" press),
    // never by itself: it looks for a bridge (omui connect) at the ports given,
    // says hello with the pairing code it made and the program shows, then
    // takes the agent's requests one at a time and answers them through
    // window.omui's path (the bus: openas decides each, S-10, S-11). What it
    // is doing goes to the program as a LINK line (JSON).
    link: null,
    linkStart: function (ports, app) {
      var P = omuiPage;
      if (P.link && P.link.state !== 'stopped' && P.link.state !== 'expired') return P.link.code;
      var bytes = new Uint8Array(8);
      crypto.getRandomValues(bytes);
      var abc = 'ABCDEFGHJKMNPQRSTUVWXYZ23456789';  // no I, L, O, 0, 1: read aloud, typed again
      var code = '';
      for (var i = 0; i < 8; i++) code += abc[bytes[i] % abc.length];
      code = code.slice(0, 4) + '-' + code.slice(4);
      P.link = { code: code, ports: ports, app: app || '', state: 'waiting', port: 0, session: '', agent: '', until: Date.now() + 600000, stopped: false };
      P.linkSay();
      P.linkHello(P.link);
      return code;
    },
    linkStop: function () {
      var P = omuiPage, l = P.link;
      if (!l) return;
      l.stopped = true;
      l.state = 'stopped';
      P.linkSay();
    },
    linkSay: function () {
      var P = omuiPage, l = P.link;
      if (!l) return;
      P.send(P.LINK, 0, 0, JSON.stringify({ state: l.state, code: l.code, port: l.port, agent: l.agent, version: l.version || '', platform: l.platform || '', error: l.error || '' }));
    },
    linkHello: function (l) {
      var P = omuiPage;
      if (l.stopped || P.link !== l) return;
      if (Date.now() > l.until) { l.state = 'expired'; P.linkSay(); return; }
      var tries = l.ports.map(function (port) {
        return fetch('http://127.0.0.1:' + port + '/omui/v1/hello', {
          method: 'POST', headers: { 'content-type': 'application/json' }, cache: 'no-store',
          body: JSON.stringify({ code: l.code, app: l.app || '', page: (typeof location !== 'undefined' ? location.href : '') })
        }).then(function (r) {
          return r.json().then(function (body) { return { ok: r.ok, body: body, port: port }; });
        });
      });
      Promise.allSettled(tries).then(function (all) {
        if (l.stopped || P.link !== l) return;
        var paired = null, refused = null;
        all.forEach(function (a) {
          if (a.status !== 'fulfilled') return;
          if (a.value.ok && !paired) paired = a.value;
          else if (!a.value.ok) refused = a.value;
        });
        if (paired) {
          l.port = paired.port;
          l.session = paired.body.session;
          l.agent = paired.body.agent || 'an agent';
          l.version = paired.body.version || '';
          l.platform = paired.body.platform || '';
          l.state = 'paired';
          l.error = '';
          P.linkSay();
          P.linkPoll(l);
          return;
        }
        if (refused && refused.body && refused.body.error) { l.error = refused.body.error; P.linkSay(); }
        setTimeout(function () { P.linkHello(l); }, 1500);
      });
    },
    linkPoll: function (l) {
      var P = omuiPage;
      if (l.stopped || P.link !== l) return;
      var base = 'http://127.0.0.1:' + l.port + '/omui/v1/';
      fetch(base + 'next?session=' + encodeURIComponent(l.session), { cache: 'no-store' }).then(function (r) {
        if (l.stopped) return null;
        if (r.status === 204) return null;
        if (!r.ok) throw new Error('the bridge answered ' + r.status);
        return r.json();
      }).then(function (job) {
        if (!job || l.stopped) { P.linkPoll(l); return; }
        // Answered through window.omui's path, then the next.
        P.request(job.request).then(function (reply) {
          return fetch(base + 'reply?session=' + encodeURIComponent(l.session), {
            method: 'POST', headers: { 'content-type': 'application/json' }, cache: 'no-store',
            body: JSON.stringify({ id: job.id, reply: reply })
          });
        }).catch(function () {}).then(function () { P.linkPoll(l); });
      }).catch(function (e) {
        // The bridge went (stopped, restarted): look for it again a while.
        if (l.stopped || P.link !== l) return;
        l.state = 'lost';
        l.error = String(e && e.message || e);
        l.until = Date.now() + 600000;
        P.linkSay();
        setTimeout(function () { P.linkHello(l); }, 1500);
      });
    },

    // ── window.omui ──

    // In a program whose agent surface is a part of its own (a world's), the first request waits for it
    // (window.omuiAsked, the page's loader) and is answered as any other; a page never asked never fetches it.
    request: function (req) {
      var P = omuiPage, coming = window.omuiAsked && window.omuiAsked();
      if (coming) return coming.then(function () { return P.request(req); });
      return new Promise(function (resolve) {
        var re = P.nextAgent++;
        P.agents.set(re, { records: [], resolve: resolve });
        P.send(P.AGENT, 0, 0, JSON.stringify(Object.assign({}, req, { re: re })));
      });
    },

    // A record answering a request; its `result` settles the promise with
    // {exitCode, data, errors, records}.
    reply: function (line) {
      var P = omuiPage, r = JSON.parse(line), pending = P.agents.get(r.re);
      if (!pending) return;
      pending.records.push(r);
      if (r.kind !== 'result') return;
      P.agents.delete(r.re);
      var data = null, errors = [];
      pending.records.forEach(function (x) {
        if (x.kind === 'data') data = x.data;
        if (x.kind === 'error') errors.push(x);
      });
      pending.resolve({ exitCode: r.exitCode, data: data, errors: errors, records: pending.records });
    },
  },

  // The page's listeners (before the canvas's: whether an event is the
  // person's is known first), the hidden textarea, the mirror's layer, the
  // live regions, window.omui; what they hear goes to `callback`.
  omui_web_open__deps: ['$omuiPage', '$omuiSoundPrime', '$UTF8ToString'],
  omui_web_open: function (selector, callback) {
    omuiPage.open(UTF8ToString(selector), callback);
    omuiSoundPrime();
  },

  // Whether the event being dispatched is the person's (isTrusted).
  omui_web_trusted__deps: ['$omuiPage'],
  omui_web_trusted: function () {
    return omuiPage.trusted ? 1 : 0;
  },

  // The textarea at the caret (logical pixels on the canvas), named for the
  // field; a negative width puts it away.
  omui_web_text_input__deps: ['$omuiPage', '$UTF8ToString'],
  omui_web_text_input: function (x, y, width, height, label) {
    omuiPage.textInput(x, y, width, height, UTF8ToString(label));
  },

  // A batch of the semantic DOM mirror's, as JSON.
  omui_web_mirror__deps: ['$omuiPage', '$UTF8ToString'],
  omui_web_mirror: function (batch) {
    omuiPage.mirror(UTF8ToString(batch));
  },

  // The agent link: looking for a bridge with a pairing code (returned, in memory the caller frees), and its end.
  omui_web_link_start__deps: ['$omuiPage', '$UTF8ToString', '$stringToNewUTF8'],
  omui_web_link_start: function (app) {
    return stringToNewUTF8(omuiPage.linkStart(omuiPage.LINK_PORTS, UTF8ToString(app)));
  },
  omui_web_link_stop__deps: ['$omuiPage'],
  omui_web_link_stop: function () { omuiPage.linkStop(); },

  omui_web_agent_reply__deps: ['$omuiPage', '$UTF8ToString'],
  omui_web_agent_reply: function (line) {
    omuiPage.reply(UTF8ToString(line));
  },

  // The clipboard as the page last knew it, in memory the caller frees.
  omui_web_clipboard__deps: ['$omuiPage', '$stringToNewUTF8'],
  omui_web_clipboard: function () {
    return stringToNewUTF8(omuiPage.clipboard);
  },

  omui_web_set_clipboard__deps: ['$omuiPage', '$UTF8ToString'],
  omui_web_set_clipboard: function (text) {
    omuiPage.writeClipboard(UTF8ToString(text));
  },

  omui_web_open_url__deps: ['$omuiPage', '$UTF8ToString'],
  omui_web_open_url: function (url) {
    return omuiPage.openUrl(UTF8ToString(url)) ? 1 : 0;
  },

  // A recording the page plays beside the interface (AG8: a show's sound): one <audio> of the page's own, kept on
  // the clock the program gives — `at` seconds when it called, advancing at `rate` (0: held). The file is fetched
  // whole the first time (a few hundred kilobytes: it seeks anywhere, whatever the server says of ranges). Each frame
  // it is compared with where that clock is and its rate set a little faster or slower in proportion (at most 8%,
  // its pitch kept), so it comes into step without a jump; it is moved only when far off (a quarter second: a
  // seek, a stall). A start begins ahead by what the last start took to sound (learned). What the comparison found
  // once a start has settled (a second after it) is kept for a check (window.omuiSoundDrift). A browser that lets
  // sound play only from a person's own gesture (Safari) has the element readied on their first press or key.
  $omuiSound: {audio: null, url: '', at: 0, rate: 0, since: 0, loop: 0, drift: [], times: [], settled: 0, ready: false, primed: false, lead: 0.04, started: 0,
               frame: 0},
  // A frame begins (the program's clock reads its time for it): a call later in the frame is anchored here.
  omui_web_frame_began__deps: ['$omuiSound'],
  omui_web_frame_began: function () {
    omuiSound.frame = performance.now();
  },
  $omuiSoundElement__deps: ['$omuiSound'],
  $omuiSoundElement: function () {
    var s = omuiSound;
    // A page without media elements (a test's document) has no sound to play.
    if (!s.audio && typeof Audio === 'undefined') return null;
    if (!s.audio) {
      s.audio = new Audio();
      s.audio.preload = 'auto';
      s.audio.preservesPitch = true;
    }
    return s.audio;
  },
  $omuiSoundFollow__deps: ['$omuiSound'],
  $omuiSoundFollow: function (now) {
    var s = omuiSound;
    s.loop = 0;
    if (!s.audio || !s.ready || s.rate <= 0) return;
    var a = s.audio;
    if (!a.paused && a.readyState >= 2) {
      var where = s.at + (now - s.since) / 1000 * s.rate;
      var drift = a.currentTime - where;
      // What the start took to sound, learned for the next (its first moving frame's lag).
      if (s.started && a.currentTime > s.started) { s.lead = Math.max(0, Math.min(0.2, s.lead - drift * 0.5)); s.started = 0; }
      if (now >= s.settled) { s.drift.push(drift); s.times.push(now); if (s.drift.length > 4000) { s.drift.shift(); s.times.shift(); } }
      if (Math.abs(drift) > 0.25) { a.currentTime = where + s.lead; a.playbackRate = s.rate; s.settled = now + 1000; }
      else if (Math.abs(drift) > 1 / 120) a.playbackRate = s.rate * (1 - Math.max(-0.08, Math.min(0.08, drift * 4)));
      else a.playbackRate = s.rate;  // within half a frame: its position read in steps, not followed
    }
    s.loop = requestAnimationFrame(omuiSoundFollow);
  },
  $omuiSoundApply__deps: ['$omuiSound', '$omuiSoundFollow'],
  $omuiSoundApply: function () {
    var s = omuiSound, a = s.audio;
    if (!a || !s.ready) return;
    var now = performance.now(), where = s.at + (s.rate > 0 ? (now - s.since) / 1000 * s.rate : 0);
    if (s.rate > 0) {
      // Started (it was held) or far off: from where the clock is, ahead by what a start takes; else left to follow.
      if (a.paused || Math.abs(a.currentTime - where) > 0.25) {
        a.currentTime = where + s.lead;
        s.started = a.currentTime;
        s.settled = now + 1000;
      }
      var played = a.play();
      if (played && played.catch) played.catch(function () {});
      if (!s.loop) s.loop = requestAnimationFrame(omuiSoundFollow);
    } else {
      a.pause();
      a.playbackRate = 1;
      if (Math.abs(a.currentTime - where) > 0.001) a.currentTime = where;
    }
  },
  omui_web_play_recording__deps: ['$omuiSound', '$omuiSoundElement', '$omuiSoundApply', '$UTF8ToString'],
  omui_web_play_recording: function (url, at, rate) {
    var s = omuiSound;
    url = UTF8ToString(url);
    if (!window.omuiSoundDrift) window.omuiSoundDrift = function () {
      var d = omuiSound.drift.map(Math.abs).sort(function (x, y) { return x - y; });
      return {url: omuiSound.url, rate: omuiSound.rate, samples: d.length, max: d.length ? d[d.length - 1] : 0,
              p95: d.length ? d[Math.min(d.length - 1, Math.floor(d.length * 0.95))] : 0, ready: omuiSound.ready, lead: omuiSound.lead,
              series: omuiSound.drift.slice(-240).map(function (x, i, all) {
                return [Math.round(omuiSound.times[omuiSound.times.length - all.length + i]), Math.round(x * 10000) / 10];
              }),
              playing: !!(omuiSound.audio && !omuiSound.audio.paused), at: omuiSound.audio ? omuiSound.audio.currentTime : 0};
    };
    if (!url) {
      if (s.audio) s.audio.pause();
      s.rate = 0;
      return 1;
    }
    var a = omuiSoundElement();
    if (!a) return 0;
    if (s.url !== url) {
      a.pause();
      s.url = url; s.ready = false; s.drift = []; s.times = [];
      fetch(url).then(function (r) {
        if (!r.ok) throw new Error('HTTP ' + r.status);
        return r.blob();
      }).then(function (blob) {
        if (s.url !== url) return;
        var ready = function () { a.removeEventListener('canplay', ready); s.ready = true; omuiSoundApply(); };
        a.addEventListener('canplay', ready);
        a.src = URL.createObjectURL(blob);
      }).catch(function (e) { console.warn('omui: the sound ' + url + ' did not come: ' + e); });
    }
    // Where the show is at the start of the program's frame (when its clock read `at`), not at this call.
    var now = performance.now();
    s.at = at; s.rate = rate; s.since = s.frame > 0 && now - s.frame < 100 ? s.frame : now;
    omuiSoundApply();
    return 1;
  },
  // Readied on the person's first press or key (a browser that lets sound start only from their own gesture).
  $omuiSoundPrime__deps: ['$omuiSound', '$omuiSoundElement'],
  $omuiSoundPrime: function () {
    var prime = function (e) {
      if (!e.isTrusted || omuiSound.primed) return;
      omuiSound.primed = true;
      window.removeEventListener('pointerup', prime, true);
      window.removeEventListener('keydown', prime, true);
      var a = omuiSoundElement();
      if (!a || a.src) return;
      a.src = 'data:audio/wav;base64,UklGRiQAAABXQVZFZm10IBAAAAABAAEAgLsAAAB3AQACABAAZGF0YQAAAAA=';
      var played = a.play();
      if (played && played.then) played.then(function () { if (!omuiSound.ready) a.pause(); }).catch(function () {});
    };
    window.addEventListener('pointerup', prime, true);
    window.addEventListener('keydown', prime, true);
  },

  omui_web_offer_file__deps: ['$omuiPage', '$UTF8ToString'],
  omui_web_offer_file: function (name, type, bytes, size) {
    return omuiPage.offerFile(UTF8ToString(name), UTF8ToString(type), HEAPU8.subarray(bytes, bytes + size)) ? 1 : 0;
  },

  // localStorage, where the page has it (reading it throws where the person
  // turned it off).
  $omuiStorage: function () {
    try {
      return typeof localStorage !== 'undefined' && localStorage ? localStorage : null;
    } catch (e) {
      return null;
    }
  },

  omui_web_store__deps: ['$omuiStorage'],
  omui_web_store: function () {
    return omuiStorage() ? 1 : 0;
  },

  omui_web_store_get__deps: ['$omuiStorage', '$UTF8ToString', '$stringToNewUTF8'],
  omui_web_store_get: function (key) {
    var s = omuiStorage(), v = s ? s.getItem(UTF8ToString(key)) : null;
    return v === null ? 0 : stringToNewUTF8(v);
  },

  // 0 when the storage is full (or refused).
  omui_web_store_set__deps: ['$omuiStorage', '$UTF8ToString'],
  omui_web_store_set: function (key, value) {
    var s = omuiStorage();
    if (!s) return 0;
    try {
      s.setItem(UTF8ToString(key), UTF8ToString(value));
      return 1;
    } catch (e) {
      return 0;
    }
  },

  omui_web_store_remove__deps: ['$omuiStorage', '$UTF8ToString'],
  omui_web_store_remove: function (key) {
    var s = omuiStorage(), k = UTF8ToString(key);
    if (!s || s.getItem(k) === null) return 0;
    s.removeItem(k);
    return 1;
  },

  // The keys that begin with the prefix, as a JSON array.
  omui_web_store_keys__deps: ['$omuiStorage', '$UTF8ToString', '$stringToNewUTF8'],
  omui_web_store_keys: function (prefix) {
    var s = omuiStorage(), p = UTF8ToString(prefix), out = [];
    for (var i = 0; s && i < s.length; ++i) {
      var k = s.key(i);
      if (k !== null && k.indexOf(p) === 0) out.push(k);
    }
    return stringToNewUTF8(JSON.stringify(out));
  },

  // A frame of RGBA8 pixels (opaque: premultiplied is straight) put on the
  // canvas, whose backing store takes the frame's size.
  omui_web_backing__deps: ['$omuiCanvas', '$UTF8ToString'],
  omui_web_backing: function (selector, width, height) {
    var canvas = omuiCanvas(UTF8ToString(selector));
    if (!canvas || width <= 0 || height <= 0) return;
    if (canvas.width !== width) canvas.width = width;
    if (canvas.height !== height) canvas.height = height;
  },

  omui_web_present__deps: ['$omuiCanvas', '$UTF8ToString'],
  omui_web_present: function (selector, pixels, width, height) {
    var canvas = omuiCanvas(UTF8ToString(selector));
    if (!canvas || width <= 0 || height <= 0) return;
    if (canvas.width !== width) canvas.width = width;
    if (canvas.height !== height) canvas.height = height;
    if (!Module.omuiContext || Module.omuiContextCanvas !== canvas) {
      Module.omuiContext = canvas.getContext('2d', { alpha: false });
      Module.omuiContextCanvas = canvas;
    }
    if (!Module.omuiContext) {  // the canvas gave another kind of context (a GPU's): said once, nothing drawn
      if (!Module.omuiContextSaid) err('openmui: the canvas has another kind of context; the CPU\'s frames cannot be shown on it');
      Module.omuiContextSaid = true;
      return;
    }
    var bytes = new Uint8ClampedArray(HEAPU8.buffer, pixels, width * height * 4);
    Module.omuiContext.putImageData(new ImageData(bytes, width, height), 0, 0);
  },

  // A canvas in the old one's place, as the page has it (its id, its class, its style): a canvas keeps the first kind of
  // context it gave, and one whose device is gone takes no other. 1, or 0: there is no canvas to take the place of.
  omui_web_renew_canvas__deps: ['$omuiCanvas', '$UTF8ToString'],
  omui_web_renew_canvas: function (selector) {
    var old = omuiCanvas(UTF8ToString(selector));
    if (!old || !old.replaceWith) return 0;
    var fresh = old.cloneNode(false), focused = document.activeElement === old;
    old.replaceWith(fresh);
    if (Module['canvas'] === old) Module['canvas'] = fresh;
    Module.omuiContext = null;
    Module.omuiContextCanvas = null;
    if (focused) fresh.focus({ preventScroll: true });
    return 1;
  },

  // The canvas's size in CSS pixels (openmui's logical pixels) and the
  // device's pixel ratio, into three floats.
  omui_web_canvas__deps: ['$omuiCanvas', '$omuiPage', '$UTF8ToString'],
  omui_web_canvas: function (selector, out) {
    var canvas = omuiCanvas(UTF8ToString(selector));
    var r = canvas ? canvas.getBoundingClientRect() : { left: 0, top: 0, width: 0, height: 0 };
    if (omuiPage.layer) omuiPage.over(r);
    HEAPF32[(out >> 2) + 0] = r.width;
    HEAPF32[(out >> 2) + 1] = r.height;
    HEAPF32[(out >> 2) + 2] = window.devicePixelRatio || 1;
  },

  // Whether there is a page at all (node runs the Web row's tests without one).
  omui_web_page: function () {
    return typeof document !== 'undefined' ? 1 : 0;
  },

  // The step a hidden page runs where no frame comes (P.wake), and what it owes: 1 input still to be given, 2 a
  // condition watched.
  omui_web_background__deps: ['$omuiPage'],
  omui_web_background: function (step, user) {
    omuiPage.step = step;
    omuiPage.user = user;
    document.addEventListener('visibilitychange', function () { omuiPage.wake(0); });
  },
  omui_web_owes__deps: ['$omuiPage'],
  omui_web_owes: function (kind) { if (kind) omuiPage.wake(kind === 1 ? 0 : 250); },
  // Whether the frames wait: the first is shown, and the program's second half is not here yet (the page's loader).
  omui_web_waits: function () { return window.omuiWaits && window.omuiWaits() ? 1 : 0; },
  // Whether the page is hidden (another tab, the app in the background).
  omui_web_hidden: function () {
    return document.hidden ? 1 : 0;
  },

  // The person's languages (navigator.languages), comma-separated, in memory
  // the caller frees.
  // The page's query: one parameter (empty when absent); the page loaded
  // again with one set, or removed when the value is empty.
  omui_web_query__deps: ['$UTF8ToString', '$stringToNewUTF8'],
  omui_web_query: function (name) {
    var v = '';
    try { v = new URLSearchParams(location.search).get(UTF8ToString(name)) || ''; } catch (e) {}
    return stringToNewUTF8(v);
  },
  // The program's arguments as the page's loader gave them (the switches of its address, #/dark), without their
  // dashes, a space apart. `main`'s caller puts the program's name first in that same array: not a switch.
  omui_web_switches__deps: ['$stringToNewUTF8'],
  omui_web_switches: function () {
    var given = programArgs.slice(programArgs[0] === thisProgram ? 1 : 0);
    return stringToNewUTF8(given.map(function (a) { return String(a).replace(/^--/, ''); }).join(' '));
  },
  omui_web_matches__deps: ['$UTF8ToString'],
  omui_web_matches: function (media) {
    try { return (typeof matchMedia === 'function' && matchMedia(UTF8ToString(media)).matches) ? 1 : 0; } catch (e) { return 0; }
  },
  omui_web_reload_with__deps: ['$UTF8ToString'],
  omui_web_reload_with: function (name, value) {
    try {
      var u = new URL(location.href), n = UTF8ToString(name), v = UTF8ToString(value);
      if (v) u.searchParams.set(n, v); else u.searchParams.delete(n);
      location.replace(u.toString());
      return 1;
    } catch (e) {
      return 0;
    }
  },

  // The page's route (its address's hash without "#/"), how many times the
  // person moved it (back, forward, a typed address), and a new step of the
  // browser's history to it.
  omui_web_route__deps: ['$stringToNewUTF8'],
  omui_web_route: function () {
    var h = '';
    try { h = decodeURIComponent((location.hash || '').replace(/^#\/?/, '')); } catch (e) {}
    return stringToNewUTF8(h);
  },
  omui_web_route_moves: function () {
    if (!window.omuiRoute) {
      window.omuiRoute = { moves: 0 };
      window.addEventListener('hashchange', function () { window.omuiRoute.moves++; });
    }
    return window.omuiRoute.moves;
  },
  // The program's first frame is shown: the page's hook, once (dist-toy fetches its later files then).
  omui_web_first_frame__deps: ['$omuiPage'],
  omui_web_first_frame: function () {
    // Where the reader is in the page's document, read before it steps aside.
    omuiPage.read = omuiPage.places();
    window.omuiHasPresented = true;
    // The press that made the page take its program (a page that waited for one, D-260): the program's to answer now.
    var load = window.omuiLoad;
    if (load && typeof load.takePress === 'function') omuiPage.press = load.takePress();
    omuiPage.answerPress();
    var f = window.omuiFirstFrame;
    window.omuiFirstFrame = null;
    if (typeof f === 'function') f();
  },
  // Its first screen is: what a page's loader waits for, before it lets frames wait for the program's second half.
  omui_web_ready: function () { window.omuiReady = true; },
  // The reader's places in the page's document, said as the page's scrolls are (before the program's first frame).
  omui_web_reading__deps: ['$omuiPage'],
  omui_web_reading: function () { omuiPage.reading(); },
  // The program needs the faces the page deferred until asked: the page's hook.
  omui_web_want_fonts: function (codePoint) {
    var f = window.omuiWantFonts;
    if (typeof f === 'function') { if (codePoint >= 0) f(codePoint); else f(); }
  },
  // A family's full face the page holds back until asked, for a character its cut lacks: the page's hook.
  omui_web_want_face__deps: ['$UTF8ToString'],
  omui_web_want_face: function (family, codePoint) {
    var f = window.omuiWantFace;
    if (typeof f === 'function') f(UTF8ToString(family), codePoint);
  },
  // A picture of the page's own document, by its source as written: its pixels as the browser decoded them (RGBA,
  // straight alpha, its natural size), in memory the caller frees. Width -1: the document has no such picture;
  // nothing with a width of 0: it has one that did not load.
  omui_web_picture__deps: ['$UTF8ToString', 'malloc'],
  omui_web_picture: function (source, width, height) {
    var wanted = UTF8ToString(source), found = null;
    var page = document.querySelector('[data-omui="static"]'), all = page && page.querySelectorAll ? page.querySelectorAll('img') : [];
    for (var i = 0; i < all.length && !found; i++) if (all[i].getAttribute('src') === wanted) found = all[i];
    HEAP32[width >> 2] = found ? 0 : -1;
    HEAP32[height >> 2] = 0;
    if (!found || !found.complete || !(found.naturalWidth > 0) || !(found.naturalHeight > 0)) return 0;
    try {
      var w = found.naturalWidth, h = found.naturalHeight, canvas = document.createElement('canvas');
      canvas.width = w; canvas.height = h;
      var context = canvas.getContext('2d');
      context.drawImage(found, 0, 0, w, h);
      var data = context.getImageData(0, 0, w, h).data, at = _malloc(data.length);
      HEAPU8.set(data, at);
      HEAP32[width >> 2] = w;
      HEAP32[height >> 2] = h;
      return at;
    } catch (e) {
      return 0;  // another origin's picture: its pixels are not the page's to read
    }
  },
  omui_web_link__deps: ['$omuiPage', '$stringToNewUTF8', '$UTF8ToString'],
  omui_web_link: function (relation) { return stringToNewUTF8(omuiPage.related(UTF8ToString(relation))); },
  omui_web_fetch__deps: ['$omuiPage', '$UTF8ToString'],
  omui_web_fetch: function (address, number) { omuiPage.file(UTF8ToString(address), number); },
  omui_web_projection__deps: ['$omuiPage', '$stringToNewUTF8'],
  omui_web_projection: function () { return stringToNewUTF8(omuiPage.projection()); },
  omui_web_projected__deps: ['$omuiPage', '$stringToNewUTF8', '$UTF8ToString'],
  omui_web_projected: function (id) { return stringToNewUTF8(omuiPage.projected(UTF8ToString(id))); },
  // Where the application's agent.md is: beside the page.
  omui_web_agent_guide__deps: ['$stringToNewUTF8'],
  omui_web_agent_guide: function () {
    var g = '';
    try { g = new URL('agent.md', location.href.split('#')[0]).href; } catch (e) {}
    return stringToNewUTF8(g);
  },
  omui_web_set_route__deps: ['$UTF8ToString'],
  omui_web_set_route: function (route) {
    window.omuiFollowsRoute = true;  // the page's own reload on a new hash is not for it
    try {
      var h = '#/' + UTF8ToString(route);
      var now = location.hash || '#/';
      if (now !== h) history.pushState(null, '', h);  // pushState fires no hashchange: not a move of the person's
    } catch (e) {}
  },

  omui_web_languages__deps: ['$stringToNewUTF8'],
  omui_web_languages: function () {
    var list = (navigator.languages && navigator.languages.length) ? navigator.languages : [navigator.language || ''];
    return stringToNewUTF8(list.join(','));
  },

  // The document's title.
  omui_web_title__deps: ['$UTF8ToString'],
  omui_web_title: function (text) {
    document.title = UTF8ToString(text);
  },
});
