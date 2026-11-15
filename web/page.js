(() => {
  const runtime = window.OneKVMPluginUI.v1
  const inToolbox = new URL(document.currentScript.src).pathname.endsWith('/manager.js')
  const { computed, defineComponent, h, nextTick, onBeforeUnmount, onMounted, ref, watch } = runtime.vue
  const {
    NAlert, NButton, NCheckbox, NDropdown, NEmpty, NInput, NInputNumber, NModal, NPopover, NProgress, NSelect, NSpace, NSpin, NTooltip,
    NTabPane, NTabs, NTag, NText, useDialog, useMessage,
  } = runtime.naive
  const terminalTheme = {
    background: '#000000',
    foreground: '#FFFFFF',
    cursor: '#FFFFFF',
    cursorAccent: '#000000',
    selectionBackground: '#FFFFFF40',
    selectionInactiveBackground: '#FFFFFF24',
    black: '#0C0C0C',
    red: '#C50F1F',
    green: '#13A10E',
    yellow: '#C19C00',
    blue: '#0037DA',
    magenta: '#881798',
    cyan: '#3A96DD',
    white: '#CCCCCC',
    brightBlack: '#767676',
    brightRed: '#E74856',
    brightGreen: '#16C60C',
    brightYellow: '#F9F1A5',
    brightBlue: '#3B78FF',
    brightMagenta: '#B4009E',
    brightCyan: '#61D6D6',
    brightWhite: '#F2F2F2',
  }
  const terminalSurfaceStyle = {
    '--cm-terminal-background': terminalTheme.background,
    '--cm-terminal-foreground': terminalTheme.foreground,
    '--cm-terminal-selection': terminalTheme.selectionBackground,
  }
  const namePattern = /^[a-z0-9][a-z0-9_-]{0,63}$/
  const pathPattern = /^\/(?!.*\.\.)[^\s\\"]{1,255}$/
  const labels = runtime.i18n.createMessages({
    'zh-TW': {
      title: '容器管理',
      listTitle: '容器',
      imagesTitle: '映像',
      create: '建立容器',
      pullImage: '拉取映像',
      edit: '編輯',
      actions: '操作',
      name: '名稱',
      nameOptional: '本機名稱（可選）',
      nameHint: '留空則使用映像倉庫名。',
      image: 'OCI 映像',
      command: '啟動命令（可選）',
      commandPlaceholder: '留空使用映像的預設命令',
      retry: '重試',
      localImage: '本機映像',
      imageSource: '映像來源',
      imageLocal: '本機',
      imageRemote: '遠端',
      network: '網路',
      netHost: '主機網路',
      netForward: '連接埠轉發',
      ports: '連接埠',
      portsHint: '例如 8080:80,443:443',
      mounts: '儲存掛載',
      source: '主機路徑',
      target: '容器路徑',
      readOnly: '唯讀',
      addMount: '新增掛載',
      pullNow: '建立後立即拉取',
      confirm: '建立',
      save: '儲存',
      cancel: '取消',
      remove: '刪除',
      confirmRemove: '刪除這個容器？',
      confirmRemoveImage: '刪除這個本機映像？',
      start: '啟動',
      stop: '停止',
      connect: '終端',
      disconnect: '中斷連線',
      refresh: '重新整理',
      running: '執行中',
      stopped: '已停止',
      notPulled: '未拉取',
      empty: '尚未建立容器。',
      emptyImages: '尚未拉取映像。',
      invalid: '名稱須為小寫字母或數字開頭，最長 64 字元。',
      created: '容器已建立。',
      updated: '容器已更新。',
      removed: '容器已刪除。',
      pulled: '已送出拉取要求。',
      pulling: '正在拉取',
      pullDone: '拉取完成',
      pullFailed: '拉取失敗',
      imageRemoved: '映像已刪除。',
      needXterm: '無法開啟終端機，請更新 OneKVM 網頁介面。',
      needEnabled: '請先啟用擴充。',
      termTitle: '容器終端',
      interpreter: '解譯器',
      interpreterHint: '可選擇或輸入容器內已安裝的解譯器絕對路徑。',
      interpreterChanged: '重新連線後使用所選解譯器，目前的終端連線將中斷。',
      termConnect: '連線',
      termReconnect: '重新連線',
      termConnected: '已連線',
      termDisconnected: '已中斷連線',
      termConnecting: '正在連線',
      termFailed: '無法連線至終端機，請確認容器正在執行且解譯器可用。',
      imagePlaceholder: 'docker.io/library/alpine:latest',
      createFrom: '建立容器',
      usedBy: '已被容器使用',
      imageReady: '可用',
      logs: '日誌',
      noLogs: '尚無日誌。',
      autoRefresh: '自動重新整理',
      recentLogs: '最近 200 行',
      close: '關閉',
      cpuQuota: 'CPU 配額（%）',
      memoryLimit: '記憶體上限（MiB）',
      unlimited: '不限制',
      resourcesHint: '留空不限制；100% 為一個 CPU 核心。下次啟動容器時生效。',
    },
    zh: {
      title: '容器管理',
      listTitle: '容器',
      imagesTitle: '镜像',
      create: '创建容器',
      pullImage: '拉取镜像',
      edit: '编辑',
      actions: '操作',
      name: '名称',
      nameOptional: '本地名称（可选）',
      nameHint: '留空则使用镜像仓库名。',
      image: 'OCI 镜像',
      command: '启动命令（可选）',
      commandPlaceholder: '留空使用镜像默认命令',
      retry: '重试',
      localImage: '本地镜像',
      imageSource: '镜像来源',
      imageLocal: '本地',
      imageRemote: '远程',
      network: '网络',
      netHost: '主机网络',
      netForward: '端口转发',
      ports: '端口',
      portsHint: '例如 8080:80,443:443',
      mounts: '存储挂载',
      source: '主机路径',
      target: '容器路径',
      readOnly: '只读',
      addMount: '添加挂载',
      pullNow: '创建后立即拉取',
      confirm: '创建',
      save: '保存',
      cancel: '取消',
      remove: '删除',
      confirmRemove: '删除这个容器？',
      confirmRemoveImage: '删除这个本地镜像？',
      start: '启动',
      stop: '停止',
      connect: '终端',
      disconnect: '断开连接',
      refresh: '刷新',
      running: '运行中',
      stopped: '已停止',
      notPulled: '未拉取',
      empty: '还没有容器。',
      emptyImages: '还没有本地镜像。',
      invalid: '名称须以小写字母或数字开头，最长 64 字符。',
      created: '容器已创建。',
      updated: '容器已更新。',
      removed: '容器已删除。',
      pulled: '已提交拉取请求。',
      pulling: '正在拉取',
      pullDone: '拉取完成',
      pullFailed: '拉取失败',
      imageRemoved: '镜像已删除。',
      needXterm: '无法打开终端，请更新 OneKVM 网页界面。',
      needEnabled: '请先启用扩展。',
      termTitle: '容器终端',
      interpreter: '解释器',
      interpreterHint: '可选择或输入容器内已安装的解释器绝对路径。',
      interpreterChanged: '重新连接后使用所选解释器，当前终端连接会断开。',
      termConnect: '连接',
      termReconnect: '重新连接',
      termConnected: '已连接',
      termDisconnected: '已断开连接',
      termConnecting: '正在连接',
      termFailed: '无法连接到终端，请确认容器正在运行且解释器可用。',
      imagePlaceholder: 'docker.io/library/alpine:latest',
      createFrom: '创建容器',
      usedBy: '已被容器使用',
      imageReady: '可用',
      logs: '日志',
      noLogs: '暂无日志。',
      autoRefresh: '自动刷新',
      recentLogs: '最近 200 行',
      close: '关闭',
      cpuQuota: 'CPU 配额（%）',
      memoryLimit: '内存上限（MiB）',
      unlimited: '不限制',
      resourcesHint: '留空不限制；100% 为一个 CPU 核心。下次启动容器时生效。',
    },
    en: {
      title: 'Container manager',
      listTitle: 'Containers',
      imagesTitle: 'Images',
      create: 'Create container',
      pullImage: 'Pull image',
      edit: 'Edit',
      actions: 'Actions',
      name: 'Name',
      nameOptional: 'Local name (optional)',
      nameHint: 'Leave empty to use the image repository name.',
      image: 'OCI image',
      command: 'Start command (optional)',
      commandPlaceholder: 'Leave empty to use the image default command',
      retry: 'Retry',
      localImage: 'Local image',
      imageSource: 'Image source',
      imageLocal: 'Local',
      imageRemote: 'Remote',
      network: 'Network',
      netHost: 'Host network',
      netForward: 'Port forward',
      ports: 'Ports',
      portsHint: 'For example 8080:80,443:443',
      mounts: 'Storage mounts',
      source: 'Host path',
      target: 'Container path',
      readOnly: 'Read-only',
      addMount: 'Add mount',
      pullNow: 'Pull immediately after creating',
      confirm: 'Create',
      save: 'Save',
      cancel: 'Cancel',
      remove: 'Remove',
      confirmRemove: 'Remove this container?',
      confirmRemoveImage: 'Remove this local image?',
      start: 'Start',
      stop: 'Stop',
      connect: 'Terminal',
      disconnect: 'Disconnect',
      refresh: 'Refresh',
      running: 'Running',
      stopped: 'Stopped',
      notPulled: 'Not pulled',
      empty: 'No containers yet.',
      emptyImages: 'No local images yet.',
      invalid: 'Name must start with a lowercase letter or digit and be at most 64 characters.',
      created: 'Container created.',
      updated: 'Container updated.',
      removed: 'Container removed.',
      pulled: 'Pull requested.',
      pulling: 'Pulling',
      pullDone: 'Pull finished',
      pullFailed: 'Pull failed',
      imageRemoved: 'Image removed.',
      needXterm: 'Unable to open the terminal. Update the OneKVM web interface.',
      needEnabled: 'Enable the extension first.',
      termTitle: 'Container terminal',
      interpreter: 'Interpreter',
      interpreterHint: 'Select or enter the absolute path of an interpreter installed in the container.',
      interpreterChanged: 'Reconnect to use the selected interpreter. The current terminal connection will close.',
      termConnect: 'Connect',
      termReconnect: 'Reconnect',
      termConnected: 'Connected',
      termDisconnected: 'Disconnected',
      termConnecting: 'Connecting',
      termFailed: 'Could not connect to the terminal. Check that the container is running and the interpreter is available.',
      imagePlaceholder: 'docker.io/library/alpine:latest',
      createFrom: 'Create container',
      usedBy: 'Used by a container',
      imageReady: 'Available',
      logs: 'Logs',
      noLogs: 'No logs yet.',
      autoRefresh: 'Auto refresh',
      recentLogs: 'Latest 200 lines',
      close: 'Close',
      cpuQuota: 'CPU quota (%)',
      memoryLimit: 'Memory limit (MiB)',
      unlimited: 'Unlimited',
      resourcesHint: 'Leave empty for no limit; 100% is one CPU core. Applies when the container next starts.',
    },
  })

  function parseMounts(value) {
    if (!Array.isArray(value)) return []
    return value.slice(0, 8).map((item) => ({
      id: `${Date.now()}-${Math.random()}`,
      source: typeof item?.source === 'string' ? item.source.slice(0, 256) : '',
      target: typeof item?.target === 'string' ? item.target.slice(0, 256) : '',
      read_only: item?.read_only === true,
    }))
  }

  function parseListed(value) {
    if (!Array.isArray(value)) return []
    return value.slice(0, 32).map((item) => ({
      name: typeof item?.name === 'string' ? item.name.slice(0, 64) : '',
      image: typeof item?.image === 'string' ? item.image.slice(0, 256) : '',
      network: item?.network === 'port-forward' ? 'port-forward' : 'host',
      ports: typeof item?.ports === 'string' ? item.ports.slice(0, 128) : '',
      command: typeof item?.command === 'string' ? item.command.slice(0, 1024) : '',
      cpu_quota: Number(item?.cpu_quota) || 0,
      memory_mb: Number(item?.memory_mb) || 0,
      mounts: parseMounts(item?.mounts),
      state: item?.state === 'running' || item?.state === 'stopped' ? item.state : 'missing',
      image_present: item?.image_present === true,
    })).filter((item) => namePattern.test(item.name))
  }

  function parseImages(value) {
    if (!Array.isArray(value)) return []
    return value.slice(0, 32).map((item) => ({
      name: typeof item?.name === 'string' ? item.name.slice(0, 64) : '',
      used_by: Number(item?.used_by) || 0,
    })).filter((item) => namePattern.test(item.name))
  }

  function specPayload(draft, pull) {
    const payload = {
      name: String(draft.name || '').trim(),
      image: String(draft.image || '').trim(),
      network: draft.network === 'port-forward' ? 'port-forward' : 'host',
      ports: String(draft.ports || '').trim(),
      command: String(draft.command || '').trim(),
      cpu_quota: Number(draft.cpu_quota) || 0,
      memory_mb: Number(draft.memory_mb) || 0,
      mounts: (draft.mounts || []).map((item) => ({
        source: String(item.source || '').trim(),
        target: String(item.target || '').trim(),
        read_only: item.read_only === true,
      })).filter((item) => item.source && item.target),
    }
    const fromImage = String(draft.from_image || '').trim()
    if (namePattern.test(fromImage)) payload.from_image = fromImage
    if (typeof pull === 'boolean') payload.pull = pull
    return payload
  }

  function emptyDraft() {
    return { name: '', image: '', image_source: 'remote', from_image: '', network: 'host', ports: '', command: '', cpu_quota: 0, memory_mb: 0, mounts: [], pull: true }
  }

  function emptyImageDraft() {
    return { name: '', image: '' }
  }

  function nameFromImageRef(value) {
    let rest = String(value || '').trim()
    const digest = rest.lastIndexOf('@')
    if (digest >= 0) rest = rest.slice(0, digest)
    const slash = rest.lastIndexOf('/')
    if (slash >= 0) rest = rest.slice(slash + 1)
    const colon = rest.lastIndexOf(':')
    if (colon >= 0) rest = rest.slice(0, colon)
    let name = ''
    for (const character of rest.toLowerCase()) {
      if (/[a-z0-9_-]/.test(character)) name += character
      else if (character === '.' || character === '+') name += '-'
    }
    while (name.startsWith('-') || name.startsWith('_')) name = name.slice(1)
    if (name.length > 64) name = name.slice(0, 64)
    return namePattern.test(name) ? name : ''
  }

  const logLimit = 64 * 1024
  function trimLog(text) {
    if (text.length <= logLimit) return text
    const newline = text.indexOf('\n', text.length - logLimit)
    return text.slice(newline < 0 ? text.length - logLimit : newline + 1)
  }
  function eventsURL(path = '', name = '') {
    const url = new URL(`/api/plugins/container/events${path}`, window.location.origin)
    if (name) url.searchParams.set('name', name)
    return url.toString()
  }
  function eventJSON(event) {
    try { return JSON.parse(event.data) } catch (_) { return null }
  }

  function termWebSocketURL(name, cols, rows, shell) {
    const url = new URL('/api/plugins/container/term', window.location.origin)
    url.protocol = url.protocol === 'https:' ? 'wss:' : 'ws:'
    url.searchParams.set('name', name)
    url.searchParams.set('cols', String(cols))
    url.searchParams.set('rows', String(rows))
    url.searchParams.set('shell', shell)
    return url.toString()
  }

  const ContainerLogs = defineComponent({
    name: 'ContainerLogs',
    props: { host: { type: Object, required: true }, name: { type: String, required: true } },
    setup(props) {
      const output = ref('')
      const error = ref('')
      const loading = ref(true)
      const automatic = ref(true)
      const logHost = ref(null)
      let active = true
      let pending = false
      let source = null
      async function show(text) {
        const element = logHost.value
        const atBottom = !element || element.scrollHeight - element.scrollTop - element.clientHeight < 32
        output.value = trimLog(text)
        await nextTick()
        if (active && atBottom && logHost.value) logHost.value.scrollTop = logHost.value.scrollHeight
      }
      async function refresh(showLoading = false) {
        if (pending || !active) return
        pending = true
        if (showLoading) loading.value = true
        try {
          const result = await props.host.invoke('logs', { name: props.name })
          if (!active) return
          if (result?.ok === false) throw new Error(result.error || labels.noLogs)
          error.value = ''
          await show(typeof result?.output === 'string' ? result.output : '')
        } catch (reason) {
          if (active) error.value = reason instanceof Error ? reason.message : String(reason)
        } finally {
          pending = false
          if (active) loading.value = false
        }
      }
      function closeStream() {
        source?.close()
        source = null
      }
      // The stream sends the latest lines, then each new line.
      function follow() {
        closeStream()
        if (!active) return
        loading.value = true
        const current = new EventSource(eventsURL('/logs', props.name))
        source = current
        let replay = true
        current.onopen = () => {
          if (source !== current) return
          replay = true
          loading.value = false
          error.value = ''
        }
        current.onmessage = (event) => {
          if (source !== current) return
          // A reconnected stream starts again from the latest lines.
          void show(`${replay ? '' : output.value}${event.data}\n`)
          replay = false
        }
        current.addEventListener('end', () => { if (source === current) closeStream() })
        current.onerror = () => {
          if (source !== current || current.readyState !== EventSource.CLOSED) return
          source = null
          void refresh()
        }
      }
      function reload() {
        if (automatic.value) follow()
        else void refresh(true)
      }
      onMounted(reload)
      watch(automatic, (value) => {
        if (value) follow()
        else closeStream()
      })
      onBeforeUnmount(() => { active = false; closeStream() })
      return () => h('div', { class: 'cm-logs', style: terminalSurfaceStyle }, [
        h('div', { class: 'cm-log-toolbar' }, [
          h('small', labels.recentLogs),
          h(NSpace, { align: 'center' }, { default: () => [
            h(NCheckbox, { checked: automatic.value, 'onUpdate:checked': value => { automatic.value = value } }, { default: () => labels.autoRefresh }),
            h(NButton, { size: 'small', loading: loading.value, onClick: reload }, { default: () => labels.refresh }),
          ] }),
        ]),
        error.value ? h(NAlert, { type: 'error', showIcon: false }, { default: () => error.value }) : null,
        h(NSpin, { show: loading.value }, { default: () =>
          h('pre', { class: 'cm-log-body', ref: logHost, tabindex: 0, role: 'log', 'aria-label': `${labels.logs} · ${props.name}`, 'aria-busy': loading.value }, output.value || (loading.value ? '' : labels.noLogs)),
        }),
      ])
    },
  })

  const ContainerTerminal = defineComponent({
    name: 'ContainerTerminal',
    props: { host: { type: Object, required: true }, open: { type: Boolean, default: true }, name: { type: String, default: '' }, initialShell: { type: String, default: '/bin/sh' } },
    emits: ['shell-choice', 'close', 'closed'],
    setup(props, { emit, expose }) {
      const termWindow = ref(null)
      const controlsOpen = ref(false)
      const controlsTrigger = ref(null)
      const menuWidth = ref(280)
      const menuPlacement = ref('bottom-end')
      const termHost = ref(null)
      const connecting = ref(false)
      const termConnected = ref(false)
      const termShell = ref(props.initialShell)
      const termActiveShell = ref('')
      const termError = ref('')
      const termShellValid = computed(() => termShell.value.length <= 256
        && /^\/(?:[a-zA-Z0-9_.+-]+\/)*[a-zA-Z0-9_.+-]+$/.test(termShell.value)
        && termShell.value.split('/').every(part => part !== '.' && part !== '..'))
      const interpreterOptions = ['/bin/sh', '/bin/bash', '/bin/ash', '/bin/dash', '/bin/zsh', '/usr/bin/fish']
        .map(path => ({ label: path, value: path }))
      let terminal = null
      let fitAddon = null
      let socket = null
      let resizeObserver = null
      let dataDisposable = null
      let resizeDisposable = null
      let terminalGeneration = 0
      function fitTerminal() {
        if (termHost.value?.clientWidth > 0 && termHost.value?.clientHeight > 0) fitAddon?.fit()
      }
      function disposeTerminal() {
        terminalGeneration += 1
        const previousSocket = socket
        socket = null
        dataDisposable?.dispose()
        resizeDisposable?.dispose()
        resizeObserver?.disconnect()
        if (previousSocket && previousSocket.readyState < WebSocket.CLOSING) previousSocket.close()
        terminal?.dispose()
        dataDisposable = null
        resizeDisposable = null
        resizeObserver = null
        terminal = null
        fitAddon = null
        connecting.value = false
        termConnected.value = false
        termActiveShell.value = ''
      }
      function sendResize() {
        if (!socket || socket.readyState !== WebSocket.OPEN || !terminal) return
        socket.send(JSON.stringify({ cols: terminal.cols, rows: terminal.rows }))
      }
      async function mountTerminal() {
        const name = props.name
        const shell = termShell.value
        if (!name || !props.open || connecting.value || !termShellValid.value) return
        disposeTerminal()
        const generation = terminalGeneration
        connecting.value = true
        termError.value = ''
        try {
          const { Terminal, FitAddon } = await runtime.xterm.load()
          await nextTick()
          if (generation !== terminalGeneration || !props.open || props.name !== name) return
          if (!termHost.value) throw new Error(labels.needXterm)
          terminal = new Terminal({
            cursorBlink: true,
            cursorStyle: 'block',
            fontFamily: 'ui-monospace, "SFMono-Regular", Menlo, Monaco, Consolas, "Liberation Mono", monospace',
            fontSize: 13,
            lineHeight: 1.3,
            scrollback: 2000,
            allowTransparency: false,
            theme: terminalTheme,
          })
          fitAddon = new FitAddon()
          terminal.loadAddon(fitAddon)
          terminal.open(termHost.value)
          fitTerminal()
          const currentTerminal = terminal
          const currentSocket = new WebSocket(termWebSocketURL(name, terminal.cols || 80, terminal.rows || 24, shell))
          socket = currentSocket
          currentSocket.binaryType = 'arraybuffer'
          currentSocket.addEventListener('open', () => {
            if (socket !== currentSocket) return
            connecting.value = false
            termConnected.value = true
            termActiveShell.value = shell
            emit('shell-choice', shell)
            sendResize()
            currentTerminal.focus()
          })
          currentSocket.addEventListener('message', (event) => {
            if (socket !== currentSocket || terminal !== currentTerminal) return
            if (typeof event.data === 'string') currentTerminal.write(event.data)
            else currentTerminal.write(new Uint8Array(event.data))
          })
          currentSocket.addEventListener('error', () => {
            if (socket !== currentSocket) return
            termError.value = labels.termFailed
            connecting.value = false
            termConnected.value = false
          })
          currentSocket.addEventListener('close', () => {
            if (socket !== currentSocket) return
            socket = null
            connecting.value = false
            termConnected.value = false
          })
          dataDisposable = terminal.onData((data) => {
            if (socket === currentSocket && currentSocket.readyState === WebSocket.OPEN)
              currentSocket.send(new TextEncoder().encode(data))
          })
          resizeDisposable = terminal.onResize(() => { if (socket === currentSocket) sendResize() })
          resizeObserver = new ResizeObserver(() => {
            if (generation !== terminalGeneration) return
            fitTerminal()
            sendResize()
          })
          resizeObserver.observe(termHost.value)
        } catch (reason) {
          if (generation !== terminalGeneration) return
          disposeTerminal()
          termError.value = reason instanceof Error ? reason.message : labels.termFailed
        } finally {
          if (generation === terminalGeneration && !socket) connecting.value = false
        }
      }

      watch(() => [props.name, props.open], ([name, open]) => {
        disposeTerminal()
        controlsOpen.value = false
        termShell.value = props.initialShell
        termError.value = ''
        if (name && open) void mountTerminal()
      }, { immediate: true, flush: 'post' })
      function closeControls() { controlsOpen.value = false }
      onMounted(() => window.addEventListener('resize', closeControls))
      onBeforeUnmount(() => { disposeTerminal(); window.removeEventListener('resize', closeControls) })
      expose({ focus: () => termWindow.value?.focus() })

      function interpreterSelect() {
        return h(NSelect, {
          value: termShell.value,
          options: interpreterOptions,
          size: 'small',
          filterable: true,
          tag: true,
          disabled: connecting.value,
          status: termShellValid.value ? undefined : 'error',
          'aria-label': labels.interpreter,
          title: labels.interpreterHint,
          to: props.host.overlayTarget?.value || 'body',
          'onUpdate:value': value => { termShell.value = String(value || '') },
        })
      }
      function connectionStatus() {
        return h(NTag, { size: 'small', type: termConnected.value ? 'success' : 'default', role: 'status' }, {
          default: () => connecting.value ? labels.termConnecting : termConnected.value ? labels.termConnected : labels.termDisconnected,
        })
      }
      function connectionAction(compact = false) {
        const label = termConnected.value ? labels.termReconnect : labels.termConnect
        const button = () => h(NButton, {
          size: 'small',
          quaternary: !compact,
          type: compact ? 'primary' : 'default',
          loading: connecting.value,
          disabled: !termShellValid.value,
          'aria-label': label,
          onClick: () => { controlsOpen.value = false; void mountTerminal() },
        }, { icon: () => h(runtime.icons.RefreshCw, { size: 14 }), default: compact ? () => label : undefined })
        return compact ? button() : h(NTooltip, { to: props.host.overlayTarget?.value || 'body', zIndex: 4000 }, { trigger: button, default: () => label })
      }
      function disconnectAction(compact = false) {
        const button = () => h(NButton, {
          size: 'small', quaternary: !compact, 'aria-label': labels.disconnect,
          onClick: () => emit('close'),
        }, { icon: () => h(runtime.icons.Unplug, { size: 14 }), default: compact ? () => labels.disconnect : undefined })
        return compact ? button() : h(NTooltip, { to: props.host.overlayTarget?.value || 'body', zIndex: 4000 }, { trigger: button, default: () => labels.disconnect })
      }
      return () => h(runtime.toolbox.Window, {
        ref: termWindow,
        host: props.host,
        open: props.open && !!props.name,
        independent: true,
        title: `${labels.termTitle}${props.name ? ` · ${props.name}` : ''}`,
        width: 860,
        height: 540,
        modal: false,
        contentLayout: 'edge-to-edge',
        onClose: () => emit('close'),
        onClosed: () => emit('closed'),
      }, {
        'header-extra': () => h('div', { class: 'cm-term-header' }, [
          h('div', { class: 'cm-term-inline-controls' }, [
            h('div', { class: 'cm-term-shell' }, [interpreterSelect()]),
            connectionStatus(), connectionAction(), disconnectAction(),
          ]),
          h('div', { class: 'cm-term-compact-controls' }, [
            h(NPopover, {
              show: controlsOpen.value,
              trigger: 'click', placement: menuPlacement.value, width: menuWidth.value, showArrow: false,
              style: { boxSizing: 'border-box', maxWidth: 'calc(100vw - 16px)' },
              to: props.host.overlayTarget?.value || 'body',
              'onUpdate:show': value => {
                if (value) {
                  const rect = controlsTrigger.value?.$el?.getBoundingClientRect()
                  const desired = Math.min(280, window.innerWidth - 16)
                  if (rect && rect.right < desired + 8 && rect.left + desired > window.innerWidth - 8) {
                    menuPlacement.value = 'bottom'
                    menuWidth.value = Math.min(desired, 2 * Math.min(rect.left + rect.width / 2 - 8, window.innerWidth - rect.left - rect.width / 2 - 8))
                  } else {
                    menuPlacement.value = rect && rect.right < desired + 8 ? 'bottom-start' : 'bottom-end'
                    menuWidth.value = desired
                  }
                }
                controlsOpen.value = value
              },
            }, {
              trigger: () => h(NButton, {
                ref: controlsTrigger, size: 'small', quaternary: true, 'aria-label': `${labels.actions} · ${labels.termTitle}`,
                'aria-expanded': controlsOpen.value,
              }, { icon: () => h(runtime.icons.Ellipsis, { size: 16 }) }),
              default: () => h('div', { class: 'cm-term-menu' }, [
                h('label', { class: 'cm-term-menu-shell' }, [h('span', labels.interpreter), interpreterSelect()]),
                h('small', labels.interpreterHint),
                h('div', { class: 'cm-term-menu-actions' }, [connectionStatus(), connectionAction(true), disconnectAction(true)]),
              ]),
            }),
          ]),
        ]),
        default: () => h('div', { class: 'cm-term', style: terminalSurfaceStyle }, [
          termConnected.value && termShell.value !== termActiveShell.value
            ? h('small', { class: 'cm-term-hint' }, labels.interpreterChanged) : null,
          termError.value ? h(NAlert, { type: 'error', showIcon: false }, { default: () => termError.value }) : null,
          h('div', { class: 'cm-term-host', ref: termHost }),
        ]),
      })
    },
  })

  const Page = defineComponent({
    name: 'ContainerManagerPage',
    props: { host: { type: Object, required: true } },
    setup(props) {
      const tab = ref('containers')
      const machines = ref([])
      const images = ref([])
      const machinesLoading = ref(true)
      const imagesLoading = ref(!inToolbox)
      const busy = ref('')
      const error = ref('')
      const pulls = ref([])
      const editorOpen = ref(false)
      const editorMode = ref('create')
      const editor = ref(emptyDraft())
      const imageEditorOpen = ref(false)
      const imageEditor = ref(emptyImageDraft())
      const selectedShells = new Map()
      const logsName = ref('')
      const activeMenu = ref('')
      const message = useMessage()
      let dialog = null
      try {
        dialog = useDialog()
      } catch (_) {
        dialog = null
      }
      const networkOptions = [
        { label: labels.netHost, value: 'host' },
        { label: labels.netForward, value: 'port-forward' },
      ]
      const imageOptions = computed(() => images.value.map((item) => ({ label: item.name, value: item.name })))
      const imageSourceOptions = [
        { label: labels.imageLocal, value: 'local' },
        { label: labels.imageRemote, value: 'remote' },
      ]
      const visibleImagePulls = computed(() => pulls.value.filter((entry) =>
        (pullActive(entry) || entry.state === 'failed') && !images.value.some((item) => item.name === entry.name)))
      const enabled = computed(() => props.host.extension.value.enabled === true)
      const editorValid = computed(() => {
        const draft = editor.value
        const name = draft.name.trim()
        if (!namePattern.test(name) || draft.image.trim().length < 1) return false
        if (editorMode.value === 'create' && machines.value.some((item) => item.name === name)) return false
        if (editorMode.value === 'create' && draft.image_source === 'local'
          && !images.value.some((item) => item.name === draft.from_image)) return false
        if (!Number.isInteger(draft.cpu_quota) || draft.cpu_quota < 0 || draft.cpu_quota > 6400) return false
        if (!Number.isInteger(draft.memory_mb) || draft.memory_mb < 0 || draft.memory_mb > 1048576
          || (draft.memory_mb > 0 && draft.memory_mb < 16)) return false
        return draft.mounts.every((mount) => {
          const source = String(mount.source || '').trim()
          const target = String(mount.target || '').trim()
          if (!source && !target) return true
          return pathPattern.test(source) && pathPattern.test(target)
        })
      })
      const derivedImageName = computed(() => nameFromImageRef(imageEditor.value.image))
      const imageEditorValid = computed(() => {
        const draft = imageEditor.value
        if (draft.image.trim().length < 1) return false
        const name = draft.name.trim()
        if (name) return namePattern.test(name)
        return derivedImageName.value.length > 0
      })

      let events = null
      let streamLive = false
      let reconnectTimer = null
      let reconnectDelay = 3000
      let eventWaiters = []
      let machinesRequest = null
      let imagesRequest = null

      function pullActive(value) {
        return value && (value.state === 'running' || value.state === 'queued')
      }
      function pullStatus(name) {
        return pulls.value.find((entry) => entry.name === name) || null
      }
      function stateLabel(item) {
        if (item.state === 'running') return labels.running
        if (item.state === 'stopped') return labels.stopped
        return labels.notPulled
      }
      function stateType(item) {
        if (item.state === 'running') return 'success'
        if (item.state === 'stopped') return 'default'
        return 'warning'
      }
      function pullLabel(current) {
        if (!current || current.state === 'idle') return ''
        if (current.state === 'done') return labels.pullDone
        if (current.state === 'failed') return `${labels.pullFailed}${current.detail ? `：${current.detail}` : ''}`
        const percent = Number.isFinite(current.percent) ? ` ${current.percent}%` : ''
        return `${labels.pulling}${percent}${current.detail ? ` · ${current.detail}` : ''}`
      }
      function pullBarStatus(current) {
        if (current.state === 'failed') return 'error'
        if (current.state === 'done') return 'success'
        return 'default'
      }

      async function refreshMachines(showLoading = false) {
        if (showLoading) machinesLoading.value = true
        if (machinesRequest) return machinesRequest
        machinesRequest = (async () => {
          try {
            const result = await props.host.invoke('list', {})
            if (result?.ok === false) throw new Error(result.error)
            machines.value = parseListed(result?.machines)
          } catch (reason) {
            error.value = reason instanceof Error ? reason.message : String(reason)
          } finally {
            machinesLoading.value = false
            machinesRequest = null
          }
        })()
        return machinesRequest
      }
      async function refreshImages(showLoading = false) {
        if (inToolbox) return
        if (showLoading) imagesLoading.value = true
        if (imagesRequest) return imagesRequest
        imagesRequest = (async () => {
          try {
            const result = await props.host.invoke('list_images', {})
            if (result?.ok === false) throw new Error(result.error)
            images.value = parseImages(result?.images)
          } catch (reason) {
            error.value = reason instanceof Error ? reason.message : String(reason)
          } finally {
            imagesLoading.value = false
            imagesRequest = null
          }
        })()
        return imagesRequest
      }
      async function refreshPulls() {
        try {
          const result = await props.host.invoke('progress', {})
          pulls.value = Array.isArray(result?.pulls) ? result.pulls : []
        } catch (_) {
          // Keep the last known progress.
        }
      }
      async function refreshAll(showLoading = true) {
        await Promise.all([refreshMachines(showLoading), refreshImages(showLoading), refreshPulls()])
      }

      function streamEvent() {
        const waiters = eventWaiters
        eventWaiters = []
        for (const done of waiters) done()
      }
      function closeStream() {
        window.clearTimeout(reconnectTimer)
        reconnectTimer = null
        events?.close()
        events = null
        streamLive = false
        streamEvent()
      }
      // Containers, images and pull progress arrive when they change.
      function openStream() {
        closeStream()
        if (!enabled.value) return
        const current = new EventSource(eventsURL())
        events = current
        const accept = (handler) => (event) => {
          if (events !== current) return
          const value = eventJSON(event)
          if (value) handler(value)
          streamEvent()
        }
        current.addEventListener('list', accept((value) => {
          machines.value = parseListed(value.machines)
          machinesLoading.value = false
        }))
        current.addEventListener('images', accept((value) => {
          images.value = parseImages(value.images)
          imagesLoading.value = false
        }))
        current.addEventListener('pulls', accept((value) => {
          pulls.value = Array.isArray(value.pulls) ? value.pulls : []
        }))
        current.onopen = () => {
          if (events !== current) return
          streamLive = true
          reconnectDelay = 3000
        }
        current.onerror = () => {
          if (events !== current) return
          streamLive = false
          // The browser reconnects a dropped stream by itself, but gives up
          // on an error reply, such as while the service restarts.
          if (current.readyState !== EventSource.CLOSED) return
          events = null
          void refreshAll(false)
          reconnectTimer = window.setTimeout(openStream, reconnectDelay)
          reconnectDelay = Math.min(reconnectDelay * 2, 60000)
        }
      }
      function reloadAll() {
        if (!enabled.value) return refreshAll()
        machinesLoading.value = true
        if (!inToolbox) imagesLoading.value = true
        openStream()
      }
      // After a successful change, wait briefly for the stream to report it.
      async function syncAfterAction(changed = true) {
        if (!streamLive) return refreshAll(false)
        if (!changed) return
        await new Promise((resolve) => {
          const timer = window.setTimeout(done, 2000)
          function done() {
            window.clearTimeout(timer)
            eventWaiters = eventWaiters.filter((entry) => entry !== done)
            resolve()
          }
          eventWaiters.push(done)
        })
      }

      function openCreate() {
        if (inToolbox) return
        editorMode.value = 'create'
        editor.value = emptyDraft()
        if (images.value.length) selectImageSource('local')
        editorOpen.value = true
      }
      function openCreateFromImage(item) {
        if (inToolbox) return
        editorMode.value = 'create'
        editor.value = {
          ...emptyDraft(),
          name: item.name,
          image: item.name,
          image_source: 'local',
          from_image: item.name,
          pull: false,
        }
        tab.value = 'containers'
        editorOpen.value = true
      }
      function openEdit(item) {
        editorMode.value = 'edit'
        editor.value = {
          name: item.name,
          image: item.image,
          image_source: 'remote',
          from_image: '',
          network: item.network,
          ports: item.ports,
          command: item.command,
          cpu_quota: item.cpu_quota,
          memory_mb: item.memory_mb,
          mounts: item.mounts.map((mount) => ({ ...mount })),
          pull: false,
        }
        editorOpen.value = true
      }
      function openPullImage() {
        if (inToolbox) return
        imageEditor.value = emptyImageDraft()
        imageEditorOpen.value = true
      }
      function addMount() {
        if (editor.value.mounts.length >= 8) return
        editor.value.mounts.push({ id: `${Date.now()}-${Math.random()}`, source: '', target: '', read_only: false })
      }
      function selectLocalImage(name) {
        editor.value.image = name
        editor.value.from_image = name
        editor.value.pull = false
        if (!editor.value.name) editor.value.name = name
      }
      function selectImageSource(source) {
        editor.value.image_source = source
        editor.value.image = ''
        editor.value.from_image = ''
        editor.value.pull = source === 'remote'
        if (source === 'local' && images.value.length) selectLocalImage(images.value[0].name)
      }
      async function commitEditor() {
        if (!editorValid.value || busy.value) return
        if (!enabled.value) {
          error.value = labels.needEnabled
          return
        }
        const creating = editorMode.value === 'create'
        if (inToolbox && creating) return
        const local = creating && editor.value.image_source === 'local'
        if (local) {
          editor.value.from_image = editor.value.image.trim()
          editor.value.pull = false
        }
        const payload = specPayload(editor.value, creating && !local ? editor.value.pull === true : false)
        busy.value = creating ? `create-${payload.name}` : `update-${payload.name}`
        error.value = ''
        try {
          const result = await props.host.invoke(creating ? 'create' : 'update', payload)
          if (result && result.ok === false && result.error) {
            error.value = result.error
            return
          }
          if (result && result.warning) error.value = result.warning
          editorOpen.value = false
          if (creating && payload.pull) {
            pulls.value = [...pulls.value.filter((entry) => entry.name !== payload.name), {
              name: payload.name, image: payload.image, state: 'queued', percent: 0, detail: labels.pulled,
            }]
          }
          message.success(creating ? labels.created : labels.updated)
          await syncAfterAction()
        } catch (reason) {
          error.value = reason instanceof Error ? reason.message : String(reason)
        } finally {
          busy.value = ''
        }
      }
      async function commitImagePull() {
        if (inToolbox) return
        if (!imageEditorValid.value || busy.value) return
        if (!enabled.value) {
          error.value = labels.needEnabled
          return
        }
        const image = imageEditor.value.image.trim()
        const name = imageEditor.value.name.trim() || derivedImageName.value
        busy.value = `pull_image-${name}`
        error.value = ''
        try {
          const payload = { image }
          if (imageEditor.value.name.trim()) payload.name = name
          const result = await props.host.invoke('pull_image', payload)
          if (result && result.ok === false && result.error) {
            error.value = result.error
            return
          }
          imageEditorOpen.value = false
          pulls.value = [...pulls.value.filter((entry) => entry.name !== name), {
            name, image, state: 'queued', percent: 0, detail: labels.pulled,
          }]
          message.success(labels.pulled)
          await syncAfterAction()
        } catch (reason) {
          error.value = reason instanceof Error ? reason.message : String(reason)
        } finally {
          busy.value = ''
        }
      }
      function ask(title, content, action) {
        if (dialog && typeof dialog.warning === 'function') {
          dialog.warning({
            title,
            content,
            positiveText: labels.remove,
            negativeText: labels.cancel,
            onPositiveClick: action,
          })
          return
        }
        if (window.confirm(content)) void action()
      }
      function confirmRemove(item) {
        ask(labels.remove, `${labels.confirmRemove} ${item.name}`, () => removeMachine(item))
      }
      function confirmRemoveImage(item) {
        ask(labels.remove, `${labels.confirmRemoveImage} ${item.name}`, () => removeImage(item))
      }
      async function removeMachine(item) {
        if (!enabled.value) {
          error.value = labels.needEnabled
          return
        }
        busy.value = `remove-${item.name}`
        error.value = ''
        try {
          const result = await props.host.invoke('remove', { name: item.name, purge: false })
          if (result && result.error) error.value = result.error
          else message.success(labels.removed)
          await syncAfterAction(!result?.error)
        } catch (reason) {
          error.value = reason instanceof Error ? reason.message : String(reason)
        } finally {
          busy.value = ''
        }
      }
      async function removeImage(item) {
        if (!enabled.value) {
          error.value = labels.needEnabled
          return
        }
        busy.value = `remove_image-${item.name}`
        error.value = ''
        try {
          const result = await props.host.invoke('remove_image', { name: item.name })
          const failed = result && result.ok === false && result.error
          if (failed) error.value = result.error
          else message.success(labels.imageRemoved)
          await syncAfterAction(!failed)
        } catch (reason) {
          error.value = reason instanceof Error ? reason.message : String(reason)
        } finally {
          busy.value = ''
        }
      }
      async function invoke(method, item) {
        if ((method === 'start' && item.state === 'running') || (method === 'stop' && item.state !== 'running')) return
        const name = item.name.trim()
        if (!namePattern.test(name) || busy.value) return
        if (!enabled.value) {
          error.value = labels.needEnabled
          return
        }
        busy.value = `${method}-${name}`
        error.value = ''
        try {
          const result = await props.host.invoke(method, { name })
          const failed = result && result.ok === false && result.error
          if (failed) error.value = result.error
          else if (result && result.warning) error.value = result.warning
          await syncAfterAction(!failed)
        } catch (reason) {
          error.value = reason instanceof Error ? reason.message : String(reason)
        } finally {
          busy.value = ''
        }
      }
      function openTerminal(item) {
        const name = item.name.trim()
        if (!namePattern.test(name)) return
        if (!enabled.value) {
          error.value = labels.needEnabled
          return
        }
        if (!runtime.toolbox?.openWindow || !runtime.xterm || typeof runtime.xterm.load !== 'function') {
          error.value = labels.needXterm
          return
        }
        try {
          runtime.toolbox.openWindow(props.host, `terminal-${name}`, {
            component: ContainerTerminal,
            props: {
              name, initialShell: selectedShells.get(name) || '/bin/sh',
              onShellChoice: shell => { selectedShells.set(name, shell) },
            },
            styles: definition.styles,
          })
        } catch (reason) {
          error.value = reason instanceof Error ? reason.message : labels.needXterm
        }
      }

      onMounted(reloadAll)
      watch(enabled, (value) => {
        if (!value) { logsName.value = ''; activeMenu.value = ''; closeStream() }
        else reloadAll()
      })
      onBeforeUnmount(closeStream)

      function field(label, control) {
        return h('label', { class: 'cm-field' }, [h('span', label), control])
      }
      function listPanel(loading, children) {
        return h(NSpin, { show: loading }, { default: () => h('article', { class: 'cm-list', 'aria-busy': loading }, children) })
      }
      function pullBlock(name) {
        const pull = pullStatus(name)
        if (!pull || pull.state === 'idle' || pull.state === 'done') return null
        return h('div', { class: 'cm-pull' }, [
          h(NProgress, { percentage: Math.max(0, Math.min(100, Number(pull.percent) || 0)), processing: pullActive(pull), status: pullBarStatus(pull), showIndicator: true }),
          h('small', pullLabel(pull)),
        ])
      }
      function actionMenu(id, name, options, select, loading) {
        return h(NDropdown, {
          trigger: 'click',
          placement: 'bottom-end',
          show: activeMenu.value === id,
          options,
          'onUpdate:show': value => { if (value) activeMenu.value = id; else if (activeMenu.value === id) activeMenu.value = '' },
          onSelect: key => {
            const option = options.find(item => item.key === key)
            if (!option || option.disabled) return
            activeMenu.value = ''
            select(key)
          },
        }, {
          default: () => h(NButton, {
            class: 'cm-actions-button',
            size: 'small',
            loading,
            disabled: !enabled.value,
            'aria-label': `${labels.actions} · ${name}`,
            'aria-haspopup': 'menu',
            'aria-expanded': activeMenu.value === id,
          }, { default: () => h('span', { class: 'cm-menu-label' }, [labels.actions, h(runtime.icons.ChevronDown, { size: 12, 'aria-hidden': true })]) }),
        })
      }
      function containerActions(item) {
        const blocked = !!busy.value || !enabled.value
        const options = [
          { key: 'start', label: labels.start, disabled: blocked || item.state === 'running' || !item.image_present || pullActive(pullStatus(item.name)) },
          { key: 'stop', label: labels.stop, disabled: blocked || item.state !== 'running' },
          { key: 'runtime-divider', type: 'divider' },
          { key: 'connect', label: labels.connect, disabled: blocked || item.state !== 'running' },
          { key: 'logs', label: labels.logs, disabled: !enabled.value },
          { key: 'edit', label: labels.edit, disabled: blocked },
          { key: 'delete-divider', type: 'divider' },
          { key: 'remove', label: () => h(NText, { type: 'error' }, { default: () => labels.remove }), disabled: blocked },
        ]
        return actionMenu(`container-${item.name}`, item.name, options, key => {
          if (key === 'start' || key === 'stop') void invoke(key, item)
          else if (key === 'connect') openTerminal(item)
          else if (key === 'logs') logsName.value = item.name
          else if (key === 'edit') openEdit(item)
          else if (key === 'remove') confirmRemove(item)
        }, ['start', 'stop', 'remove', 'update'].some(key => busy.value === `${key}-${item.name}`))
      }
      function imageActions(item) {
        const blocked = !!busy.value || !enabled.value
        return actionMenu(`image-${item.name}`, item.name, [
          { key: 'create', label: labels.createFrom, disabled: blocked || machines.value.length >= 16 || machinesLoading.value },
          { key: 'delete-divider', type: 'divider' },
          { key: 'remove', label: () => h(NText, { type: 'error' }, { default: () => labels.remove }), disabled: blocked },
        ], key => {
          if (key === 'create') openCreateFromImage(item)
          else if (key === 'remove') confirmRemoveImage(item)
        }, busy.value === `remove_image-${item.name}`)
      }

      function containerList() {
        return listPanel(machinesLoading.value, [
          machines.value.length === 0 && !machinesLoading.value
            ? h(NEmpty, { description: labels.empty }, {
              extra: () => inToolbox ? null : h(NButton, { size: 'small', type: 'primary', disabled: imagesLoading.value || !enabled.value, onClick: openCreate }, { default: () => labels.create }),
            })
            : machines.value.map((item) => h('div', { key: item.name, class: 'cm-card' }, [
              h('div', { class: 'cm-card-head' }, [
                h('div', { class: 'cm-card-summary' }, [
                  h('div', { class: 'cm-card-title' }, [
                    h('div', { class: 'cm-name' }, item.name),
                    h(NTag, { size: 'small', type: stateType(item) }, { default: () => stateLabel(item) }),
                  ]),
                  h('code', item.image || labels.imagePlaceholder),
                  h('div', { class: 'cm-meta' }, [
                    item.network === 'port-forward' ? `${labels.netForward}${item.ports ? ` ${item.ports}` : ''}` : labels.netHost,
                    item.mounts.length ? ` · ${item.mounts.length} ${labels.mounts}` : '',
                    item.cpu_quota ? ` · CPU ${item.cpu_quota}%` : '',
                    item.memory_mb ? ` · ${item.memory_mb} MiB` : '',
                  ].join('')),
                ]),
                containerActions(item),
              ]),
              pullBlock(item.name),
            ])),
        ])
      }

      return () => h('section', { class: ['cm-page', { 'cm-tool': inToolbox }] }, [
        h('header', { class: 'cm-header' }, [
          inToolbox ? null : h('h2', labels.title),
          h(NSpace, { size: 'small' }, {
            default: () => [
              h(NButton, { size: 'small', loading: machinesLoading.value || imagesLoading.value, onClick: reloadAll }, { default: () => labels.refresh }),
              !inToolbox && tab.value === 'containers'
                ? h(NButton, { type: 'primary', onClick: openCreate, disabled: machines.value.length >= 16 || machinesLoading.value || imagesLoading.value || !enabled.value }, { default: () => labels.create })
                : null,
            ],
          }),
        ]),
        error.value ? h(NAlert, { type: 'error', showIcon: false }, { default: () => error.value }) : null,
        inToolbox ? containerList() : h(NTabs, { value: tab.value, type: 'line', 'onUpdate:value': (value) => { activeMenu.value = ''; tab.value = value } }, {
          default: () => [
            h(NTabPane, { name: 'containers', tab: labels.listTitle }, {
              default: containerList,
            }),
            !inToolbox ? h(NTabPane, { name: 'images', tab: labels.imagesTitle }, {
              default: () => listPanel(imagesLoading.value, [
                h('header', { class: 'cm-tab-actions' }, [
                  h(NButton, { type: 'primary', disabled: !enabled.value, onClick: openPullImage }, { default: () => labels.pullImage }),
                ]),
                images.value.length === 0 && visibleImagePulls.value.length === 0 && !imagesLoading.value
                  ? h(NEmpty, { description: labels.emptyImages })
                  : null,
                images.value.map((item) => h('div', { key: item.name, class: 'cm-card' }, [
                  h('div', { class: 'cm-card-head' }, [
                    h('div', { class: 'cm-card-summary' }, [
                      h('div', { class: 'cm-card-title' }, [
                        h('div', { class: 'cm-name' }, item.name),
                        h(NTag, { size: 'small', type: item.used_by ? 'success' : 'default' }, { default: () => item.used_by ? labels.usedBy : labels.imageReady }),
                      ]),
                      pullStatus(item.name)?.image ? h('code', pullStatus(item.name).image) : null,
                    ]),
                    imageActions(item),
                  ]),
                  pullBlock(item.name),
                ])),
                visibleImagePulls.value.map((entry) => h('div', { key: `pull-${entry.name}`, class: 'cm-card' }, [
                  h('div', { class: 'cm-card-head' }, [
                    h('div', { class: 'cm-card-summary' }, [
                      h('div', { class: 'cm-name' }, entry.name),
                      h('code', entry.image || ''),
                    ]),
                    entry.state === 'failed'
                      ? h(NButton, { size: 'small', disabled: !!busy.value || !enabled.value, onClick: () => {
                        imageEditor.value = { name: entry.name, image: entry.image }
                        imageEditorOpen.value = true
                      } }, { default: () => labels.retry })
                      : null,
                  ]),
                  pullBlock(entry.name),
                ])),
              ]),
            }) : null,
          ],
        }),
        h(NModal, {
          show: !!logsName.value,
          'onUpdate:show': value => { if (!value) logsName.value = '' },
          preset: 'card',
          title: `${labels.logs} · ${logsName.value}`,
          style: { width: 'min(920px, 94vw)' },
        }, {
          default: () => logsName.value ? h(ContainerLogs, { key: logsName.value, host: props.host, name: logsName.value }) : null,
          footer: () => h(NButton, { onClick: () => { logsName.value = '' } }, { default: () => labels.close }),
        }),

        h(NModal, {
          show: editorOpen.value && (!inToolbox || editorMode.value === 'edit'),
          'onUpdate:show': (value) => { editorOpen.value = value },
          preset: 'card',
          title: editorMode.value === 'create' ? labels.create : labels.edit,
          style: { width: 'min(560px, 92vw)' },
        }, {
          default: () => h('div', { class: 'cm-editor' }, [
            field(labels.name, h(NInput, {
              value: editor.value.name,
              maxlength: 64,
              disabled: editorMode.value === 'edit',
              placeholder: 'web',
              'onUpdate:value': (value) => { editor.value.name = value },
            })),
            h('div', { class: 'cm-field' }, [
              h('div', { class: 'cm-field-head' }, [
                h('span', labels.image),
                editorMode.value === 'create' ? h(NSelect, {
                  class: 'cm-image-source',
                  size: 'small',
                  value: editor.value.image_source,
                  options: imageSourceOptions,
                  'aria-label': labels.imageSource,
                  'onUpdate:value': selectImageSource,
                }) : null,
              ]),
              editorMode.value === 'create' && editor.value.image_source === 'local'
                ? h(NSelect, {
                  value: editor.value.from_image || null,
                  options: imageOptions.value,
                  filterable: true,
                  disabled: imageOptions.value.length === 0,
                  placeholder: imageOptions.value.length ? labels.localImage : labels.emptyImages,
                  'aria-label': labels.localImage,
                  'onUpdate:value': selectLocalImage,
                })
                : h(NInput, {
                  value: editor.value.image,
                  maxlength: 256,
                  placeholder: labels.imagePlaceholder,
                  'aria-label': labels.image,
                  'onUpdate:value': (value) => { editor.value.image = value },
                }),
            ]),
            field(labels.command, h(NInput, {
              value: editor.value.command,
              maxlength: 1024,
              placeholder: labels.commandPlaceholder,
              'onUpdate:value': (value) => { editor.value.command = value },
            })),
            field(labels.network, h(NSelect, {
              value: editor.value.network,
              options: networkOptions,
              'onUpdate:value': (value) => { editor.value.network = value },
            })),
            h('div', { class: 'cm-resources' }, [
              field(labels.cpuQuota, h(NInputNumber, {
                value: editor.value.cpu_quota || null, min: 1, max: 6400, precision: 0, clearable: true,
                placeholder: labels.unlimited,
                'onUpdate:value': value => { editor.value.cpu_quota = value || 0 },
              })),
              field(labels.memoryLimit, h(NInputNumber, {
                value: editor.value.memory_mb || null, min: 16, max: 1048576, precision: 0, clearable: true,
                placeholder: labels.unlimited,
                'onUpdate:value': value => { editor.value.memory_mb = value || 0 },
              })),
            ]),
            h('small', { class: 'cm-resource-hint' }, labels.resourcesHint),
            editor.value.network === 'port-forward'
              ? field(labels.ports, h(NInput, {
                value: editor.value.ports,
                maxlength: 128,
                placeholder: labels.portsHint,
                'onUpdate:value': (value) => { editor.value.ports = value },
              }))
              : null,
            h('div', { class: 'cm-field' }, [
              h('span', labels.mounts),
              editor.value.mounts.map((mount) => h('div', { key: mount.id, class: 'cm-mount' }, [
                h(NInput, { value: mount.source, maxlength: 256, placeholder: labels.source, 'onUpdate:value': (value) => { mount.source = value } }),
                h(NInput, { value: mount.target, maxlength: 256, placeholder: labels.target, 'onUpdate:value': (value) => { mount.target = value } }),
                h(NCheckbox, { checked: mount.read_only, 'onUpdate:checked': (value) => { mount.read_only = value } }, { default: () => labels.readOnly }),
                h(NButton, { size: 'tiny', quaternary: true, onClick: () => { editor.value.mounts = editor.value.mounts.filter((item) => item.id !== mount.id) } }, { default: () => labels.remove }),
              ])),
              h(NButton, { size: 'small', dashed: true, disabled: editor.value.mounts.length >= 8, onClick: addMount }, { default: () => labels.addMount }),
            ]),
            editorMode.value === 'create' && editor.value.image_source === 'remote'
              ? h(NCheckbox, { checked: editor.value.pull === true, 'onUpdate:checked': (value) => { editor.value.pull = value } }, { default: () => labels.pullNow })
              : null,
          ]),
          footer: () => h(NSpace, { justify: 'end' }, {
            default: () => [
              h(NButton, { onClick: () => { editorOpen.value = false } }, { default: () => labels.cancel }),
              h(NButton, {
                type: 'primary',
                disabled: !editorValid.value,
                loading: busy.value.startsWith('create-') || busy.value.startsWith('update-'),
                onClick: commitEditor,
              }, { default: () => editorMode.value === 'create' ? labels.confirm : labels.save }),
            ],
          }),
        }),
        h(NModal, {
          show: !inToolbox && imageEditorOpen.value,
          'onUpdate:show': (value) => { imageEditorOpen.value = value },
          preset: 'card',
          title: labels.pullImage,
          style: { width: 'min(520px, 92vw)' },
        }, {
          default: () => h('div', { class: 'cm-editor' }, [
            field(labels.image, h(NInput, {
              value: imageEditor.value.image,
              maxlength: 256,
              placeholder: labels.imagePlaceholder,
              'onUpdate:value': (value) => { imageEditor.value.image = value },
            })),
            field(labels.nameOptional, h(NInput, {
              value: imageEditor.value.name,
              maxlength: 64,
              placeholder: derivedImageName.value || labels.nameHint,
              'onUpdate:value': (value) => { imageEditor.value.name = value },
            })),
          ]),
          footer: () => h(NSpace, { justify: 'end' }, {
            default: () => [
              h(NButton, { onClick: () => { imageEditorOpen.value = false } }, { default: () => labels.cancel }),
              h(NButton, {
                type: 'primary',
                disabled: !imageEditorValid.value,
                loading: busy.value.startsWith('pull_image-'),
                onClick: commitImagePull,
              }, { default: () => labels.pullImage }),
            ],
          }),
        }),
      ])
    },
  })

  const definition = {
    apiVersion: 1,
    component: Page,
    styles: [`
      .cm-page { display: grid; gap: 16px; }
      .cm-header { display: flex; justify-content: space-between; gap: 12px; align-items: flex-start; flex-wrap: wrap; }
      .cm-header h2 { margin: 0; font-size: 20px; }
      .cm-copy { margin: 6px 0 0; color: var(--n-text-color-3, #888); }
      .cm-list { display: grid; gap: 10px; padding-top: 8px; min-height: 96px; }
      .cm-tab-actions { display: flex; justify-content: flex-end; }
      .cm-card { display: grid; gap: 10px; padding: 14px; border: 1px solid var(--n-border-color, #444); border-radius: 8px; }
      .cm-card-head { display: flex; justify-content: space-between; gap: 12px; align-items: flex-start; }
      .cm-card-summary { flex: 1; min-width: 0; }
      .cm-card-title { display: flex; align-items: center; gap: 8px; flex-wrap: wrap; }
      .cm-actions-button { flex-shrink: 0; }
      .cm-menu-label { display: inline-flex; align-items: center; gap: 6px; }
      .cm-name { font-weight: 650; overflow-wrap: anywhere; }
      .cm-card code { display: block; margin-top: 4px; font-size: 12px; overflow-wrap: anywhere; }
      .cm-meta { margin-top: 4px; font-size: 12px; color: var(--n-text-color-3, #888); }
      .cm-pull { display: grid; gap: 4px; }
      .cm-pull small { color: var(--n-text-color-3, #888); overflow-wrap: anywhere; }
      .cm-term { display: flex; flex-direction: column; box-sizing: border-box; width: 100%; height: 100%; min-height: 0; padding: 10px 8px 8px; gap: 8px; color: var(--cm-terminal-foreground); background: var(--cm-terminal-background); }
      .cm-term-host { flex: 1; min-height: 0; overflow: hidden; }
      .cm-term-host .xterm { height: 100%; }
      .cm-term-hint { color: var(--cm-terminal-foreground); opacity: .76; }
      .cm-term-header, .cm-term-inline-controls { display: flex; align-items: center; gap: 6px; }
      .cm-term-shell { width: 140px; }
      .cm-term-compact-controls { display: none; }
      .cm-term-menu { display: grid; gap: 10px; width: 100%; }
      .cm-term-menu-shell { display: grid; gap: 6px; }
      .cm-term-menu-actions { display: flex; flex-wrap: wrap; align-items: center; justify-content: flex-end; gap: 6px; }
      .tool-window:has(.cm-term) { container-type: inline-size; }
      @container (max-width: 640px) {
        .cm-term-inline-controls { display: none; }
        .cm-term-compact-controls { display: flex; }
      }
      .cm-tool .cm-header { justify-content: flex-end; }
      .cm-editor { display: grid; gap: 12px; }
      .cm-field { display: grid; gap: 6px; }
      .cm-field > span { font-size: 13px; font-weight: 600; }
      .cm-field-head { display: flex; align-items: center; justify-content: space-between; gap: 12px; }
      .cm-field-head > span { font-size: 13px; font-weight: 600; }
      .cm-image-source { width: 110px; }
      .cm-mount { display: grid; gap: 6px; }
      .cm-resources { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 12px; }
      .cm-resource-hint { color: var(--n-text-color-3, #888); }
      .cm-logs { display: grid; gap: 12px; }
      .cm-log-toolbar { display: flex; justify-content: space-between; align-items: center; flex-wrap: wrap; gap: 12px; }
      .cm-log-body { box-sizing: border-box; height: min(60vh, 480px); min-height: 120px; margin: 0; padding: 10px 8px 8px; overflow: auto; white-space: pre-wrap; overflow-wrap: anywhere; color: var(--cm-terminal-foreground); background: var(--cm-terminal-background); border-radius: 8px; box-shadow: inset 0 0 0 1px color-mix(in srgb, var(--cm-terminal-foreground) 18%, transparent); font: 13px/1.3 ui-monospace, "SFMono-Regular", Menlo, Monaco, Consolas, "Liberation Mono", monospace; }
      .cm-log-body::selection, .cm-log-body *::selection { background: var(--cm-terminal-selection); }
    `],
  }
  if (inToolbox) runtime.toolbox.register('container', 'manager', definition)
  else runtime.register('container', definition)
})()
