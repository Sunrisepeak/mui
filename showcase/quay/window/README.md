# showcase.quay.window

Quay in a window, on the desktop and the Web: the picture drawn on the host's own device (SDL_GPU, or the page's WebGPU or WebGL2), each step heard through the system's output.

```sh
mcpp run -p showcase.quay.window -- --stage second-night --record run.log
```

- `quay [--stage harbour|second-night] [--record FILE]`, with omui's options (`--headless`, `--frames N`, `--png FILE`).
- W A S D walk, the mouse looks (click the harbour; Escape lets go), the left button fires, Space jumps, E works the beacon or a fuse box, Shift runs; or a gamepad.
- `--record` writes each step's input when the window closes; `quay-play replay FILE` plays the same game with no window, bit for bit.

It draws the game of [showcase.quay](../README.md) and holds no rules of its own. The device is the host's; where there is none the pictures cannot be drawn on it.

`mcpp test -p showcase.quay.window` plays it by keys and mouse, checks what is heard and the recording.
