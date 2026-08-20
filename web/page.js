(() => {
  const runtime = window.OneKVMPluginUI.v1
  const { computed, defineComponent, h, nextTick, onBeforeUnmount, onMounted, ref, watch } = runtime.vue
  const { NAlert, NButton, NInput, NProgress, NSpace, useMessage } = runtime.naive
  const namePattern = /^[A-Za-z0-9][A-Za-z0-9_-]{0,63}$/
  const labels = runtime.i18n.createMessages({
    'zh-TW': {
      title: '容器機器',
      description: '此擴充會載入 nspawn 核心模組。OCI 拉取與機器生命週期走主機 systemd-container。終端使用宿主 xterm.js，經 session WebSocket 接到 machinectl shell。Cube 約 193 MB RAM，請只用 riscv64 小型映像。',
      host: '主機能力',
      nspawn: 'systemd-nspawn',
      importctl: 'importctl',
      machinectl: 'machinectl',
      pidNs: 'PID namespace',
      yes: '可用',
      no: '缺少',
      listTitle: '已儲存機器',
      name: '名稱',
      image: 'OCI 參照',
      namePlaceholder: 'web',
      imagePlaceholder: 'docker.io/library/alpine:latest',
      add: '新增',
      remove: '刪除',
      save: '儲存清單',
      refresh: '重新整理狀態',
      listHost: '列出主機機器',
      start: '啟動',
      stop: '停止',
      pull: '拉取',
      connect: '終端',
      disconnect: '中斷',
      termTitle: '容器終端',
      termHint: '連線後會呼叫宿主打包的 xterm.js，並透過 /api/plugins/container/term 接入機器。',
      empty: '尚未儲存機器。',
      invalid: '名稱須為字母或數字開頭，最長 64 字元。',
      duplicate: '名稱不能重複。',
      tooLarge: '清單超過 4 KiB。',
      saved: '清單已儲存。',
      pulled: '拉取已送出。',
      pulling: '正在拉取',
      pullDone: '拉取完成',
      pullFailed: '拉取失敗',
      pullIdle: '尚未開始拉取。',
      needXterm: '宿主 UI 未提供 xterm.js，請更新 OneKVM UI。',
      needEnabled: '請先啟用擴充，終端服務才會啟動。',
    },
    zh: {
      title: '容器机器',
      description: '此扩展会加载 nspawn 内核模块。OCI 拉取和机器生命周期走主机 systemd-container。终端使用宿主 xterm.js，经 session WebSocket 接到 machinectl shell。Cube 大约 193 MB RAM，请只用 riscv64 小型镜像。',
      host: '主机能力',
      nspawn: 'systemd-nspawn',
      importctl: 'importctl',
      machinectl: 'machinectl',
      pidNs: 'PID namespace',
      yes: '可用',
      no: '缺少',
      listTitle: '已保存的机器',
      name: '名称',
      image: 'OCI 引用',
      namePlaceholder: 'web',
      imagePlaceholder: 'docker.io/library/alpine:latest',
      add: '添加',
      remove: '删除',
      save: '保存列表',
      refresh: '刷新状态',
      listHost: '列出主机机器',
      start: '启动',
      stop: '停止',
      pull: '拉取',
      connect: '终端',
      disconnect: '断开',
      termTitle: '容器终端',
      termHint: '连接后会调用宿主打包的 xterm.js，并通过 /api/plugins/container/term 接入机器。',
      empty: '还没有保存机器。',
      invalid: '名称须以字母或数字开头，最长 64 字符。',
      duplicate: '名称不能重复。',
      tooLarge: '列表超过 4 KiB。',
      saved: '列表已保存。',
      pulled: '拉取已发出。',
      pulling: '正在拉取',
      pullDone: '拉取完成',
      pullFailed: '拉取失败',
      pullIdle: '还没有开始拉取。',
      needXterm: '宿主 UI 未提供 xterm.js，请更新 OneKVM UI。',
      needEnabled: '请先启用扩展，终端服务才会启动。',
    },
    en: {
      title: 'Container machines',
      description: 'This extension loads nspawn kernel modules. OCI pulls and machine lifecycle use host systemd-container. The terminal uses the host xterm.js bundle over a session WebSocket to machinectl shell. The Cube has about 193 MB RAM — use small linux/riscv64 images only.',
      host: 'Host capabilities',
      nspawn: 'systemd-nspawn',
      importctl: 'importctl',
      machinectl: 'machinectl',
      pidNs: 'PID namespace',
      yes: 'available',
      no: 'missing',
      listTitle: 'Saved machines',
      name: 'Name',
      image: 'OCI reference',
      namePlaceholder: 'web',
      imagePlaceholder: 'docker.io/library/alpine:latest',
      add: 'Add',
      remove: 'Remove',
      save: 'Save list',
      refresh: 'Refresh status',
      listHost: 'List host machines',
      start: 'Start',
      stop: 'Stop',
      pull: 'Pull',
      connect: 'Terminal',
      disconnect: 'Disconnect',
      termTitle: 'Container terminal',
      termHint: 'Connect uses the host-bundled xterm.js and /api/plugins/container/term.',
      empty: 'No machines yet.',
      invalid: 'Name must start with a letter or digit and be at most 64 characters.',
      duplicate: 'Names must be unique.',
      tooLarge: 'The list exceeds 4 KiB.',
      saved: 'List saved.',
      pulled: 'Pull requested.',
      pulling: 'Pulling',
      pullDone: 'Pull finished',
      pullFailed: 'Pull failed',
      pullIdle: 'No pull in progress.',
      needXterm: 'The host UI does not expose xterm.js. Update OneKVM UI.',
      needEnabled: 'Enable the extension first so the terminal service can start.',
    },
  })

  function parseMachines(value) {
    try {
      const parsed = JSON.parse(typeof value === 'string' ? value : '[]')
      if (!Array.isArray(parsed)) return []
      return parsed.slice(0, 16).map((item, index) => ({
        id: `${Date.now()}-${index}-${Math.random()}`,
        name: typeof item?.name === 'string' ? item.name.slice(0, 64) : '',
        image: typeof item?.image === 'string' ? item.image.slice(0, 256) : '',
      }))
    } catch (_) {
      return []
    }
  }

  function serialized(machines) {
    return JSON.stringify(machines.map(({ name, image }) => ({
      name: String(name || '').trim(),
      image: String(image || '').trim(),
    })))
  }

  function termWebSocketURL(name, cols, rows) {
    const url = new URL('/api/plugins/container/term', window.location.origin)
    url.protocol = url.protocol === 'https:' ? 'wss:' : 'ws:'
    url.searchParams.set('name', name)
    url.searchParams.set('cols', String(cols))
    url.searchParams.set('rows', String(rows))
    return url.toString()
  }

  const Page = defineComponent({
    name: 'ContainerPage',
    props: { host: { type: Object, required: true } },
    setup(props) {
      const initial = String(props.host.extension.value.settings.machines_json || '[]')
      const machines = ref(parseMachines(initial))
      const saved = ref(serialized(machines.value))
      const saving = ref(false)
      const busy = ref('')
      const error = ref('')
      const hostStatus = ref(null)
      const hostList = ref('')
      const pull = ref(null)
      const termHost = ref(null)
      const termName = ref('')
      const connecting = ref(false)
      const message = useMessage()
      const duplicates = computed(() => {
        const seen = new Set()
        const duplicate = new Set()
        for (const item of machines.value) {
          const name = item.name.trim()
          if (!name) continue
          if (seen.has(name)) duplicate.add(name)
          seen.add(name)
        }
        return duplicate
      })
      const tooLarge = computed(() => new TextEncoder().encode(serialized(machines.value)).byteLength > 4096)
      const valid = computed(() => !tooLarge.value && machines.value.length <= 16 && duplicates.value.size === 0 &&
        machines.value.every((item) => namePattern.test(item.name.trim()) && item.image.trim().length > 0 && item.image.trim().length <= 256))
      const dirty = computed(() => serialized(machines.value) !== saved.value)
      const enabled = computed(() => props.host.extension.value.enabled === true)
      const unregister = props.host.registerSettings({
        dirty,
        valid,
        showHostActions: false,
        collect: () => ({ machines_json: serialized(machines.value) }),
        reset: (settings) => {
          machines.value = parseMachines(settings.machines_json)
          saved.value = serialized(machines.value)
          error.value = ''
        },
      })

      let terminal = null
      let fitAddon = null
      let socket = null
      let resizeObserver = null
      let dataDisposable = null
      let resizeDisposable = null

      function closeTerminal() {
        dataDisposable?.dispose()
        resizeDisposable?.dispose()
        resizeObserver?.disconnect()
        if (socket && socket.readyState < WebSocket.CLOSING) socket.close()
        terminal?.dispose()
        dataDisposable = null
        resizeDisposable = null
        resizeObserver = null
        socket = null
        terminal = null
        fitAddon = null
        termName.value = ''
      }

      function sendResize() {
        if (!socket || socket.readyState !== WebSocket.OPEN || !terminal) return
        socket.send(JSON.stringify({ cols: terminal.cols, rows: terminal.rows }))
      }

      async function connectTerminal(item) {
        const name = item.name.trim()
        if (!namePattern.test(name) || connecting.value) return
        if (!enabled.value) {
          error.value = labels.needEnabled
          return
        }
        if (!runtime.xterm || typeof runtime.xterm.load !== 'function') {
          error.value = labels.needXterm
          return
        }
        connecting.value = true
        error.value = ''
        closeTerminal()
        try {
          const { Terminal, FitAddon } = await runtime.xterm.load()
          await nextTick()
          if (!termHost.value) throw new Error(labels.needXterm)
          terminal = new Terminal({
            cursorBlink: true,
            fontFamily: 'ui-monospace, "SFMono-Regular", Menlo, Monaco, Consolas, "Liberation Mono", monospace',
            fontSize: 12,
            lineHeight: 1.4,
            scrollback: 1000,
            theme: {
              background: '#11161a',
              foreground: '#c5ced5',
              cursor: '#42d2a4',
              selectionBackground: '#345d55',
            },
          })
          fitAddon = new FitAddon()
          terminal.loadAddon(fitAddon)
          terminal.open(termHost.value)
          fitAddon.fit()
          const url = termWebSocketURL(name, terminal.cols || 80, terminal.rows || 24)
          socket = new WebSocket(url)
          socket.binaryType = 'arraybuffer'
          socket.addEventListener('open', () => {
            sendResize()
            termName.value = name
          })
          socket.addEventListener('message', (event) => {
            if (!terminal) return
            if (typeof event.data === 'string') terminal.write(event.data)
            else terminal.write(new Uint8Array(event.data))
          })
          socket.addEventListener('error', () => {
            error.value = 'terminal websocket failed'
          })
          socket.addEventListener('close', () => {
            if (termName.value === name) termName.value = ''
          })
          dataDisposable = terminal.onData((data) => {
            if (socket?.readyState === WebSocket.OPEN) socket.send(new TextEncoder().encode(data))
          })
          resizeDisposable = terminal.onResize(() => sendResize())
          resizeObserver = new ResizeObserver(() => {
            fitAddon?.fit()
            sendResize()
          })
          resizeObserver.observe(termHost.value)
        } catch (reason) {
          closeTerminal()
          error.value = reason instanceof Error ? reason.message : String(reason)
        } finally {
          connecting.value = false
        }
      }

      async function refreshStatus() {
        try {
          hostStatus.value = await props.host.invoke('status', {})
        } catch (reason) {
          error.value = reason instanceof Error ? reason.message : String(reason)
        }
      }
      let pullTimer = null
      function pullActive(value) {
        return value && (value.state === 'running' || value.state === 'queued')
      }
      function stopPullPoll() {
        if (pullTimer === null) return
        window.clearInterval(pullTimer)
        pullTimer = null
      }
      async function refreshPull() {
        try {
          const result = await props.host.invoke('progress', {})
          if (result && result.ok !== false) pull.value = result
          if (pullActive(pull.value)) startPullPoll()
          else stopPullPoll()
        } catch (_) {
          stopPullPoll()
        }
      }
      function startPullPoll() {
        if (pullTimer !== null) return
        pullTimer = window.setInterval(() => { void refreshPull() }, 1000)
      }
      function pullStatus(item) {
        const current = pull.value
        if (!current || current.name !== item.name.trim()) return null
        return current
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

      onMounted(() => {
        void refreshStatus()
        void refreshPull()
      })
      watch(enabled, (value) => { if (!value) closeTerminal() })
      onBeforeUnmount(() => {
        unregister()
        closeTerminal()
        stopPullPoll()
      })

      function flag(value) {
        return value ? labels.yes : labels.no
      }

      function add() {
        if (machines.value.length >= 16) return
        machines.value.push({ id: `${Date.now()}-${Math.random()}`, name: '', image: '' })
      }
      function remove(id) {
        machines.value = machines.value.filter((item) => item.id !== id)
      }
      async function saveList() {
        if (!valid.value || saving.value || busy.value) return
        saving.value = true
        error.value = ''
        try {
          await props.host.saveSettings()
          saved.value = serialized(machines.value)
          message.success(labels.saved)
        } catch (reason) {
          error.value = reason instanceof Error ? reason.message : String(reason)
        } finally {
          saving.value = false
        }
      }
      async function invoke(method, item) {
        const name = item.name.trim()
        const image = item.image.trim()
        if (!namePattern.test(name) || busy.value) return
        busy.value = `${method}-${item.id}`
        error.value = ''
        try {
          const payload = method === 'pull' ? { name, image } : { name }
          const result = await props.host.invoke(method, payload)
          if (result && result.ok === false && result.error) {
            error.value = result.error
          } else if (method === 'pull') {
            pull.value = { name, image, state: 'queued', percent: 0, detail: labels.pulled }
            startPullPoll()
            void refreshPull()
            message.success(labels.pulled)
          }
        } catch (reason) {
          error.value = reason instanceof Error ? reason.message : String(reason)
        } finally {
          busy.value = ''
        }
      }
      async function listHost() {
        busy.value = 'list'
        error.value = ''
        try {
          const result = await props.host.invoke('list', {})
          if (result && result.ok === false) {
            error.value = result.error || labels.no
            hostList.value = ''
          } else {
            hostList.value = result?.machines || ''
          }
        } catch (reason) {
          error.value = reason instanceof Error ? reason.message : String(reason)
        } finally {
          busy.value = ''
        }
      }

      return () => h('section', { class: 'container-page' }, [
        h('h2', labels.title),
        h('p', { class: 'container-description' }, labels.description),
        error.value ? h(NAlert, { type: 'error', showIcon: false }, { default: () => error.value }) : null,
        tooLarge.value ? h(NAlert, { type: 'warning', showIcon: false }, { default: () => labels.tooLarge }) : null,
        h('article', [
          h('strong', labels.host),
          h(NSpace, { size: 'small', style: { marginTop: '8px' } }, {
            default: () => [
              h(NButton, { size: 'small', onClick: refreshStatus }, { default: () => labels.refresh }),
              h(NButton, { size: 'small', onClick: listHost, loading: busy.value === 'list' }, { default: () => labels.listHost }),
            ],
          }),
          hostStatus.value ? h('ul', [
            h('li', `${labels.nspawn}: ${flag(hostStatus.value.nspawn)}`),
            h('li', `${labels.importctl}: ${flag(hostStatus.value.importctl)}`),
            h('li', `${labels.machinectl}: ${flag(hostStatus.value.machinectl)}`),
            h('li', `${labels.pidNs}: ${flag(hostStatus.value.pid_ns)}`),
          ]) : null,
          hostList.value ? h('pre', { class: 'container-host-list' }, hostList.value) : null,
        ]),
        h('article', { class: 'container-list' }, [
          h('strong', labels.listTitle),
          machines.value.length === 0 ? h('p', labels.empty) : machines.value.map((item) =>
            h('div', { key: item.id, class: 'container-machine' }, [
              h(NInput, {
                value: item.name,
                maxlength: 64,
                placeholder: labels.namePlaceholder,
                status: item.name && !namePattern.test(item.name.trim()) ? 'error' : undefined,
                'onUpdate:value': (value) => { item.name = value },
              }),
              h(NInput, {
                value: item.image,
                maxlength: 256,
                placeholder: labels.imagePlaceholder,
                'onUpdate:value': (value) => { item.image = value },
              }),
              h(NSpace, { size: 'small' }, {
                default: () => [
                  h(NButton, { size: 'small', onClick: () => invoke('pull', item), loading: busy.value === `pull-${item.id}` || pullActive(pullStatus(item)) }, { default: () => labels.pull }),
                  h(NButton, { size: 'small', onClick: () => invoke('start', item), loading: busy.value === `start-${item.id}` }, { default: () => labels.start }),
                  h(NButton, { size: 'small', onClick: () => invoke('stop', item), loading: busy.value === `stop-${item.id}` }, { default: () => labels.stop }),
                  h(NButton, {
                    size: 'small',
                    type: termName.value === item.name.trim() ? 'primary' : 'default',
                    loading: connecting.value && termName.value === item.name.trim(),
                    onClick: () => connectTerminal(item),
                  }, { default: () => labels.connect }),
                  h(NButton, { size: 'small', type: 'error', ghost: true, onClick: () => remove(item.id) }, { default: () => labels.remove }),
                ],
              }),
              pullStatus(item) && pullStatus(item).state !== 'idle' ? h('div', { class: 'container-pull' }, [
                h(NProgress, {
                  percentage: Math.max(0, Math.min(100, Number(pullStatus(item).percent) || 0)),
                  processing: pullActive(pullStatus(item)),
                  status: pullBarStatus(pullStatus(item)),
                  showIndicator: true,
                }),
                h('small', pullLabel(pullStatus(item))),
              ]) : null,
            ]),
          ),
          duplicates.value.size ? h(NAlert, { type: 'error', showIcon: false, style: { marginTop: '8px' } }, { default: () => labels.duplicate }) : null,
          h(NSpace, { size: 'small', style: { marginTop: '12px' } }, {
            default: () => [
              h(NButton, { onClick: add, disabled: machines.value.length >= 16 }, { default: () => labels.add }),
              h(NButton, { type: 'primary', onClick: saveList, disabled: !valid.value || !dirty.value, loading: saving.value }, { default: () => labels.save }),
            ],
          }),
        ]),
        h('article', { class: 'container-term' }, [
          h('header', [
            h('strong', labels.termTitle),
            termName.value ? h(NButton, { size: 'small', onClick: closeTerminal }, { default: () => labels.disconnect }) : null,
          ]),
          h('p', { class: 'container-description' }, labels.termHint),
          h('div', { class: 'container-term-host', ref: termHost }),
        ]),
      ])
    },
  })

  runtime.register('container', {
    apiVersion: 1,
    component: Page,
    styles: [`
      .container-page { display: grid; gap: 14px; }
      .container-page h2 { margin: 0; font-size: 18px; }
      .container-description { margin: 0; color: var(--n-text-color-3, #888); }
      .container-list { margin-top: 4px; }
      .container-machine { display: grid; gap: 8px; margin-top: 12px; }
      .container-pull { display: grid; gap: 4px; }
      .container-pull small { color: var(--n-text-color-3, #888); overflow-wrap: anywhere; }
      .container-host-list { white-space: pre-wrap; font-size: 12px; }
      .container-term header { display: flex; align-items: center; justify-content: space-between; gap: 12px; }
      .container-term-host { height: 280px; padding: 8px; border: 1px solid #30363d; border-radius: 6px; background: #11161a; overflow: hidden; }
      .container-term-host .xterm { height: 100%; }
    `],
  })
})()
