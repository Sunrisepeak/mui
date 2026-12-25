# oweb：设计

[English](design.md)

## 问题

一个站点有三类读者：人、搜索引擎和 Agent。框架常常为第一类写一个脚本应用，为第二类补元数据，为第三类另写一份文本，三者逐渐走样。只读页面的访问者还要为画页面的程序付费。

## 模型

```text
pages/*.md, oweb.config.ts ──▶ 路由 ──▶ 一棵语义树 ──▶ index.html   （人、搜索引擎）
                                          │          ├──▶ index.md     （只抓取的 Agent）
                                          │          └──▶ 站点表       （路由、搜索、llms.txt、分发清单）
                                          └──▶ 画布，仅当路由要求：程序读回页面
                                               自己的 HTML，画出同一棵树
```

## 核心契约

| 契约 | 守住什么 | 在哪里 |
|---|---|---|
| 写出 | 页面的 HTML 读回、Markdown 再解析，都是给它的文档 | omui 的语义写出；`template_test` 对每条路由检查 |
| 表 | `site.routes`、`site.search`（`search@1`）、`site.delivery`（`delivery@1`）、`llms.txt` | `oweb`、`mlibs.delivery` |
| 同一个视图 | 构建器与程序用同一个函数做出页面视图，所以节点在两处是同一个编号 | [oweb.shell](../modules/shell) |
| 页面的程序 | 在构建好的页面上启动，一一接手写出的元素 | [oweb.reader](../modules/reader) |
| Agent 的门 | 命令、页面的工具、连接到页面的 Agent、抓取到的文件，回答一致 | `tests/site/doors_test.cpp` |

## 决定

**一棵树，写两次。** 树里没有的不写，两种写法都不丢树里有的。未采用：每种输出一套模板引擎，或给 Agent 另备一份 Markdown。

**页面不需要脚本就能读。** 程序是路由的选择（`eager`、`idle`、`interaction` 或不要）。未采用：读页面前必须加载的应用外壳。

**程序读页面自己的 HTML。** 不发状态、解析器或文本的第二份。未采用：页面旁的序列化状态。

**Agent 只需要地址。** `llms.txt`、页面的 `index.md`、各表和页面自己的工具是同样的答案。未采用：另一套带自己内容的 Agent 接口。

**访问者下载的东西要计数并守住。** 超出预算的路由使构建失败并指名。未采用：没人看的报告。

## 边界

程序比系统对该平台的 Web 低线重；带程序的长页面在浏览器里滚动掉帧；按页面字符裁剪的字体保留字形编号，所以外观是可选的（[status](status.md)）。
