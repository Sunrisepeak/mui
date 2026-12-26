// The tables' cases, as an agent asks them, over the shop's items (fixtures/items.csv): a price changed and taken back, a
// row put in and taken out again, a column there is not.
import { defineCases } from "mstudio/define";

export default defineCases({
  cases: [
    {
      name: "price-then-undo",
      steps: [
        { ask: { op: "tables.set", at: "items/sword", column: "price", value: 150 }, gives: { at: "items/sword" } },
        { ask: { op: "props", subject: "tables", at: "items/sword", names: ["price"] }, gives: { properties: [{ name: "price", type: "number", value: 150 }] } },
        { ask: { op: "undo" } },
        { ask: { op: "props", subject: "tables", at: "items/sword", names: ["price"] }, gives: { properties: [{ value: 120 }] } },
      ],
    },
    {
      name: "insert-then-undo",
      steps: [
        { ask: { op: "tables.insert", table: "items", values: { id: "axe", name: "Axe", price: 200, sold: true } }, gives: { at: "items/axe" } },
        { ask: { op: "undo" } },
        { ask: { op: "tables.remove", at: "items/axe" }, fails: "not-found" },
      ],
    },
    { name: "no-such-column", steps: [{ ask: { op: "tables.set", at: "items/bow", column: "weight", value: 1 }, fails: "not-found" }] },
  ],
  design: { address: "items/sword", property: "price", value: 150 },
});
