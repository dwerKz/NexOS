#!/usr/bin/env bash
# FreeRTOS is only a comparison reference. It is never part of NexOS.
set -euo pipefail
cd "$(dirname "$0")/../.."
dest=build/_deps/freertos
[ -f "$dest/tasks.c" ] && exit 0
mkdir -p "$dest"
curl -sSfL https://codeload.github.com/FreeRTOS/FreeRTOS-Kernel/tar.gz/refs/tags/V11.1.0 |
    tar xz -C "$dest" --strip-components=1
