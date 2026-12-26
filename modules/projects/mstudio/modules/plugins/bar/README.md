# status.bar — the window's status bar in TypeScript

This is a script plugin of Meng Studio's workbench (view role, D-489). It contributes the window's status bar (`contributes.bar`) as one view document. The program's own bar is written in C++ and is the default; a person chooses another in Plugins or on Mui's card (the setting `window.bar`). Mui, at the bar's start, belongs to the program and stays in place.

The plugin has no code. The window provides the signals and models the bar shows (room, status, project, now, busy, steps, reviewing, keys; people, plugins, jobs). The items call the window's verbs (`studio.find`, `studio.save`, `studio.undo`, `studio.redo`, `studio.open`). Five parts are the window's own, placed by the document: people, waiting, level, stop and review.

```text
mstudio plugin check modules/plugins/bar                   Meng Studio's suite on it
mstudio pack modules/plugins/bar                           one signed file, installed elsewhere by `mstudio install`
```

## The document

| Function | What it writes |
|---|---|
| `words`, `number`, `icon` | a line of words, a figure as wide as its longest value, an icon |
| `button`, `card` | an item that does something, and the card that opens as it is pointed at |
| `place`, `room` | a part of the window's own in its place, and the room its buttons and Mui take |
| `more` | the way to what left the bar |

Numbers have eight points a digit, so that a changing number moves nothing. In a narrow window the items leave in the order of their `priority`.

## Its states

![The bar's samples: as it is, narrower twice, in Chinese, at rest and in trouble](media/states.webp)

`ui/fixtures/` holds four samples: `default`, `rest`, `narrow` and `trouble`. The canvas shows all four, one under another, while the document is edited.

## How it was made

Three agents wrote the document in an open window of Meng Studio, a person watching. The steps, the problems met and what was changed for them are in the [record of the work](../../../../../../.agents/docs/2026-12-24-bar-plugin-workflow-record.md).
