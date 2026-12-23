// The formula designer's view: the formula an area opens (`of`, its object's address) as its source in a text box and
// its terms a row each in reading order (indented by depth), each with a text box holding the term's own LaTeX. A term's
// box written replaces that term in the source; the source's box written replaces the whole and the terms follow. Every
// node has an explicit id; each edit is the plugin's request, sent as the person's, which writes the domain's own
// property and is taken back by the session's undo. A derivation is laid out by an agent (formula.designer.derive).
import { defineView } from "openmui/define";

export default defineView({
  omui: "0.1",
  view: {
    name: "Formula",
    signals: {
      of: { type: "string", provided: true },
      moment: { type: "double", provided: true },
    },
    models: { written: "source", terms: "term" },
    root: {
      type: "column",
      id: "formula",
      props: { gap: 6, padding: 12, grow: 1 },
      children: [
        { type: "text", id: "title", props: { text: { expr: "tr('formula.designer.title', {'of': of})" }, style: "label" } },
        {
          type: "text_box",
          id: "source",
          props: { text: { expr: "lookup(lookup(written, 0), 'latex', '')" }, placeholder: { tr: "formula.designer.latex" }, label: { tr: "formula.designer.source" } },
          on: { submitted: [{ verb: "formula.designer.source", args: { at: "of", latex: "event.text" } }] },
        },
        { type: "text", id: "terms.title", props: { text: { tr: "formula.designer.terms" }, style: "label" } },
        {
          for: "term",
          in: "terms",
          body: [
            {
              type: "row",
              props: { gap: 8 },
              children: [
                { type: "text", id: "shown", props: { text: { expr: "term.shown" }, style: "caption" } },
                {
                  type: "text_box",
                  id: "latex",
                  props: { text: { expr: "term.latex" }, label: { expr: "tr('formula.designer.term', term)" } },
                  on: { submitted: [{ verb: "formula.designer.term", args: { term: "term.term", latex: "event.text" } }] },
                },
              ],
            },
          ],
        },
      ],
    },
  },
});
