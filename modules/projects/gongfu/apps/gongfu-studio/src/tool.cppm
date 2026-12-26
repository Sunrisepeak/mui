// gongfu.studio:tool — making fighters as an agent's subject, `gongfu`: its catalog's operations (gongfu.ops.xdef.ts) —
// fighter.check, .bake, .embed, .sheet; stage.picture; art.cut, art.picture; roster.versus. The `gongfu-studio`
// command is this subject behind the tool kernel's entries (meng.agent:host): `gongfu-studio fighter.check
// showcase/fighting/fighters`, `gongfu-studio mcp`; each report a record.
export module gongfu.studio:tool;

import std;
export import meng.agent;
import :catalog;

export namespace gongfu::studio {

class Studio final : public meng::agent::Carded<> {
public:
    // Its state is the files it reads and writes: no hash of its own.
    Studio() : Carded<>({.name = "gongfu", .interface_name = "gongfu.studio@1", .capabilities = {.observation = true, .control = true}, .operations = ops::catalog,
                         .listing = ops::listing, .guide = ops::guide}) {}
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;
};

}  // namespace gongfu::studio
