// openmui.rhi.webgl's half in the page: omui.rhi on the browser's WebGL2,
// the compatibility path. An Emscripten library (--js-library, build.mcpp):
// each omui_webgl_* function is linked into the program's JavaScript by
// name, and src/native/browser/page.cpp calls it.
//
// The context is made when the device is (the canvas present() shows
// frames on, or one of the page's own that nobody sees); everything in
// WebGL2 is synchronous, readback too. Resources are created one call each,
// by the slot index the C++ side gave them; a submission crosses in one
// call, as rhi's wire words (openmui.rhi:wire), and becomes GL calls in its
// order. The state rhi keeps per pass and pipeline is WebGL's to keep here:
// a framebuffer per (target, depth), cleared as the pass begins with the
// scissor off; a pipeline's program, blend and depth state set with it;
// vertex attributes pointed at the bound buffers when a draw finds them
// changed (a draw's vertex offset and first instance moved into the
// pointers: WebGL2 has neither), textures and samplers on units (a
// fragment stage's slot i on unit i, a vertex stage's on 16 + i), uniforms
// in one buffer at the context's offset alignment, bound by range (a vertex
// stage's slot i at point i, a fragment stage's at 4 + i).
//
// A packed page carries the program's shader texts apart from it (mlibs.apart, omui-gen's packer): the ESSL is
// asked for as the program loads where WebGL2 is the page's GPU, and a text is read by its address.
//
// rhi's textures are top-down — row 0 the top, as on every other backend —
// and GL's bottom-up: openmui.shader's ESSL flips y at the vertex stage's
// end, so GL's row 0 is the top too, and only present() flips (the canvas
// is GL's). bgra8 is kept as RGBA8 (WebGL2 has no BGRA), its bytes swapped
// where they cross: uploads and readback.
addToLibrary({
  $omuiGl__deps: ['$omuiWire', '$UTF8ToString', '$addRunDependency', '$removeRunDependency'],
  $omuiGl__postset: 'omuiGl.start();',
  $omuiGl: {
    // rhi's Format: internal format, format, type, bytes a texel, kind, R/B swapped.
    FORMATS: [
      ['RGBA8', 'RGBA', 'UNSIGNED_BYTE', 4, 'unorm', false],
      ['RGBA8', 'RGBA', 'UNSIGNED_BYTE', 4, 'unorm', true],   // bgra8_unorm
      ['R8', 'RED', 'UNSIGNED_BYTE', 1, 'unorm', false],
      ['RGBA16F', 'RGBA', 'HALF_FLOAT', 8, 'float', false],
      ['R32F', 'RED', 'FLOAT', 4, 'float', false],
      ['R32UI', 'RED_INTEGER', 'UNSIGNED_INT', 4, 'uint', false],
      ['DEPTH_COMPONENT32F', 'DEPTH_COMPONENT', 'FLOAT', 4, 'depth', false],
      ['DEPTH32F_STENCIL8', 'DEPTH_STENCIL', 'FLOAT_32_UNSIGNED_INT_24_8_REV', 8, 'depth', false],
      // Pictures kept as blocks (4 × 4 texels in 16 bytes), by their extensions' numbers: BPTC's BC7
      // (EXT_texture_compression_bptc), ETC2 with EAC's cover (WEBGL_compressed_texture_etc), ASTC's 4 × 4
      // (WEBGL_compressed_texture_astc) — each plain and as a display's colours.
      [0x8E8C, null, null, 0, 'blocks', false],
      [0x8E8D, null, null, 0, 'blocks', false],
      [0x9278, null, null, 0, 'blocks', false],
      [0x9279, null, null, 0, 'blocks', false],
      [0x93B0, null, null, 0, 'blocks', false],
      [0x93D0, null, null, 0, 'blocks', false],
    ],
    // rhi's VertexFormat: components, type, normalised, integer.
    VERTEX_FORMATS: [[1, 'FLOAT', false, false], [2, 'FLOAT', false, false], [3, 'FLOAT', false, false], [4, 'FLOAT', false, false],
                     [4, 'UNSIGNED_BYTE', true, false], [1, 'UNSIGNED_INT', false, true]],
    BLEND_FACTORS: ['ZERO', 'ONE', 'SRC_COLOR', 'ONE_MINUS_SRC_COLOR', 'DST_COLOR', 'ONE_MINUS_DST_COLOR', 'SRC_ALPHA', 'ONE_MINUS_SRC_ALPHA',
                    'DST_ALPHA', 'ONE_MINUS_DST_ALPHA'],
    BLEND_OPS: ['FUNC_ADD', 'FUNC_SUBTRACT', 'FUNC_REVERSE_SUBTRACT', 'MIN', 'MAX'],
    TOPOLOGIES: ['TRIANGLES', 'TRIANGLE_STRIP', 'LINES'],
    COMPARES: ['NEVER', 'LESS', 'EQUAL', 'LEQUAL', 'GREATER', 'NOTEQUAL', 'GEQUAL', 'ALWAYS'],
    ADDRESS: ['CLAMP_TO_EDGE', 'REPEAT', 'MIRRORED_REPEAT'],
    FILTERS: ['NEAREST', 'LINEAR'],
    VERTEX_UNITS: 16,     // a vertex stage's sampler slot i is on unit 16 + i
    FRAGMENT_POINTS: 4,   // a fragment stage's uniform slot i is at point 4 + i

    gl: null,
    canvas: null,
    shown: false,         // the context is the canvas present() shows on
    info: null,           // {name, software, maxTexture, maxSamples, colorFloat}
    why: '',
    errors: [],
    lost: '',
    buffers: [],          // by slot: {buffer, size, index}
    textures: [],         // by slot: {texture | renderbuffer, f (FORMATS entry), width, height, samples}
    samplers: [],
    pipelines: [],
    framebuffers: null,   // "color:depth" (then ":more" for each target after the first) -> WebGLFramebuffer
    indexed: null,        // OES_draw_buffers_indexed, where the context has it
    vao: null,
    ubo: null,
    uboSize: 0,
    uboBytes: null,
    uboAlign: 256,
    blockSlack: 16384,

    align: function (v, a) { return Math.ceil(v / a) * a; },
    fail: function (e) { omuiGl.errors.push(e && e.message || String(e)); return 0; },

    // The program's ESSL, where its page's packer carried the texts apart (Module.omuiApart): fetched as the program
    // loads where WebGL2 is the GPU the host takes (omui.host.web) — the page has no WebGPU, or its ?renderer= asks for
    // WebGL2 — else read when a pipeline first needs it (text()). Where the page has neither GPU, or a software one,
    // and no WebGPU, the CPU draws and the texts were fetched for nothing (no context is made here to know).
    start: function () {
      var apart = typeof Module !== 'undefined' && Module['omuiApart'];
      if (!apart || typeof navigator === 'undefined') return;
      var asked = '';
      try { asked = new URLSearchParams(location.search).get('renderer') || ''; } catch (e) {}
      if (asked === 'cpu' || asked === 'webgpu' || (navigator.gpu && asked !== 'webgl')) return;
      addRunDependency('omui-webgl');
      var done = function () { removeRunDependency('omui-webgl'); };
      apart.want('essl').then(done, done);
    },

    // A shader's ESSL as the program gives it: in place, or — its first byte 0, the page's packer having carried the
    // program's texts apart (mlibs.apart) — the page's, by its address (fetched as the program loaded, or now).
    text: function (at, length) {
      var apart = length && HEAPU8[at] === 0 && typeof Module !== 'undefined' && Module['omuiApart'];
      if (!apart) return UTF8ToString(at, length);
      var texts = apart.texts('essl'), text = texts && texts[at];
      if (typeof text !== 'string') throw new Error('the page holds no ESSL at ' + at + ' (the program carries its shaders apart)');
      return text;
    },
    c: function (name) { return omuiGl.gl[name]; },

    open: function (selector) {
      var G = omuiGl;
      G.framebuffers = new Map();
      var canvas = null;
      if (selector) {
        canvas = (typeof Module !== 'undefined' && Module['canvas']) || (typeof document !== 'undefined' && document.querySelector(selector));
        if (!canvas) { G.why = 'no canvas matches ' + selector; return 0; }
      } else if (typeof document !== 'undefined' && document.createElement) {
        canvas = document.createElement('canvas');
      } else if (typeof OffscreenCanvas !== 'undefined') {
        canvas = new OffscreenCanvas(1, 1);
      } else {
        G.why = 'this page has no canvas for WebGL2';
        return 0;
      }
      var gl = canvas.getContext && canvas.getContext('webgl2', {
        alpha: true, premultipliedAlpha: true, antialias: false, depth: false, stencil: false, preserveDrawingBuffer: false,
      });
      if (!gl) { G.why = 'this page has no WebGL2'; return 0; }
      G.gl = gl;
      G.canvas = canvas;
      G.shown = !!selector;
      var colorFloat = !!gl.getExtension('EXT_color_buffer_float');
      var halfFloat = colorFloat || !!gl.getExtension('EXT_color_buffer_half_float');
      gl.getExtension('EXT_float_blend');
      // Each draw buffer blending its own way: without it they all blend as the first.
      G.indexed = gl.getExtension('OES_draw_buffers_indexed');
      gl.getExtension('OES_texture_float_linear');
      var bptc = gl.getExtension('EXT_texture_compression_bptc'), etc = gl.getExtension('WEBGL_compressed_texture_etc');
      var astc = gl.getExtension('WEBGL_compressed_texture_astc');
      var debug = gl.getExtension('WEBGL_debug_renderer_info');
      var name = (debug && gl.getParameter(debug.UNMASKED_RENDERER_WEBGL)) || gl.getParameter(gl.RENDERER) || 'WebGL2';
      G.info = {
        name: String(name),
        software: /swiftshader|llvmpipe|lavapipe|warp|basic render|software/i.test(String(name)),
        maxTexture: gl.getParameter(gl.MAX_TEXTURE_SIZE),
        maxSamples: gl.getParameter(gl.MAX_SAMPLES),
        colorFloat: colorFloat,
        halfFloat: halfFloat,
        drawBuffers: gl.getParameter(gl.MAX_DRAW_BUFFERS) || 1,
        indexedBlend: !!G.indexed,
        blocks: (bptc ? 1 : 0) | (etc ? 2 : 0) | (astc ? 4 : 0),
      };
      G.uboAlign = gl.getParameter(gl.UNIFORM_BUFFER_OFFSET_ALIGNMENT) || 256;
      G.blockSlack = gl.getParameter(gl.MAX_UNIFORM_BLOCK_SIZE) || 16384;
      G.vao = gl.createVertexArray();
      gl.bindVertexArray(G.vao);
      gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
      gl.pixelStorei(gl.PACK_ALIGNMENT, 1);
      // The vertex stage's end turns the picture over (above), and with it the way round of every triangle: what goes
      // round counter-clockwise in rhi's clip space is a front here as on every other backend.
      gl.frontFace(gl.CW);
      if (canvas.addEventListener) {
        // Of the context in use alone: the event of one let go arrives later, and is nothing to the next.
        canvas.addEventListener('webglcontextlost', function () { if (G.canvas === canvas) G.lost = 'the WebGL2 context was lost'; });
      }
      return 1;
    },

    close: function () {
      var G = omuiGl, gl = G.gl;
      if (!gl) return;
      G.framebuffers.forEach(function (f) { gl.deleteFramebuffer(f); });
      G.buffers.forEach(function (b) { if (b) gl.deleteBuffer(b.buffer); });
      G.textures.forEach(function (t) { if (t) { if (t.renderbuffer) gl.deleteRenderbuffer(t.renderbuffer); else gl.deleteTexture(t.texture); } });
      G.samplers.forEach(function (s) { if (s) gl.deleteSampler(s); });
      G.pipelines.forEach(function (p) { if (p) gl.deleteProgram(p.program); });
      if (G.ubo) gl.deleteBuffer(G.ubo);
      gl.deleteVertexArray(G.vao);
      // A canvas of the program's own is seen by no one and kept by no one: its context is given up, not left to be
      // collected (a page holds only so many).
      var lose = !G.shown && gl.getExtension('WEBGL_lose_context');
      if (lose) lose.loseContext();
      G.gl = null; G.canvas = null; G.ubo = null; G.uboSize = 0; G.framebuffers = null; G.indexed = null;
      G.buffers = []; G.textures = []; G.samplers = []; G.pipelines = []; G.errors = []; G.lost = '';
      G.watch = G.WATCHED; G.always = false;
    },

    // Where GL's errors are read. Reading one (getError) is a round trip to the GPU process: it waits for all the
    // work before it — a long page scrolled waited 7.7 ms a frame for the two a frame used to read (red 164). So
    // they are read where that costs nothing more or where an error comes from: a resource made, a readback (it
    // waits anyway), wait(); and a submission or a present only while watched — the first frames, and the next
    // ones after anything is made (what a frame does for the first time). A steady frame reads none. GL keeps an
    // error until it is read, so it is still said, by the first look after it; what is lost is which submission
    // made it. `always` reads every submission and present (Options::checked; a page with ?gl-checks).
    WATCHED: 4,           // submissions and presents read after the context is made and after anything is made
    watch: 4,
    always: false,
    look: function (what) {
      var G = omuiGl;
      if (!G.always) {
        if (G.watch <= 0) return true;
        --G.watch;
      }
      return G.check(what);
    },
    // A resource made: its errors read now, and the next submissions and presents watched.
    made: function (what) {
      var G = omuiGl;
      G.watch = G.WATCHED;
      return G.check(what) ? 1 : 0;
    },

    // What GL says went wrong since the last look, as an error of `what`.
    check: function (what) {
      var gl = omuiGl.gl, e = gl.getError();
      if (e === gl.NO_ERROR) return true;
      var names = { 0x0500: 'INVALID_ENUM', 0x0501: 'INVALID_VALUE', 0x0502: 'INVALID_OPERATION', 0x0505: 'OUT_OF_MEMORY',
                    0x0506: 'INVALID_FRAMEBUFFER_OPERATION', 0x9242: 'CONTEXT_LOST_WEBGL' };
      omuiGl.fail('GL ' + (names[e] || '0x' + e.toString(16)) + ' in ' + what);
      while (gl.getError() !== gl.NO_ERROR) { /* the rest of the same */ }
      return false;
    },

    // The framebuffer of a colour target and a depth target (ids; NONE:
    // none). Making one binds it (to FRAMEBUFFER, read and draw): a caller
    // that binds two gets both first.
    // `more`: the ids of the colour targets after the first (a pass of several), each at the next point.
    framebuffer: function (color, depth, more) {
      var G = omuiGl, gl = G.gl, key = color + ':' + depth;
      if (more) for (var o = 0; o < more.length; ++o) key += ':' + more[o];
      var f = G.framebuffers.get(key);
      if (f) return f;
      f = gl.createFramebuffer();
      gl.bindFramebuffer(gl.FRAMEBUFFER, f);
      var attach = function (point, t) {
        if (t.renderbuffer) gl.framebufferRenderbuffer(gl.FRAMEBUFFER, point, gl.RENDERBUFFER, t.renderbuffer);
        else gl.framebufferTexture2D(gl.FRAMEBUFFER, point, gl.TEXTURE_2D, t.texture, 0);
      };
      if (color !== omuiWire.NONE) attach(gl.COLOR_ATTACHMENT0, G.textures[color]);
      if (more && more.length) {
        var points = [gl.COLOR_ATTACHMENT0];
        for (var a = 0; a < more.length; ++a) {
          attach(gl.COLOR_ATTACHMENT0 + 1 + a, G.textures[more[a]]);
          points.push(gl.COLOR_ATTACHMENT0 + 1 + a);
        }
        gl.drawBuffers(points);  // the framebuffer's own state: set once
      }
      if (depth !== omuiWire.NONE) {
        var z = G.textures[depth];
        attach(z.f[1] === 'DEPTH_STENCIL' ? gl.DEPTH_STENCIL_ATTACHMENT : gl.DEPTH_ATTACHMENT, z);
      }
      var status = gl.checkFramebufferStatus(gl.FRAMEBUFFER);
      if (status !== gl.FRAMEBUFFER_COMPLETE) {
        gl.deleteFramebuffer(f);
        throw new Error('the framebuffer of ' + key + ' is incomplete (0x' + status.toString(16) + ')');
      }
      G.framebuffers.set(key, f);
      return f;
    },

    forget: function (id) {
      var G = omuiGl;
      G.framebuffers.forEach(function (f, key) {
        var parts = key.split(':');
        if (parts.some(function (part) { return Number(part) === id; })) { G.gl.deleteFramebuffer(f); G.framebuffers.delete(key); }
      });
    },

    shader: function (type, code, label) {
      var gl = omuiGl.gl, s = gl.createShader(type);
      gl.shaderSource(s, code);
      gl.compileShader(s);
      if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) {
        var log = gl.getShaderInfoLog(s);
        gl.deleteShader(s);
        throw new Error('compiling ' + label + ': ' + log);
      }
      return s;
    },

    // A graphics pipeline from its words (page.cpp: graphics_words — the
    // same as rhi.webgpu's) and its ESSL.
    graphics: function (w, vs, fs, label) {
      var G = omuiGl, gl = G.gl;
      var v = G.shader(gl.VERTEX_SHADER, vs, label + ' (vertex)');
      var f = G.shader(gl.FRAGMENT_SHADER, fs, label + ' (fragment)');
      var program = gl.createProgram();
      gl.attachShader(program, v);
      gl.attachShader(program, f);
      gl.linkProgram(program);
      gl.deleteShader(v);
      gl.deleteShader(f);
      if (!gl.getProgramParameter(program, gl.LINK_STATUS)) {
        var log = gl.getProgramInfoLog(program);
        gl.deleteProgram(program);
        throw new Error('linking ' + label + ': ' + log);
      }
      var counts = function (at) { return { samplers: w[at], storageTextures: w[at + 1], storageBuffers: w[at + 2], uniforms: w[at + 3] }; };
      var p = { program: program, vertex: counts(0), fragment: counts(4), blocks: [[], []], buffers: [] };
      gl.useProgram(program);
      var stages = [['vs', p.vertex, G.VERTEX_UNITS, 0], ['fs', p.fragment, 0, G.FRAGMENT_POINTS]];
      for (var s = 0; s < 2; ++s) {
        var st = stages[s];
        for (var i = 0; i < st[1].samplers; ++i) {
          var loc = gl.getUniformLocation(program, 'omui_' + st[0] + '_sampler' + i);
          if (loc) gl.uniform1i(loc, st[2] + i);
        }
        for (var u = 0; u < st[1].uniforms; ++u) {
          var index = gl.getUniformBlockIndex(program, 'omui_' + st[0] + '_uniform' + u);
          if (index === gl.INVALID_INDEX) { p.blocks[s].push(0); continue; }
          gl.uniformBlockBinding(program, index, st[3] + u);
          p.blocks[s].push(gl.getActiveUniformBlockParameter(program, index, gl.UNIFORM_BLOCK_DATA_SIZE));
        }
      }
      p.base = gl.getUniformLocation(program, 'omui_base');
      var blend = function (from) {
        return w[from] ? {
          src: gl[G.BLEND_FACTORS[w[from + 1]]], dst: gl[G.BLEND_FACTORS[w[from + 2]]], op: gl[G.BLEND_OPS[w[from + 3]]],
          srcAlpha: gl[G.BLEND_FACTORS[w[from + 4]]], dstAlpha: gl[G.BLEND_FACTORS[w[from + 5]]], opAlpha: gl[G.BLEND_OPS[w[from + 6]]],
        } : null;
      };
      p.blend = blend(9);
      p.mode = gl[G.TOPOLOGIES[w[16]]];
      p.depth = w[17] !== omuiWire.NONE ? { test: w[18] !== 0, write: w[18] !== 0 && w[19] !== 0, func: gl[G.COMPARES[w[20]]] } : null;
      var at = 22, n = w[at++];
      for (var b = 0; b < n; ++b) {
        var layout = { stride: w[at++], instance: w[at++] !== 0, attributes: [] }, count = w[at++];
        for (var a = 0; a < count; ++a) {
          var vf = G.VERTEX_FORMATS[w[at + 1]];
          layout.attributes.push({ location: w[at], size: vf[0], type: gl[vf[1]], normalized: vf[2], integer: vf[3], offset: w[at + 2] });
          at += 3;
        }
        p.buffers.push(layout);
      }
      // The targets after the first, where the words go on: how each blends (their formats are their textures').
      p.more = [];
      if (at < w.length) for (var more = w[at++]; more > 0; --more, at += 8) p.more.push(blend(at + 1));
      return p;
    },

    // One submission: rhi's wire words, already validated.
    run: function (w) {
      var G = omuiGl, gl = G.gl, O = omuiWire.OP, NONE = omuiWire.NONE;
      var f32 = new Float32Array(w.buffer, w.byteOffset, w.length);
      var i, op, len;
      // The uniforms the list pushes, written once at their offsets.
      var pushed = 0;
      for (i = 0; i < w.length; i += 1 + len) {
        op = w[i] & 0xff;
        len = w[i] >>> 8;
        if (op === O.push_uniforms) pushed += G.align(w[i + 5], G.uboAlign);
      }
      if (pushed) {
        if (!G.ubo || G.uboSize < pushed + G.blockSlack) {
          if (G.ubo) gl.deleteBuffer(G.ubo);
          G.uboSize = Math.max(G.align(pushed + G.blockSlack, 4096), G.uboSize * 2);
          G.ubo = gl.createBuffer();
          gl.bindBuffer(gl.UNIFORM_BUFFER, G.ubo);
          gl.bufferData(gl.UNIFORM_BUFFER, G.uboSize, gl.DYNAMIC_DRAW);
        }
        if (!G.uboBytes || G.uboBytes.length < pushed) G.uboBytes = new Uint8Array(G.align(pushed, 4096));
        var at0 = 0;
        for (i = 0; i < w.length; i += 1 + len) {
          op = w[i] & 0xff;
          len = w[i] >>> 8;
          if (op === O.push_uniforms) {
            G.uboBytes.set(HEAPU8.subarray(w[i + 3], w[i + 3] + w[i + 5]), at0);
            at0 += G.align(w[i + 5], G.uboAlign);
          }
        }
        gl.bindBuffer(gl.UNIFORM_BUFFER, G.ubo);
        gl.bufferSubData(gl.UNIFORM_BUFFER, 0, G.uboBytes, 0, pushed);
      }

      var target = null, resolve = null, pipeline = null, indexWide = false, indexOffset = 0, pushAt = 0;
      var vertexBuffers = [], textures = [[], []], uniforms = [[], []];
      var attributesDirty = true, texturesDirty = true, uniformsDirty = true, lastBase = null;
      var enabled = G.enabled || (G.enabled = new Set());
      var points = function (draw) {
        // Vertex attributes: pointed at the bound buffers, a draw's vertex
        // offset (indexed) and first instance moved into the pointers.
        var vbase = draw.indexed ? draw.vertexOffset : 0, ibase = draw.firstInstance;
        var key = vbase + ':' + ibase;
        if (attributesDirty || key !== lastBase) {
          var want = new Set();
          for (var s = 0; s < pipeline.buffers.length; ++s) {
            var l = pipeline.buffers[s], vb = vertexBuffers[s];
            gl.bindBuffer(gl.ARRAY_BUFFER, vb.buffer);
            for (var a = 0; a < l.attributes.length; ++a) {
              var at = l.attributes[a];
              var offset = vb.offset + at.offset + (l.instance ? ibase : vbase) * l.stride;
              if (offset < 0) throw new Error('a vertex offset of ' + vbase + ' points before vertex buffer ' + s + "'s start");
              gl.enableVertexAttribArray(at.location);
              if (at.integer) gl.vertexAttribIPointer(at.location, at.size, at.type, l.stride, offset);
              else gl.vertexAttribPointer(at.location, at.size, at.type, at.normalized, l.stride, offset);
              gl.vertexAttribDivisor(at.location, l.instance ? 1 : 0);
              want.add(at.location);
            }
          }
          enabled.forEach(function (location) { if (!want.has(location)) gl.disableVertexAttribArray(location); });
          G.enabled = enabled = want;
          attributesDirty = false;
          lastBase = key;
        }
        if (texturesDirty) {
          var stages = [[pipeline.vertex, G.VERTEX_UNITS], [pipeline.fragment, 0]];
          for (var t = 0; t < 2; ++t)
            for (var k = 0; k < stages[t][0].samplers; ++k) {
              var unit = stages[t][1] + k, bound = textures[t][k];
              gl.activeTexture(gl.TEXTURE0 + unit);
              gl.bindTexture(gl.TEXTURE_2D, bound.texture);
              gl.bindSampler(unit, bound.sampler);
            }
          texturesDirty = false;
        }
        if (uniformsDirty) {
          var blocks = [[pipeline.vertex, 0], [pipeline.fragment, G.FRAGMENT_POINTS]];
          for (var b2 = 0; b2 < 2; ++b2)
            for (var u = 0; u < blocks[b2][0].uniforms; ++u) {
              var p = uniforms[b2][u];
              if (!p) continue;  // never pushed: as on any backend, what the block holds is undefined
              gl.bindBufferRange(gl.UNIFORM_BUFFER, blocks[b2][1] + u, G.ubo, p.offset, Math.max(p.size, pipeline.blocks[b2][u] || 0));
            }
          uniformsDirty = false;
        }
        if (pipeline.base) {
          gl.uniform4i(pipeline.base, draw.indexed ? draw.vertexOffset : 0, draw.indexed ? draw.vertexOffset : draw.firstVertex,
                       draw.firstInstance, draw.firstInstance);
        }
      };

      for (i = 0; i < w.length; i += 1 + len) {
        op = w[i] & 0xff;
        len = w[i] >>> 8;
        var k = i + 1;
        switch (op) {
          case O.upload_buffer: {
            gl.bindBuffer(gl.COPY_WRITE_BUFFER, G.buffers[w[k]].buffer);
            gl.bufferSubData(gl.COPY_WRITE_BUFFER, w[k + 1], HEAPU8, w[k + 2], w[k + 4]);
            break;
          }
          case O.upload_texture:
            G.upload(G.textures[w[k]], w[k + 1], w[k + 2], w[k + 3], w[k + 4], w[k + 5], w[k + 8], len > 9 ? w[k + 9] : 0);
            break;
          case O.copy_texture: {
            var source = G.framebuffer(w[k], NONE), destination = G.framebuffer(w[k + 5], NONE);
            gl.bindFramebuffer(gl.READ_FRAMEBUFFER, source);
            gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, destination);
            gl.disable(gl.SCISSOR_TEST);
            var x = w[k + 1], y = w[k + 2], cw = w[k + 3], ch = w[k + 4], dx = w[k + 6], dy = w[k + 7];
            gl.blitFramebuffer(x, y, x + cw, y + ch, dx, dy, dx + cw, dy + ch, gl.COLOR_BUFFER_BIT, gl.NEAREST);
            break;
          }
          case O.begin_render: {
            target = G.textures[w[k]];
            resolve = w[k + 6] !== NONE ? { id: w[k + 6], from: w[k] } : null;
            // The targets after the first, where the command goes on: how many, each with how it begins.
            var others = [], m;
            if (len > 12) for (m = 0; m < w[k + 12]; ++m) others.push(w[k + 13 + 6 * m]);
            gl.bindFramebuffer(gl.FRAMEBUFFER, G.framebuffer(w[k], w[k + 7], others));
            gl.viewport(0, 0, target.width, target.height);
            gl.disable(gl.SCISSOR_TEST);
            var cleared = function (texture, point, at) {
              if (w[at] !== omuiWire.LOAD.clear) return;
              gl.colorMask(true, true, true, true);
              var clear = [f32[at + 1], f32[at + 2], f32[at + 3], f32[at + 4]];
              if (texture.f[4] === 'uint') gl.clearBufferuiv(gl.COLOR, point, new Uint32Array(clear));
              else gl.clearBufferfv(gl.COLOR, point, clear);
            };
            cleared(target, 0, k + 1);
            for (m = 0; m < others.length; ++m) cleared(G.textures[others[m]], 1 + m, k + 14 + 6 * m);
            if (w[k + 7] !== NONE && w[k + 8] === omuiWire.LOAD.clear) {
              gl.depthMask(true);
              if (G.textures[w[k + 7]].f[1] === 'DEPTH_STENCIL') gl.clearBufferfi(gl.DEPTH_STENCIL, 0, f32[k + 9], w[k + 10]);
              else gl.clearBufferfv(gl.DEPTH, 0, [f32[k + 9]]);
            }
            pipeline = null;
            textures = [[], []];
            vertexBuffers = [];
            attributesDirty = texturesDirty = uniformsDirty = true;
            break;
          }
          case O.end_render:
            if (resolve) {
              var samples = G.framebuffer(resolve.from, NONE), resolved = G.framebuffer(resolve.id, NONE);
              gl.bindFramebuffer(gl.READ_FRAMEBUFFER, samples);
              gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, resolved);
              gl.disable(gl.SCISSOR_TEST);
              gl.blitFramebuffer(0, 0, target.width, target.height, 0, 0, target.width, target.height, gl.COLOR_BUFFER_BIT, gl.NEAREST);
            }
            target = null;
            resolve = null;
            break;
          case O.set_pipeline: {
            pipeline = G.pipelines[w[k]];
            gl.useProgram(pipeline.program);
            var bl = pipeline.blend;
            if (bl) {
              gl.enable(gl.BLEND);
              gl.blendFuncSeparate(bl.src, bl.dst, bl.srcAlpha, bl.dstAlpha);
              gl.blendEquationSeparate(bl.op, bl.opAlpha);
            } else gl.disable(gl.BLEND);
            // What was just set is every draw buffer's; then each target after the first its own way, where
            // the context can (without OES_draw_buffers_indexed the device refuses a pipeline that asks).
            if (G.indexed) {
              for (var mb = 0; mb < pipeline.more.length; ++mb) {
                var its = pipeline.more[mb];
                if (its) {
                  G.indexed.enableiOES(gl.BLEND, 1 + mb);
                  G.indexed.blendFuncSeparateiOES(1 + mb, its.src, its.dst, its.srcAlpha, its.dstAlpha);
                  G.indexed.blendEquationSeparateiOES(1 + mb, its.op, its.opAlpha);
                } else G.indexed.disableiOES(gl.BLEND, 1 + mb);
              }
            }
            var d = pipeline.depth;
            if (d && d.test) {
              gl.enable(gl.DEPTH_TEST);
              gl.depthFunc(d.func);
            } else gl.disable(gl.DEPTH_TEST);
            gl.depthMask(!!(d && d.write));
            gl.colorMask(true, true, true, true);
            attributesDirty = texturesDirty = uniformsDirty = true;
            break;
          }
          case O.set_viewport:
            gl.viewport(f32[k], f32[k + 1], f32[k + 2], f32[k + 3]);
            break;
          case O.set_scissor:
            gl.enable(gl.SCISSOR_TEST);
            gl.scissor(w[k], w[k + 1], Math.min(w[k + 2], target.width - w[k]), Math.min(w[k + 3], target.height - w[k + 1]));
            break;
          case O.bind_vertex_buffer:
            vertexBuffers[w[k]] = { buffer: G.buffers[w[k + 1]].buffer, offset: w[k + 2] };
            attributesDirty = true;
            break;
          case O.bind_index_buffer:
            gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, G.buffers[w[k]].buffer);
            indexOffset = w[k + 1];
            indexWide = w[k + 2] !== 0;
            break;
          case O.bind_texture:
            textures[w[k]][w[k + 1]] = { texture: G.textures[w[k + 2]].texture, sampler: G.samplers[w[k + 3]] };
            texturesDirty = true;
            break;
          case O.draw:
            points({ indexed: false, firstVertex: w[k + 2], firstInstance: w[k + 3] });
            gl.drawArraysInstanced(pipeline.mode, w[k + 2], w[k], w[k + 1]);
            break;
          case O.draw_indexed: {
            points({ indexed: true, vertexOffset: w[k + 3] | 0, firstVertex: 0, firstInstance: w[k + 4] });
            var size = indexWide ? 4 : 2;
            gl.drawElementsInstanced(pipeline.mode, w[k], indexWide ? gl.UNSIGNED_INT : gl.UNSIGNED_SHORT, indexOffset + w[k + 2] * size, w[k + 1]);
            break;
          }
          case O.push_uniforms: {
            if (w[k] !== omuiWire.STAGE.compute) uniforms[w[k]][w[k + 1]] = { offset: pushAt, size: w[k + 4] };
            pushAt += G.align(w[k + 4], G.uboAlign);
            uniformsDirty = true;
            break;
          }
          default:
            // Storage and compute: refused before the page sees them (page.cpp).
            throw new Error('WebGL2 has no ' + Object.keys(O).find(function (n) { return O[n] === op; }));
        }
      }
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
      return G.look('the submission') ? 1 : 0;
    },

    // Rows of a region from the program's memory, `pitch` bytes apart (0: tight).
    upload: function (t, x, y, width, height, at, pitch, level) {
      var G = omuiGl, gl = G.gl, f = t.f, bpp = f[3], row = width * bpp;
      gl.bindTexture(gl.TEXTURE_2D, t.texture);
      if (f[4] === 'blocks') {
        // Rows of blocks, packed tight for the call.
        var across = ((width + 3) >> 2) * 16, rows = (height + 3) >> 2, blocks;
        pitch = pitch || across;
        if (pitch === across) blocks = HEAPU8.subarray(at, at + across * rows);
        else {
          blocks = new Uint8Array(across * rows);
          for (var br = 0; br < rows; ++br) blocks.set(HEAPU8.subarray(at + br * pitch, at + br * pitch + across), br * across);
        }
        gl.compressedTexSubImage2D(gl.TEXTURE_2D, level || 0, x, y, width, height, f[0], blocks);
        return;
      }
      pitch = pitch || row;
      var data, offset = 0;
      if (f[5] || pitch % bpp || at % Math.min(bpp, 4)) {
        // bgra8's bytes swapped, an odd pitch, data a typed array cannot start at: copied tight.
        data = new Uint8Array(row * height);
        for (var r = 0; r < height; ++r) data.set(HEAPU8.subarray(at + r * pitch, at + r * pitch + row), r * row);
        if (f[5]) for (var p = 0; p < data.length; p += 4) { var b = data[p]; data[p] = data[p + 2]; data[p + 2] = b; }
        pitch = row;
      } else {
        data = HEAPU8;
        offset = at;
      }
      gl.pixelStorei(gl.UNPACK_ROW_LENGTH, pitch / bpp);
      var type = gl[f[2]];
      var view = type === gl.UNSIGNED_BYTE ? data
               : type === gl.HALF_FLOAT ? new Uint16Array(data.buffer, data.byteOffset)
               : type === gl.FLOAT ? new Float32Array(data.buffer, data.byteOffset)
               : new Uint32Array(data.buffer, data.byteOffset);
      var unit = type === gl.UNSIGNED_BYTE ? 1 : type === gl.HALF_FLOAT ? 2 : 4;
      gl.texSubImage2D(gl.TEXTURE_2D, level || 0, x, y, width, height, gl[f[1]], type, view, offset / unit);
      gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0);
    },

    // A half's bits of a float (round to nearest even; what a GPU writes).
    half: function (v) {
      var f = new Float32Array([v]), u = new Uint32Array(f.buffer)[0];
      var sign = (u >>> 16) & 0x8000, e = ((u >>> 23) & 0xff) - 127 + 15, m = u & 0x7fffff;
      if (((u >>> 23) & 0xff) === 0xff) return sign | 0x7c00 | (m ? 0x200 : 0);
      if (e >= 0x1f) return sign | 0x7c00;
      if (e <= 0) {
        if (e < -10) return sign;
        m |= 0x800000;
        var shift = 14 - e, h = m >>> shift, rest = m & ((1 << shift) - 1), halfway = 1 << (shift - 1);
        if (rest > halfway || (rest === halfway && (h & 1))) ++h;
        return sign | h;
      }
      var hm = m >>> 13, r2 = m & 0x1fff;
      var out = sign | (e << 10) | hm;
      if (r2 > 0x1000 || (r2 === 0x1000 && (hm & 1))) ++out;
      return out;
    },

    read: function (id, x, y, width, height, out) {
      var G = omuiGl, gl = G.gl, t = G.textures[id], f = t.f, n = width * height;
      gl.bindFramebuffer(gl.READ_FRAMEBUFFER, G.framebuffer(id, omuiWire.NONE));
      if (f[4] === 'unorm' && f[0] === 'RGBA8') {
        gl.readPixels(x, y, width, height, gl.RGBA, gl.UNSIGNED_BYTE, HEAPU8, out);
        if (f[5]) for (var p = out; p < out + n * 4; p += 4) { var b = HEAPU8[p]; HEAPU8[p] = HEAPU8[p + 2]; HEAPU8[p + 2] = b; }
      } else if (f[4] === 'unorm') {  // r8: read as RGBA, its red kept
        var bytes = new Uint8Array(n * 4);
        gl.readPixels(x, y, width, height, gl.RGBA, gl.UNSIGNED_BYTE, bytes);
        for (var i = 0; i < n; ++i) HEAPU8[out + i] = bytes[i * 4];
      } else if (f[4] === 'float') {
        var floats = new Float32Array(n * 4);
        gl.readPixels(x, y, width, height, gl.RGBA, gl.FLOAT, floats);
        if (f[0] === 'RGBA16F') {
          var halves = new Uint16Array(n * 4);
          for (var h = 0; h < n * 4; ++h) halves[h] = G.half(floats[h]);
          HEAPU8.set(new Uint8Array(halves.buffer), out);
        } else {
          var reds = new Float32Array(n);
          for (var r = 0; r < n; ++r) reds[r] = floats[r * 4];
          HEAPU8.set(new Uint8Array(reds.buffer), out);
        }
      } else {  // r32ui
        var uints = new Uint32Array(n * 4);
        gl.readPixels(x, y, width, height, gl.RGBA_INTEGER, gl.UNSIGNED_INT, uints);
        var ur = new Uint32Array(n);
        for (var q = 0; q < n; ++q) ur[q] = uints[q * 4];
        HEAPU8.set(new Uint8Array(ur.buffer), out);
      }
      gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
      return G.check('reading the texture back') ? 1 : 0;
    },
  },

  // 1 and [software, largest texture, most samples, float colour targets,
  // half-float colour targets] in `out` (5 words), or 0 (omui_webgl_why).
  // `selector`: the canvas present() shows on; "": one nobody sees.
  omui_webgl_open__deps: ['$omuiGl', '$UTF8ToString'],
  omui_webgl_open: function (selector, out) {
    var G = omuiGl;
    try {
      if (!G.open(UTF8ToString(selector))) return 0;
    } catch (e) { G.why = 'WebGL2: ' + (e && e.message || e); return 0; }
    HEAPU32[out >> 2] = G.info.software ? 1 : 0;
    HEAPU32[(out >> 2) + 1] = G.info.maxTexture;
    HEAPU32[(out >> 2) + 2] = G.info.maxSamples;
    HEAPU32[(out >> 2) + 3] = G.info.colorFloat ? 1 : 0;
    HEAPU32[(out >> 2) + 4] = G.info.halfFloat ? 1 : 0;
    HEAPU32[(out >> 2) + 5] = G.info.drawBuffers;
    HEAPU32[(out >> 2) + 6] = G.info.indexedBlend ? 1 : 0;
    HEAPU32[(out >> 2) + 7] = G.info.blocks;
    return 1;
  },

  omui_webgl_close__deps: ['$omuiGl'],
  omui_webgl_close: function () { omuiGl.close(); },

  omui_webgl_name__deps: ['$omuiGl', '$stringToNewUTF8'],
  omui_webgl_name: function () { return stringToNewUTF8(omuiGl.info ? omuiGl.info.name : ''); },

  omui_webgl_why__deps: ['$omuiGl', '$stringToNewUTF8'],
  omui_webgl_why: function () { return stringToNewUTF8(omuiGl.why || 'no WebGL2 context'); },

  omui_webgl_buffer__deps: ['$omuiGl'],
  omui_webgl_buffer: function (id, size, usage) {
    var G = omuiGl, gl = G.gl;
    try {
      var b = gl.createBuffer();
      // An index buffer is bound as one from its first binding on (WebGL2's
      // rule); every other kind takes its data through COPY_WRITE_BUFFER.
      var index = (usage & omuiWire.BUF.index) !== 0;
      var target = index ? gl.ELEMENT_ARRAY_BUFFER : gl.COPY_WRITE_BUFFER;
      gl.bindBuffer(target, b);
      gl.bufferData(target, size, gl.DYNAMIC_DRAW);
      G.buffers[id] = { buffer: b, size: size, index: index };
      return G.made('creating a buffer');
    } catch (e) { return G.fail(e); }
  },

  omui_webgl_texture__deps: ['$omuiGl'],
  omui_webgl_texture: function (id, format, width, height, samples, levels) {
    var G = omuiGl, gl = G.gl;
    try {
      var f = G.FORMATS[format];
      var t = { f: f, width: width, height: height, samples: samples };
      if (samples > 1) {
        t.renderbuffer = gl.createRenderbuffer();
        gl.bindRenderbuffer(gl.RENDERBUFFER, t.renderbuffer);
        gl.renderbufferStorageMultisample(gl.RENDERBUFFER, samples, gl[f[0]], width, height);
      } else {
        t.texture = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, t.texture);
        gl.texStorage2D(gl.TEXTURE_2D, levels, f[4] === 'blocks' ? f[0] : gl[f[0]], width, height);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      }
      G.textures[id] = t;
      return G.made('creating a texture');
    } catch (e) { return G.fail(e); }
  },

  omui_webgl_sampler__deps: ['$omuiGl'],
  omui_webgl_sampler: function (id, min, mag, u, v, between) {
    var G = omuiGl, gl = G.gl;
    try {
      var s = gl.createSampler();
      // Smaller than its texels: within a level as `min` says, between levels as `between` (a texture of one level has that one).
      gl.samplerParameteri(s, gl.TEXTURE_MIN_FILTER, gl[G.FILTERS[min] + '_MIPMAP_' + G.FILTERS[between]]);
      gl.samplerParameteri(s, gl.TEXTURE_MAG_FILTER, gl[G.FILTERS[mag]]);
      gl.samplerParameteri(s, gl.TEXTURE_WRAP_S, gl[G.ADDRESS[u]]);
      gl.samplerParameteri(s, gl.TEXTURE_WRAP_T, gl[G.ADDRESS[v]]);
      G.samplers[id] = s;
      return G.made('creating a sampler');
    } catch (e) { return G.fail(e); }
  },

  omui_webgl_graphics__deps: ['$omuiGl', '$UTF8ToString'],
  omui_webgl_graphics: function (id, words, count, vs, vsLength, fs, fsLength, label) {
    var G = omuiGl;
    try {
      var w = HEAPU32.slice(words >> 2, (words >> 2) + count);
      G.pipelines[id] = G.graphics(w, G.text(vs, vsLength), G.text(fs, fsLength), UTF8ToString(label));
      return G.made('creating the pipeline');
    } catch (e) { return G.fail(e); }
  },

  omui_webgl_destroy__deps: ['$omuiGl'],
  omui_webgl_destroy: function (kind, id) {
    var G = omuiGl, gl = G.gl, K = omuiWire.KIND;
    if (!gl) return;
    if (kind === K.buffer && G.buffers[id]) { gl.deleteBuffer(G.buffers[id].buffer); G.buffers[id] = null; }
    else if (kind === K.texture && G.textures[id]) {
      G.forget(id);
      var t = G.textures[id];
      if (t.renderbuffer) gl.deleteRenderbuffer(t.renderbuffer);
      else gl.deleteTexture(t.texture);
      G.textures[id] = null;
    } else if (kind === K.sampler && G.samplers[id]) { gl.deleteSampler(G.samplers[id]); G.samplers[id] = null; }
    else if (kind === K.graphics && G.pipelines[id]) { gl.deleteProgram(G.pipelines[id].program); G.pipelines[id] = null; }
  },

  omui_webgl_run__deps: ['$omuiGl'],
  omui_webgl_run: function (words, count) {
    var G = omuiGl;
    try {
      return G.run(HEAPU32.subarray(words >> 2, (words >> 2) + count));
    } catch (e) {
      G.gl.bindFramebuffer(G.gl.FRAMEBUFFER, null);
      return G.fail(e);
    }
  },

  omui_webgl_read_texture__deps: ['$omuiGl'],
  omui_webgl_read_texture: function (id, x, y, width, height, out) {
    var G = omuiGl;
    try {
      return G.read(id, x, y, width, height, out);
    } catch (e) { return G.fail(e); }
  },

  omui_webgl_read_buffer__deps: ['$omuiGl'],
  omui_webgl_read_buffer: function (id, offset, length, out) {
    var G = omuiGl, gl = G.gl;
    try {
      gl.bindBuffer(gl.COPY_READ_BUFFER, G.buffers[id].buffer);
      gl.getBufferSubData(gl.COPY_READ_BUFFER, offset, HEAPU8, out, length);
      return G.check('reading the buffer back') ? 1 : 0;
    } catch (e) { return G.fail(e); }
  },

  omui_webgl_error__deps: ['$omuiGl', '$stringToNewUTF8'],
  omui_webgl_error: function () {
    var G = omuiGl;
    if (G.lost) return stringToNewUTF8(G.lost);
    if (!G.errors.length) return 0;
    var e = G.errors.join('; ');
    G.errors = [];
    return stringToNewUTF8(e);
  },

  omui_webgl_lost__deps: ['$omuiGl'],
  omui_webgl_lost: function () { return omuiGl.lost ? 1 : 0; },

  // Every submission and present read for GL's errors (Options::checked), or as the page asks: an address with
  // ?gl-checks in it.
  omui_webgl_checked__deps: ['$omuiGl'],
  omui_webgl_checked: function (on) {
    var asked = typeof location !== 'undefined' && /[?&]gl-checks(?:[=&]|$)/.test(location.search || '');
    omuiGl.always = !!on || asked;
  },

  // What GL says of the work so far (wait(): a caller that waits wants to know). 1 nothing, 0 an error (said).
  omui_webgl_settle__deps: ['$omuiGl'],
  omui_webgl_settle: function () {
    var G = omuiGl;
    if (!G.gl) return 1;
    return G.check('the work before waiting') ? 1 : 0;
  },

  // The frame onto the canvas the context is: flipped (the canvas is GL's,
  // bottom-up), texel for pixel at the same size, filtered when scaled.
  // 1 shown, 0 nothing to show (a canvas of no size), -1 failed.
  omui_webgl_present__deps: ['$omuiGl'],
  omui_webgl_present: function (id) {
    var G = omuiGl, gl = G.gl;
    try {
      var c = G.canvas, t = G.textures[id];
      if (!c.width || !c.height) return 0;
      gl.bindFramebuffer(gl.READ_FRAMEBUFFER, G.framebuffer(id, omuiWire.NONE));
      gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, null);
      gl.disable(gl.SCISSOR_TEST);
      var same = t.width === c.width && t.height === c.height;
      gl.blitFramebuffer(0, 0, t.width, t.height, 0, c.height, c.width, 0, gl.COLOR_BUFFER_BIT, same ? gl.NEAREST : gl.LINEAR);
      gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
      return G.look('presenting') ? 1 : -1;
    } catch (e) { G.fail(e); return -1; }
  },
});
