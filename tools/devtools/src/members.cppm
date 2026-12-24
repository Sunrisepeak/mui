// mlibs.devtools.members — the workspace's members as their manifests say:
// which member a file belongs to, and which members depend on one (by `path`).
// For checks that take what a change touches and its direct consumers.
export module mlibs.devtools.members;

import std;

export namespace mlibs::devtools::members {

struct Member {
    std::string path;               // "modules/projects/mrender/modules/mesh", as the workspace lists it
    std::vector<std::string> uses;  // members it depends on by `path` (dependencies of every kind)
};

// A path of "/" parts without its "." and ".." ("a/b/../c" is "a/c"; a climb above the start keeps
// its "..").
std::string normal(std::string_view path);

// The paths in the root manifest's `[workspace] members`.
std::vector<std::string> listed(std::string_view root_manifest);

// The workspace's members under `root`, as its root manifest lists them, a `dir/*` entry expanded to each directory
// under `dir` with a manifest (in path order).
std::vector<std::string> expanded(const std::filesystem::path& root);

// The root manifest's [workspace.dependencies] that name a path (D-311): each key and its path from the root.
std::map<std::string, std::string> inherited(std::string_view root_manifest);

// The members a manifest depends on by `path`, resolved against its own
// directory, or by `x.workspace = true`, resolved through the root's table;
// kept when they are members.
std::vector<std::string> uses_of(std::string_view member, std::string_view manifest, std::span<const std::string> all,
                                 const std::map<std::string, std::string>& inherited = {});

// The member a file (a path from the workspace's root) belongs to: the
// longest member path it lies under, or empty.
std::string owner_of(std::string_view file, std::span<const Member> all);

// The members given and the members that use any of them directly, in the
// workspace's order.
std::vector<std::string> with_consumers(std::span<const std::string> chosen, std::span<const Member> all);

// The members split into `count` blocks in the workspace's order, their sizes differing by at most one (RC0.10:
// a workspace's tests run as several `mcpp test`s, a failure's report and a build's disk held to a block); none empty.
std::vector<std::vector<std::string>> blocks(std::span<const std::string> members, std::size_t count);

// Why the blocks are not the members each exactly once (one missing, one twice, one not a member), or empty.
std::string cover_problem(std::span<const std::string> members, std::span<const std::vector<std::string>> blocks);

}  // namespace mlibs::devtools::members
