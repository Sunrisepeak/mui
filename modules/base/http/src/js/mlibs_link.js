// The page's WebSocket under mlibs.http's Link (src/native/web/link.cpp): an object a handle. What arrives waits in a list
// until the program takes it: the program is never called into.
mergeInto(LibraryManager.library, {
  $mlibsLinks: { next: 1, held: new Map() },

  mlibs_link_open__deps: ['$mlibsLinks'],
  mlibs_link_open: function (address, length) {
    const link = { socket: null, arrived: [], code: 0, reason: '', closed: false };
    const id = mlibsLinks.next++;
    mlibsLinks.held.set(id, link);
    const ended = (code, reason) => { if (!link.closed) { link.closed = true; link.code = code; link.reason = reason; } };
    try {
      const socket = (link.socket = new WebSocket(UTF8ToString(address, length)));
      socket.binaryType = 'arraybuffer';
      socket.onmessage = ({ data }) => link.arrived.push(typeof data === 'string' ? { binary: false, bytes: new TextEncoder().encode(data) } : { binary: true, bytes: new Uint8Array(data) });
      socket.onclose = ({ code, reason }) => ended(code, reason || (code === 1006 ? 'the connection was lost, or could not be made' : ''));
    } catch (error) {
      ended(1006, String(error && error.message ? error.message : error));
    }
    return id;
  },
  // 0 being opened, 1 open, 2 ended.
  mlibs_link_state__deps: ['$mlibsLinks'],
  mlibs_link_state: function (id) {
    const link = mlibsLinks.held.get(id);
    return !link || link.closed ? 2 : link.socket.readyState === 0 ? 0 : 1;
  },
  // The next message's length (-1: none waits), then its bytes; answers whether it is binary.
  mlibs_link_next__deps: ['$mlibsLinks'],
  mlibs_link_next: function (id) {
    const link = mlibsLinks.held.get(id);
    return link && link.arrived.length > 0 ? link.arrived[0].bytes.length : -1;
  },
  mlibs_link_take__deps: ['$mlibsLinks'],
  mlibs_link_take: function (id, into) {
    const { binary, bytes } = mlibsLinks.held.get(id).arrived.shift();
    HEAPU8.set(bytes, into);
    return binary ? 1 : 0;
  },
  mlibs_link_send__deps: ['$mlibsLinks'],
  mlibs_link_send: function (id, bytes, length, binary) {
    const link = mlibsLinks.held.get(id);
    if (!link || link.closed || link.socket.readyState !== 1) return 0;
    link.socket.send(binary ? HEAPU8.slice(bytes, bytes + length) : UTF8ToString(bytes, length));
    return 1;
  },
  mlibs_link_queued__deps: ['$mlibsLinks'],
  mlibs_link_queued: function (id) {
    const link = mlibsLinks.held.get(id);
    return link && link.socket ? link.socket.bufferedAmount : 0;
  },
  mlibs_link_code__deps: ['$mlibsLinks'],
  mlibs_link_code: function (id) {
    const link = mlibsLinks.held.get(id);
    return link ? link.code : 0;
  },
  mlibs_link_reason__deps: ['$mlibsLinks', '$stringToUTF8'],
  mlibs_link_reason: function (id, into, capacity) {
    const link = mlibsLinks.held.get(id);
    return stringToUTF8(link ? link.reason : '', into, capacity);
  },
  mlibs_link_close__deps: ['$mlibsLinks'],
  mlibs_link_close: function (id, code, reason, length) {
    const link = mlibsLinks.held.get(id);
    if (link && link.socket && link.socket.readyState < 2) {
      // A page may say 1000, or 3000 and above: another code goes as the closest it may.
      try { link.socket.close(code === 1000 || code >= 3000 ? code : 3000 + (code % 1000), UTF8ToString(reason, length)); } catch {}
    }
  },
  mlibs_link_drop__deps: ['$mlibsLinks'],
  mlibs_link_drop: function (id) {
    const link = mlibsLinks.held.get(id);
    if (!link) return;
    if (link.socket) {
      link.socket.onmessage = link.socket.onclose = null;
      if (link.socket.readyState < 2) link.socket.close();
    }
    mlibsLinks.held.delete(id);
  },
});
