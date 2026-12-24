// Background jobs (W8, PPet §2.1): work an operation started without
// waiting for it — making, evaluating, preparing — each with a handle the
// moment it is asked for. The interface keeps running, input keeps coming,
// requests keep being answered while it runs; its progress and its end can
// be read at any time and stay readable; a cancel is taken at once, and what
// a cancelled job would have committed never is. omui.agent:jobs
// implements them (JobBroker); ops-gen makes the table and listings.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "job",
  module: "omui.agent",
  partition: "jobs",
  namespace: "omui::agent::jobs",
  doc: "Background jobs: started with a handle at once, their progress and end readable, cancelled without waiting, the interface running all along.",
  generated: "src/catalog",
  operations: [
    {
      name: "job.list",
      effect: "read",
      summary: "The background jobs, newest first: each one's id, what it is, who started it, its state (running, done, failed, cancelled), its progress and how long it has run",
      params: [{ name: "all", type: "bool", doc: "the ended ones too (default: running and the last ten ended)", optional: true }],
      result: "json",
      cost: "instant",
    },
    {
      name: "job.status",
      effect: "read",
      summary: "One job: its state, progress (0…1, and what it is doing), and once ended its result or why it failed",
      params: [{ name: "job", type: "string", doc: "a job's id" }],
      result: "json",
      cost: "instant",
    },
    {
      name: "job.cancel",
      effect: "reversible",
      summary: "Cancels a job: taken at once (it answers without waiting for the work to stop), nothing the job would have committed is, and the work is asked to stop",
      params: [{ name: "job", type: "string", doc: "a job's id" }],
      result: "json",
      cost: "instant",
      undo: "none needed: nothing it would have made was kept; start it again",
    },
  ],
});
