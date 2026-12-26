# oweb

A site framework on omui: one semantic tree published as a site that people, search engines and agents each read in their own way.

基于 omui 的站点框架：一棵语义树发布成站点，人、搜索引擎与 Agent 各按自己的方式读。

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 一份内容，三种读法：画布、HTML 与 Markdown 是同一棵树的写出，每条路由都能读回源文档 | 预览 | [site_test](tests/site/site_test.cpp)、[template_test](tests/site/template_test.cpp) |
| Agent 像人一样到达：有地址就够；四扇门，一个答案 | 预览 | [doors_test](tests/site/doors_test.cpp) |
| 一条路由一次请求 2.4 kB，238 ms 画出；与 Starlight 相比字节少 22 倍、早 2.0 倍；构建 27 ms，mdBook 要 41 ms（2026-11-27） <!-- claim:oweb.docs-route --> | 预览 | [site_test](tests/site/site_test.cpp) |
| 页面只在路由要求时才接手画它的程序，程序读回页面自己的 HTML | 预览 | [layer_test](tests/site/layer_test.cpp)、[reader](modules/reader/README.md) |

## 开始

依赖 `oweb = { git = "https://github.com/meng-engine/oweb", rev = "…" }`，或用命令：`oweb site.build --site docs --out dist` 把 `docs/pages/` 的每条路由写成 HTML 与 Markdown。

## 布局

| 目录 | 内容 |
|---|---|
| [src](src) | 构建器、命令 `oweb` 与它的目录 |
| [modules](modules/README.md) | `rules`（构建规则）、`reader`（页面的程序）、`shell`（页面视图与搜索） |
| [docs](docs/README.md)、[tools](tools/README.md)、[templates](templates) | [设计](docs/design.zh.md)（[English](docs/design.md)）、[指南](docs/guide.md)；`oweb-devtools`；文档模板 |

## Agent 面

主体 `site`（`oweb@1`）：`site.build`、`describe`、`routes`、`page`、`search`（[目录](oweb.ops.xdef.ts)，`oweb mcp`）。构建好的站点本身就是一个面：`llms.txt`、各路由的 `index.md`、路由表与搜索表；接手了程序的页面从内部回答。

## 状态

预览（0.1.0）。系统的[官网](https://github.com/meng-engine/site)由它构建（[status](docs/status.md)）。

### 已知局限

- **程序的体积**（基础）：文档站的程序发送 1,412,187 B，守在 1,450,000 内；约 1.1 MB 的 Web 低线未达到。页面按路由的选择接手它，默认不接手。
- **浏览器里滚动长页面掉帧**（基础）：omui 的 Web 宿主。
- **按字符裁剪的字体保留字形编号**（基础）：只用两个字符的字体仍有 0.38 MB；裁掉之前外观保持可选。

## 在系统里的位置

第 4 层，基于 omui、与游戏层并列的框架：两者互不认识。依赖 [omui](https://github.com/meng-engine/omui) 与 [mlibs](https://github.com/meng-engine/mlibs)；不依赖 meng。Apache-2.0。
