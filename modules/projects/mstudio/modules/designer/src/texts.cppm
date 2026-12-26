// mstudio.designer:texts — the texts the design's sources came through, so that no one's work is
// written over in silence (LD6, D-473; D-488): what each participant last had of each source, who
// changed it since and at which places, and a change put in over a text that is another by now.
module mstudio.designer:texts;

import std;
import omui.lang.ts;

namespace mstudio::designer {

// A participant is meng.agent's participant_of an actor ("agent:ada"). A place is
// omui.lang.ts's: a definition, an item of a list, a property of a component.
class Texts {
public:
    // `text` kept for a later merge: its hash (meng::agent::source_hash).
    std::string keep(std::string_view text);
    // The text of a hash kept, none where it is not (or no longer).
    [[nodiscard]] const std::string* of(std::string_view hash) const;
    // `participant` has `text` as the source `path` now: it read it whole, or wrote it whole.
    void had(std::string_view participant, std::string_view path, std::string_view text);
    // `participant` changed `path` from `before` to `after` in `words` at `now`, at the places
    // `changes` says (none where a text does not read): each is its, and what it changed is in
    // what it has of the source — unless it is writing a text whole (`whole`), which it then has.
    void changed(std::string_view participant, std::string_view path, std::string_view before,
                 std::string_view after, std::span<const omui::lang::ts::PlaceChange> changes,
                 std::string_view words, double now, bool whole = false);
    // A source read again from its file: a change no participant made here.
    void saved(std::string_view path);
    // Who changed `path` last, where it was not `participant`, and in what words; none where no
    // other has.
    struct By {
        std::string who, words;
    };
    [[nodiscard]] std::optional<By> another(std::string_view participant,
                                            std::string_view path) const;

    // One place two changed apart: who changed it last, from what to what, why and when.
    struct Clash {
        std::string key, said;
        std::size_t line = 0;  // in the running text, 0 where it is not there
        std::string who, from, to, say;
        double at = 0;  // 0: not known
    };
    struct Over {
        std::string text;     // what is put in
        bool merged = false;  // it is not what was sent
        std::vector<Clash> insisted;  // places another had changed, put in all the same
    };
    struct Refusal {
        std::string why, way;
        std::vector<Clash> clashes;
    };
    // A whole text `sent` for `path` over the `running` one. Made from it, it is `sent`; made from
    // another — the one `from` names, else the one `participant` last had — what it changed is put
    // into the running text place by place (omui.lang.ts:places), by whole lines where a text does
    // not read. Refused where both changed one place (unless `insist`), where `from` names no text
    // kept, and where `participant` never had the source and another has changed it.
    [[nodiscard]] std::expected<Over, Refusal> over(std::string_view participant,
                                                    std::string_view path, std::string_view sent,
                                                    std::optional<std::string_view> from,
                                                    std::string_view running, bool insist,
                                                    double now) const;
    // A change made on the running text itself (a property set, a child inserted), at the places
    // `changes` says: refused where one is not as `participant` last had it (unless `insist`).
    // The places it puts over another's (`insist`).
    [[nodiscard]] std::expected<std::vector<Clash>, Refusal> upon(
        std::string_view participant, std::string_view path, std::string_view running,
        std::span<const omui::lang::ts::PlaceChange> changes, bool insist, double now) const;

    // A place two have been putting back and forth: this change would begin a third round of it.
    struct Turn {
        std::string key, said, other;
        std::uint64_t asked = 0;  // the question put to the person for it, 0 none yet
    };
    [[nodiscard]] std::optional<Turn> third_round(
        std::string_view participant, std::string_view path,
        std::span<const omui::lang::ts::PlaceChange> changes) const;
    // The question the person was asked about a place, and their answer: the rounds begin anew.
    void asked(std::string_view path, std::string_view key, std::uint64_t question);
    void settled(std::string_view path, std::string_view key);

private:
    struct Last {
        std::string who, say, from, to;
        double at = 0;
        int turns = 0;  // how often it went from one of two to the other and back
        std::uint64_t question = 0;
    };
    [[nodiscard]] const Last* last(std::string_view path, std::string_view key) const;
    [[nodiscard]] Clash clash(std::string_view participant, std::string_view path,
                              const omui::lang::ts::SourcePlace& place, std::size_t line,
                              std::string_view from, std::string_view to) const;

    std::map<std::string, std::string, std::less<>> kept_;            // by hash
    std::deque<std::string> order_;                                   // their hashes, oldest first
    std::map<std::pair<std::string, std::string>, std::string> had_;  // {participant, path} → hash
    std::map<std::string, std::vector<By>, std::less<>> by_;  // path → who changed it, newest last
    std::map<std::pair<std::string, std::string>, Last> places_;  // {path, key} → its last change
};

}  // namespace mstudio::designer
