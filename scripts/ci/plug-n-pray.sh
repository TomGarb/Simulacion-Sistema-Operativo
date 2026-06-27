#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PLUG_TESTS_DIR="${PLUG_TESTS_DIR:-${REPO_ROOT}/../plug-n-pray-pruebas}"
ARTIFACTS_ROOT="${CI_ARTIFACTS_DIR:-${REPO_ROOT}/.ci-artifacts/plug-n-pray}"

PLAN_TIMEOUT_SECONDS="${CI_PLUG_PLAN_TIMEOUT_SECONDS:-360}"
MEMORY_TIMEOUT_SECONDS="${CI_PLUG_MEMORY_TIMEOUT_SECONDS:-180}"
PLAN_INSTRUCTION_DELAY_MS="${CI_PLUG_PLAN_INSTRUCTION_DELAY_MS:-1000}"
MEMORY_INSTRUCTION_DELAY_MS="${CI_PLUG_MEMORY_INSTRUCTION_DELAY_MS:-1000}"

PIDS_TO_KILL=()
PASSED=0
FAILED=0

cleanup() {
  for pid in "${PIDS_TO_KILL[@]}"; do
    kill "${pid}" 2>/dev/null || true
  done

  for pid in "${PIDS_TO_KILL[@]}"; do
    wait "${pid}" 2>/dev/null || true
  done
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

fail_now() {
  echo "FAIL $*" >&2
  exit 1
}

assert_file_exists() {
  local path="$1"

  [[ -f "${path}" ]] || fail_now "missing required file: ${path}"
}

assert_log_contains() {
  local label="$1"
  local log_file="$2"
  local pattern="$3"

  if grep -Eq "${pattern}" "${log_file}" 2>/dev/null; then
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

assert_log_not_contains() {
  local label="$1"
  local log_file="$2"
  local pattern="$3"

  if grep -Eq "${pattern}" "${log_file}" 2>/dev/null; then
    echo "FAIL ${label} - unexpected pattern '${pattern}' found in ${log_file}" >&2
    grep -nE "${pattern}" "${log_file}" >&2 || true
    FAILED=$((FAILED + 1))
  else
    echo "PASS ${label}"
    PASSED=$((PASSED + 1))
  fi
}

assert_line_order() {
  local label="$1"
  local log_file="$2"
  shift 2

  local previous=0
  local pattern line
  for pattern in "$@"; do
    line="$(grep -nE "${pattern}" "${log_file}" 2>/dev/null | head -n 1 | cut -d: -f1 || true)"
    if [[ -z "${line}" || "${line}" -le "${previous}" ]]; then
      echo "FAIL ${label} - order broke at pattern '${pattern}' in ${log_file}" >&2
      FAILED=$((FAILED + 1))
      return
    fi
    previous="${line}"
  done

  echo "PASS ${label}"
  PASSED=$((PASSED + 1))
}

wait_for_log() {
  local log_file="$1"
  local pattern="$2"
  local timeout_seconds="$3"
  local limit=$((timeout_seconds * 5))
  local elapsed=0

  while ! grep -Eq "${pattern}" "${log_file}" 2>/dev/null; do
    sleep 0.2
    elapsed=$((elapsed + 1))
    if [[ "${elapsed}" -ge "${limit}" ]]; then
      return 1
    fi
  done

  return 0
}

wait_for_count() {
  local log_file="$1"
  local pattern="$2"
  local expected="$3"
  local timeout_seconds="$4"
  local limit=$((timeout_seconds * 5))
  local elapsed=0
  local count=0

  while true; do
    count="$(grep -Ec "${pattern}" "${log_file}" 2>/dev/null || true)"
    if [[ "${count}" -ge "${expected}" ]]; then
      return 0
    fi

    sleep 0.2
    elapsed=$((elapsed + 1))
    if [[ "${elapsed}" -ge "${limit}" ]]; then
      echo "Timed out waiting for ${expected} matches of '${pattern}' in ${log_file}; found ${count}" >&2
      return 1
    fi
  done
}

start_module() {
  local run_dir="$1"
  local name="$2"
  shift 2

  echo "Starting ${name}"
  (
    cd "${run_dir}"
    "$@"
  ) >"${run_dir}/stdout/${name}.out" 2>"${run_dir}/stdout/${name}.err" &

  local pid=$!
  PIDS_TO_KILL+=("${pid}")
}

write_common_configs() {
  local run_dir="$1"
  local scripts_dir="$2"
  local port_km="$3"
  local port_ks="$4"
  local port_ms="$5"
  local segment_max_size="$6"
  local instruction_delay="$7"
  local compaction_delay="$8"
  local planification_algorithm="$9"
  local queues_algorithms="${10}"
  local suspension_timeout="${11}"
  local memory_size="${12}"

  cat >"${run_dir}/km.config" <<EOF
LOG_LEVEL=DEBUG
PUERTO_ESCUCHA=${port_km}
SEGMENT_MAX_SIZE=${segment_max_size}
ALLOCATION_STRATEGY=BEST
INSTRUCTION_DELAY=${instruction_delay}
COMPACTION_DELAY=${compaction_delay}
SCRIPTS_BASEPATH=${scripts_dir}
EOF

  cat >"${run_dir}/ks.config" <<EOF
LOG_LEVEL=DEBUG
PLANIFICATION_ALGORITHM=${planification_algorithm}
QUEUES_ALGORITHMS=${queues_algorithms}
RR_QUANTUM=${CI_PLUG_PLAN_RR_QUANTUM:-1000}
QUEUE_PREEMPTION=${CI_PLUG_PLAN_QUEUE_PREEMPTION:-FALSE}
SUSPENSION_TIMEOUT=${suspension_timeout}
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=${port_km}
PUERTO_ESCUCHA=${port_ks}
EOF

  cat >"${run_dir}/cpu.config" <<EOF
LOG_LEVEL=DEBUG
IP_KERNEL_SCHEDULER=127.0.0.1
PUERTO_KERNEL_SCHEDULER=${port_ks}
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=${port_km}
EOF

  cat >"${run_dir}/io.config" <<EOF
LOG_LEVEL=DEBUG
IP_KERNEL_SCHEDULER=127.0.0.1
PUERTO_KERNEL_SCHEDULER=${port_ks}
EOF

  cat >"${run_dir}/ms.config" <<EOF
LOG_LEVEL=DEBUG
IP_ESCUCHA=127.0.0.1
PUERTO_ESCUCHA=${port_ms}
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=${port_km}
MEMORY_DELAY=0
EOF

  cat >"${run_dir}/swap.config" <<EOF
LOG_LEVEL=DEBUG
SWAP_FILE_PATH=${run_dir}/swapfile.bin
SWAP_FILE_SIZE=$((memory_size * 8))
BLOCK_SIZE=64
IP_KERNEL_MEMORY=127.0.0.1
PUERTO_KERNEL_MEMORY=${port_km}
EOF
}

prepare_run_dir() {
  local scenario="$1"
  local prefix="$2"
  local run_dir="${ARTIFACTS_ROOT}/${scenario}"
  local scripts_dir="${run_dir}/scripts"

  rm -rf "${run_dir}"
  mkdir -p "${scripts_dir}" "${run_dir}/stdout"

  shopt -s nullglob
  local files=("${PLUG_TESTS_DIR}/${prefix}"_*.prc)
  shopt -u nullglob
  if [[ "${#files[@]}" -eq 0 ]]; then
    fail_now "no ${prefix}_*.prc files found in ${PLUG_TESTS_DIR}"
  fi
  cp "${files[@]}" "${scripts_dir}/"

  echo "${run_dir}"
}

start_base_stack() {
  local run_dir="$1"
  local memory_size="$2"

  start_module "${run_dir}" "kernel_memory" "${REPO_ROOT}/kernel_memory/bin/kernel_memory" "${run_dir}/km.config"
  wait_for_log "${run_dir}/logs/KERNEL_MEMORY.log" "Servidor Kernel Memory escuchando" 10 ||
    fail_now "kernel_memory did not start for ${run_dir}"

  start_module "${run_dir}" "swap" "${REPO_ROOT}/swap/bin/swap" "${run_dir}/swap.config"
  sleep 0.5

  start_module "${run_dir}" "memory_stick" "${REPO_ROOT}/memory_stick/bin/memory_stick" "${run_dir}/ms.config" "${memory_size}"
  sleep 0.5
}

run_planificacion() {
  local run_dir scripts_dir port_km port_ks port_ms
  run_dir="$(prepare_run_dir "planificacion" "PLANI_PRE")"
  scripts_dir="${run_dir}/scripts"
  port_km="$(reserve_port)"
  port_ks="$(reserve_port)"
  port_ms="$(reserve_port)"
  local alg="${CI_PLUG_PLAN_ALGORITHM:-FIFO}"
  local queues="${CI_PLUG_PLAN_QUEUES:-[FIFO]}"
  local suspension="${CI_PLUG_PLAN_SUSPENSION_TIMEOUT:-60000}"

  write_common_configs "${run_dir}" "${scripts_dir}" "${port_km}" "${port_ks}" "${port_ms}" \
    128 "${PLAN_INSTRUCTION_DELAY_MS}" 2000 "${alg}" "${queues}" "${suspension}" 256

  echo ""
  echo "=== Plug-n-Pray: planificacion preliminar ==="
  echo "Ports: KM=${port_km} KS=${port_ks} MS=${port_ms}"
  echo "Artifacts: ${run_dir}"

  start_base_stack "${run_dir}" 256

  start_module "${run_dir}" "kernel_scheduler" "${REPO_ROOT}/kernel_scheduler/bin/kernel_scheduler" "${run_dir}/ks.config" "PLANI_PRE_0.prc"
  wait_for_log "${run_dir}/logs/KERNEL_SCHEDULER.log" "Kernel Scheduler escuchando" 10 ||
    fail_now "kernel_scheduler did not start for planificacion"

  start_module "${run_dir}" "io_sleep" "${REPO_ROOT}/io/bin/io" "${run_dir}/io.config" "SLEEP"
  sleep 0.3

  start_module "${run_dir}" "cpu_0" "${REPO_ROOT}/cpu/bin/cpu" "${run_dir}/cpu.config" "0"

  wait_for_count "${run_dir}/logs/KERNEL_SCHEDULER.log" "final.*SUCCESS" 6 "${PLAN_TIMEOUT_SECONDS}" || FAILED=$((FAILED + 1))

  echo ""
  echo "--- Checking planificacion logs ---"

  assert_log_contains "plan-km-swap-connected" "${run_dir}/logs/KERNEL_MEMORY.log" "SWAP Conectado"
  assert_log_contains "plan-km-ms-connected" "${run_dir}/logs/KERNEL_MEMORY.log" "Memory Stick de 256 bytes Conectada"
  assert_log_contains "plan-km-ks-connected" "${run_dir}/logs/KERNEL_MEMORY.log" "Kernel Scheduler Conectado"
  assert_log_contains "plan-km-cpu-connected" "${run_dir}/logs/KERNEL_MEMORY.log" "CPU.*Conectada"
  assert_log_contains "plan-ks-cpu-connected" "${run_dir}/logs/KERNEL_SCHEDULER.log" "CPU.*Conectada"
  assert_log_contains "plan-ks-io-sleep-connected" "${run_dir}/logs/KERNEL_SCHEDULER.log" "IO SLEEP Conectada"
  assert_log_contains "plan-io-sleep-ran" "${run_dir}/logs/IO.log" "Haciendo sleep"

  for pid in 0 1 2 3 4 5; do
    assert_log_contains "plan-km-pid-${pid}-created" "${run_dir}/logs/KERNEL_MEMORY.log" "PID: ${pid} - Proceso Creado"
    assert_log_contains "plan-ks-pid-${pid}-new" "${run_dir}/logs/KERNEL_SCHEDULER.log" "\\(${pid}\\) Se crea el proceso - Estado: NEW"
    assert_log_contains "plan-ks-pid-${pid}-success" "${run_dir}/logs/KERNEL_SCHEDULER.log" "\\(${pid}\\) final.*SUCCESS"
  done

  assert_line_order "plan-fifo-first-dispatches" "${run_dir}/logs/KERNEL_SCHEDULER.log" \
    "\\(0\\) Pasa del estado READY al estado EXEC" \
    "\\(1\\) Pasa del estado READY al estado EXEC" \
    "\\(2\\) Pasa del estado READY al estado EXEC"

  assert_log_contains "plan-cpu-init-proc" "${run_dir}/logs/cpu_0.log" "Ejecutando: INIT_PROC"
  assert_log_contains "plan-cpu-sleep" "${run_dir}/logs/cpu_0.log" "Ejecutando: SLEEP"
  assert_log_contains "plan-cpu-exit" "${run_dir}/logs/cpu_0.log" "Ejecutando: EXIT"

  local unexpected="SEG_FAULT|ERROR_MEMORIA|BSOD|CPU_DESCONECTADA|\\[ERROR\\]|No se pudo|fall[oó]"
  assert_log_not_contains "plan-ks-no-errors" "${run_dir}/logs/KERNEL_SCHEDULER.log" "${unexpected}"
  assert_log_not_contains "plan-km-no-errors" "${run_dir}/logs/KERNEL_MEMORY.log" "${unexpected}"
  assert_log_not_contains "plan-cpu-no-errors" "${run_dir}/logs/cpu_0.log" "${unexpected}"
}

run_memoria() {
  local run_dir scripts_dir port_km port_ks port_ms
  run_dir="$(prepare_run_dir "memoria" "MEMORIA_PRE")"
  scripts_dir="${run_dir}/scripts"
  port_km="$(reserve_port)"
  port_ks="$(reserve_port)"
  port_ms="$(reserve_port)"

  write_common_configs "${run_dir}" "${scripts_dir}" "${port_km}" "${port_ks}" "${port_ms}" \
    128 "${MEMORY_INSTRUCTION_DELAY_MS}" 2000 FIFO "[FIFO]" 60000 256

  echo ""
  echo "=== Plug-n-Pray: memoria preliminar ==="
  echo "Ports: KM=${port_km} KS=${port_ks} MS=${port_ms}"
  echo "Artifacts: ${run_dir}"

  start_base_stack "${run_dir}" 256

  start_module "${run_dir}" "kernel_scheduler" "${REPO_ROOT}/kernel_scheduler/bin/kernel_scheduler" "${run_dir}/ks.config" "MEMORIA_PRE_0.prc"
  wait_for_log "${run_dir}/logs/KERNEL_SCHEDULER.log" "Kernel Scheduler escuchando" 10 ||
    fail_now "kernel_scheduler did not start for memoria"

  start_module "${run_dir}" "io_sleep" "${REPO_ROOT}/io/bin/io" "${run_dir}/io.config" "SLEEP"
  sleep 0.3
  start_module "${run_dir}" "io_stdout" "${REPO_ROOT}/io/bin/io" "${run_dir}/io.config" "STDOUT"
  sleep 0.3
  start_module "${run_dir}" "io_stdin" bash -c 'printf "%s\n" "$3" | "$1" "$2" STDIN' _ "${REPO_ROOT}/io/bin/io" "${run_dir}/io.config" "ABCDEFGH"
  sleep 0.3

  start_module "${run_dir}" "cpu_0" "${REPO_ROOT}/cpu/bin/cpu" "${run_dir}/cpu.config" "0"

  wait_for_count "${run_dir}/logs/KERNEL_SCHEDULER.log" "final.*SUCCESS" 3 "${MEMORY_TIMEOUT_SECONDS}" || FAILED=$((FAILED + 1))
  wait_for_count "${run_dir}/logs/KERNEL_SCHEDULER.log" "final.*SEG_FAULT" 1 20 || FAILED=$((FAILED + 1))

  echo ""
  echo "--- Checking memoria logs ---"

  assert_log_contains "mem-km-swap-connected" "${run_dir}/logs/KERNEL_MEMORY.log" "SWAP Conectado"
  assert_log_contains "mem-km-ms-connected" "${run_dir}/logs/KERNEL_MEMORY.log" "Memory Stick de 256 bytes Conectada"
  assert_log_contains "mem-ks-cpu-connected" "${run_dir}/logs/KERNEL_SCHEDULER.log" "CPU.*Conectada"
  assert_log_contains "mem-ks-io-sleep-connected" "${run_dir}/logs/KERNEL_SCHEDULER.log" "IO SLEEP Conectada"
  assert_log_contains "mem-ks-io-stdin-connected" "${run_dir}/logs/KERNEL_SCHEDULER.log" "IO STDIN Conectada"
  assert_log_contains "mem-ks-io-stdout-connected" "${run_dir}/logs/KERNEL_SCHEDULER.log" "IO STDOUT Conectada"

  for pid in 0 1 2 3; do
    assert_log_contains "mem-km-pid-${pid}-created" "${run_dir}/logs/KERNEL_MEMORY.log" "PID: ${pid} - Proceso Creado"
  done

  assert_log_contains "mem-pid0-success" "${run_dir}/logs/KERNEL_SCHEDULER.log" "\\(0\\) final.*SUCCESS"
  assert_log_contains "mem-pre3-segfault" "${run_dir}/logs/KERNEL_SCHEDULER.log" "\\(1\\) final.*SEG_FAULT"
  assert_log_contains "mem-pre1-success" "${run_dir}/logs/KERNEL_SCHEDULER.log" "\\(2\\) final.*SUCCESS"
  assert_log_contains "mem-pre2-success" "${run_dir}/logs/KERNEL_SCHEDULER.log" "\\(3\\) final.*SUCCESS"

  assert_log_contains "mem-cpu-mem-alloc" "${run_dir}/logs/cpu_0.log" "Ejecutando: MEM_ALLOC"
  assert_log_contains "mem-cpu-mem-free" "${run_dir}/logs/cpu_0.log" "Ejecutando: MEM_FREE"
  assert_log_contains "mem-cpu-mov-in" "${run_dir}/logs/cpu_0.log" "Ejecutando: MOV_IN"
  assert_log_contains "mem-cpu-mov-out" "${run_dir}/logs/cpu_0.log" "Ejecutando: MOV_OUT"
  assert_log_contains "mem-cpu-stdin" "${run_dir}/logs/cpu_0.log" "Ejecutando: STDIN"
  assert_log_contains "mem-cpu-stdout" "${run_dir}/logs/cpu_0.log" "Ejecutando: STDOUT"
  assert_log_contains "mem-cpu-segfault" "${run_dir}/logs/cpu_0.log" "SEG_FAULT"

  assert_log_contains "mem-km-segment-created" "${run_dir}/logs/KERNEL_MEMORY.log" "Segmento Creado"
  assert_log_contains "mem-km-read" "${run_dir}/logs/KERNEL_MEMORY.log" "Lectura - Dir. Física"
  assert_log_contains "mem-km-write" "${run_dir}/logs/KERNEL_MEMORY.log" "Escritura - Dir. Física"
  assert_log_contains "mem-km-compaction-start" "${run_dir}/logs/KERNEL_MEMORY.log" "Inicio de compactación"
  assert_log_contains "mem-km-compaction-end" "${run_dir}/logs/KERNEL_MEMORY.log" "Fin de compactación"
  assert_log_contains "mem-ks-compaction-start" "${run_dir}/logs/KERNEL_SCHEDULER.log" "Inicio de compactación"
  assert_log_contains "mem-io-stdin-ran" "${run_dir}/logs/IO.log" "Ingrese 8 caracteres"
  assert_log_contains "mem-io-stdout-ran" "${run_dir}/logs/IO.log" "PID: 3"
  assert_log_contains "mem-ms-write" "${run_dir}/logs/MEMORY_STICK.log" "Escritura de"
  assert_log_contains "mem-ms-read" "${run_dir}/logs/MEMORY_STICK.log" "Lectura de"
}

main() {
  assert_file_exists "${PLUG_TESTS_DIR}/PLANI_PRE_0.prc"
  assert_file_exists "${PLUG_TESTS_DIR}/MEMORIA_PRE_0.prc"

  echo "=== Plug-n-Pray CI ==="
  echo "Tests dir: ${PLUG_TESTS_DIR}"
  echo "Artifacts: ${ARTIFACTS_ROOT}"

  make -C "${REPO_ROOT}" ci-build

  run_planificacion
  run_memoria

  echo ""
  echo "=== Plug-n-Pray results: ${PASSED} passed, ${FAILED} failed ==="
  if [[ "${FAILED}" -gt 0 ]]; then
    exit 1
  fi
}

main "$@"
