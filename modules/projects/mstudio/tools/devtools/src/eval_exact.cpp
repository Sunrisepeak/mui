// eval exact (the closing design's EV9): how right a tool's pictures are, where the right picture is known. A scene is a
// shape whose place at every moment is a formula; a tool draws it — its sources in tools/eval/film/exact/<tool> — and
// gives a PNG a frame. Each frame is held to the shape's exact coverage of each pixel: what is wrong at its edges, how
// far its middle is from where it was to be, how much of it there is, its colour, and whether a frame repeats the last.
//
// Scenes, 640 × 360 on white, two seconds: `disc`, radius 40, #3366ff, its middle from (120, 180) to (520, 180) at one
// speed; `needle`, a bar 240 × 2, #111111, about (320, 180), a quarter turn clockwise at one speed.
module mstudio.devtools.eval;

import std;
import mcpplibs.os;
import nlohmann.json;
import mlibs.image;

namespace mstudio::devtools::eval {

namespace {

namespace fs = std::filesystem;
namespace os = mcpplibs::os;
using nlohmann::ordered_json;

constexpr int width = 640, height = 360;
constexpr double seconds = 2;
constexpr int fine = 32;  // coverage: so many places each way in a pixel

struct Place {
    double x = 0, y = 0;
};

struct Shape {
    std::string_view name;
    std::array<double, 3> colour;
    Place (*middle)(double time);
    bool (*holds)(double x, double y, double time);
    double (*near)(double x, double y, double time);  // at least how far a point is from its edge, in pixels
};

double disc_edge(double x, double y, double time) { return std::hypot(x - (120 + 200 * time), y - 180) - 40; }
// The bar's own axes at a moment: along it, and across.
Place along_needle(double x, double y, double time) {
    const double turn = time / seconds * std::numbers::pi / 2, dx = x - 320, dy = y - 180;
    return {dx * std::cos(turn) + dy * std::sin(turn), dy * std::cos(turn) - dx * std::sin(turn)};
}
double needle_edge(double x, double y, double time) {
    const Place own = along_needle(x, y, time);
    return std::max(std::abs(own.x) - 120, std::abs(own.y) - 1);
}

constexpr std::array shapes{
    Shape{"disc", {0x33, 0x66, 0xff}, [](double time) { return Place{120 + 200 * time, 180}; }, [](double x, double y, double time) { return disc_edge(x, y, time) <= 0; }, disc_edge},
    Shape{"needle", {0x11, 0x11, 0x11}, [](double) { return Place{320, 180}; }, [](double x, double y, double time) { return needle_edge(x, y, time) <= 0; }, needle_edge},
};

// How much of a pixel the shape covers.
double covered(const Shape& shape, int column, int row, double time) {
    const double away = shape.near(column + 0.5, row + 0.5, time);
    if (away > 0.75) return 0;
    if (shape.name == "disc" && away < -0.75) return 1;
    int inside = 0;
    for (int down = 0; down < fine; ++down)
        for (int over = 0; over < fine; ++over) inside += shape.holds(column + (over + 0.5) / fine, row + (down + 0.5) / fine, time);
    return static_cast<double>(inside) / (fine * fine);
}

struct Frame {
    double edge = 0, worst = 0;  // coverage, of 255: the mean square's root over the pixels its edge crosses, and the largest
    double off = 0;              // its middle from where it was to be, in pixels
    double amount = 0;           // its coverage, of what it was to be
    double colour = 0;           // the largest a whole pixel's channel is off
};

Frame held(const mlibs::image::Image& picture, const Shape& shape, double time) {
    Frame out;
    double sum = 0, right_sum = 0, at_x = 0, at_y = 0, square = 0, length = 0;
    std::size_t crossed = 0;
    for (const double channel : shape.colour) length += (255 - channel) * (255 - channel);
    for (int row = 0; row < height; ++row) {
        const auto pixels = picture.row(row);
        for (int column = 0; column < width; ++column) {
            const auto* pixel = pixels.data() + static_cast<std::size_t>(column) * 4;
            double there = 0;  // how far the pixel is on the way from white to the shape's colour
            for (std::size_t channel = 0; channel < 3; ++channel) there += (255 - pixel[channel]) * (255 - shape.colour[channel]) / length;
            const double right = covered(shape, column, row, time);
            sum += there, right_sum += right, at_x += there * (column + 0.5), at_y += there * (row + 0.5);
            if (right > 0 && right < 1) square += (there - right) * (there - right), ++crossed, out.worst = std::max(out.worst, 255 * std::abs(there - right));
            if (right == 1)
                for (std::size_t channel = 0; channel < 3; ++channel) out.colour = std::max(out.colour, std::abs(pixel[channel] - shape.colour[channel]));
        }
    }
    const Place middle = shape.middle(time);
    out.edge = 255 * std::sqrt(square / static_cast<double>(std::max<std::size_t>(crossed, 1)));
    out.off = sum > 0 ? std::hypot(at_x / sum - middle.x, at_y / sum - middle.y) : std::hypot(width, height);
    out.amount = sum / right_sum;
    return out;
}

double rounded(double value, double to) { return std::round(value * to) / to; }

}  // namespace

int exact(const fs::path& root, const Exact& asked) {
    const auto shape = std::ranges::find(shapes, std::string_view(asked.scene), &Shape::name);
    if (shape == shapes.end()) {
        std::cerr << std::format("mstudio-devtools eval exact: no scene `{}`: disc or needle\n", asked.scene);
        return 2;
    }
    std::vector<fs::path> files;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(asked.frames, error))
        if (const std::string name = os::fs::utf8(entry.path().filename()); name.ends_with(".png") && !name.ends_with(".strip.png")) files.push_back(entry.path());
    std::ranges::sort(files);
    const auto count = static_cast<std::size_t>(seconds * asked.rate);
    if (files.size() < count) {
        std::cerr << std::format("mstudio-devtools eval exact: {} holds {} PNG files; the scene is {} frames at {} a second, in the order of their names\n",
                                 os::fs::utf8(asked.frames), files.size(), count, asked.rate);
        return 1;
    }
    files.resize(count);
    Frame mean, most;
    int same = 0;
    std::vector<std::uint8_t> before;
    for (std::size_t frame = 0; frame < files.size(); ++frame) {
        const auto picture = mlibs::image::load(files[frame]);
        if (!picture || picture->width != width || picture->height != height) {
            std::cerr << std::format("mstudio-devtools eval exact: {}: {}\n", os::fs::utf8(files[frame]),
                                     picture ? std::format("{}×{}, asked {}×{}", picture->width, picture->height, width, height) : picture.error());
            return 1;
        }
        const Frame one = held(*picture, *shape, static_cast<double>(frame) / asked.rate);
        const double share = 1.0 / static_cast<double>(files.size());
        mean.edge += one.edge * share, mean.off += one.off * share, mean.amount += one.amount * share;
        most.worst = std::max(most.worst, one.worst), most.off = std::max(most.off, one.off), most.colour = std::max(most.colour, one.colour);
        same += frame > 0 && picture->rgba == before;
        before = picture->rgba;
    }
    ordered_json row{{"tool", asked.tool}, {"scene", asked.scene}, {"frames", files.size()}, {"edge", rounded(mean.edge, 100)}, {"edge_worst", rounded(most.worst, 10)},
                     {"off", rounded(mean.off, 10000)}, {"off_most", rounded(most.off, 10000)}, {"amount", rounded(mean.amount, 10000)}, {"colour", rounded(most.colour, 10)}, {"same", same}};
    std::cout << row.dump() << '\n';
    if (!asked.dry_run) {
        row.push_back({"date", std::format("{:%F}", std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now()))});
        std::ofstream(root / ".agents/docs/evaluation/exact.eval.xdef.jsonl", std::ios::binary | std::ios::app) << row.dump() << '\n';
    }
    return 0;
}

}  // namespace mstudio::devtools::eval
