# meng

meng is an agent-native engine system in which people and agents develop and play as equals. Its core is one semantic tree read through many renderings: pixels, accessibility, agents and tests are views of the same tree. Its UI framework, omui, stands on its own and is the UI of meng. Every engine states, observes and controls itself through contracts an agent can discover, and every repository follows the rules in [AGENTS.md](https://github.com/meng-engine/.github/blob/main/AGENTS.md).

<img src="architecture.svg" alt="meng's architecture: six layers, each repository a card in its layer; the standards openmui and openas beside them; one semantic tree under it all, rendered as pixels, motion, accessibility, agents and tests" width="100%">

<img src="progress.svg" alt="Each repository's packages by label and its closure checklist" width="100%">

The two boards are one application, designed live in [Meng Studio](https://github.com/meng-engine/mstudio) through its designer's operations; their figures are read from the repositories and drawn again as the repositories change ([design/](https://github.com/meng-engine/.github/tree/main/design)).

| Repository | What it is |
|---|---|
| [mlibs](https://github.com/meng-engine/mlibs) | Domain-free libraries, pure abstract interfaces and the general toolchain under every engine of the system. |
| [mpal](https://github.com/meng-engine/mpal) | The services an operating system gives an application, as one contract on every platform. |
| [mrender](https://github.com/meng-engine/mrender) | A general-purpose renderer whose CPU and GPU paths share one source, the Web among its targets, its pixels reviewable by agents. |
| [hanim](https://github.com/Sunrisepeak/hanim) | A composable, agent-native animation engine: one set of capabilities for UI animation, video and game animation. |
| [omui](https://github.com/meng-engine/omui) | A UI framework in which one semantic tree drives pixels, strong motion, accessibility, agents and tests. |
| [gongfu](https://github.com/meng-engine/gongfu) | A deterministic, rollback-ready fighting-game framework whose characters are data. |
| [oweb](https://github.com/meng-engine/oweb) | A site framework on omui: one semantic tree published as a site that people, search engines and agents each read in their own way. |
| [meng](https://github.com/meng-engine/meng) | An agent-native game engine system in which people and agents develop and play as equals. |
| [mstudio](https://github.com/meng-engine/mstudio) | Live Design's product: the application is its own designer, people and several agents work on one design, and its course replays as a work. |
| [showcase](https://github.com/meng-engine/showcase) | Works built on the whole system, each a real tool with a signature shot that replays exactly, and the system's benchmarks. |
| [site](https://github.com/meng-engine/site) | The system's site: one page designed live by an agent, and the documents behind it. |

The repositories are listed in layer order; a repository depends only on those above it in the table. The rules that hold in all of them are in [AGENTS.md](https://github.com/meng-engine/.github/blob/main/AGENTS.md).
