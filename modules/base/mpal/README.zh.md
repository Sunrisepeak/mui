# mpal

The services an operating system gives an application, as one contract on every platform.

操作系统给应用的服务，在每个平台上是同一份契约。

## 标志性特性
| 特性 | 标注 | 证据 |
|---|---|---|
| 每项服务一份契约，按用途命名；平台不提供时回答 `unsupported` | 预览 | [services_test](tests/services_test.cpp) |
| 通知与人的回答可以读回：Linux（D-Bus）、Windows（toast）、macOS（UserNotifications） | 预览 | [services_test](tests/services_test.cpp) |
| 每个系统一次构建，后端由 `mcpplibs.os` 的平台问题选定；openkal 镜像跑同一套测试 | 预览 | [docs/design.zh.md](docs/design.zh.md) |

## 开始

依赖 `mcpplibs.mpal = { git = "https://github.com/meng-engine/mpal", rev = "…" }`，`import mcpplibs.mpal;`，显示一条通知：
<!-- code: tests/services_test.cpp#readme -->
```cpp
auto notes = mcpplibs::mpal::Notifier::open();
if (!notes) return std::format("open {}: {}", code_name(notes.error().code), notes.error().text);
auto shown = notes->show({.application = "mpal probe", .title = "mpal", .body = "a probe of the system's notifications", .actions = {{"open", "Open"}}});
if (!shown) return std::format("show {}: {}", code_name(shown.error().code), shown.error().text);
auto answer = notes->next(std::chrono::milliseconds(200));
if (!answer) return std::format("next {}: {}", code_name(answer.error().code), answer.error().text);
(void)notes->close(*shown);
return std::format("shown {}", *shown);
```

## 布局
| 目录 | 内容 |
|---|---|
| [src/](src) | 包 `mcpplibs.mpal`：`notify`、`pick`、`preferences`、D-Bus 线格式、Windows 与 macOS 的后端 |
| [tests/](tests)、[tools/](tools) | 对着自带总线与门户的测试套件；本仓库的检查 `mpal-devtools` |
| [docs/](docs/README.md) | 设计、各项服务、状态 |

## Agent 面

没有自己的：它是库。人的回答作为服务自己的事件回来（`Notifier::next`、`PreferenceWatch::next`）；Agent 经使用本库的程序看到。

## 状态
预览。通知在 Linux、Windows 与 macOS 上可用；文件选择与偏好在 Linux 上可用。各服务的平台见 [docs/status.md](docs/status.md)。

### 已知局限

- **只有名字的服务**（基础）：`transfer`、`launch`、`shell`、`secrets` 与 `power` 没有契约，也没有后端。
- **平台少于服务**（基础）：文件选择与偏好在 Linux 之外回答 `unsupported`；iOS、Android 与 Web 没有后端。

## 在系统里的位置

第 0 层，在 `mcpplibs.os` 之上（openkal → os → mpal）。使用它的是 [omui](https://github.com/meng-engine/omui) 的桌面宿主。Apache-2.0（`LICENSE`）。
