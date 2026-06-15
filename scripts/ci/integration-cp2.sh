#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TMPDIR_BASE="$(mktemp -d /tmp/cp2-integration-XXXXXX)"
ARTIFACTS_DIR="${CI_ARTIFACTS_DIR:-${REPO_ROOT}/.ci-artifacts/cp2}"
TIMEOUT_SECONDS="${CI_CP2_TIMEOUT_SECONDS:-12}"
PIDS_TO_KILL=()
PASSED=0
FAILED=0

cleanup() {
  for pid in "${PIDS_TO_KILL[@]}"; do
    kill "${pid}" 2>/dev/null || true
    wait "${pid}" 2>/dev/null || true
  done

  mkdir -p "${ARTIFACTS_DIR}"
  rm -rf "${ARTIFACTS_DIR}/run"
  cp -R "${TMPDIR_BASE}" "${ARTIFACTS_DIR}/run" 2>/dev/null || true

  rm -rf "${TMPDIR_BASE}"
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

assert_log_contains() {
  local label="$1"
  local log_file="$2"
  local pattern="$3"

  if grep -q "${pattern}" "${log_file}" 2>/dev/null; then
    echo "PASS ${label}"
    PASSED=$((PASSED + 1))
  else
    echo "FAIL ${label} - pattern '${pattern}' not found in ${log_file}" >&2
    if [[ -f "${log_file}" ]]; then
      grep -n "." "${log_file}" >&2 || true
    else
      echo "  log file does not exist" >&2
    fi
    FAILED=$((FAILED + 1))
  fi
}

start_module() {
  local name="$1"
  shift
  echo "Starting ${name}"
  "$@" &
  local pid=$!
  PIDS_TO_KILL+=("${pid}")
}

wait_for_log() {
  local log_file="$1"
  local pattern="$2"
  local limit="$3"
  local elapsed=0

  while ! grep -q "${pattern}" "${log_file}" 2>/dev/null; do
    sleep 0.2
    elapsed=$((elapsed + 1))
    if [[ "${elapsed}" -ge "${limit}" ]]; then
      return 1
    fi
  done

  return 0
}

PORT_KM="$(reserve_port)"
PORT_KS="$(reserve_port)"
PORT_MS="$(reserve_port)"

LOG_KM="${TMPDIR_BASE}/logs/KERNEL_MEMORY.log"
LOG_KS="${TMPDIR_BASE}/logs/KERNEL_SCHEDULER.log"
LOG_CPU="${TMPDIR_BASE}/logs/cpu_0.log"
LOG_IO="${TMPDIR_BASE}/logs/IO.log"
LOG_MS="${TMPDIR_BASE}/logs/MEMORY_STICK.log"
LOG_SWAP="${TMPDIR_BASE}/logs/SWAP.log"
SCRIPT_DIR="${TMPDIR_BASE}/scripts"

mkdir -p "${SCRIPT_DIR}"

cat > "${SCRIPT_DIR}/init.pseudo" <<'EOF'
SET AX 4
SET BX 4
SET SI 32
SET DI 64
MEM_ALLOC 0 64
STDOUT SI AX
STDIN DI BX
MUTEX_CREATE LOCK_A
MUTEX_LOCK LOCK_A
SLEEP 20
MUTEX_UNLOCK LOCK_A
INIT_PROC child.pseudo 1
EXIT
EOF

cat > "${SCRIPT_DIR}/child.pseudo" <<'EOF'
SET AX 3
SUM AX AX
EXIT
EOF

cat > "${TMPDIR_BASE}/km.config" <<EOF
LOG_LEVEL=DEBUG
PUERTO_ESCUCHA=${PORT_KM}
SEGMENT_MAX_SIZE=1024
ALLOCATION_STRATEGY=BEST
INSTRUCTION_DELAY=5
COMPACTION_DELAY=0
SCRIPTS_BASEPATH=${SCRIPT_DIR}
EOF

cat > "${TMPDIR_BASE}/ks.config" <<EOF
LOG_LEVEL=DEBUG
PLANIFICATION_ALGORITHM=RR
QUEUES_ALGORITHMS=[FIFO]
RR_QUANTUM=100
QUEUE_PREEMPTION=FALSE
SUSPENSION_TIMEOUT=30000
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=${PORT_KM}
PUERTO_ESCUCHA=${PORT_KS}
EOF

cat > "${TMPDIR_BASE}/cpu.config" <<EOF
LOG_LEVEL=DEBUG
IP_KERNEL_SCHEDULER=127.0.0.1
PUERTO_KERNEL_SCHEDULER=${PORT_KS}
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=${PORT_KM}
EOF

cat > "${TMPDIR_BASE}/io.config" <<EOF
LOG_LEVEL=DEBUG
IP_KERNEL_SCHEDULER=127.0.0.1
PUERTO_KERNEL_SCHEDULER=${PORT_KS}
EOF

cat > "${TMPDIR_BASE}/ms.config" <<EOF
LOG_LEVEL=DEBUG
IP_ESCUCHA=127.0.0.1
PUERTO_ESCUCHA=${PORT_MS}
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=${PORT_KM}
MEMORY_DELAY=0
EOF

cat > "${TMPDIR_BASE}/swap.config" <<EOF
LOG_LEVEL=DEBUG
SWAP_FILE_PATH=${TMPDIR_BASE}/swapfile.bin
SWAP_FILE_SIZE=512
BLOCK_SIZE=64
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=${PORT_KM}
EOF

echo "=== CP2 Advisory Integration Test ==="
echo "Ports: KM=${PORT_KM} KS=${PORT_KS} MS=${PORT_MS}"
echo "Temp dir: ${TMPDIR_BASE}"
echo "Artifacts: ${ARTIFACTS_DIR}/run"

cd "${TMPDIR_BASE}"

start_module "kernel_memory" "${REPO_ROOT}/kernel_memory/bin/kernel_memory" "${TMPDIR_BASE}/km.config"
if ! wait_for_log "${LOG_KM}" "Servidor Kernel Memory escuchando" 25; then
  echo "FAIL kernel_memory did not start" >&2
  exit 1
fi

start_module "swap" "${REPO_ROOT}/swap/bin/swap" "${TMPDIR_BASE}/swap.config"
sleep 0.5

start_module "memory_stick" "${REPO_ROOT}/memory_stick/bin/memory_stick" "${TMPDIR_BASE}/ms.config" "256"
sleep 0.5

start_module "kernel_scheduler" "${REPO_ROOT}/kernel_scheduler/bin/kernel_scheduler" "${TMPDIR_BASE}/ks.config" "init.pseudo"
if ! wait_for_log "${LOG_KS}" "Kernel Scheduler escuchando" 25; then
  echo "FAIL kernel_scheduler did not start" >&2
  exit 1
fi

start_module "io_sleep" "${REPO_ROOT}/io/bin/io" "${TMPDIR_BASE}/io.config" "SLEEP"
sleep 0.3

start_module "io_stdout" "${REPO_ROOT}/io/bin/io" "${TMPDIR_BASE}/io.config" "STDOUT"
sleep 0.3

start_module "io_stdin" bash -c 'exec "$1" "$2" STDIN <<< "wxyz"' _ "${REPO_ROOT}/io/bin/io" "${TMPDIR_BASE}/io.config"
sleep 0.3

start_module "cpu_0" "${REPO_ROOT}/cpu/bin/cpu" "${TMPDIR_BASE}/cpu.config" "0"
sleep "${TIMEOUT_SECONDS}"

echo ""
echo "--- Checking CP2 logs ---"

assert_log_contains "ks-connected-to-km" "${LOG_KS}" "Conectado a Kernel Memory"
assert_log_contains "ks-cpu-connected" "${LOG_KS}" "CPU.*Conectada"
assert_log_contains "ks-io-connected" "${LOG_KS}" "IO SLEEP Conectada"
assert_log_contains "ks-io-stdout-connected" "${LOG_KS}" "IO STDOUT Conectada"
assert_log_contains "ks-io-stdin-connected" "${LOG_KS}" "IO STDIN Conectada"
assert_log_contains "km-pid0-created" "${LOG_KM}" "PID: 0 - Proceso Creado"
assert_log_contains "km-pid1-created" "${LOG_KM}" "PID: 1 - Proceso Creado"
assert_log_contains "km-segment-created" "${LOG_KM}" "PID: 0 - Segmento Creado 0 - Tamaño: 64"
assert_log_contains "km-read-mock" "${LOG_KM}" "PID: 0 - Lectura - Dir. Física: 32 - Tamaño: 4"
assert_log_contains "km-write-mock" "${LOG_KM}" "PID: 0 - Escritura - Dir. Física: 64 - Tamaño: 4"
assert_log_contains "cpu-fetch-pid0" "${LOG_CPU}" "FETCH - Program Counter"
assert_log_contains "cpu-mem-alloc" "${LOG_CPU}" "Ejecutando: MEM_ALLOC"
assert_log_contains "cpu-stdout" "${LOG_CPU}" "Ejecutando: STDOUT"
assert_log_contains "cpu-stdin" "${LOG_CPU}" "Ejecutando: STDIN"
assert_log_contains "cpu-mutex-create" "${LOG_CPU}" "Ejecutando: MUTEX_CREATE"
assert_log_contains "cpu-sleep" "${LOG_CPU}" "Ejecutando: SLEEP"
assert_log_contains "cpu-init-proc" "${LOG_CPU}" "Ejecutando: INIT_PROC"
assert_log_contains "cpu-child-set" "${LOG_CPU}" "Ejecutando: SET"
assert_log_contains "ks-mutex-taken" "${LOG_KS}" "Toma el Mutex LOCK_A"
assert_log_contains "ks-mutex-released" "${LOG_KS}" "Libera el Mutex LOCK_A"
assert_log_contains "io-started" "${LOG_IO}" "Inicio de IO"
assert_log_contains "io-finished" "${LOG_IO}" "Fin de IO"
assert_log_contains "ks-success" "${LOG_KS}" "SUCCESS"

echo ""
echo "=== CP2 advisory results: ${PASSED} passed, ${FAILED} failed ==="

if [[ "${FAILED}" -gt 0 ]]; then
  exit 1
fi
