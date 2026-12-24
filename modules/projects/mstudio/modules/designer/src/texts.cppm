// mstudio.designer:texts — the texts the design's sources came through, so that no one's work is
// written over in silence (LD6, D-473): what each participant last had of each source, who changed
// it since, and a whole text put in over one that is another by now.
module mstudio.designer:texts;

import std;

namespace mstudio::designer {

// A participant is meng.agent's participant_of an actor ("agent:ada").
class Texts {
public:
    // `text` kept for a later merge: its hash (meng::agent::source_hash).
    std::string keep(std::string_view text);
    // The text of a hash kept, none where it is not (or no longer).
    [[nodiscard]] const std::string* of(std::string_view hash) const;
    // `participant` has `text` as the source `path` now: it read it whole, or wrote it whole.
    void had(std::string_view participant, std::string_view path, std::string_view text);
    // `participant` changed `path` from `before` to `after` in `words`: one who had `before` has
    // `after`.
    void changed(std::string_view participant, std::string_view path, std::string_view before,
                 std::string_view after, std::string_view words);
    // A source read again from its file: a change no participant made here.
    void saved(std::string_view path);
    // Who changed `path` last, where it was not `participant`, and in what words; none where no
    // other has.
    struct By {
        std::string who, words;
    };
    [[nodiscard]] std::optional<By> another(std::string_view participant,
                                            std::string_view path) const;

    // A whole text `sent` for `path` over the `running` one. Made from it, it is `sent`; made from
    // another — the one `from` names, else the one `participant` last had — it is merged with what
    // changed since by whole lines (meng::agent::merge_text). Refused where both changed the same
    // lines, where `from` names no text kept, and where `participant` never had the source and
    // another has changed it: saying who, which lines, and the way out.
    struct Over {
        std::string text;     // what is put in
        bool merged = false;  // it is not what was sent
    };
    struct Refusal {
        std::string why, way;
    };
    [[nodiscard]] std::expected<Over, Refusal> over(std::string_view participant,
                                                    std::string_view path, std::string_view sent,
                                                    std::optional<std::string_view> from,
                                                    std::string_view running) const;
private:
    std::map<std::string, std::string, std::less<>> kept_;            // by hash
    std::deque<std::string> order_;                                   // their hashes, oldest first
    std::map<std::pair<std::string, std::string>, std::string> had_;  // {participant, path} → hash
    std::map<std::string, std::vector<By>, std::less<>> by_;  // path → who changed it, newest last
};

}  // namespace mstudio::designer
