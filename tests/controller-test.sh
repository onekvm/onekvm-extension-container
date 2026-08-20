#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT INT TERM

c++ -std=c++20 -Wall -Wextra -Wpedantic -o "$build/onekvm-container" \
  "$root/src/main.cpp" "$root/src/term.cpp"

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

if printf '%s' '{"event":"invoke","extension_id":"container","method":"start","request":{"name":"bad name"}}' |
    "$build/onekvm-container" --controller; then
  echo "invalid machine name was accepted" >&2
  exit 1
fi

if "$build/onekvm-container" --term; then
  echo "term server started without ONEKVM_EXTENSION_SOCKET" >&2
  exit 1
fi

echo "controller tests passed"
