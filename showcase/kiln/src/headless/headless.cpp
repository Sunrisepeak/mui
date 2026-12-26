module showcase.kiln;

import std;
import openas;
import meng.agent;
import meng.cellular.matter.agent;
import meng.cellular.rigid.agent;

namespace kiln {

namespace {
// The standard definition lives as long as the program: shared without owning.
std::shared_ptr<const meng::matter::Program> definition() { return {std::shared_ptr<void>(), &kiln::matter()}; }
}  // namespace

Causes::Causes(Standalone& game, openas::Actor player)
    : game_(&game), lattice_(*game.state().world), matter_(definition(), lattice_, {.seed = game.state().world->seed()}) {
    lattice_.by(player);
    game.tell([this](const State& state) { lattice_.stepped(*state.world); }, [this](const State& state) { lattice_.rewound(*state.world); });
}

Causes::~Causes() { game_->tell({}, {}); }

std::vector<meng::agent::Subject*> subjects(Standalone& game, Causes* causes) {
    std::vector<meng::agent::Subject*> out{&game};
    if (causes && game.tier().full_view) out.push_back(&causes->matter());
    return out;
}

std::expected<State, std::string> Play::begin(std::string_view heading) {
    if (!heading.starts_with("level ")) return std::unexpected(std::string("line 1: `level NAME`, the level it was played on"));
    const std::string_view name = heading.substr(6);
    const auto level = level::named(name);
    if (!level) return std::unexpected(std::format("line 1: no level is named `{}` (first, flawed)", name));
    return start(*level);
}

}  // namespace kiln
