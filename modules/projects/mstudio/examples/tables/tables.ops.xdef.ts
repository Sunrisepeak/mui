// The operations of the service `tables`: a project's CSV tables read and edited by row and column. ops-gen writes
// src/catalog from this file for the program; the workbench reads it as it is.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "tables",
  module: "mstudio.example.tables",
  namespace: "mstudio::example",
  generated: "src/catalog",
  doc: "A project's tables, the CSV files in its directory: the first line names the columns, each line after it is a row. A row is addressed by its table and its first cell (`items/sword`) where that is a word no row before it has, else by its place (`items/row-3`). An edit changes the lines it names; the others keep their bytes.",
  operations: [
    {
      name: "tables.read", effect: "read", summary: "A table whole or a stretch of it: its columns, then each row's address and cells", result: "json", cost: "instant",
      params: [
        { name: "table", type: "string", doc: "the table: its file's name without .csv" },
        { name: "from", type: "integer", doc: "the first row, from 0", optional: true },
        { name: "limit", type: "integer", doc: "at most so many rows (100)", optional: true },
      ],
      examples: [{ op: "tables.read", table: "items" }],
    },
    {
      name: "tables.set", effect: "reversible", summary: "Set one cell of a row", result: "json", cost: "instant",
      params: [
        { name: "at", type: "string", doc: "the row, as `tree` gives it: `items/sword`" },
        { name: "column", type: "string", doc: "the column's name" },
        { name: "value", type: "json", doc: "text, a number, true or false" },
      ],
      undo: "the answer's `undo`", examples: [{ op: "tables.set", at: "items/sword", column: "price", value: 120 }],
    },
    {
      name: "tables.insert", effect: "reversible", summary: "Put a row into a table", result: "json", cost: "instant",
      params: [
        { name: "table", type: "string", doc: "the table: its file's name without .csv" },
        { name: "index", type: "integer", doc: "where, from 0 (none: last)", optional: true },
        { name: "values", type: "json", doc: "its cells by column; one not given is empty", optional: true },
        { name: "from", type: "string", doc: "a row of this table: a copy of it is put in, its first cell numbered", optional: true },
      ],
      undo: "the answer's `undo`", examples: [{ op: "tables.insert", table: "items", values: { id: "axe", price: 80 } }],
    },
    {
      name: "tables.remove", effect: "reversible", summary: "Take a row out", result: "json", cost: "instant",
      params: [{ name: "at", type: "string", doc: "the row" }],
      undo: "the answer's `undo`", examples: [{ op: "tables.remove", at: "items/sword" }],
    },
  ],
  tasks: [
    {
      name: "change-a-value",
      summary: "Find a row and change one of its cells",
      doc: "`tree` lists the tables, then a table's rows; `props` a row's cells with the request that writes each. The answer's `undo` takes a change back, sent as it is.",
      steps: [{ op: "tables.set", at: "items/sword", column: "price", value: 150 }],
    },
  ],
});
