// mrender.film.cts — a picture made of light on a device (mrender.film@1): the same instants exposed and developed by a
// device's passes and by the reference's are the same picture, within tolerances said case by case. A backend's tests open
// their device and declare the suite against it:
//
//     options.formats = mrender::film::cts::shader_formats();
//     auto device = backend::create(options);
//     mrender::film::cts::declare(**device, {.subject = (*device)->caps().device});
export module mrender.film.cts;

import std;
import mlibs.rhi;
import mlibs.cts;

export namespace mrender::film::cts {

// The shader formats a film's shaders are compiled to: what a device for this suite is made with.
[[nodiscard]] mlibs::rhi::ShaderFormats shader_formats();
// Every case's id, in order.
[[nodiscard]] std::vector<std::string> cases();
// Every case against `device`: mtest's conformance cases `<device>/film.*`.
void declare(mlibs::rhi::Device& device, mlibs::cts::Against who = {}, std::source_location at = std::source_location::current());

}  // namespace mrender::film::cts
