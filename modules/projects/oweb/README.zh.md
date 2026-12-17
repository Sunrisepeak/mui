# oweb

A site framework on omui: one semantic tree published as a site that people, search engines and agents each read in their own way.

基于 omui 的站点框架：一棵语义树发布成站点，人、搜索引擎与 Agent 各按自己的方式读。

还没有自己的图：它构建的文档模板作为页面发布，[meng-engine/site](https://github.com/meng-engine/site) 里的系统官网也由它构建。

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 一份内容，三种读法：画布、HTML 与 Markdown 是同一棵树的三种写出，每条路由都能读回它源文件的文档 | 预览 | [site_test](tests/site/site_test.cpp)、[template_test](tests/site/template_test.cpp) |
| Agent 像人一样到达：有地址就够——`llms.txt`、页面的 Markdown、页面自己的工具、一次连接——四扇门，一个答案 | 预览 | [doors_test](tests/site/doors_test.cpp) |
| 一条路由一次请求 2.4 kB，238 ms 画出；与 Starlight 相比字节少 22 倍、早 2.0 倍；构建 27 ms，mdBook 要 41 ms（2026-11-27） <!-- claim:oweb.docs-route --> | 预览 | [site_test](tests/site/site_test.cpp) |
| 页面只在路由要求时才接手画它的程序，程序读回页面自己的 HTML：不重复发送 Markdown、状态或解析器 | 预览 | [layer_test](tests/site/layer_test.cpp)、[reader](reader/README.md) |

## 开始

```toml
[dependencies]
oweb = { git = "https://github.com/meng-engine/oweb", rev = "…" }  # 列车记下的提交；或用命令：oweb site.build --site docs --out dist
```

把一个三页、两种语言的站点构建进一个目录，每条路由都写成 HTML 与 Markdown：

<!-- code: tests/site/site_test.cpp#readme -->
```cpp
const auto out = scratch("docs");
const auto built = oweb::build(data() / "docs", out, {.languages = {"en", "zh"}, .url = "https://example.org/notes/"});
expect(built.has_value()) << (built ? "" : built.error());
if (!built) return;
expect(built->routes.size() == 3u && built->delivery.files.size() == 12u) << built->delivery.files.size();
```

## Agent 面

工具内核之后的主体 `oweb`（接口 `oweb@1`）：`site.build`（可撤销）、`site.describe`、`routes.list`、`page.read`、`docs.search`；目录 [oweb.ops.xdef.ts](oweb.ops.xdef.ts)，skill [skill.omui.md](skill.omui.md)，`oweb mcp`。读取类操作对源目录与构建好的站点回答相同；接手了程序的页面从内部回答它们（[oweb.reader](reader) 的主体 `site`）。构建好的站点本身就是一个面：`llms.txt`、每条路由的 `index.md`、路由表、搜索表与分发表，不需要引擎和脚本。

## 包

| 包 | 标注 | 是什么 |
|---|---|---|
| `oweb` | 预览 | 构建器、命令 `oweb` 与它的目录 |
| [oweb.rules](rules) | 预览 | 构建规则：作为站点的包在每次构建时写出站点 |
| [oweb.reader](reader) | 预览 | 站点页面加载的程序：读回页面自己的 HTML 并画出 |
| [oweb.shell](shell) | 预览 | 页面的外壳作为视图，构建器与程序共用的一个函数；搜索 |
| [oweb.devtools](tools) | 预览 | `oweb-devtools`：本仓库的检查 |

文档模板（`templates/docs`，`omui new N --template oweb:docs`）是样例，也是一个站点的起点。深入：[docs/guide.md](docs/guide.md)。

## 状态

预览（0.1.0）。还没有：用 TypeScript 视图写的页面与布局、代码高亮、`page` 与 `site` 预设、带程序页面的窗口滚动、裁到阅读所需的程序。

### 已知局限

- **程序的体积**（基础）：文档站的程序发送 1,611,888 B，D-247 的 Web 低线约 1.1 MB（omui 的红灯 166）；页面按路由的选择接手它，默认不接手。
- **浏览器里滚动长页面掉帧**（基础）：omui 的 Web 宿主，红灯 164。
- **按字符裁剪的字体保留字形编号**（基础）：只用两个字符的字体仍有 0.38 MB（`mlibs.text.subset`）；在裁掉之前外观保持可选。

## 在系统里的位置

第 4 层，基于 omui、与游戏层并列的框架：两者互不认识（D-275）。依赖 [omui](https://github.com/meng-engine/omui)（视图、语义树、无头宿主、基础与 Markdown 组件）与 [mlibs](https://github.com/meng-engine/mlibs)（`mlibs.markdown`、`mlibs.agent`、`mlibs.text.fonts`、`mlibs.delivery`）；不依赖 meng。使用它的是 [site](https://github.com/meng-engine/site)。列车：[mui](https://github.com/Sunrisepeak/mui)。

## 许可

Apache-2.0（`LICENSE`）。
