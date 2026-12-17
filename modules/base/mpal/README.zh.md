# mpal

The services an operating system gives an application, as one contract on every platform.

操作系统给应用的服务，在每个平台上是同一份契约。

没有图：一个系统服务的库（通知、选择文件、偏好），不画任何东西。

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 按用途划分服务，每个一份契约；平台不提供时如实说 `unsupported`，从不假装 | 预览 | [services_test](tests/services_test.cpp) |
| 通知与人的回答可以读回：Linux（D-Bus）、Windows（toast）与 macOS（UserNotifications） | 预览 | [services_test](tests/services_test.cpp) |
| 每个系统一次构建：后端由 `mcpplibs.os` 的平台问题选定；openkal 镜像跑同一套测试 | 预览 | [services_test](tests/services_test.cpp)、[docs/guide.md](docs/guide.md) |
| 自己的 D-Bus 线格式：没有 libdbus、没有 sd-bus，任何地方都没有系统头文件 | 预览 | [services_test](tests/services_test.cpp) |

## 开始

```toml
[dependencies]
mcpplibs.mpal = { git = "https://github.com/meng-engine/mpal", rev = "…" }  # 列车记下的提交；`import mcpplibs.mpal;`
```

显示一条通知，等它的回答，再关掉——或说明为什么不能：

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

## Agent 面

没有自己的：它是库。人的回答作为服务自己的事件回来（`Notifier::next`、`PreferenceWatch::next`），Agent 经使用它的程序看到（omui 的桌面宿主跟随人的偏好并经它发通知）。

## 包

| 包 | 标注 | 是什么 |
|---|---|---|
| `mcpplibs.mpal`（根） | 预览 | `notify`、`pick`、`preferences`（Linux 已做；notify 在 Windows 与 macOS 也已做）；`transfer`、`launch`、`shell`、`secrets`、`power` 计划中 |
| [mcpplibs.mpal.devtools](tools) | 稳定 | `mpal-devtools`：本仓库的检查 |

## 状态

预览。已做：`notify`（Linux、Windows、macOS）、`pick`（Linux 的桌面门户）、`preferences`（Linux 的桌面门户）。各服务的平台：[docs/guide.md](docs/guide.md)。

### 已知局限

- **计划中的服务还没做**（基础）：`transfer`、`launch`、`shell`、`secrets` 与 `power` 有契约的位置，还没有后端。
- **移动端与 Web**（基础）：iOS、Android 与 Web 的后端在计划中；在那里回答 `unsupported`。
- **openkal 镜像与对象模型的服务**（基础）：从镜像到不了 Windows 的 toast 与 macOS 的通知中心；在那里回答 `unsupported`。

## 在系统里的位置

第 0 层，与 mlibs 并列：在 `mcpplibs.os` 之上（openkal → os → mpal），除了建在 mlibs.devtools 上的工具，不依赖系统里的任何东西。使用它的是 [omui](https://github.com/meng-engine/omui) 的桌面宿主（通知、文件选择、人的偏好）。列车：[mui](https://github.com/Sunrisepeak/mui)。

## 许可

Apache-2.0（`LICENSE`）。
