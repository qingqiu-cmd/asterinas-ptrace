#!/bin/sh
# SPDX-License-Identifier: MPL-2.0

set -eu

cd "$(dirname "$0")"
./tracee_openat &
pid=$!
trap 'kill "$pid" 2>/dev/null || true' EXIT INT TERM

sleep 1
./ptrace_tracer -c 2 -o /tmp/tracer.log "$pid"
cat /tmp/tracer.log
