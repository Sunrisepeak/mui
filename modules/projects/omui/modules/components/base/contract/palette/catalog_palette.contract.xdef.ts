// A palette of commands from any catalog: over the window's middle, a field for words and the operations of the
// catalogs a command set holds (a product's `<product>.ops.xdef.ts`, the application's own, a plugin's) that match
// them, each with the keys a keymap@1 binds it to; arrows choose, Enter takes the command — it runs at once when it
// asks nothing, else the field asks for each argument in turn (a closed set of words checked, a number read as
// one) and, for what cannot be taken back or reaches outside, for a last Enter — and Escape goes back. Each command
// is an item of its own an agent can run with its arguments; the palette runs nothing itself: the set's runner
// does, as the person.
import { defineContract } from "openmui/define";

export default defineContract({
  catalog_palette: {
    role: "dialog",
    spec: "0.1",
    doc: "Commands from any catalog found by name and run with their arguments asked for; each with its keys from a keymap.",
    props: {
      open: { type: "bool", default: false, bindable: true },
      query: { type: "string", default: "", bindable: true, doc: "The words the commands are found by." },
      set: { type: "string", default: "", doc: "The command set it offers, by name (`palette::command_set(name)` fills it); empty: the one named `default`." },
      keymap: { type: "string", default: "", doc: "The keymap its commands' keys are read from, by name (`palette::keymap(name)`); empty: none shown." },
      placeholder: { type: "string", default: "Type a command" },
      label: { type: "string", default: "Commands", doc: "Its name." },
    },
    events: {
      ran: { args: { command: "string", ok: "bool", text: "string" }, doc: "A command was run (by the person's Enter or an agent's `run`): which, whether it did, and what the runner said." },
      closed: { args: {} },
    },
    actions: {
      show: { effect: "reversible" },
      dismiss: { effect: "reversible" },
      set_query: { effect: "reversible", args: { query: "string" } },
      back: { effect: "reversible", doc: "What Escape does: from an argument or a confirmation back to the commands, from the commands closed." },
      next: { effect: "reversible", doc: "Chooses the next command." },
      previous: { effect: "reversible", doc: "Chooses the command before." },
      accept: { effect: "reversible", doc: "What Enter does: runs the chosen command, or asks for its first argument, or takes the answer in the field." },
      reply: { effect: "reversible", args: { text: "string" }, doc: "Gives the argument being asked for, as typed in the field (the same words a person types)." },
      run: {
        effect: "reversible",
        args: { command: "string", args: "any" },
        doc: "Runs a command by its id with its arguments as data ({\"name\": value}), the runner of its catalog performing it. Every operation of every catalog in the set that asks nothing is run this way; one that cannot be taken back or reaches outside is `run_confirmed`'s.",
      },
      run_confirmed: {
        effect: "external",
        answer: true,
        args: { command: "string", args: "any" },
        doc: "The same for a command whose operation cannot be taken back or reaches outside: it is answered \"yes\" first, as the operation itself asks to be.",
      },
    },
    keys: { Down: "next", Up: "previous", Enter: "accept", Escape: "back" },
    parts: { surface: {}, field: {}, command: {}, chosen: {}, prompt: {} },
  },
});
