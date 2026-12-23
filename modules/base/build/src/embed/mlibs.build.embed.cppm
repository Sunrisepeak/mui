// mlibs.build.embed — the build plugin for data files a program carries (D-73): each file becomes a partition
// holding its text (`xdef embed`, mlibs.xdef's emitter), so a shipped program reads no file to have them; with
// `index`, one table of them all. Content made in code (a sound, a piece of music) is carried `evaluated`, as what its
// module exports; a data module of omui's kinds by omui's build plugin (omui.build.embed), on top of these edges.
export module mlibs.build.embed;

import std;
import mcpp;
export import mlibs.build.plan;

export namespace mlibs::build {

struct embed_options {
    std::string module;     // the package's module
    std::string ns;         // the namespace of the texts (default: the module's)
    std::string dir;        // where the files are
    std::string suffix;     // which: ".locale.xdef.json"
    std::string tag;        // the partitions' and constants' suffix: <stem>_<tag>
    bool        evaluated = false;  // modules (`theme.ts`, D-421): carried as what each exports by default, a snapshot named `theme.json`
    bool        index = false;  // and <tag>_files, a table of them all (the module exports it)
    // The files left out (a feature the build does not have): no partition a file, and with `index` an empty
    // table, so the code reading it builds the same and finds nothing.
    bool        left_out = false;
    std::string out_dir = std::string(mcpp::out_dir());  // generated files go under out_dir/<subdir>
    std::string subdir = "embed";
};

// Each file `<stem><suffix>` in `dir` as a partition `<module>:<stem>_<tag>` holding its text (`-` and `.` in the stem
// become `_`), made by `xdef embed`; with `index`, `<module>:<tag>_files`, a table of them all by file name (a data
// module, `*.xdef.ts`, listed by its snapshot's name, `.xdef.json`). Edges, for a plugin to adjust before submitting.
[[nodiscard]] std::vector<edge> plan_embed(const embed_options& opt);
// The edges planned and submitted; false (and why, on stderr) when nothing could be.
bool embed(embed_options opt);

struct tree_options {
    std::string module;  // the partition that has them: "acme.templates:files"
    std::string ns;      // its namespace
    std::string dir;     // the directory, relative to the package (it may lie beside it: "../templates")
    std::string name;    // the table's
    std::vector<std::string> left_out;  // names of files and directories not carried, and endings ("*.png")
};

// A directory's files carried by path: one partition with `name`, a table of (the path below `dir` with `/`, the
// file's bytes), sorted, written by the build program itself; the program lays them out or reads them as they are.
// False (and why, on stderr) when the directory has none.
bool embed_tree(const tree_options& options);

}  // namespace mlibs::build
