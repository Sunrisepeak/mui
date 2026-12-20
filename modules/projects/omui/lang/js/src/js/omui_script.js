// omui.lang.js on the Web (D-237, G1): a script's JavaScript runs on the page's own engine — no second engine in the
// wasm. This is the page's half of the binding; src/native/web/runtime.cpp is the program's.
//
//   program → page   omui_script_begin(id, prelude, dispatch, settled)   a script: its `openmui` module and table
//                    omui_script_run(id, run, name, code)                  a module evaluated (import(), asynchronous);
//                                                                         settled(id, run, ok, text) when it is done
//                    omui_script_call(id, function, argument, parse)       a kept function called: its result as text
//                    omui_script_release(id, function), omui_script_end(id)
//                    omui_script_pause()                                     a moment for the page (a waiting program's)
//   page → program   dispatch(id, op, arguments)                           the `__omui` table's natives (Natives, natives.cppm):
//                                                                         text in, an envelope out — {"v": value} or {"e": why}
//
// The script's functions (handlers, watches, verbs, a promise's two ends) are the page's to keep: the program names
// them by number. Nothing here blocks: a module's evaluation settles later, and the player collects it at a frame
// boundary.
addToLibrary({
  $omuiScripts__deps: ['$UTF8ToString', '$stringToNewUTF8', '$getWasmTableEntry', 'free'],
  $omuiScripts: {
    scripts: {},
    // A module's text as a URL the engine imports. The same text is the same URL, so the same module — what the page
    // keeps by it — and every module a script imports shares its `openmui`; a module changed is new text and a module
    // evaluated again. On a page a Blob URL: short, whatever the module's size — a data: URL is the text itself, and a
    // script imports the prelude by its URL, so each module carried the prelude's whole text again, encoded once more,
    // in every URL the page kept. Where there is no Blob URL to import (node), data:. (Decided when it runs, not when
    // the library is linked: a value here is evaluated by the linker, in node.)
    // encodeURIComponent leaves ' ( ) unescaped: a module imported with single quotes would end at the first.
    url: function (text) {
      if (typeof Blob === 'function' && typeof URL === 'function' && typeof URL.createObjectURL === 'function' && (typeof window !== 'undefined' || typeof importScripts === 'function')) {
        var known = (omuiScripts.blobs = omuiScripts.blobs || new Map());
        var url = known.get(text);
        if (!url) known.set(text, url = URL.createObjectURL(new Blob([text], { type: 'text/javascript' })));
        return url;
      }
      return 'data:text/javascript;charset=utf-8,' + encodeURIComponent(text).replace(/['()]/g, function (c) { return '%' + c.charCodeAt(0).toString(16).toUpperCase(); });
    },
    // The program's answer to one of the table's natives: its value, or thrown.
    ask: function (s, op, args) {
      var opText = stringToNewUTF8(op), argsText = stringToNewUTF8(JSON.stringify(args));
      var answered = getWasmTableEntry(s.dispatch)(s.id, opText, argsText);
      _free(opText);
      _free(argsText);
      var envelope = JSON.parse(UTF8ToString(answered));
      _free(answered);
      if (envelope.e !== undefined) throw new Error(envelope.e);
      return envelope.v;
    },
    // The program waiting for a run (omui_script_wait) goes on: its pause ends.
    wake: function (s, run) {
      var waiting = s.waiters[run];
      if (!waiting) return;
      delete s.waiters[run];
      waiting.forEach(function (resolve) { resolve(1); });
    },
    keep: function (s, f) { var id = s.next++; s.functions.set(id, f); return id; },
    // A module's name in the page's stack traces, as QuickJS names it (a data: URL has none of its own): where an
    // element was built (the prelude's builtAt) and where an error came from read the same on both engines.
    named: function (name) { return '\n//# sourceURL=' + name + '\n'; },
    // A script's `__omui`: the natives the prelude calls (`N.…`), each one a dispatch.
    table: function (s) {
      var ask = function (op) { return function () { return omuiScripts.ask(s, op, Array.prototype.slice.call(arguments)); }; };
      var keep = function (f) { return omuiScripts.keep(s, f); };
      var t = {};
      ['signalCreate', 'signalGet', 'signalSet', 'catalog', 'unmount', 'document', 'task', 'invoke', 'act', 'snapshot', 'find', 'get',
       'set', 'rows', 'splice', 'nativeCall', 'theme', 'themes', 'keepsBuiltAt', 'log', 'copy', 'linkAgent', 'agentLink'].forEach(function (op) { t[op] = ask(op); });
      t.signalWatch = function (signal, f) { return omuiScripts.ask(s, 'signalWatch', [signal, keep(f)]); };
      t.mount = function (slot, tree, handlers) { return omuiScripts.ask(s, 'mount', [slot, tree, handlers.map(keep)]); };
      t.verb = function (name, options, f) { return omuiScripts.ask(s, 'verb', [name, options, keep(f)]); };
      // An async native: a promise whose two ends the program settles by number.
      t.nativeAsync = function (module, fn, args) {
        return new Promise(function (resolve, reject) {
          omuiScripts.ask(s, 'nativeAsync', [module, fn, args, keep(resolve), keep(reject)]);
        });
      };
      return t;
    },
    // A module's imports rewritten to URLs: "openmui" to the script's own module, "openmui:native/<name>" and a
    // module by path to theirs (the program gives their text: a path's with its types blanked).
    linked: function (s, code, name) {
      return code.replace(/(\bfrom\s*|\bimport\s*\(?\s*)(["'])([^"']+)\2/g, function (whole, head, quote, specifier) {
        if (specifier === 'openmui') return head + quote + s.preludeUrl + quote;
        if (specifier.indexOf('openmui:native/') === 0 || specifier.charAt(0) === '.' || specifier.charAt(0) === '/') {
          var key = specifier.charAt(0) === '.' ? name + '\u0000' + specifier : specifier;
          if (!s.modules.has(key)) {
            var found = omuiScripts.ask(s, 'module', [specifier, name]);  // {name, code}
            s.modules.set(key, omuiScripts.url(omuiScripts.linked(s, found.code, found.name) + omuiScripts.named(found.name)));
          }
          return head + quote + s.modules.get(key) + quote;
        }
        // A bare name is no module here (as the program says it, whichever engine runs the script).
        throw new Error('no module `' + specifier + '` (scripts import "openmui", "openmui:native/<name>" and their own files by path)');
      });
    },
  },

  omui_script_begin__deps: ['$omuiScripts', '$UTF8ToString'],
  omui_script_begin: function (id, prelude, dispatch, settled) {
    var s = { id: id, dispatch: dispatch, settled: settled, functions: new Map(), next: 1, modules: new Map(), waiters: {} };
    globalThis.__omuiScripts = globalThis.__omuiScripts || {};
    globalThis.__omuiScripts[id] = omuiScripts.table(s);
    // The prelude reads its table from the realm; on the page every script has its own.
    var text = UTF8ToString(prelude).replace('const N = globalThis.__omui;', 'const N = globalThis.__omuiScripts[' + id + '];');
    s.preludeUrl = omuiScripts.url(text + omuiScripts.named('openmui'));
    omuiScripts.scripts[id] = s;
  },

  omui_script_run__deps: ['$omuiScripts', '$UTF8ToString', '$stringToNewUTF8', '$getWasmTableEntry'],
  omui_script_run: function (id, run, name, code) {
    var s = omuiScripts.scripts[id];
    var moduleName = UTF8ToString(name);
    var settle = function (ok, text) {
      if (!omuiScripts.scripts[id]) return;  // ended meanwhile
      getWasmTableEntry(s.settled)(id, run, ok ? 1 : 0, stringToNewUTF8(text));
      omuiScripts.wake(s, run);  // a program waiting for this run goes on
    };
    var url;
    try {
      // A page keeps a module by its URL, and a module's URL is its text: each run links its imports afresh (an edited
      // module is new text, an unchanged one the module already there), and its own text names the run, so a run of
      // the same text is evaluated again.
      s.modules = new Map();
      var text = omuiScripts.linked(s, UTF8ToString(code), moduleName) + omuiScripts.named(moduleName + '#run=' + run);
      url = omuiScripts.url(text);
    } catch (e) {
      settle(false, moduleName + ': ' + String(e && e.message !== undefined ? e.message : e));
      return;
    }
    // Its name first, as QuickJS says where (a module from a data: URL has no name of its own on the page).
    import(/* webpackIgnore: true */ url).then(function () { settle(true, ''); }, function (e) {
      settle(false, moduleName + ': ' + String(e && e.message !== undefined ? e.message : e) + (e && e.stack ? '\n' + e.stack : ''));
    });
  },

  omui_script_call__deps: ['$omuiScripts', '$UTF8ToString', '$stringToNewUTF8'],
  omui_script_call: function (id, fn, argument, parse) {
    var s = omuiScripts.scripts[id];
    var f = s && s.functions.get(fn);
    if (!f) return 0;
    var text = UTF8ToString(argument);
    try {
      var result = f(parse ? JSON.parse(text) : text);
      return stringToNewUTF8(result === undefined ? '' : String(result));
    } catch (e) {
      console.error('openmui js:', e);
      return 0;
    }
  },

  // A moment for the page (a macrotask: what import() settles in): 1 after it; -1 where this program cannot wait
  // (built without -sASYNCIFY).
  // Whether a pause lets the page run: a program linked to suspend (-sASYNCIFY).
  omui_script_can_pause: function () {
#if ASYNCIFY
    return 1;
#else
    return 0;
#endif
  },
  omui_script_pause__async: 'auto',
  // A task of its own, not setTimeout(0): a timer set from a timer's callback waits at least 4 ms after five levels
  // (HTML's clamping), and a program waiting here resumes in the last one's.
  omui_script_pause: function () {
#if ASYNCIFY
    return new Promise(function (resolve) {
      if (typeof MessageChannel !== 'function') return setTimeout(function () { resolve(1); }, 0);
      var channel = new MessageChannel();
      channel.port1.onmessage = function () { channel.port1.close(); resolve(1); };
      channel.port2.postMessage(0);
    });
#else
    return -1;
#endif
  },

  // The program waits until a run has settled — one pause for the whole of it, where `omui_script_pause` is a moment
  // and a program waiting by it wakes again and again (each wake is the whole stack unwound and wound again): 1 after
  // it settled, 0 where the script has gone, -1 where this program cannot wait (built without -sASYNCIFY).
  omui_script_wait__deps: ['$omuiScripts'],
  omui_script_wait__async: 'auto',
  omui_script_wait: function (id, run) {
#if ASYNCIFY
    var s = omuiScripts.scripts[id];
    if (!s) return 0;
    return new Promise(function (resolve) { (s.waiters[run] = s.waiters[run] || []).push(resolve); });
#else
    return -1;
#endif
  },

  omui_script_release__deps: ['$omuiScripts'],
  omui_script_release: function (id, fn) {
    var s = omuiScripts.scripts[id];
    if (s) s.functions.delete(fn);
  },

  omui_script_end__deps: ['$omuiScripts'],
  omui_script_end: function (id) {
    var s = omuiScripts.scripts[id];
    if (!s) return;
    delete omuiScripts.scripts[id];
    for (var run in s.waiters) omuiScripts.wake(s, run);  // a program still waiting for a run is let go
    if (globalThis.__omuiScripts) delete globalThis.__omuiScripts[id];
  },
});
