// mstudio:status — the workbench at a glance (the window's design §8, D-460): a member for each question a person asks
// of it without opening anything — what this is and whether it is kept, what goes on, who is here and what waits for
// the person, what agents may do, which plugins serve and which fail — and, where a window shows it, how that window
// runs. The window's bar draws these values and `workbench.status` answers them: one reading, never two accounts of it.
export module mstudio:status;

import std;
import :workbench;

export namespace mstudio {

// One JSON object:
//   { "project": { "name", "where"?, "unsaved", "why"? },
//     "activity": { "who", "name", "number", "kind", "subject", "at", "words", "since", "under_way" } | null,
//     "people": [ { "participant", "name", "number", "person", "subject", "at", "level", "waiting", "unread", "since" } ], "waiting": 1,
//     "review": { "making", "marks", "done", "asked" } | null,
//     "level": "edit" | null, "plugins": { "active", "failed", "all": [ { "name", "summary", "state", "why"?, "longest_ms"?, "calls"? } ] },
//     "window": { … } | null,
//     "branch"?: "main", "jobs"?: [ { "name", "state", "seconds", "why"? } ] }
// The last two where the program that opened the project tells them (Workbench::status_tells): the branch of its history
// it is on, and what is under way in other processes, the newest last (`state`: running, done, failed, cancelled).
// `number`: the one a participant came as here, whose colour is theirs everywhere. `unread`: how much of what they said the person has not read. `since` is on the workbench's clock, in seconds: when it was last so, not how long ago (nothing changes as time goes by).
// `self`: the person whose window it is, left out of `people` ("" no one is).
[[nodiscard]] std::string status_of(Workbench& workbench, std::string_view self = {});

}  // namespace mstudio
