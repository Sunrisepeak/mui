# 设计

## 问题

应用需要操作系统提供的服务：在窗口之外告诉人一件事、让人选择文件、得知人偏好的外观与动效。各系统的接口不同，有的是协议，有的是对象，多数异步回答。框架若直接调用它们，平台代码会进入其上的每一层。

## 模型

```
应用，或框架的桌面宿主
        |  每项服务一份契约：notify、pick、preferences
      mpal            后端按平台问题选定
        |
   mcpplibs.os        原语：本地连接、进程、环境、对象模型
        |
  openkal，或系统本身
```

`mcpplibs.os` 放系统的原语，mpal 放系统的服务。mpal 不画任何东西：服务的自绘替身，以及原生与自绘之间的选择，属于上面的界面层（omui 的 `Runtime::NativeSurfaces`）。

## 核心契约

| 契约 | 位置 | 定下什么 |
|---|---|---|
| `Error` | [src/error.cppm](../src/error.cppm) | 四个码：`unsupported`、`unavailable`、`refused`、`failed`，带一段文字 |
| `notify`、`Notifier` | [src/notify.cppm](../src/notify.cppm) | 显示的通知、它的动作、人的回答 |
| `pick` | [src/pick.cppm](../src/pick.cppm) | 人选择的文件或目录；取消时为空 |
| `preferences`、`PreferenceWatch` | [src/preferences.cppm](../src/preferences.cppm) | 外观与动效，读取并监听 |
| `dbus::Bus` | [src/dbus/dbus.cppm](../src/dbus/dbus.cppm) | 编组、认证、方法调用与信号 |
| 原生通知中心 | [src/native.cppm](../src/native.cppm) | 同一份通知契约，落在 Windows 与 macOS 的对象模型上 |

各项服务的细节见 [services.md](services.md)。

## 决定

| 决定 | 理由 | 没有采用 |
|---|---|---|
| 服务不是原语。内核或 C 库就能回答的归 `mcpplibs.os`；与会话或系统服务的一次对话、且人看得见效果的归这里 | 两者因不同的原因变化，命令行工具只需要前者 | 把服务放进 `mcpplibs.os` |
| 每项服务一份契约，按用途命名；没有它的平台回答 `unsupported` | 调用方知道什么也没发生，可以改用自绘 | 每个平台一套接口；静默不做的调用 |
| 每个系统一次构建：原生构建用 `os::can_run_on` 决定，openkal 镜像查询 `os::host()` | 一个镜像在多个系统上运行，选择有一半在运行时 | 每个平台一个包或一个 feature |
| mpal 自己讲 D-Bus（`:dbus`） | 没有系统库与系统头文件，同一份代码在镜像里也能用 | libdbus（许可）、sd-bus（系统库） |
| 对象模型的服务经 `mcpplibs.os` 的 COM 与 Objective-C 模型，放在只为该系统构建的单元里 | 源码里没有 SDK 头文件 | 在契约单元里引入平台头文件 |
| mpal 不起自己的线程：回答用 `next(wait)` 拉取，`stop()` 从另一线程结束等待 | 在哪里等待由调用方决定 | 在 mpal 启动的线程上回调 |

## 边界

- 第 0 层。依赖 `mcpplibs.os`，以及 Windows 后端引号处理用的 `mlibs.utils`。
- 输入（键盘、指针、触摸、手柄、输入法）不是服务：它随窗口到达，来自界面的宿主。
- mpal 需要而 `mcpplibs.os` 缺少的原语加到那里，不在这里实现。
- 接收像素、返回事件的服务（例如一块表面）位于渲染器之上，不进这个包。
- openkal 镜像能用以协议讲的服务；对象模型的服务回答 `unsupported`。
- 没有会话服务的沙箱或无头系统回答 `unavailable`。
