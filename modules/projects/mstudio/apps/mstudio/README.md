# mstudio — Meng Studio's command line

`mstudio` is Live Design's commands over omui's (D-294). They were `omui design …`; they moved with the designer, so omui's command line carries no designer and finds Meng Studio's development player at run time.

```text
mstudio new NAME [--kind film|app|plugin] [--dir DIR]
                                         a project in the standard layout; a film's renders as it is
mstudio check [DIR]                      the layout and the rules, the modules' types, every entry read: a record a
                                         finding, a record an entry; exit 1 when one is wrong
mstudio render [ENTRY] [--dir DIR] [--out F] [--size WxH] [--seconds S] [--quality Q]
                                         an entry (`film`, `src/film.ts#teaser`) made: out/<entry>.webm
mstudio open [--dir DIR] [--document NAME] [--png FILE]
                                         the workbench's window on a project: hanim's documents in the outline and the
                                         preview (mstudio.editors), the workbench and the documents served to agents
mstudio plugin new NAME [--role view|domain|service] [--face editor|bar] [--dir DIR] [--author agent:NAME]
                                         a script plugin that passes the suite as written: manifest, catalog, code, an
                                         editor's view with explicit ids, a domain's design, its cases; with
                                         `--face bar`, a bar for the window (its manifest and its view)
mstudio plugin check [DIR]               Meng Studio's plugin suite (mstudio.plugin.cts) on it: a record a case, exit 1
                                         when one failed, 2 when there is no plugin
mstudio plugin dev [DIR] [--seconds S]   the plugin served at mstudio.plugin.<name> while it is written: a change of
                                         its files reloads it, its state kept
mstudio plugin index [--dir DIR]         the bundles in a directory as its catalogue, catalogue.plugins.xdef.json: each
                                         one's name, version, summary, role, tier, what it
                                         requires, its effects, publisher and SHA-256
mstudio plugin list --from DIR [--q WORDS]
                                         what a catalogue has; with WORDS, what has each of them
mstudio work list [--dir DIR]            the sessions on record in a project (.mstudio/work): when, how long, whose
mstudio work cut WORK [--out F] [--rules F] [--size WxH]
                                         the first cut of a record (or of a list, `<name>.requests.xdef.ts`): a
                                         timeline@1 to go on from — what is seen, how fast, the camera, the words
mstudio work still WORK --at T [--out F] a moment of its film, to the pixel
mstudio work film WORK [--out F] [--shown full|pointer|marks|off] [--acts F] [--pace P] [--size WxH]
                  [--scale S] [--theme light|dark] [--language TAG] [--fps N] [--sound acts|cut|none]
                                         the work played again on a copy of the project and made a film (WebP, or a
                                         WebM with sound): the pointer has come as each thing is done
mstudio serve                            these operations for a program that starts this one, a request a line: what was
                                         played of recorded work is kept between them
mstudio design sync [--dir DIR]          Live Design's history carried into git as design/<branch>, the work tree untouched
mstudio design film [--out F] [--branch B] [--fps N] [--seconds S]
                                         the history as a captioned film: the development player makes the frames,
                                         `meng video render` encodes them
mstudio agent <verb> <app> …             omui's agent command with the designer's catalog: design.* typed by it
mstudio mcp                              omui's MCP server with Live Design's verbs as design_* tools
mstudio connect claude-code|codex|cursor [--dir DIR] [--scope project|user] [--remove]
                                         the client's MCP configuration given `mstudio mcp`, beside its servers
mstudio pack [--dir DIR] [--out F] [--key SEEDFILE]
                                         a plugin, or a project's assets, as a bundle signed by its publisher
mstudio install F [--dir PROJECT] [--publisher HEX] [--replace]
                                         a bundle checked and installed: a plugin held to the suite before it is enabled
mstudio install NAME --from DIR [--dir PROJECT]
                                         a plugin by its name from a catalogue: its bytes and its publisher as listed
mstudio open --share HOST:PORT [--as person:NAME] [--address A] [--tls PEM|self-signed]
                                         the window is the project's authority: participants join over Noise, a page
                                         served over https too where it listens under TLS
mstudio open --join INVITATION [--code C] [--key SEEDFILE] [--dir COPY]
                                         a window that follows another's project: seen here at once, decided there
mstudio join INVITATION [--code C] [--key SEEDFILE] [--head FILE] [--request R]
                                         a participant without a window: requests a line each, the history checked
mstudio relay --to HOST:PORT [--listen HOST:PORT]
                                         carries a shared workbench's channel, ciphertext alone
```

Every command is an operation of its catalog ([`mstudio.ops.xdef.ts`](mstudio.ops.xdef.ts)), the subject `mstudio` behind the tool kernel: `mstudio describe`, `mstudio find WORDS`, `mstudio <command> --help`. `open` and `mcp` hold the terminal: a person's command line runs them. `mstudio agent` and `mstudio mcp` are omui's own command and server (`omui::cli::agent`, `omui::cli::serve_mcp`) given the designer's catalog (`omui::cli::Verbs`): omui types and lists the verbs a tool above it carries, and knows none itself. `mstudio connect` writes the server where each client reads its servers — Claude Code a project's `.mcp.json` (its person approves a project's server once), Cursor a project's `.cursor/mcp.json` or the user's `~/.cursor/mcp.json`, Codex its own `$CODEX_HOME/config.toml` (`~/.codex` by default; a project's `.codex/config.toml` is read only in a project Codex trusts) — beside the servers it has; the command is the bare `mstudio` when PATH finds this program, else its absolute path; the answer's `undo` takes it out. `mstudio pack` writes a bundle (mlibs.delivery's `bundle@1`: the manifest signed by the publisher's Ed25519 key, then the files): a plugin's directory, named and versioned by its manifest, or a project's assets, each description with the block it names; the key is a file holding its seed or the keyring's (`mstudio`/`publisher`, made there on first use). `mstudio install` checks the signature and every file (and, given `--publisher`, who signed it); a plugin is unpacked beside those installed, held to Meng Studio's suite there and only when it passes placed in `.mstudio/plugins/<name>` and recorded enabled in `.mstudio/installed.json`; `mstudio open` enables what that record lists only where this user agreed to run it (kept in their configuration directory by name and code hash; installing as a person is the agreement, else enabling it in the window is); assets go into the project's store by their hashes, a description that differs from one there refused unless `--replace`.

## Recorded work in a film

A film's cut takes a stretch of recorded work beside its animations and views, and `mstudio check` and `render` read and draw it (meng.video's source `work`; its types, [`typescript/work.d.ts`](typescript/work.d.ts), written beside a project with the others):

```ts
cut: [title, { work: "making/bench.timeline.xdef.json", start: 12, seconds: 6, with: { theme: "dark", pace: 1.5 } }]
```

The work is a record, a list or a cut, drawn by the same `Film` as `mstudio work film`, onwards, on a copy of its project: the frames are that film's own, byte for byte. `with` says how it is shown (`size`, `scale`, `theme`, `language`, `shown`, `pace`); a member or a value it does not know is refused at its place, before anything is played. The window is a cut's own, else 1152 wide in the film's shape, drawn at the film's pixels.

## What a film of work is heard with

A WebM carries what its cut states (`--sound cut`, the default): the recordings and scores of its audio tracks and its `sound:` clips, a clip at its place, level and fades. `--sound acts` adds what the participants do: each act whose motion names a sound (omui's table of acts, `ActMotion::sound`) is heard at its moment in the film from a small bank ([`src/sounds/acts.ts`](src/sounds/acts.ts): short, quiet, dry, one key), softer where the camera is far and a little to the side it is done at; the same sound within 80 ms is one, and what the cut skips makes none. `--sound none` gives no sound track. The whole is no louder than −16 LUFS with its true peak under −1.5 dBTP, and the report says both, and each act's sound at its sample. A WebP carries no sound.

It offers itself to meng (`[package.metadata.meng.contributes] toolkit = { name = "studio", program = "mstudio" }`): `meng studio …` runs it.

Tests: `mcpp test -p mstudio.cli` (plugin new, check and dev; design sync into git, the designer's verbs typed, the MCP server's design_* tools and their hints; the three clients' configurations connected and taken out; a plugin and a project's assets packed, installed, and refused when altered, signed by another, or failing the suite).
