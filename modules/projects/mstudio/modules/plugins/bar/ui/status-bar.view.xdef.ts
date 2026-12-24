// The bar over the window: a view document (openmui's), forty points tall. It is given what there is to show (signals the
// window provides) and has the window's own items to place (slots); the room at its ends is the window's buttons' and Mui's.
// A row that folds shows what has room for it, whole: the lowest `priority` leaves first, 0 never; `more` lists what left.
import { defineView } from "openmui/define";

// ── Its parts: each element by a name of its own, its words by their key ──

const at = (name: string) => `status-bar.${name}`;
const say = (key: string, args = "") => ({ expr: `tr('status.bar.${key}'${args && `, ${args}`})` });
const one = { wrap: false, max_lines: 1 }; // words on one line, cut where there is no room

const words = (id: string, text: unknown, props = {}) => ({ type: "text", id: at(id), props: { text, style: "caption", color: "text_muted", ...one, ...props } });
// Its digits are as wide as one another and have the room of its longest: nothing beside it moves as it changes.
const number = (id: string, text: unknown, digits: number, props = {}) => words(id, text, { style: "figures", align: "end", min_width: 8 * digits, ...props });
const icon = (id: string, name: string, props = {}) => ({ type: "icon", id: at(id), props: { name, color: "text_muted", size: 16, ...props } });
const push = (id: string) => ({ type: "spacer", id: at(id) });
const button = (id: string, label: unknown, press: object, children: unknown[], props = {}) => ({ type: "tool_button", id: at(id), props: { label, ...props }, on: { activated: [press] }, children });

// The window's own item, in its place; the room its buttons and Mui take; what was left out.
const place = (slot: string, priority = 0) => ({ type: "row", id: at(slot), props: { align: "center", shrink: 0, overflow: "fold", priority }, children: [{ slot }] });
const room = (end: "start" | "end") => ({ type: "box", id: at(`room_${end}`), props: { width: { expr: `room.${end}` }, shrink: 0 } });
const more = (end: "start" | "end") => ({ type: "more", id: at(`${end}.more`), props: { label: say("more") } });
// Half of what the middle leaves; what its end takes stands outside of what folds: nothing is ever under it.
const half = (children: unknown[]) => ({ type: "row", props: { height: "100%", grow: 1, basis: 0, min_width: 0, align: "center" }, children });
const side = { height: "100%", grow: 1, basis: 0, min_width: 0, align: "center", gap: 2, overflow: "fold" };

// A card: a title with a word beside it, then its rows; open while the item is pointed at, or by a press.
const card = (id: string, open: string, title: unknown, note: unknown, rows: unknown[]) => ({
  type: "hover_card",
  id: at(`${id}.card`),
  props: { open: { bind: open }, delay: 0.25, label: title },
  children: [
    {
      if: open,
      then: [
        {
          type: "column",
          id: at(`${id}.facts`),
          props: { width: 264, gap: 6 },
          children: [
            { type: "row", id: at(`${id}.head`), props: { align: "center", height: 22 }, children: [words(`${id}.title`, title, { style: "label", color: "text" }), push(`${id}.push`), words(`${id}.note`, note)] },
            { type: "separator", id: at(`${id}.line`) },
            ...rows,
          ],
        },
      ],
    },
  ],
});
const fact = (id: string, key: string, value: unknown) => ({
  type: "row",
  id: at(id),
  props: { gap: 16, height: 20, align: "center" },
  children: [words(`${id}.what`, say(key)), push(`${id}.push`), words(`${id}.is`, value, { color: "text" })],
});
// A list's rows: a name, and how it stands (the row itself is the list's, named by its item).
const listed = (each: string, list: string, name: string, stands: string, color: string, before: unknown[] = []) => ({
  for: each,
  in: list,
  body: [
    {
      type: "row",
      props: { gap: 8, height: 22, align: "center" },
      children: [...before, words(`${each}.name`, { expr: name }, { color: "text" }), push(`${each}.push`), words(`${each}.stands`, { expr: stands }, { color: { expr: color } })],
    },
  ],
});

const frames = "status.window.frames";
const last_job = "status.jobs[size(status.jobs) - 1]";

export default defineView({
  omui: "0.1",
  view: {
    name: "status.bar",
    signals: {
      room: { type: "map", provided: true },
      project: { type: "map", provided: true },
      now: { type: "map", provided: true },
      steps: { type: "map", provided: true },
      keys: { type: "map", provided: true },
      project_open: { type: "bool", value: false },
      status: { type: "map", provided: true },
      plugins_open: { type: "bool", value: false },
      frames_open: { type: "bool", value: false },
      jobs_open: { type: "bool", value: false },
    },
    root: {
      type: "row",
      id: "status-bar",
      props: { height: 40, grow: 1, align: "center" },
      children: [
        // What this is: the project — a dot at its name's corner while something of it is not on disk —, its branch, and
        // the person's last step, back and again.
        half([
          room("start"),
          {
            type: "row",
            id: at("start"),
            props: side,
            children: [
              button("project", { expr: "project.kept == '' ? project.title : project.title + ' · ' + project.kept" }, { verb: "studio.save" }, [
                {
                  type: "stack",
                  id: at("name"),
                  props: { min_width: 0, shrink: 1 },
                  children: [
                    words("title", { expr: "project.title" }, { style: "label", color: "text", min_width: 0 }),
                    { if: "project.tone != ''", then: [{ type: "box", id: at("unsaved"), props: { position: "absolute", right: -6, top: -1, width: 6, height: 6, radius: 3, background: { expr: "project.tone" } } }] },
                  ],
                },
              ], { shrink: 1, min_width: 48 }),
              card("project", "project_open", { expr: "project.title" }, { expr: "status.branch" }, [fact("kept", "kept", { expr: "project.kept" }), fact("save", "save", { expr: "keys.save" })]),
              button("branch", say("branch", "{'name': status.branch}"), { verb: "studio.open", args: { editor: "'commits'" } }, [icon("branch.icon", "branch", { size: 15 }), words("branch.name", { expr: "status.branch" }, { priority: 1 })], { priority: 3 }),
              button("undo", { expr: "steps.back == '' ? tr('status.bar.undo_none') : tr('status.bar.undo', {'what': steps.back})" }, { verb: "studio.undo" }, [icon("undo.icon", "undo", { color: { expr: "steps.back == '' ? 'text_disabled' : 'text_muted'" } })], { priority: 5, disabled: { expr: "steps.back == ''" } }),
              button("redo", { expr: "steps.again == '' ? tr('status.bar.redo_none') : tr('status.bar.redo', {'what': steps.again})" }, { verb: "studio.redo" }, [icon("redo.icon", "redo", { color: { expr: "steps.again == '' ? 'text_disabled' : 'text_muted'" } })], { priority: 4, disabled: { expr: "steps.again == ''" } }),
              more("start"),
            ],
          },
        ]),
        // What goes on, and the way to everything: as wide whatever it says.
        {
          type: "row",
          id: at("field"),
          props: { width: "28%", min_width: 120, max_width: 420, shrink: 1, height: 26, padding_x: 10, gap: 8, align: "center", background: "surface", border_color: "border", border_width: 1, radius: 8, clip: true, label: say("find") },
          on: { press: [{ verb: "studio.find" }] },
          children: [
            { if: "now.who != '' && !now.mine", then: [{ type: "avatar", id: at("who"), props: { name: { expr: "now.name" }, participant: { expr: "now.number" }, size: 16 } }], else: [icon("search", "search", { size: 14 })] },
            words("words", { expr: "now.who == '' ? tr('status.bar.find') : now.words" }, { color: { expr: "now.who == '' ? 'text_muted' : 'text'" }, grow: 1, min_width: 0 }),
            words("keys", { expr: "now.seconds > 0 ? tr('status.bar.seconds', {'seconds': now.seconds}) : keys.find" }, { color: "text_disabled", priority: 1 }),
          ],
        },
        // Who is here and what they may — the window's own —, then what runs: jobs, plugins, frames.
        half([
          {
            type: "row",
            id: at("end"),
            props: { ...side, justify: "end" },
            children: [
              place("people", 40),
              place("waiting"),
              place("level", 21),
              place("review", 20),
              place("stop"),
              { type: "box", id: at("line"), props: { width: 1, height: 16, shrink: 0, background: "border_strong" } },
              {
                if: `size(status.jobs) > 0 && ${last_job}.state == 'running'`,
                then: [
                  button("jobs", say("jobs_title"), { set: "jobs_open", expr: "!jobs_open" }, [icon("jobs.icon", "clock", { color: "accent" }), number("jobs.seconds", say("seconds", `{'seconds': ${last_job}.seconds}`), 5, { color: "text", priority: 3 })], { priority: 7, selected: { expr: "jobs_open" } }),
                  card("jobs", "jobs_open", say("jobs_title"), "", [listed("job", "jobs", "job.name", "job.state == 'running' ? tr('status.bar.seconds', {'seconds': job.seconds}) : tr('status.bar.job_' + job.state)", "job.state == 'failed' ? 'danger' : 'text_muted'")]),
                ],
              },
              button("plugins", say("plugins", "{'count': status.plugins.active}"), { set: "plugins_open", expr: "!plugins_open" }, [icon("plugins.icon", "plug", { color: { expr: "status.plugins.failed > 0 ? 'danger' : 'text_muted'" } }), number("plugins.count", { expr: "format('{}', status.plugins.active)" }, 2, { color: { expr: "status.plugins.failed > 0 ? 'danger' : 'text_muted'" }, priority: 2 })], { priority: 6, selected: { expr: "plugins_open" } }),
              card("plugins", "plugins_open", say("plugins_title"), say("on", "{'count': status.plugins.active}"), [
                listed("plugin", "plugins", "plugin.name", "plugin.state == 'active' && has(plugin.longest_ms) ? tr('status.bar.ms', {'ms': plugin.longest_ms}) : tr('status.bar.' + plugin.state)", "plugin.state == 'failed' ? 'danger' : 'text_muted'", [
                  { type: "box", id: at("plugin.lamp"), props: { width: 6, height: 6, radius: 3, background: { expr: "plugin.state == 'failed' ? 'danger' : plugin.state == 'active' ? 'success' : 'text_disabled'" } } },
                ]),
              ]),
              // The last frames as a line, level at rest: as wide as while something moves.
              button("frames", { expr: `${frames}.moving ? tr('status.bar.rate', {'rate': ${frames}.rate}) : tr('status.bar.still')` }, { set: "frames_open", expr: "!frames_open" }, [
                { type: "path", id: at("frames.trace"), props: { d: { expr: `${frames}.moving ? ${frames}.line : 'M0 20L100 20'` }, stroke: { expr: `${frames}.moving ? 'accent' : 'text_disabled'` }, stroke_width: 4, view_box: "0 0 100 40", width: 34, height: 14 } },
                number("frames.rate", { expr: `${frames}.moving ? format('{}', ${frames}.rate) : '–'` }, 3, { color: { expr: `${frames}.moving ? 'text_muted' : 'text_disabled'` }, priority: 1 }),
              ], { priority: 5, selected: { expr: "frames_open" } }),
              card("frames", "frames_open", say("runs"), { expr: `${frames}.moving ? tr('status.bar.rate', {'rate': ${frames}.rate}) : tr('status.bar.still')` }, [
                {
                  if: `${frames}.moving`,
                  then: [
                    { type: "path", id: at("frames.last"), props: { d: { expr: `${frames}.line` }, stroke: "accent", stroke_width: 2, view_box: "0 0 100 40", width: 264, height: 48 } },
                    fact("slowest", "slowest", say("rate", `{'rate': ${frames}.low}`)),
                    fact("work", "work", say("ms", `{'ms': ${frames}.work_ms}`)),
                    fact("missed", "missed", { expr: `format('{}', ${frames}.missed)` }),
                  ],
                },
                fact("nodes", "nodes", say("drawn", "{'all': status.window.nodes.all, 'drawn': status.window.nodes.painted}")),
                fact("drawn_by", "drawn_by", { expr: "status.window.drawn_by" }),
              ]),
              more("end"),
            ],
          },
          room("end"),
        ]),
      ],
    },
    models: { plugins: { type: "plugin" }, jobs: { type: "job" } },
  },
});
