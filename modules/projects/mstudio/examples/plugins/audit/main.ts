import { operation, request } from "mstudio/plugin";

type Node = { address: string; kind: string; label: string; children: number };
type Property = { name: string; type: string; value: unknown };
type Finding = { kind: string; at: string; why: string };

function asked(what: Record<string, unknown>): Record<string, unknown> {
  const answered = request(what);
  if (!answered.data) throw new Error(answered.error ? answered.error.text : `${String(what.op)} answered nothing`);
  return answered.data as Record<string, unknown>;
}

operation("audit.run", ({ of }: { of?: string }) => {
  const document = (of ?? "").split("/")[0];
  if (document === "") return { rows: [], note: "open a document in this area" };
  const nodes = asked({ op: "tree", subject: "document", at: document, depth: 32, limit: 1000 }).nodes as Node[];
  const values = (at: string) => new Map((asked({ op: "props", subject: "document", at }).properties as Property[]).map((each) => [each.name, each.value]));
  const background = values(document).get("background");
  const objects = nodes.filter((node) => node.address.startsWith(`${document}/objects/`) && node.address.split("/").length === 3);
  // What a step names: every reference a program's node holds.
  const named = new Set<string>();
  for (const node of nodes)
    if (node.address.startsWith(`${document}/program`))
      for (const each of values(node.address).values()) for (const one of Array.isArray(each) ? each : [each]) if (typeof one === "string") named.add(one);
  // What is drawn at the start has a box; nothing of the others is in the picture.
  const drawn = new Set((asked({ op: "space", subject: "document", of: document }).boxes as { address: string }[]).map((box) => box.address));
  const findings: Finding[] = [];
  for (const object of objects) {
    const id = object.address.split("/")[2], own = values(object.address);
    if (typeof own.get("fill") === "string" && typeof background === "string") {
      const seen = request({ op: "contrast.check", ink: own.get("fill"), paper: background }).data as { ratio: number; large: boolean } | undefined;
      if (seen && !seen.large) findings.push({ kind: "contrast", at: object.address, why: `its fill has a contrast of ${seen.ratio} on the background: a shape shows at 3` });
    }
    if (!drawn.has(object.address) && !named.has(id) && !named.has(object.address)) findings.push({ kind: "unseen", at: object.address, why: "nothing of it is drawn at the start, and no step brings it in" });
  }
  return { rows: findings.map((one, index) => ({ key: String(index), ...one, shown: `${one.at.split("/").slice(2).join("/")} · ${one.why}` })), count: findings.length };
});

// The finding's node selected as the plugin's own: every editor marks it, in the plugin's colour.
operation("audit.show", ({ at }: { at: string }) => {
  asked({ op: "select", subject: "document", at: [at] });
  return { at };
});
