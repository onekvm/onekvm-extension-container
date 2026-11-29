#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT INT TERM

c++ -std=c++20 -Wall -Wextra -Wpedantic -o "$build/onekvm-container" \
  "$root/src/main.cpp" "$root/src/term.cpp"
c++ -std=c++20 -Wall -Wextra -Wpedantic -o "$build/runtime-test" \
  "$root/tests/runtime-test.cpp" "$root/src/term.cpp"
"$build/runtime-test"
c++ -std=c++20 -Wall -Wextra -Wpedantic -o "$build/term-test" \
  "$root/tests/term-test.cpp"
"$build/term-test"

printf '%s' '{"event":"enable","extension_id":"container","enabled":true}' |
  "$build/onekvm-container" --controller | grep -q '"type":"ensure"'

printf '%s' '{"event":"disable","extension_id":"container","enabled":false}' |
  "$build/onekvm-container" --controller | grep -q '"type":"remove_all"'

printf '%s' '{"event":"invoke","extension_id":"container","method":"status"}' |
  "$build/onekvm-container" --controller | grep -q '"term":"/api/plugins/container/term"'

printf '%s' '{"event":"invoke","extension_id":"container","method":"pull","request":{"name":"web","image":"docker.io/library/alpine:latest"}}' |
  "$build/onekvm-container" --controller | grep -q '"name":"pull_web"'

ONEKVM_EXTENSION_DATA="$build" printf '%s' '{"event":"invoke","extension_id":"container","method":"progress"}' |
  "$build/onekvm-container" --controller | grep -q '"pulls":\[\]'

printf '%s' '{"event":"invoke","extension_id":"container","method":"list"}' |
  "$build/onekvm-container" --controller | grep -q '"machines":\['

ONEKVM_EXTENSION_DATA="$build" printf '%s' '{"event":"invoke","extension_id":"container","method":"list_images"}' |
  "$build/onekvm-container" --controller | grep -q '"images":\['

printf '%s' '{"event":"invoke","extension_id":"container","method":"pull_image","request":{"name":"alpine","image":"docker.io/library/alpine:latest"}}' |
  "$build/onekvm-container" --controller | grep -q '"name":"pull_alpine"'

derived=$(printf '%s' '{"event":"invoke","extension_id":"container","method":"pull_image","request":{"image":"docker.io/riscv64/alpine:latest"}}' |
  "$build/onekvm-container" --controller)
printf '%s' "$derived" | grep -q '"name":"pull_alpine"'

if printf '%s' '{"event":"invoke","extension_id":"container","method":"pull_image","request":{"image":"::"}}' |
    "$build/onekvm-container" --controller; then
  echo "undervable image name was accepted" >&2
  exit 1
fi

if printf '%s' '{"event":"invoke","extension_id":"container","method":"start","request":{"name":"bad name"}}' |
    "$build/onekvm-container" --controller; then
  echo "invalid machine name was accepted" >&2
  exit 1
fi

if printf '%s' '{"event":"invoke","extension_id":"container","method":"create","request":{"name":"Web","image":"docker.io/library/alpine:latest","network":"host","pull":false}}' |
    "$build/onekvm-container" --controller; then
  echo "uppercase machine name was accepted" >&2
  exit 1
fi

data="$build/data"
mkdir -p "$data"
export ONEKVM_EXTENSION_DATA="$data"

create=$(printf '%s' '{"event":"invoke","extension_id":"container","method":"create","request":{"name":"web","image":"docker.io/library/alpine:latest","network":"host","ports":"","mounts":[],"pull":false}}' |
  "$build/onekvm-container" --controller)
printf '%s' "$create" | grep -q '"ok":true'
printf '%s' "$create" | grep -q '"nspawn_applied":false'
test -f "$data/machines/web.json"

clone_fail=$(printf '%s' '{"event":"invoke","extension_id":"container","method":"create","request":{"name":"web2","image":"alpine","from_image":"alpine","network":"host","pull":false}}' |
  "$build/onekvm-container" --controller)
printf '%s' "$clone_fail" | grep -q '"ok":false'
test ! -f "$data/machines/web2.json"

if printf '%s' '{"event":"invoke","extension_id":"container","method":"create","request":{"name":"badmount","image":"docker.io/library/alpine:latest","network":"host","mounts":[{"source":"/tmp/../etc","target":"/data"}],"pull":false}}' |
    ONEKVM_EXTENSION_DATA="$data" "$build/onekvm-container" --controller; then
  echo "parent-directory bind mount was accepted" >&2
  exit 1
fi

queued=$(printf '%s' '{"event":"invoke","extension_id":"container","method":"pull","request":{"name":"web-1","image":"docker.io/library/alpine:latest"}}' |
  "$build/onekvm-container" --controller)
printf '%s' "$queued" | grep -q '"name":"pull_web_1"'
printf '%s' "$queued" | grep -qv 'remove_all'

removed_pull=$(printf '%s' '{"event":"invoke","extension_id":"container","method":"remove","request":{"name":"web-1","purge":true}}' |
  "$build/onekvm-container" --controller)
printf '%s' "$removed_pull" | grep -q '"type":"remove"'
printf '%s' "$removed_pull" | grep -q '"name":"pull_web_1"'
printf '%s' "$removed_pull" | grep -qv 'remove_all'

listed=$(printf '%s' '{"event":"invoke","extension_id":"container","method":"list"}' |
  "$build/onekvm-container" --controller)
printf '%s' "$listed" | grep -q '"name":"web"'
printf '%s' "$listed" | grep -q '"network":"host"'

updated=$(printf '%s' '{"event":"invoke","extension_id":"container","method":"update","request":{"name":"web","image":"docker.io/library/alpine:latest","command":"sleep infinity","network":"port-forward","ports":"8080:80","mounts":[{"source":"/tmp/data","target":"/data","read_only":true}],"pull":false}}' |
  "$build/onekvm-container" --controller)
printf '%s' "$updated" | grep -q '"ok":true'
grep -q 'port-forward' "$data/machines/web.json"
grep -q '8080:80' "$data/nspawn/web.nspawn" || grep -q 'Port=' "$data/nspawn/web.nspawn"
grep -q '^Parameters=sleep infinity$' "$data/nspawn/web.nspawn"
grep -q '^Parameters=$' "$data/nspawn/web.nspawn"
awk '/^\[/{in_exec=($0=="[Exec]")} in_exec && $0=="ResolvConf=copy-uplink"{found=1} END{exit !found}' "$data/nspawn/web.nspawn"

duplicate=$(printf '%s' '{"event":"invoke","extension_id":"container","method":"create","request":{"name":"web","image":"docker.io/library/alpine:latest","network":"host","pull":false}}' |
  "$build/onekvm-container" --controller)
printf '%s' "$duplicate" | grep -q 'already exists'

removed=$(printf '%s' '{"event":"invoke","extension_id":"container","method":"remove","request":{"name":"web","purge":true}}' |
  "$build/onekvm-container" --controller)
printf '%s' "$removed" | grep -q '"ok":true'
test ! -f "$data/machines/web.json"

legacy="$build/legacy"
mkdir -p "$legacy"
export ONEKVM_EXTENSION_DATA="$legacy"
migrated=$(printf '%s' '{"event":"invoke","extension_id":"container","method":"list","settings":{"machines_json":"[{\"name\":\"legacy\",\"image\":\"docker.io/library/alpine:latest\",\"network\":\"host\"}]"}}' |
  "$build/onekvm-container" --controller)
printf '%s' "$migrated" | grep -q '"name":"legacy"'
test ! -e "$legacy/machines"
printf '%s' '{"event":"enable","extension_id":"container","enabled":true,"settings":{"machines_json":"[{\"name\":\"legacy\",\"image\":\"docker.io/library/alpine:latest\",\"network\":\"host\"}]"}}' |
  "$build/onekvm-container" --controller >/dev/null
test -f "$legacy/machines/legacy.json"
test -f "$legacy/machines/.migrated"
printf '%s' '{"event":"invoke","extension_id":"container","method":"remove","request":{"name":"legacy","purge":true}}' |
  "$build/onekvm-container" --controller >/dev/null
resurrected=$(printf '%s' '{"event":"invoke","extension_id":"container","method":"list","settings":{"machines_json":"[{\"name\":\"legacy\",\"image\":\"docker.io/library/alpine:latest\",\"network\":\"host\"}]"}}' |
  "$build/onekvm-container" --controller)
if printf '%s' "$resurrected" | grep -q '"name":"legacy"'; then
  echo "deleted machine was resurrected from settings" >&2
  exit 1
fi
test ! -f "$legacy/machines/legacy.json"

if "$build/onekvm-container" --term; then
  echo "term server started without ONEKVM_EXTENSION_SOCKET" >&2
  exit 1
fi

echo "controller tests passed"
