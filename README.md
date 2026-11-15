# OneKVM container extension

[简体中文](README.zh-CN.md)

Pull images and run containers on this device. The extension loads nspawn
helpers and exposes a systemd-nspawn / `importctl` management page.

> **Packaging:** this repository is source only. Official IPKs and the `.ipks`
> bundle are built by `onekvm-distro`.
>

## What it does

- Declares `bridge`, `macvlan`, and `veth` so the plugin manager can
  `modprobe` them before the extension starts (built-in kernels still
  succeed). `loop` and `dm-mod` stay in the base kernel for RAUC and USB MSD.
- Checks that `systemd-nspawn` and `importctl` exist on the host.
- Management page with separate container and image lists. Create, start,
  stop, attach, and view logs for machines; pull and delete local nspawn images.
  Loading indicators appear during initial loads and manual refreshes.
  Specs live under extension DATA, not the 4 KiB settings blob. Network and
  mount settings are applied through `/etc/systemd/nspawn`. OCI entrypoints
  and environment are preserved; an optional start command overrides the image
  default. OCI mount stacks share immutable layers with separate writable state.
  Terminals open in a floating window that can be moved, resized, and maximized.
  Open terminals for different containers at the same time; reopening a container
  restores its existing terminal. Closing or minimizing the manager leaves the
  terminal running; the terminal has its own minimize and restore task.
  Interpreter and connection controls are in the title bar, with a compact menu
  in narrow windows. Terminals and logs share the terminal extension's classic
  black background, white text, and monospace styling.
- Toolbox window for managing existing containers: start, stop, terminal, logs,
  edit, and remove. Create containers and manage images from the settings page.
- Set CPU quota and memory limits when creating or editing a container. Empty
  values mean no limit; 100% is one CPU core. Changes apply when the container
  next starts. The start button is disabled while the container is running.
- Container logs show the latest 200 lines of startup and runtime output,
  then follow new lines while automatic refresh is on. Logs remain available
  after stopping.
- Lists, starts, and stops machines via `machinectl`.
- Pulls OCI images with `importctl pull-oci` (needs host `systemd-container`
  and `libarchive`).
- Opens a machine terminal on the management page. The page calls the host UI
  `OneKVMPluginUI.v1.xterm` runtime (do not bundle xterm.js) and the
  controller `ensure`s a WebSocket PTY on `term.sock`, proxied at
  `/api/plugins/container/term`. The PTY enters the running container's
  namespaces and root directory, with `machinectl shell` as a fallback.
  Select an interpreter such as `/bin/sh` or `/bin/bash`, or enter the absolute
  path of another interpreter installed in the container. Reconnect to apply
  the selection; this closes the current terminal connection. Missing
  interpreters are not replaced, and disconnecting does not stop the container.
- The same service streams server-sent events on `events.sock`, proxied at
  `/api/plugins/container/events`: `list`, `images` and `pulls` carry the
  bodies of the methods of the same name (`progress` for pulls, without
  `transfers`). Each connection starts with all three; afterwards an event is
  sent only when its body changes. Changes are detected with inotify on
  machined's `/run/systemd/machines`, `/var/lib/machines` and the extension's
  `machines` and `pulls` data directories, so the page does not poll.
  `/api/plugins/container/events/logs?name=NAME` sends the latest 200 journal
  lines of a saved container, then each new line, and ends with an `end` event
  if the journal cannot be followed.

The extension requires the host's `container-admin` permission: its sandbox runs
as root with writable container image and nspawn settings directories. Port
forwarding also configures networking for OCI apps without a DHCP client.
Container runtimes stay in host
`systemd-container`; this package does not embed `nspawn`.

## Kernel module IPKs

OneKVM ships loadable nspawn helpers as `onekvm-kernel-module-container`.
The OpenEmbedded recipe `onekvm-extension-container-ipks` packs that IPK
with the extension into an `onekvm-ipks` v1 bundle for plugin-manager
upload.

## License

GNU General Public License v3.0. See [`LICENSE`](LICENSE).
