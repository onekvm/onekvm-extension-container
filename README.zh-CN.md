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
- 管理页分容器和镜像两栏。容器：创建/启动/停止/终端（独立弹窗）；镜像：拉取/删除。
  规格写在扩展 DATA 目录，不占用 4 KiB 设置。沙箱写不了 `/etc/systemd/nspawn`，
  页面会返回 `nspawn_applied` 说明这些 drop-in 是否真正生效。
- 用 `machinectl` 列出、启动、停止机器。
- 用 `importctl pull-oci` 拉取 OCI 镜像（需要主机 `systemd-container` 和
  `libarchive`）。
- 管理页里的容器终端调用宿主 UI 打包的 xterm.js
  （`OneKVMPluginUI.v1.xterm.load()`），经 session WebSocket
  `/api/plugins/container/term` 接到 `machinectl shell`。

扩展进程在沙箱里。容器运行时仍是主机的 `systemd-container`，本包不内嵌
`nspawn`。

## 内核模块 IPK

OneKVM 把可加载 nspawn 辅助模块打成 `onekvm-kernel-module-container`。配方
`onekvm-extension-container-ipks` 把它和扩展打进 `onekvm-ipks` v1 包，供插件
管理器上传。

## 许可证

GNU General Public License v3.0，见 [`LICENSE`](LICENSE)。
