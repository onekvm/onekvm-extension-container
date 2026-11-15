# OneKVM 容器扩展

[English](README.md) | 简体中文

在本机拉取镜像并运行容器。扩展会加载 nspawn 相关辅助模块，并提供
systemd-nspawn / `importctl` 管理页。

> **打包：** 本仓库只有源码。正式 IPK 和 `.ipks` 包由 `onekvm-distro` 构建。
>

## 功能

- 声明 `bridge`、`macvlan`、`veth`，插件管理器在启动扩展前 `modprobe`
  （编进内核时也会成功）。`loop` 和 `dm-mod` 留在基础内核里，给 RAUC 和
  USB MSD 用。
- 检查主机是否有 `systemd-nspawn` 和 `importctl`。
- 管理页分容器和镜像两栏，加载和手动刷新时显示进度。容器：创建/启动/停止/终端/日志；镜像：拉取/删除。
  规格写在扩展 DATA 目录，不占用 4 KiB 设置。网络和挂载配置通过
  `/etc/systemd/nspawn` 生效。保留 OCI 镜像的启动命令和环境变量，也可指定
  启动命令；分层镜像共用只读层，每个容器有独立的可写层。
- 终端使用可移动、缩放和最大化的工具小窗。工具箱提供已有容器的启动、停止、
  终端、日志、编辑和删除；创建容器与镜像管理仍在设置页操作。
  不同容器可同时打开终端，同一容器再次打开会恢复已有窗口。
  关闭或最小化管理窗不影响终端，终端可独立最小化和恢复。
  解释器和连接操作放在终端标题栏，窄窗收进菜单；终端与日志共用终端插件的
  经典黑底白字配色和等宽字体。
- 创建或编辑时可设置 CPU 配额和内存上限；留空不限制，100% 为一个 CPU
  核心，下次启动容器时生效。运行中的容器不能重复点击启动。
- 容器日志显示最近 200 行启动和运行输出，开启自动刷新时持续显示新输出；停止后仍可查看。
- 用 `machinectl` 列出、启动、停止机器。
- 用 `importctl pull-oci` 拉取 OCI 镜像（需要主机 `systemd-container` 和
  `libarchive`）。
- 管理页里的容器终端调用宿主 UI 打包的 xterm.js
  （`OneKVMPluginUI.v1.xterm.load()`），经 session WebSocket
  `/api/plugins/container/term` 进入运行中容器的命名空间和根目录，
  不能获取进程时回退到 `machinectl shell`。
  可选择 `/bin/sh`、`/bin/bash` 等解释器，也可输入容器内已安装的解释器绝对
  路径；更换后点击重新连接会断开当前终端连接。未安装的解释器不会替换为其他
  解释器，断开连接不停止容器。
- 同一服务在 `events.sock` 上提供 SSE，代理路径为
  `/api/plugins/container/events`：`list`、`images`、`pulls` 事件分别携带同名
  方法的返回体（拉取进度对应 `progress`，不含 `transfers`）。每次连接先发送三者，
  之后只在内容变化时推送。变化由 inotify 监听 machined 的
  `/run/systemd/machines`、`/var/lib/machines` 以及扩展数据目录下的 `machines`
  和 `pulls` 得到，页面不再轮询。
  `/api/plugins/container/events/logs?name=NAME` 先发送已保存容器最近 200 行
  日志，再逐行推送新输出；无法继续读取日志时以 `end` 事件结束。

扩展需要宿主的 `container-admin` 权限：以 root 运行于沙箱，只额外开放容器
镜像和 nspawn 配置目录写入。端口转发也适用于没有 DHCP 客户端的 OCI 应用。
容器运行时仍是主机的 `systemd-container`，本包不内嵌
`nspawn`。

## 内核模块 IPK

OneKVM 把可加载 nspawn 辅助模块打成 `onekvm-kernel-module-container`。配方
`onekvm-extension-container-ipks` 把它和扩展打进 `onekvm-ipks` v1 包，供插件
管理器上传。

## 许可证

GNU General Public License v3.0，见 [`LICENSE`](LICENSE)。
