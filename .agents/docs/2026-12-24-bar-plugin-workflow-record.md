# 用 Meng Studio 做一条状态栏插件：过程与问题

2026-12-24，进行中。上级：[窗口设计 §8.13](2026-12-23-workbench-window-design.md)（TB7）。

目的有两个：得到状态栏的 TypeScript 一套（D-489）；把 Meng Studio 做界面的流程从头走一遍，记下每一处不顺。问题先记录，走不下去的才当场修，做完一起分析。

## 1. 步骤

| 步 | 做什么 | 用什么 | 结果 |
|---|---|---|---|
| 1 | 建立插件 | `mstudio plugin new designed.bar --face bar` | |
| 2 | 打开工程，换上它的状态栏 | `mstudio open`，设置 `window.bar` | |
| 3 | 几位 Agent 在开着的窗口里设计 | `view.*`、`intend`、`steps` | |
| 4 | 检查 | `mstudio plugin check` | |
| 5 | 随程序带上 | `modules/plugins/bar` | |
| 6 | 打包，装进另一个工程 | `mstudio pack`、`mstudio install` | |

## 2. 问题

| 编号 | 哪一步 | 发生了什么 | 影响 | 花的时间 | 原因或想法 |
|---|---|---|---|---|---|

## 3. 分析

做完后写。
