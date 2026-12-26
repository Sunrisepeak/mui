# The design of Meng Studio

## 1. The problem

Design tools keep the work in files of their own, and what ships is written again from them. Agents write code well and see badly; people see at once and write slowly. A tool made for one leaves the other outside: a canvas an agent must operate by clicking, or a chat whose results a person sees after they are done.

Meng Studio puts both in one place. The work is the project's source; what is on the canvas is that source running; a person and any number of agents change it at the same time, and what each does is seen as it is done.

## 2. The model

```
   person ── gestures ──┐                              ┌── the canvas: what runs
                        ├─► request ─► decided ─► source ─► evaluated ─► properties, timeline …
   agents ── requests ──┘     │        (openas)     │  └── history: commits, branches
                              ▼                     ▼
                       the record of the work ── played again ──► a film
```

- **A project** is code and data in one layout. A film, a shot, an interface or a sound is a module; a manifest names the entries.
- **A domain** is a kind of work: interfaces, animations, films, worlds, sounds. It is served by its owner as a *designed subject*: a tree, properties, time, pictures and operations.
- **An editor** reads a subject through those facets and changes it only by its operations. It knows no domain.
- **A request** is the only way to change anything. A drag of a person's and a call of an agent's are the same request, decided by the same rules, with an `undo` in its answer.
- **The record** is every request with who asked and when. From it a session is played again.

## 3. The contracts

| Contract | What it promises | Where it lives |
|---|---|---|
| Design service `meng.agent.design@1` | What a domain answers to be edited by any editor and any agent | [magent](https://github.com/meng-engine/magent) |
| Plugin `plugin@1` | A role (domain, view, service), a tier (built in, script, a process), its operations, effects and budget | `src/` |
| Layout `workbench@1` | Which areas are open, where, on what | `src/` |
| Cases `cases@1` | What a plugin must do, run by its suite | `modules/plugin/cts` |
| Record `requests@1` | The work, enough to play it again to the same bytes | magent, [work-films.md](work-films.md) |
| Designer slot | How an application on omui carries its own designer in development and none in release | omui, `modules/designer` |

The core has no interface: an agent or a test holds a whole workbench without a window.

## 4. Decisions

**Code is the work.** A gesture is written into the source, with the author's text and comments kept, so everything a tool for source can do (compare, merge, revert) holds for a design. *Not taken:* a document format with an export, where what ships and what is designed part ways.

**What runs is the canvas.** A change is evaluated in the running program and its state is kept; the edit is on screen in the frame after its answer. *Not taken:* a preview built beside the program, which is a second implementation of it.

**One canvas is the interface.** The window opens as a bar over one infinite canvas with the project's things on it; an editor for a domain opens for that domain. *Not taken:* a fixed frame of panels, which gives a code editor's layout to work that is looked at.

**An agent writes code, and the studio shows it.** Agents are not asked to act slowly or to stream gestures. Each request is one act, and how it is seen (a pointer that goes there, the thing that answers) is made by the studio from the act. Presentation touches no state, may be turned off, and may be chosen again when the work is made a film. *Not taken:* agents driving a pointer.

**A participant is a name, and its work is its own.** Every request has an author; undo takes back one's own step; a place being changed is claimed, and a write there by another is refused with who holds it. Work in different places goes on in parallel. *Not taken:* turns, or a lock on a file.

**The person decides.** An agent's level, a stop for all, a question that waits and a review handed over whole are in the bar and in Mui's card, whatever bar a plugin puts there. What a file or a program says of itself grants nothing.

**Every editor is a plugin.** The first-party ones pass the same suite and use the same operations. A script plugin has the language alone, bounded in memory and time; a program of its own is held to its budget. The bar, too, can be a plugin's; Mui's place in it cannot.

**The window is drawn before the project is ready.** The first frame is the window's own; domains, plugins and pictures arrive after it, each where it will be.

## 5. What it stands on

Meng Studio is layer 5. [magent](https://github.com/meng-engine/magent) decides and keeps, [omui](https://github.com/meng-engine/omui) draws the window, [hanim](https://github.com/Sunrisepeak/hanim) moves, [mrender](https://github.com/meng-engine/mrender) makes pictures, [meng](https://github.com/meng-engine/meng) brings films, sound and worlds. None depends on it: they find it at run time when it is there ([contributions.md](contributions.md)). A mechanism found here belongs to the layer that owns the capability; the studio is its user.

## 6. Bounds

- A domain without a source it can write is shown, not edited.
- A view plugin does not run in the frame; what draws every frame is built in.
- A shared workbench has one authority, the window that shares it.
- What is experimental or not yet here is in [status.md](status.md).
