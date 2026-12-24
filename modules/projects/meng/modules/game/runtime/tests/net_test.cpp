// Rollback netcode over a simulated network: two peers playing a small game
// send each other only their inputs, through a link with latency, jitter and
// loss; each predicts the other, rolls back when wrong, waits when too far
// ahead. Whatever the link, both end on the bytes of an offline run of the
// same inputs, every exchanged checksum agrees, and a peer whose game differs
// is named with the frame it parted at. The game is this test's own: two
// runners whose every input moves the state, so a wrong prediction shows in
// it (a real game on the session is the fighting showcase's net test).
import std;
import meng.net;
import mlibs.hash;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

namespace {

namespace net = meng::net;

// What a player holds on a frame: a direction (a keypad's digit, 5 at rest) and buttons.
struct Pad {
    std::uint8_t direction = 5;
    std::uint8_t buttons = 0;
    friend constexpr bool operator==(Pad, Pad) noexcept = default;
};

struct State {
    std::int32_t frame = 0;
    std::array<std::int32_t, 2> x{-100, 100}, speed{}, health{1 << 20, 1 << 20};
    std::uint64_t inputs = 0;  // every input the game has played, hashed in turn
};

// Two runners on a line: a direction pushes, a button strikes the other (harder up close).
struct Runners {
    using Input = Pad;
    using State = ::State;
    State state;
    std::int32_t tamper_at = -1;  // a frame on which this peer's game quietly differs
    void advance(const Input& first, const Input& second) {
        const std::array<Pad, 2> pads{first, second};
        for (std::size_t player = 0; player < 2; ++player) {
            const int column = (pads[player].direction - 1) % 3;  // 0 left, 1 still, 2 right
            state.speed[player] = state.speed[player] * 7 / 8 + (column - 1) * 4;
            state.x[player] += state.speed[player];
            if (pads[player].buttons != 0) state.health[1 - player] -= std::abs(state.x[player] - state.x[1 - player]) < 60 ? 300 : 10;
        }
        state.inputs = mlibs::hash::Fnv1a(state.inputs).byte(first.direction).byte(first.buttons).byte(second.direction).byte(second.buttons).value();
        ++state.frame;
        if (state.frame == tamper_at) state.health[0] -= 1;
    }
    [[nodiscard]] State save() const { return state; }
    void load(const State& saved) { state = saved; }
    [[nodiscard]] std::uint64_t checksum_of(const State& of) const {
        mlibs::hash::Fnv1a hash;
        hash.i64(of.frame).u64(of.inputs);
        for (std::size_t player = 0; player < 2; ++player) hash.i64(of.x[player]).i64(of.speed[player]).i64(of.health[player]);
        return hash.value();
    }
    [[nodiscard]] std::uint64_t checksum() const { return checksum_of(state); }
};
static_assert(net::Game<Runners>);

struct Rng {
    std::uint64_t seed;
    std::uint32_t next() {
        seed ^= seed << 13, seed ^= seed >> 7, seed ^= seed << 17;
        return static_cast<std::uint32_t>(seed >> 11);
    }
};

// Inputs a person holds for a while, as people do.
std::vector<Pad> script(std::uint64_t seed, int frames) {
    Rng rng{seed};
    std::vector<Pad> out;
    Pad held{};
    for (int frame = 0; frame < frames; ++frame) {
        if (rng.next() % 6 == 0) {
            constexpr std::array<std::uint8_t, 9> directions{5, 4, 6, 2, 3, 1, 8, 5, 5};
            const std::uint32_t value = rng.next();
            held = Pad{.direction = directions[(value >> 4) % directions.size()],
                       .buttons = static_cast<std::uint8_t>(value % 3 == 0 ? 1u << (value % 6) : 0u)};
        } else {
            held.buttons = 0;  // a press is one frame; a direction is held
        }
        out.push_back(held);
    }
    return out;
}

// A one-way link: each message delayed `latency` ± `jitter` ticks, some lost,
// none reordered past one another's delivery time.
struct Link {
    int latency = 0, jitter = 0;
    double loss = 0;
    Rng rng{7};
    std::multimap<int, std::vector<std::byte>> in_flight;
    void send(int now, std::vector<std::byte> bytes) {
        if (loss > 0 && (rng.next() % 1000) < static_cast<std::uint32_t>(loss * 1000)) return;
        const int wobble = jitter ? static_cast<int>(rng.next() % static_cast<std::uint32_t>(2 * jitter + 1)) - jitter : 0;
        in_flight.emplace(now + std::max(0, latency + wobble), std::move(bytes));
    }
    std::vector<std::vector<std::byte>> arrive(int now) {
        std::vector<std::vector<std::byte>> out;
        while (!in_flight.empty() && in_flight.begin()->first <= now) {
            out.push_back(std::move(in_flight.begin()->second));
            in_flight.erase(in_flight.begin());
        }
        return out;
    }
};

struct Outcome {
    std::uint64_t first = 0, second = 0, offline = 0;
    int rollbacks = 0, waited = 0;
    std::optional<std::int32_t> desync;
    std::int32_t frames = 0;
};

// Plays `frames` frames on two peers over the links; their states' checksums
// at the end and an offline run's.
Outcome play(int frames, Link there, Link back, net::Options options, bool tamper = false) {
    const auto inputs0 = script(11, frames + options.delay + 1), inputs1 = script(29, frames + options.delay + 1);
    Runners game0{.tamper_at = tamper ? 200 : -1}, game1{};
    net::Session<Runners> peer0(game0, 0, options), peer1(game1, 1, options);
    Outcome out;
    int given0 = 0, given1 = 0;
    for (int now = 0; now < frames * 20 && (peer0.frame() < frames || peer1.frame() < frames || peer0.confirmed() < frames - 1 || peer1.confirmed() < frames - 1);
         ++now) {
        // Each peer gives its input for the frame `delay` ahead once its game
        // has played the frame before (a frame of its own clock), else just
        // sends what the other has not acknowledged.
        const auto give = [&](net::Session<Runners>& peer, int& given, const std::vector<Pad>& inputs, Link& link) {
            const int ahead = options.delay + given;
            if (given <= peer.frame() && ahead < static_cast<int>(inputs.size())) {
                link.send(now, net::encode(peer.local(inputs[static_cast<std::size_t>(ahead)])));
                ++given;
            } else {
                link.send(now, net::encode(peer.message()));
            }
        };
        give(peer0, given0, inputs0, there);
        give(peer1, given1, inputs1, back);
        for (auto& message : there.arrive(now))
            if (auto decoded = net::decode(message)) peer1.receive(*decoded);
        for (auto& message : back.arrive(now))
            if (auto decoded = net::decode(message)) peer0.receive(*decoded);
        if (peer0.frame() < frames && peer0.advance() == net::Step::waiting) ++out.waited;
        if (peer1.frame() < frames && peer1.advance() == net::Step::waiting) ++out.waited;
        peer0.correct();  // past the last frame, a late input still corrects
        peer1.correct();
    }
    out.frames = std::min(peer0.frame(), peer1.frame());
    out.first = game0.checksum();
    out.second = game1.checksum();
    out.rollbacks = peer0.rollbacks() + peer1.rollbacks();
    out.desync = peer0.desync() ? peer0.desync() : peer1.desync();
    // Offline: the inputs each frame actually played with.
    Runners offline;
    for (int frame = 0; frame < frames; ++frame)
        offline.advance(frame < options.delay ? Pad{} : inputs0[static_cast<std::size_t>(frame)], frame < options.delay ? Pad{} : inputs1[static_cast<std::size_t>(frame)]);
    out.offline = offline.checksum();
    return out;
}

}  // namespace

UTest cases{"meng.net", [] {
    "messages: bytes that read back, and refuse what is not one"_test = [] {
        net::Message message{.first = 12, .count = 2, .inputs = std::vector<std::byte>(8, std::byte{3}), .ack = 9, .frame = 15, .checksum_frame = 0,
                             .checksum = 0x0123456789abcdefULL};
        const auto bytes = net::encode(message);
        auto back = net::decode(bytes);
        expect(back && back->first == 12 && back->count == 2 && back->inputs == message.inputs && back->ack == 9 && back->frame == 15 &&
               back->checksum == message.checksum);
        auto cut = bytes;
        cut.pop_back();
        expect(!net::decode(cut)) << "a short message";
        auto wrong = bytes;
        wrong[0] = std::byte{0};
        expect(!net::decode(wrong)) << "not a message of this format";
    };

    "a perfect link: no rollback, both peers and the offline run alike"_test = [] {
        const auto outcome = play(600, Link{}, Link{}, {.delay = 2});
        expect(outcome.frames == 600 && outcome.first == outcome.second && outcome.first == outcome.offline)
            << std::format("{} frames; {:016x} {:016x} offline {:016x}", outcome.frames, outcome.first, outcome.second, outcome.offline);
        expect(eq(outcome.rollbacks, 0));
    };

    "latency within the input delay: still no rollback"_test = [] {
        const auto outcome = play(600, Link{.latency = 2}, Link{.latency = 2}, {.delay = 3});
        expect(outcome.first == outcome.second && outcome.first == outcome.offline);
        expect(eq(outcome.rollbacks, 0));
    };

    "latency past the delay, jitter and loss: rollbacks, and the same bytes as offline"_test = [] {
        for (const auto& [latency, jitter, loss] : {std::tuple{4, 0, 0.0}, std::tuple{6, 3, 0.05}, std::tuple{8, 4, 0.15}}) {
            const auto outcome = play(1200, Link{.latency = latency, .jitter = jitter, .loss = loss},
                                      Link{.latency = latency, .jitter = jitter, .loss = loss, .rng = {91}}, {.delay = 2, .max_rollback = 10});
            expect(outcome.frames == 1200 && outcome.first == outcome.second && outcome.first == outcome.offline)
                << std::format("latency {}±{}, loss {}: {:016x} {:016x} offline {:016x}", latency, jitter, loss, outcome.first, outcome.second, outcome.offline);
            expect(outcome.rollbacks > 0 && !outcome.desync) << std::format("{} rollbacks, desync {}", outcome.rollbacks, outcome.desync.value_or(-1));
        }
    };

    "a peer far behind is waited for: no frame runs past max_rollback"_test = [] {
        const auto outcome = play(300, Link{.latency = 20}, Link{.latency = 20}, {.delay = 1, .max_rollback = 6});
        expect(outcome.waited > 0 && outcome.first == outcome.second && outcome.first == outcome.offline) << std::format("waited {} times", outcome.waited);
    };

    "a game altered behind the session's back is named at the frame they parted"_test = [] {
        const auto outcome = play(900, Link{.latency = 3}, Link{.latency = 3}, {.delay = 2, .checksum_every = 30}, true);
        expect(outcome.desync.has_value()) << "the checksums disagree";
        if (outcome.desync)
            expect(*outcome.desync > 200 && *outcome.desync <= 240)
                << std::format("parted at frame {} (the state at the start of the first checked frame after 200)", *outcome.desync);
    };

    "options out of range are taken as the nearest accepted: no negative ring, no checksum every 0 frames"_test = [] {
        constexpr net::Options valid = net::Options{.delay = -3, .max_rollback = 500, .checksum_every = 0}.valid();
        static_assert(valid.delay == 0 && valid.max_rollback == 120 && valid.checksum_every == 1);
        Runners game0, game1;
        net::Session<Runners> peer0(game0, 0, {.delay = -3, .max_rollback = -1, .checksum_every = 0}), peer1(game1, 7, {});
        for (int frame = 0; frame < 10; ++frame) {
            peer1.receive(net::decode(net::encode(peer0.local(Pad{}))).value());
            peer0.receive(net::decode(net::encode(peer1.local(Pad{}))).value());
            (void)peer0.advance();
            (void)peer1.advance();
        }
        expect(peer0.frame() > 0) << "the session ran";
    };
}};
