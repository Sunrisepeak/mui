// omui.film: the one caption of the films drawn by a cut.
module omui.film;

import std;
import omui.core;
import omui.view;

namespace omui {

Element film_caption(Size window, std::string words, double level) {
    std::vector<Element> line;
    if (!words.empty())
        line.push_back(box({.id = "caption",
                            .padding = Edges(8.0f, 14.0f),
                            .background = Fill(std::string("#0f172ae8")),
                            .radius = 10,
                            .opacity = static_cast<float>(std::clamp(level, 0.0, 1.0)),
                            .label = words},
                           {text({.text = words, .style = "label", .color = Fill(std::string("#f8fafc")), .align = "center", .wrap = true, .max_lines = 2,
                                  .max_width = std::max(0.0f, window.width - 56.0f)})}));
    return column({.width = window.width, .height = window.height, .padding = 14, .justify = "end", .align = "center"}, std::move(line));
}

}  // namespace omui
