#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TMPDIR_BASE=$(mktemp -d /tmp/cp1-integration-XXXXXX)
PIDS_TO_KILL=()
PASSED=0
FAILED=0
TIMEOUT_SECONDS="${CI_CP1_TIMEOUT_SECONDS:-8}"

cleanup() {
  for pid in "${PIDS_TO_KILL[@]}"; do
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
  done
  rm -rf "$TMPDIR_BASE"
}
trap cleanup EXIT

reserve_port() {
  python3 -c "
import socket
s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
s.bind(('127.0.0.1', 0))
print(s.getsockname()[1])
s.close()
"
}

PORT_KM=$(reserve_port)
PORT_KS=$(reserve_port)
PORT_MS=$(reserve_port)

LOG_KM="$TMPDIR_BASE/logs/KERNEL_MEMORY.log"
LOG_KS="$TMPDIR_BASE/logs/KERNEL_SCHEDULER.log"
LOG_CPU="$TMPDIR_BASE/logs/cpu_0.log"
LOG_IO="$TMPDIR_BASE/logs/IO.log"
LOG_MS="$TMPDIR_BASE/logs/MEMORY_STICK.log"
LOG_SWAP="$TMPDIR_BASE/logs/SWAP.log"

SCRIPT_DIR="$TMPDIR_BASE/scripts"
mkdir -p "$SCRIPT_DIR"
echo "NOOP" > "$SCRIPT_DIR/init.pseudo"

cat > "$TMPDIR_BASE/km.config" <<EOF
LOG_LEVEL=DEBUG
PUERTO_ESCUCHA=$PORT_KM
SEGMENT_MAX_SIZE=1024
ALLOCATION_STRATEGY=BEST
INSTRUCTION_DELAY=0
COMPACTION_DELAY=0
SCRIPTS_BASEPATH=$SCRIPT_DIR
EOF

cat > "$TMPDIR_BASE/ks.config" <<EOF
LOG_LEVEL=DEBUG
PLANIFICATION_ALGORITHM=FIFO
QUEUES_ALGORITHMS=[FIFO]
RR_QUANTUM=1000
QUEUE_PREEMPTION=FALSE
SUSPENSION_TIMEOUT=30000
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=$PORT_KM
PUERTO_ESCUCHA=$PORT_KS
EOF

cat > "$TMPDIR_BASE/cpu.config" <<EOF
LOG_LEVEL=DEBUG
IP_KERNEL_SCHEDULER=127.0.0.1
PUERTO_KERNEL_SCHEDULER=$PORT_KS
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=$PORT_KM
EOF

cat > "$TMPDIR_BASE/io.config" <<EOF
LOG_LEVEL=DEBUG
IP_KERNEL_SCHEDULER=127.0.0.1
PUERTO_KERNEL_SCHEDULER=$PORT_KS
EOF

cat > "$TMPDIR_BASE/ms.config" <<EOF
LOG_LEVEL=DEBUG
IP_ESCUCHA=127.0.0.1
PUERTO_ESCUCHA=$PORT_MS
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=$PORT_KM
MEMORY_DELAY=0
EOF

cat > "$TMPDIR_BASE/swap.config" <<EOF
LOG_LEVEL=DEBUG
SWAP_FILE_PATH=$TMPDIR_BASE/swapfile.bin
SWAP_FILE_SIZE=512
BLOCK_SIZE=64
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=$PORT_KM
EOF

assert_log_contains() {
  local label="$1"
  local log_file="$2"
  local pattern="$3"

  if grep -q "$pattern" "$log_file" 2>/dev/null; then
    echo "PASS $label"
    PASSED=$((PASSED + 1))
  else
    echo "FAIL $label — pattern '$pattern' not found in $log_file" >&2
    if [[ -f "$log_file" ]]; then
      echo "  log contents:" >&2
      head -20 "$log_file" >&2
    else
      echo "  log file does not exist" >&2
    fi
    FAILED=$((FAILED + 1))
  fi
}

start_module() {
  local name="$1"
  shift
  "$@" &
  local pid=$!
  PIDS_TO_KILL+=("$pid")
}

wait_for_log() {
  local log_file="$1"
  local pattern="$2"
  local limit="$3"
  local elapsed=0

  while ! grep -q "$pattern" "$log_file" 2>/dev/null; do
    sleep 0.2
    elapsed=$((elapsed + 1))
    if [[ $elapsed -ge $limit ]]; then
      return 1
    fi
  done
  return 0
}

echo "=== CP1 Integration Test ==="
echo "Ports: KM=$PORT_KM  KS=$PORT_KS  MS=$PORT_MS"
echo "Temp dir: $TMPDIR_BASE"
echo ""

cd "$TMPDIR_BASE"

start_module "kernel_memory" "$REPO_ROOT/kernel_memory/bin/kernel_memory" "$TMPDIR_BASE/km.config"
if ! wait_for_log "$LOG_KM" "Servidor Kernel Memory escuchando" 25; then
  echo "FAIL kernel_memory did not start" >&2
  exit 1
fi

start_module "swap" "$REPO_ROOT/swap/bin/swap" "$TMPDIR_BASE/swap.config"
sleep 0.5

start_module "memory_stick" "$REPO_ROOT/memory_stick/bin/memory_stick" "$TMPDIR_BASE/ms.config" "256"
sleep 0.5

start_module "kernel_scheduler" "$REPO_ROOT/kernel_scheduler/bin/kernel_scheduler" "$TMPDIR_BASE/ks.config" "init.pseudo"
if ! wait_for_log "$LOG_KS" "Kernel Scheduler escuchando" 25; then
  echo "FAIL kernel_scheduler did not start" >&2
  exit 1
fi

start_module "io_sleep" "$REPO_ROOT/io/bin/io" "$TMPDIR_BASE/io.config" "SLEEP"
sleep 0.3

start_module "cpu_0" "$REPO_ROOT/cpu/bin/cpu" "$TMPDIR_BASE/cpu.config" "0"
sleep 1.5

echo ""
echo "--- Checking logs ---"

assert_log_contains "km-swap-connected"       "$LOG_KM"   "SWAP Conectado"
assert_log_contains "km-ms-connected"          "$LOG_KM"   "Memory Stick de 256 bytes Conectada"
assert_log_contains "km-ks-connected"          "$LOG_KM"   "Kernel Scheduler Conectado - FD del socket"
assert_log_contains "km-cpu-connected"         "$LOG_KM"   "CPU.*Conectada"
assert_log_contains "km-pid0-created"          "$LOG_KM"   "## PID: 0 - Proceso Creado"

assert_log_contains "ks-connected-to-km"       "$LOG_KS"   "Conectado a Kernel Memory"
assert_log_contains "ks-cpu-connected"         "$LOG_KS"   "CPU.*Conectada"
assert_log_contains "ks-io-connected"           "$LOG_KS"   "IO SLEEP Conectada"
assert_log_contains "ks-pid0-created"          "$LOG_KS"   "Se crea el proceso - Estado: NEW"

assert_log_contains "swap-connected-to-km"     "$LOG_SWAP" "Conectado a Kernel Memory"
assert_log_contains "ms-connected-to-km"       "$LOG_MS"   "Conectado a Kernel Memory"
assert_log_contains "io-connected-to-ks"       "$LOG_IO"   "Conectado a Kernel Scheduler"

assert_log_contains "cpu-connected-to-ks"      "$LOG_CPU"  "Conectado a Kernel Scheduler"
assert_log_contains "cpu-connected-to-km"      "$LOG_CPU"  "Conectado a Kernel Memory"

echo ""
echo "=== Results: $PASSED passed, $FAILED failed ==="

if [[ $FAILED -gt 0 ]]; then
  exit 1
fi
