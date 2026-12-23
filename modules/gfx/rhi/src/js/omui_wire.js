// openmui.rhi:wire's numbers in the page, for the page's half of a device (rhi.webgpu, rhi.webgl): the ops, the
// states a command names and the kinds of thing destroyed, each as the C++ side numbers them (the backends'
// tests/js checks them against it). An Emscripten library (--js-library, mlibs.rhi's build.mcpp): a backend's
// library depends on $omuiWire.
addToLibrary({
  $omuiWire: {
    // TextureUsage and BufferUsage bits.
    TEX: { sampled: 1, color_target: 2, storage_read: 4, compute_read: 8, compute_write: 16, depth_target: 32 },
    BUF: { vertex: 1, index: 2, indirect: 4, storage_read: 8, compute_read: 16, compute_write: 32 },
    LOAD: { clear: 0, load: 1, dont_care: 2 },
    STAGE: { vertex: 0, fragment: 1, compute: 2 },
    OP: {
      upload_buffer: 0, upload_texture: 1, copy_texture: 2, begin_render: 3, end_render: 4, set_pipeline: 5, set_viewport: 6,
      set_scissor: 7, bind_vertex_buffer: 8, bind_index_buffer: 9, bind_texture: 10, bind_storage_texture: 11,
      bind_storage_buffer: 12, draw: 13, draw_indexed: 14, begin_compute: 15, end_compute: 16, set_compute_pipeline: 17,
      dispatch: 18, push_uniforms: 19,
    },
    NONE: 0xffffffff,  // no handle
    KIND: { buffer: 0, texture: 1, sampler: 2, graphics: 3, compute: 4 },
  },
});
