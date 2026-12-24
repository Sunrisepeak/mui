// Each kind of act as it is seen, at eight moments (kept as media/participant-acts.webp): a participant whose pointer
// stood at the first card does one thing to a board of cards, drawn by the framework's own table of acts. The strips are
// compared with the kept picture, pixel by pixel: a change of how an act looks is seen in the repository.
import std;
import mlibs.text.harfbuzz;
import mlibs.image;
import omui.ui.base;
import omui.host.headless;
import mlibs.testing;
import meng.agent;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
using meng::agent::Act;
using meng::agent::ActKind;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

constexpr int cell_width = 240, cell_height = 150;
constexpr std::array<double, 8> moments{0.06, 0.18, 0.3, 0.42, 0.55, 0.72, 0.95, 1.5};

// A board of cards by name, drawn as it is now; the participant's pointer at the first of them.
struct Board {
    std::map<std::string, std::pair<Rect, Color>, std::less<>> cards{{"first", {{18, 18, 56, 34}, Color::hex(0xcbd5e1)}}, {"second", {{140, 84, 64, 40}, Color::hex(0xcbd5e1)}}};
    std::uint64_t batches = 0;
    Headless h;

    // `words`: with what acts and marks say in words; without, what is told is told by motion alone.
    explicit Board(bool words = true) : h{HeadlessOptions{.size = {cell_width, cell_height}, .fps = {words ? 60 : 30, 1}, .fonts = &fonts(), .parallel_raster = false}} {
        h.mount(agent_presence_slot, agent_presence({.id = "presence"}));
        if (!words) {
            Theme theme = h.runtime().theme();
            for (auto& [name, motion] : theme.acts) std::erase_if(motion.pieces, [](const ActPiece& piece) { return piece.draw == "words"; });
            theme.marks["label"].hidden = true;
            h.runtime().set_theme(std::move(theme));
        }
        Element board = painter({.id = "board", .width = cell_width, .height = cell_height, .paint = [this](PaintContext& ctx) {
                                     ctx.list.fill_rect({0, 0, cell_width, cell_height}, mrender::Paint::solid(ctx.theme.color("surface")));
                                     for (const auto& [name, card] : cards) ctx.list.fill_round_rect(card.first, CornerRadii::all(6), mrender::Paint::solid(card.second));
                                 }});
        board.shows = [this](const Showing& asked) -> std::optional<Rect> {
            const auto card = cards.find(asked.target.at);
            if (asked.target.subject != "board" || card == cards.end()) return std::nullopt;
            return asked.place ? Rect{card->second.first.x + static_cast<float>(asked.place->at[0]), card->second.first.y + static_cast<float>(asked.place->at[1]), 0, 0} : card->second.first;
        };
        h.mount("main", std::move(board));
        (void)h.settle();
        done(ActKind::point, "first");
        for (int frame = 0; frame < (words ? 60 : 30); ++frame) (void)h.step();
    }

    // As a session tells it: before it runs, what it does, and as it has ended.
    void act(Act one, const std::function<void()>& does, bool ends = true) {
        auto& books = h.runtime().kernel_books();
        const double now = h.now().count();
        one.actor = "agent:ada", one.operation = "board.do", one.at = now;
        one.number = books.acts->begin(one);
        books.presence->point(one.actor, meng::agent::Pointed{.target = one.targets.front(), .place = one.place, .time = {}, .doing = {}}, now);
        if (does) does();
        h.runtime().invalidate_paint(h.runtime().find("main"));
        if (!ends) return waiting.push_back(one);
        one.ended = now, one.batch = ++batches;
        books.acts->end(one);
    }
    void done(ActKind kind, std::string card, const std::function<void()>& does = {}) { act({.kind = kind, .targets = {{"board", std::move(card)}}}, does); }
    std::vector<Act> waiting;

    void step_to(double time) {
        while (h.now().count() < time) (void)h.step();
    }
};

// What each kind does to the board.
void perform(Board& board, ActKind kind) {
    auto& cards = board.cards;
    const auto put = [&](std::string name, Rect at, std::uint32_t ink) { cards[std::move(name)] = {at, Color::hex(ink)}; };
    auto& books = board.h.runtime().kernel_books();
    const double now = board.h.now().count();
    const std::vector<meng::agent::Target> second{{"board", "second"}};
    switch (kind) {
        using enum ActKind;
        case look: return board.done(look, "second");
        case point: return board.act({.kind = point, .targets = second, .place = {{20, 14}, 2}}, {});
        case select: return board.done(select, "second", [&] { books.presence->select("agent:ada", second, now); });
        case hold: return board.done(hold, "second", [&] { (void)board.h.runtime().claim({.part = "board/second", .intent = "the walk"}, {"agent", "ada", {}}); });
        case set: return board.act({.kind = set, .targets = second, .property = "fill", .before = R"("#cbd5e1")", .after = R"("#ef4444")"}, [&] { cards["second"].second = Color::hex(0xef4444); });
        case type: return board.act({.kind = type, .targets = second, .property = "words", .before = R"("Hel")", .after = R"("Hello")"}, {});
        case insert: return board.done(insert, "third", [&] { put("third", {104, 30, 96, 54}, 0x5b8def); });
        case remove: return board.done(remove, "second", [&] { cards.erase("second"); });
        case move: return board.done(move, "second", [&] { cards["second"].first = {28, 96, 64, 40}; });
        case run: return board.act({.kind = run, .targets = second}, {}, false);
        case undo: {
            // A card put in, seen, then taken back.
            board.done(insert, "third", [&] { put("third", {104, 30, 96, 54}, 0x5b8def); });
            const std::uint64_t made = board.batches;
            board.step_to(board.h.now().count() + 2);
            return board.act({.kind = undo, .targets = {{"board", "third"}}, .undoes = made}, [&] { cards.erase("third"); });
        }
        case ask: return board.act({.kind = ask, .targets = second, .intent = "delete the card", .code = "needs_answer", .text = "it waits for its person"}, {});
        case refuse: return board.act({.kind = refuse, .targets = second, .code = "claimed", .text = "held by bo"}, {});
        case say: return board.act({.kind = say, .targets = second, .text = "This is the walk."}, {});
    }
}

}  // namespace

static UTest cases{"ui.base.acts_strips", [] {
    register_base_components();

    // Every kind, a row each, at the eight moments; how many different pictures each comes to.
    const auto drawn = [](bool words, std::vector<std::size_t>& different) {
        const auto kinds = meng::agent::act_kind_names();
        mrender::raster::Surface sheet(cell_width * static_cast<int>(moments.size()), cell_height * static_cast<int>(kinds.size()));
        for (std::size_t row = 0; row < kinds.size(); ++row) {
            Board board(words);
            const ActKind kind = *meng::agent::parse_act_kind(kinds[row]);
            perform(board, kind);
            const double start = board.h.now().count();
            std::set<std::vector<std::uint8_t>> pictures;
            for (std::size_t column = 0; column < moments.size(); ++column) {
                // What runs has run for a while before it is shown to.
                board.step_to(start + moments[column] + (kind == ActKind::run ? 0.25 : 0));
                const mrender::raster::Surface& now = board.h.pixels();
                std::vector<std::uint8_t> bytes;
                for (int y = 0; y < cell_height; ++y) {
                    std::copy_n(now.row(y), cell_width, sheet.row(static_cast<int>(row) * cell_height + y) + static_cast<int>(column) * cell_width);
                    const auto raw = std::as_bytes(std::span(now.row(y), static_cast<std::size_t>(cell_width)));
                    for (const std::byte one : raw) bytes.push_back(static_cast<std::uint8_t>(one));
                }
                pictures.insert(std::move(bytes));
            }
            different.push_back(pictures.size());
        }
        return sheet;
    };
    // Written to be looked at, or kept: as small as it gets, which takes a while (`small`), or at once.
    const auto saved = [](const mrender::raster::Surface& sheet, std::string_view name, bool small) {
        const std::filesystem::path made = scratch_dir(name) / std::format("{}.webp", name);
        const mlibs::image::View pixels{reinterpret_cast<const std::uint8_t*>(sheet.row(0)), sheet.width(), sheet.height(), sheet.width() * 4, mlibs::image::Alpha::premultiplied};
        expect(mlibs::image::save_webp(made, pixels, {.quality = small ? 100.0f : 0.0f, .lossless = true, .method = small ? 6 : 0}).has_value());
        return made;
    };

    "every kind at eight moments, as the kept picture has it (media/participant-acts.webp)"_test = [&] {
        const auto kinds = meng::agent::act_kind_names();
        std::vector<std::size_t> different;
        const mrender::raster::Surface sheet = drawn(true, different);
        for (std::size_t row = 0; row < kinds.size(); ++row) expect(different[row] >= 5) << std::format("`{}` is {} pictures of eight: hardly seen to happen", kinds[row], different[row]);
        const auto kept = mlibs::image::load_webp(std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path().parent_path() / "media" / "participant-acts.webp");
        if (!kept || kept->width != sheet.width() || kept->height != sheet.height()) {
            expect(false) << "no picture of these strips is kept; this one was made: " << saved(sheet, "participant-acts", true).string();
            return;
        }
        std::string differs;
        for (std::size_t row = 0; row < kinds.size(); ++row)
            for (std::size_t column = 0; column < moments.size(); ++column)
                for (int y = 0; y < cell_height; ++y) {
                    const std::size_t from = column * cell_width;
                    const auto now = std::as_bytes(std::span(sheet.row(static_cast<int>(row) * cell_height + y) + from, static_cast<std::size_t>(cell_width)));
                    if (std::memcmp(now.data(), kept->row(static_cast<int>(row) * cell_height + y).data() + from * 4, now.size()) == 0) continue;
                    differs += std::format(" {}@{}", kinds[row], moments[column]);
                    break;
                }
        if (!differs.empty()) expect(false) << std::format("not as the kept picture has it:{}; as it is now: {}", differs, saved(sheet, "participant-acts", true).string());
    };

    "without a word, every kind is still seen to happen, each in its own way"_test = [&] {
        const auto kinds = meng::agent::act_kind_names();
        std::vector<std::size_t> different;
        const mrender::raster::Surface sheet = drawn(false, different);
        (void)saved(sheet, "participant-acts-wordless", false);
        for (std::size_t row = 0; row < kinds.size(); ++row) expect(different[row] >= 4) << std::format("`{}` is {} pictures of eight without words", kinds[row], different[row]);
        // No two kinds look alike at every moment.
        const auto strip = [&](std::size_t row) {
            std::vector<std::byte> bytes;
            for (int y = 0; y < cell_height; ++y) std::ranges::copy(std::as_bytes(std::span(sheet.row(static_cast<int>(row) * cell_height + y), static_cast<std::size_t>(sheet.width()))), std::back_inserter(bytes));
            return bytes;
        };
        for (std::size_t row = 0; row < kinds.size(); ++row)
            for (std::size_t other = row + 1; other < kinds.size(); ++other) expect(strip(row) != strip(other)) << kinds[row] << " and " << kinds[other];
    };
}};
