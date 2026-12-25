# showcase.quay.play

`quay-play`: Quay on this machine's device (desktop only), drawn by `mrender.mesh.gpu` through SDL_GPU.

```sh
mcpp run -p showcase.quay.play -- shot --out frames               # the signature shot, the same pixels every run
mcpp run -p showcase.quay.play -- shot --out frames --reference   # on the CPU reference, no device
mcpp run -p showcase.quay.play -- replay run.log                  # a window's recording with no window
```

- `shot --out DIR [--size WxH] [--every N] [--to N] [--level NAME] [--reference]`: the guide's game, frame by frame.
- `replay FILE`: where the recorded game ended, and its hash.

It needs a GPU or lavapipe except with `--reference`. It is desktop only, because SDL_GPU is the native systems' device.

`mcpp test -p showcase.quay.play` holds the device to the reference and opens the window of `showcase.quay.window` on a real window's device; see [the work](../README.md).
