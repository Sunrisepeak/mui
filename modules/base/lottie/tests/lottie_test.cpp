// mlibs.lottie: the specification's model read, written and read back the same; members the model
// does not know kept; problems at their pointers.
import std;
import mlibs.lottie;
import mcpplibs.mtest;
import mlibs.testing;

using namespace mcpplibs::mtest;
namespace lottie = mlibs::lottie;

namespace {

// A small animation using every object of the specification: a precomposition, an image, a solid,
// a null parent, a shape layer with each shape, a mask and a matte, a split position, a slot.
constexpr std::string_view every_object = R"json({
  "ver": 10000, "nm": "every object", "fr": 30, "ip": 0, "op": 60, "w": 200, "h": 100,
  "assets": [
    { "id": "inner", "nm": "inner", "layers": [
      { "ty": 3, "ind": 1, "ip": 0, "op": 60, "ks": {} } ] },
    { "id": "picture", "w": 16, "h": 16, "u": "", "p": "data:image/png;base64,AAAA", "e": 1 }
  ],
  "markers": [ { "cm": "start", "tm": 0, "dr": 10 } ],
  "slots": { "tint": { "p": { "a": 0, "k": [1, 0, 0, 1] } } },
  "layers": [
    { "ty": 3, "nm": "parent", "ind": 1, "ip": 0, "op": 60,
      "ks": { "p": { "s": true, "x": { "a": 0, "k": 10 }, "y": { "a": 1, "k": [
        { "t": 0, "s": [0], "o": { "x": [0.4], "y": [0] }, "i": { "x": [0.6], "y": [1] } },
        { "t": 30, "s": [50] } ] } } } },
    { "ty": 4, "nm": "shapes", "ind": 2, "parent": 1, "ip": 0, "op": 60, "ao": 0, "tt": 1, "tp": 3,
      "ks": { "a": { "a": 0, "k": [0, 0] }, "p": { "a": 1, "k": [
          { "t": 0, "s": [0, 0], "to": [10, 0], "ti": [-10, 0], "o": { "x": 0.3, "y": 0 }, "i": { "x": 0.7, "y": 1 } },
          { "t": 60, "s": [100, 50], "h": 1 } ] },
        "s": { "a": 0, "k": [100, 100] }, "r": { "a": 0, "k": 45 }, "o": { "a": 0, "k": 100 },
        "sk": { "a": 0, "k": 0 }, "sa": { "a": 0, "k": 0 } },
      "masksProperties": [ { "nm": "cut", "mode": "a", "o": { "a": 0, "k": 100 },
        "pt": { "a": 0, "k": { "c": true, "v": [[0, 0], [10, 0], [10, 10]], "i": [[0, 0], [0, 0], [0, 0]], "o": [[0, 0], [0, 0], [0, 0]] } } } ],
      "shapes": [
        { "ty": "gr", "nm": "group", "np": 3, "it": [
          { "ty": "rc", "d": 1, "p": { "a": 0, "k": [0, 0] }, "s": { "a": 0, "k": [20, 10] }, "r": { "a": 0, "k": 2 } },
          { "ty": "el", "p": { "a": 0, "k": [5, 5] }, "s": { "a": 0, "k": [8, 8] } },
          { "ty": "sr", "sy": 1, "p": { "a": 0, "k": [0, 0] }, "or": { "a": 0, "k": 10 }, "os": { "a": 0, "k": 0 },
            "ir": { "a": 0, "k": 5 }, "is": { "a": 0, "k": 0 }, "r": { "a": 0, "k": 0 }, "pt": { "a": 0, "k": 5 } },
          { "ty": "sh", "ks": { "a": 1, "k": [
            { "t": 0, "s": [{ "c": false, "v": [[0, 0], [1, 1]], "i": [[0, 0], [0, 0]], "o": [[0, 0], [0, 0]] }] },
            { "t": 10, "s": [{ "c": false, "v": [[0, 0], [2, 2]], "i": [[0, 0], [0, 0]], "o": [[0, 0], [0, 0]] }] } ] } },
          { "ty": "fl", "o": { "a": 0, "k": 100 }, "c": { "sid": "tint" }, "r": 1 },
          { "ty": "st", "o": { "a": 0, "k": 100 }, "c": { "a": 0, "k": [0, 0, 1] }, "w": { "a": 0, "k": 2 },
            "lc": 2, "lj": 1, "ml": 4, "d": [ { "n": "d", "v": { "a": 0, "k": 3 } }, { "n": "g", "v": { "a": 0, "k": 1 } } ] },
          { "ty": "gf", "o": { "a": 0, "k": 100 }, "r": 2, "s": { "a": 0, "k": [0, 0] }, "e": { "a": 0, "k": [10, 0] }, "t": 1,
            "g": { "p": 2, "k": { "a": 0, "k": [0, 1, 0, 0, 1, 0, 0, 1] } } },
          { "ty": "gs", "o": { "a": 0, "k": 100 }, "s": { "a": 0, "k": [0, 0] }, "e": { "a": 0, "k": [10, 0] }, "t": 2,
            "h": { "a": 0, "k": 0 }, "a": { "a": 0, "k": 0 }, "w": { "a": 0, "k": 1 },
            "g": { "p": 2, "k": { "a": 0, "k": [0, 1, 1, 1, 1, 0, 0, 0] } } },
          { "ty": "tm", "s": { "a": 0, "k": 0 }, "e": { "a": 0, "k": 50 }, "o": { "a": 0, "k": 0 }, "m": 1 },
          { "ty": "tr", "a": { "a": 0, "k": [0, 0] }, "p": { "a": 0, "k": [0, 0] }, "s": { "a": 0, "k": [100, 100] },
            "r": { "a": 0, "k": 0 }, "o": { "a": 0, "k": 100 } }
        ] }
      ] },
    { "ty": 1, "nm": "matte", "ind": 3, "ip": 0, "op": 60, "ks": {}, "sw": 200, "sh": 100, "sc": "#ff8000" },
    { "ty": 2, "ind": 4, "ip": 0, "op": 60, "ks": {}, "refId": "picture" },
    { "ty": 0, "ind": 5, "ip": 0, "op": 60, "ks": {}, "refId": "inner", "w": 200, "h": 100, "st": 0, "sr": 1,
      "tm": { "a": 1, "k": [ { "t": 0, "s": [0] }, { "t": 60, "s": [2] } ] } }
  ]
})json";

}  // namespace

UTest model_read{"the specification's objects are read into the model", [] {
                     const auto animation = lottie::read(every_object, "every.json");
                     expect(animation.has_value())
                         << (animation ? "" : animation.error().front().text());
                     if (!animation)
                         return;
                     expect(animation->version == 10000 && animation->frame_rate == 30 &&
                            animation->width == 200)
                         << "the composition";
                     expect(animation->assets.size() == 2 && animation->precomposition("inner") &&
                            !animation->precomposition("picture"))
                         << "the assets";
                     expect(animation->slots.size() == 1 && animation->slots[0].id == "tint")
                         << "the slot";
                     expect(animation->layers.size() == 5) << "five layers";
                     const auto& parent = animation->layers[0];
                     const auto* split =
                         parent.transform && parent.transform->position
                             ? std::get_if<lottie::SplitPosition>(&*parent.transform->position)
                             : nullptr;
                     expect(split && split->y.animated && split->y.keyframes.size() == 2 &&
                            split->y.keyframes[0].value == 0.0)
                         << "a split position";
                     expect(split && split->y.keyframes[0].out &&
                            split->y.keyframes[0].out->x == std::vector<double>{0.4})
                         << "with its easing";
                     const auto& shapes_layer = animation->layers[1];
                     expect(shapes_layer.matte_mode == lottie::MatteMode::alpha &&
                            shapes_layer.matte_parent == 3 && shapes_layer.parent == 1)
                         << "the matte and the parent";
                     expect(shapes_layer.masks.size() == 1 &&
                            shapes_layer.masks[0].mode == lottie::MaskMode::add &&
                            shapes_layer.masks[0].shape.value->vertices.size() == 3)
                         << "the mask";
                     const auto* position =
                         std::get_if<lottie::PositionProperty>(&*shapes_layer.transform->position);
                     expect(position && position->keyframes.size() == 2 &&
                            position->keyframes[0].tangent_out == lottie::Vector{10, 0} &&
                            position->keyframes[1].hold)
                         << "a position's spatial tangents and a hold";
                     const auto* layer = std::get_if<lottie::ShapeLayer>(&shapes_layer.kind);
                     expect(layer && layer->shapes.size() == 1) << "one group";
                     if (!layer || layer->shapes.empty())
                         return;
                     const auto* group = std::get_if<lottie::Group>(&layer->shapes[0].kind);
                     expect(group && group->items.size() == 10) << "of every shape";
                     if (!group || group->items.size() != 10)
                         return;
                     const auto& items = group->items;
                     expect(std::holds_alternative<lottie::Rectangle>(items[0].kind) &&
                            items[0].direction == lottie::ShapeDirection::normal)
                         << "rc";
                     expect(std::holds_alternative<lottie::Ellipse>(items[1].kind)) << "el";
                     expect(std::get_if<lottie::PolyStar>(&items[2].kind) &&
                            std::get<lottie::PolyStar>(items[2].kind).star_type ==
                                lottie::StarType::star)
                         << "sr";
                     const auto* path = std::get_if<lottie::Path>(&items[3].kind);
                     expect(path && path->shape.keyframes.size() == 2 &&
                            path->shape.keyframes[1].value->vertices[1] == lottie::Point{2, 2})
                         << "sh, keyframed";
                     const auto* fill = std::get_if<lottie::Fill>(&items[4].kind);
                     expect(fill && fill->color.slot == "tint" && !fill->color.value &&
                            fill->rule == lottie::FillRule::non_zero)
                         << "fl, its colour from a slot";
                     const auto* stroke = std::get_if<lottie::Stroke>(&items[5].kind);
                     expect(stroke && stroke->style.cap == lottie::LineCap::round &&
                            stroke->style.dashes.size() == 2 && stroke->color.value->blue == 1.0 &&
                            !stroke->color.value->alpha)
                         << "st, with dashes and a colour of three components";
                     const auto* gradient = std::get_if<lottie::GradientFill>(&items[6].kind);
                     expect(gradient && gradient->gradient.gradient.count == 2 &&
                            gradient->gradient.gradient.stops.value->size() == 8)
                         << "gf";
                     expect(std::holds_alternative<lottie::GradientStroke>(items[7].kind)) << "gs";
                     const auto* trim = std::get_if<lottie::TrimPath>(&items[8].kind);
                     expect(trim && trim->end.value == 50.0 &&
                            trim->multiple == lottie::TrimMultiple::simultaneously)
                         << "tm";
                     expect(std::holds_alternative<lottie::ShapeTransform>(items[9].kind)) << "tr";
                     expect(std::holds_alternative<lottie::SolidLayer>(animation->layers[2].kind) &&
                            std::get<lottie::SolidLayer>(animation->layers[2].kind).color ==
                                "#ff8000")
                         << "a solid layer";
                     const auto* precomposition =
                         std::get_if<lottie::PrecompositionLayer>(&animation->layers[4].kind);
                     expect(precomposition && precomposition->reference == "inner" &&
                            precomposition->time_remap &&
                            precomposition->time_remap->keyframes.size() == 2)
                         << "a precomposition layer and its time remap";
                     expect(items[5].at == "/layers/1/shapes/0/it/5" &&
                            stroke->style.dashes[1].at == "/layers/1/shapes/0/it/5/d/1")
                         << "each object knows its pointer";
                 }};

UTest round_trip{"written and read back, the model is the same", [] {
                     const auto first = lottie::read(every_object, "every.json");
                     expect(first.has_value());
                     if (!first)
                         return;
                     for (const bool pretty : {false, true}) {
                         const auto text = lottie::write(*first, {.pretty = pretty});
                         const auto again = lottie::read(text, "again.json");
                         expect(again.has_value()) << (again ? "" : again.error().front().text());
                         expect(again && *again == *first)
                             << std::format("{} text reads back as the same model",
                                            pretty ? "pretty" : "compact");
                         if (again)
                             expect(lottie::write(*again, {.pretty = pretty}) == text)
                                 << "and writes the same text again";
                     }
                     // Built in code: the same once read, but for the pointers.
                     lottie::Animation built;
                     built.frame_rate = 24;
                     built.out_point = 48;
                     lottie::Layer layer;
                     layer.type = static_cast<int>(lottie::LayerType::shape);
                     layer.out_point = 48;
                     layer.transform = lottie::Transform{};
                     lottie::Shape circle;
                     circle.type = "el";
                     lottie::Ellipse ellipse;
                     ellipse.position.value = lottie::Vector{0, 0};
                     ellipse.size.value = lottie::Vector{10.5, 1e-7};
                     circle.kind = ellipse;
                     layer.kind = lottie::ShapeLayer{{circle}};
                     built.layers.push_back(layer);
                     const auto read_back = lottie::read(lottie::write(built));
                     expect(read_back && read_back->layers.size() == 1)
                         << "an animation made in code is written";
                     if (!read_back)
                         return;
                     const auto& shapes =
                         std::get<lottie::ShapeLayer>(read_back->layers[0].kind).shapes;
                     expect(std::get<lottie::Ellipse>(shapes[0].kind).size.value ==
                            lottie::Vector{10.5, 1e-7})
                         << "its numbers exactly";
                 }};

UTest unknown_members{
    "members the model does not know are kept, and written back", [] {
        constexpr std::string_view text =
            R"json({ "fr": 60, "ip": 0, "op": 10, "w": 10, "h": 10, "v": "5.7.4", "meta": { "g": "an exporter" },
      "layers": [ { "ty": 13, "ip": 0, "op": 10, "ks": {}, "pe": { "a": 0, "k": 600 }, "st": 0 },
        { "ty": 4, "ip": 0, "op": 10, "ks": { "o": { "a": 0, "k": 50, "ix": 11 } }, "mn": "ADBE Vector Layer",
          "shapes": [ { "ty": "xx", "c": { "a": 0, "k": 3 }, "nm": "a shape of no type the model has" },
                      { "ty": "fl", "o": { "a": 0, "k": 100 }, "c": { "a": 0, "k": [1, 1, 1, 1], "x": "loopOut()" } } ] } ] })json";
        const auto animation = lottie::read(text);
        expect(animation.has_value()) << (animation ? "" : animation.error().front().text());
        if (!animation)
            return;
        expect(animation->extra.find("v") && animation->extra.find("meta") &&
               *animation->extra.find("meta") == R"json({"g":"an exporter"})json")
            << "the animation's own";
        const auto& camera = animation->layers[0];
        expect(std::holds_alternative<lottie::UnknownLayer>(camera.kind) && camera.type == 13 &&
               camera.extra.find("pe") && camera.extra.find("st"))
            << "a layer of a type the model does not know keeps what is its own";
        const auto& shape_layer = animation->layers[1];
        expect(shape_layer.extra.find("mn") && shape_layer.transform->opacity->extra.find("ix"))
            << "a layer's and a property's";
        const auto& shapes = std::get<lottie::ShapeLayer>(shape_layer.kind).shapes;
        expect(std::holds_alternative<lottie::UnknownShape>(shapes[0].kind) &&
               shapes[0].type == "xx" && shapes[0].extra.find("c"))
            << "a shape's";
        expect(std::get<lottie::Fill>(shapes[1].kind).color.expression == "loopOut()")
            << "an expression, kept and never evaluated";
        const auto again = lottie::read(lottie::write(*animation));
        expect(again && *again == *animation) << "all of it written back";
    }};

UTest
    beyond{"the features beyond the specification are read, written and named where they are", [] {
               constexpr std::string_view text =
                   R"json({ "fr": 30, "ip": 0, "op": 30, "w": 100, "h": 100, "ddd": 0,
      "fonts": { "list": [ { "fName": "Inter-Bold", "fFamily": "Inter", "fStyle": "Bold", "ascent": 72.7, "origin": 0 } ] },
      "layers": [
        { "ty": 5, "nm": "title", "ind": 1, "ip": 0, "op": 30, "ks": {}, "bm": 1,
          "t": { "d": { "k": [ { "t": 0, "s": { "t": "Hello\rworld", "f": "Inter-Bold", "s": 24, "fc": [1, 1, 1], "j": 2,
                                                "tr": 10, "lh": 28.8, "ls": 0, "sz": [200, 60], "ps": [-100, -30], "ca": 0 } },
                               { "t": 15, "s": { "t": "Bye", "f": "Inter-Bold", "s": 24 } } ] },
                 "p": {}, "m": { "g": 1, "a": { "a": 0, "k": [0, 0] } }, "a": [] },
          "ef": [ { "ty": 5, "nm": "Slider Control", "mn": "ADBE Slider Control", "en": 1,
                    "ef": [ { "ty": 0, "nm": "Slider", "v": { "a": 0, "k": 42 } },
                            { "ty": 2, "nm": "Colour", "v": { "a": 0, "k": [1, 0, 0, 1] } },
                            { "ty": 3, "nm": "Point", "v": { "a": 0, "k": [10, 20] } },
                            { "ty": 6, "nm": "Ignored", "v": 0 } ] } ] },
        { "ty": 4, "ind": 2, "ip": 0, "op": 30, "ks": {}, "td": 1,
          "masksProperties": [ { "mode": "f", "pt": { "a": 0, "k": { "c": true, "v": [], "i": [], "o": [] } } } ],
          "shapes": [
            { "ty": "rp", "c": { "a": 0, "k": 3 }, "o": { "a": 0, "k": 0 }, "m": 1,
              "tr": { "ty": "tr", "p": { "a": 0, "k": [10, 0] }, "so": { "a": 0, "k": 100 }, "eo": { "a": 0, "k": 30 } } },
            { "ty": "mm", "mm": 4 },
            { "ty": "op", "a": { "a": 0, "k": 5 }, "lj": 2, "ml": { "a": 0, "k": 4 } },
            { "ty": "pb", "a": { "a": 0, "k": 20 } },
            { "ty": "rd", "r": { "a": 0, "k": 8 } },
            { "ty": "zz", "r": { "a": 0, "k": 6 }, "s": { "a": 0, "k": 3 }, "pt": { "a": 0, "k": 2 } },
            { "ty": "tw", "a": { "a": 0, "k": 90 }, "c": { "a": 0, "k": [0, 0] } } ] } ] })json";
               const auto animation = lottie::read(text);
               expect(animation.has_value()) << (animation ? "" : animation.error().front().text());
               if (!animation)
                   return;
               expect(animation->fonts.size() == 1 && animation->fonts[0].family == "Inter" &&
                      animation->fonts[0].ascent == 72.7)
                   << "the fonts";
               const auto& title = animation->layers[0];
               const auto* text_layer = std::get_if<lottie::TextLayer>(&title.kind);
               expect(text_layer && text_layer->documents.size() == 2 &&
                      text_layer->documents[0].document.text == "Hello\rworld" &&
                      text_layer->documents[0].document.justify == 2 &&
                      text_layer->documents[0].document.box_size == lottie::Vector{200, 60} &&
                      text_layer->extra.find("m") && text_layer->extra.find("a"))
                   << "a text layer: its documents typed, its options and animators kept";
               expect(title.blend_mode == 1 && title.effects.size() == 1 &&
                      title.effects[0].values.size() == 4 && title.effects[0].values[0].scalar &&
                      title.effects[0].values[0].scalar->value == 42.0 &&
                      title.effects[0].values[1].color && title.effects[0].values[2].point &&
                      title.effects[0].values[3].extra.find("v"))
                   << "an effect's values by their type, one it does not read kept";
               const auto& shapes = std::get<lottie::ShapeLayer>(animation->layers[1].kind).shapes;
               expect(shapes.size() == 7) << "seven shapes";
               if (shapes.size() != 7)
                   return;
               const auto* repeater = std::get_if<lottie::Repeater>(&shapes[0].kind);
               expect(repeater && repeater->copies.value == 3.0 && repeater->end_opacity &&
                      repeater->end_opacity->value == 30.0 && repeater->transform.extra.find("ty"))
                   << "a repeater and each copy's transform";
               expect(std::get_if<lottie::MergePaths>(&shapes[1].kind) &&
                      std::get<lottie::MergePaths>(shapes[1].kind).mode == 4)
                   << "merge paths";
               expect(std::holds_alternative<lottie::OffsetPath>(shapes[2].kind) &&
                      std::holds_alternative<lottie::PuckerBloat>(shapes[3].kind) &&
                      std::holds_alternative<lottie::RoundedCorners>(shapes[4].kind) &&
                      std::holds_alternative<lottie::ZigZag>(shapes[5].kind) &&
                      std::holds_alternative<lottie::Twist>(shapes[6].kind))
                   << "offset, pucker and bloat, rounded corners, zig-zag, twist";
               const auto found = lottie::beyond_specification(*animation);
               const std::vector<lottie::Beyond> expected{
                   {"/fonts", "fonts"},
                   {"/layers/0", "text layer"},
                   {"/layers/0", "blend mode"},
                   {"/layers/0/ef/0", "effect"},
                   {"/layers/1", "matte target (td)"},
                   {"/layers/1/masksProperties/0", "mask mode beyond add, subtract and intersect"},
                   {"/layers/1/shapes/0", "repeater"},
                   {"/layers/1/shapes/1", "merge paths"},
                   {"/layers/1/shapes/2", "offset path"},
                   {"/layers/1/shapes/3", "pucker and bloat"},
                   {"/layers/1/shapes/4", "rounded corners"},
                   {"/layers/1/shapes/5", "zig-zag"},
                   {"/layers/1/shapes/6", "twist"},
               };
               expect(found == expected)
                   << std::format("each named where it is ({} found)", found.size());
               for (const bool pretty : {false, true}) {
                   const auto again = lottie::read(lottie::write(*animation, {.pretty = pretty}));
                   expect(again && *again == *animation) << "and written back";
               }
               const auto plain = lottie::read(
                   R"json({ "fr": 1, "ip": 0, "op": 1, "w": 1, "h": 1, "layers": [] })json");
               expect(plain && lottie::beyond_specification(*plain).empty())
                   << "an animation within the specification uses none";
           }};

UTest problems{
    "a member of the wrong shape is a problem at its pointer", [] {
        const auto case_of = [](std::string_view text) { return lottie::read(text, "bad.json"); };
        auto missing = case_of(R"json({ "fr": 60, "ip": 0, "op": 10, "w": 10, "layers": [] })json");
        expect(!missing && missing.error().front().at == "" &&
               missing.error().front().message.find("`h`") != std::string::npos)
            << "a missing height";
        auto colour = case_of(
            R"json({ "fr": 60, "ip": 0, "op": 10, "w": 10, "h": 10, "layers": [ { "ty": 4, "ip": 0, "op": 10, "ks": {},
        "shapes": [ { "ty": "fl", "o": { "a": 0, "k": 100 }, "c": { "a": 0, "k": [1, 1] } } ] } ] })json");
        expect(!colour && colour.error().front().at == "/layers/0/shapes/0/c/k" &&
               colour.error().front().line == 2)
            << (colour ? "" : colour.error().front().text());
        auto keyframe = case_of(
            R"json({ "fr": 60, "ip": 0, "op": 10, "w": 10, "h": 10, "layers": [ { "ty": 3, "ip": 0, "op": 10,
        "ks": { "r": { "a": 1, "k": [ { "s": [0] } ] } } } ] })json");
        expect(!keyframe && keyframe.error().front().at == "/layers/0/ks/r/k/0" &&
               keyframe.error().front().message.find("`t`") != std::string::npos)
            << "a keyframe without its time";
        auto malformed = case_of(R"json({ "fr": 60, )json");
        expect(!malformed && malformed.error().front().line == 1) << "malformed JSON at its place";
        auto rate =
            case_of(R"json({ "fr": 0, "ip": 0, "op": 10, "w": 10, "h": 10, "layers": [] })json");
        expect(!rate && rate.error().front().at == "/fr") << "a frame rate of 0";

        "groups one inside another without end are refused, not run out of stack"_test = [] {
        const auto times = [](std::string_view piece, int count) {
            std::string out;
            for (int n = 0; n < count; ++n) out += piece;
            return out;
        };
            const auto animation = [&](int depth) {
                return mlibs::testing::on_small_stack([&] { return lottie::read(R"json({"fr":30,"ip":0,"op":10,"w":10,"h":10,"layers":[{"ty":4,"ip":0,"op":10,"st":0,"ks":{},"shapes":[)json" + times(R"({"ty":"gr","it":[)", depth) +
                                    times("]}", depth) + "]}]}"); });
            };
            expect(!animation(5000).has_value());
            const auto deep = animation(65);
            expect(!deep && std::ranges::any_of(deep.error(), [](const auto& problem) { return problem.message.contains("64 deep"); }));
            expect(animation(60).has_value()) << "sixty groups";
        };
    }};
