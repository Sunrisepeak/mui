// The keys of commands: a box in which a chord that nothing in it took runs the command a keymap@1 binds it to, with the
// focus anywhere in it, or nowhere. A chord gives no arguments and no answer: of a command that wants either, `asked`
// says which, and a palette takes it up.
import { defineContract } from "openmui/define";

export default defineContract({
  command_keys: {
    role: "group",
    spec: "0.1",
    children: "any",
    doc: "A box whose unclaimed chords run the commands a keymap binds them to.",
    props: {
      set: { type: "string", default: "", doc: "The command set, by name (`palette::command_set(name)`); empty: the one named `default`." },
      keymap: { type: "string", default: "", doc: "The keymap, by name (`palette::keymap(name)`); empty: no key is taken." },
      scopes: { type: "list<string>", default: [], doc: "The scopes active now: a binding of one of them holds before one for everywhere." },
      label: { type: "string", default: "", doc: "Its name." },
    },
    events: {
      ran: { args: { command: "string", ok: "bool", text: "string" }, doc: "A chord ran a command: which, whether it did, and what the runner said." },
      asked: { args: { command: "string" }, doc: "A chord's command wants arguments, or an answer." },
    },
  },
});
