#!/usr/bin/env bash
set -e

REPO=/home/utnso/Desktop/TP2026/tp-2026-1c-CuervosXeneizes
LOG_DIR="${REPO}/logs/pmp"

mkdir -p "${LOG_DIR}"

cleanup() {
    echo "Limpiando procesos lanzados..."
    kill ${KM_PID} ${SWAP_PID} ${MS1_PID} ${MS2_PID} ${MS3_PID} ${MS4_PID} \
         ${KS_PID} ${IO_SLEEP_PID} ${IO_STDIN_PID} ${IO_STDOUT_PID} ${CPU_PID} 2>/dev/null || true
    wait 2>/dev/null || true
    echo "Limpieza completa."
}
trap cleanup EXIT

echo "Iniciando Kernel Memory..."
cd "${REPO}/kernel_memory"
./bin/kernel_memory kernel_memory.config > "${LOG_DIR}/km_stdout.log" 2>&1 &
KM_PID=$!

sleep 3

echo "Iniciando Swap..."
cd "${REPO}/swap"
./bin/swap swap.config > "${LOG_DIR}/swap_stdout.log" 2>&1 &
SWAP_PID=$!
sleep 1

echo "Iniciando Memory Stick 1 (16 bytes)..."
cd "${REPO}/memory_stick"
./bin/memory_stick ms_1.config 16 > "${LOG_DIR}/ms_1_stdout.log" 2>&1 &
MS1_PID=$!
sleep 1

echo "Iniciando Memory Stick 2 (16 bytes)..."
./bin/memory_stick ms_2.config 16 > "${LOG_DIR}/ms_2_stdout.log" 2>&1 &
MS2_PID=$!
sleep 1

echo "Iniciando Memory Stick 3 (32 bytes)..."
./bin/memory_stick ms_3.config 32 > "${LOG_DIR}/ms_3_stdout.log" 2>&1 &
MS3_PID=$!
sleep 1

echo "Iniciando Memory Stick 4 (64 bytes)..."
./bin/memory_stick ms_4.config 64 > "${LOG_DIR}/ms_4_stdout.log" 2>&1 &
MS4_PID=$!
sleep 1

echo "Iniciando Kernel Scheduler..."
cd "${REPO}/kernel_scheduler"
./bin/kernel_scheduler kernel_scheduler.config PMP.prc > "${LOG_DIR}/ks_stdout.log" 2>&1 &
KS_PID=$!
sleep 2

echo "Iniciando IO SLEEP..."
cd "${REPO}/io"
./bin/io io.config SLEEP > "${LOG_DIR}/io_sleep_stdout.log" 2>&1 &
IO_SLEEP_PID=$!
sleep 1

echo "Iniciando IO STDIN..."
{
    printf '%s\n' AAAABBBBCCCCDDDD
    printf '%s\n' EEEEFFFFGGGGHHHH
    printf '%s\n' 1111222233334444
    printf '%s\n' 5555666677778888
    printf '%s\n' IIIIJJJJKKKKLLLL
    printf '%s\n' MMMMNNNNOOOOPPPP
    printf '%s\n' QQQQRRRRSSSSTTTT
    printf '%s\n' UUUUVVVVWWWWXXXX
} | ./bin/io io.config STDIN > "${LOG_DIR}/io_stdin_stdout.log" 2>&1 &
IO_STDIN_PID=$!
sleep 1

echo "Iniciando IO STDOUT..."
./bin/io io.config STDOUT > "${LOG_DIR}/io_stdout.log" 2>&1 &
IO_STDOUT_PID=$!
sleep 1

echo "Iniciando CPU 0..."
cd "${REPO}/cpu"
./bin/cpu cpu_0.config 0 > "${LOG_DIR}/cpu_stdout.log" 2>&1 &
CPU_PID=$!

echo "Procesos iniciados. IO STDIN recibe cadenas predefinidas de 16 caracteres."
echo "Registros en ${LOG_DIR}."

LIMIT=180
ELAPSED=0
while kill -0 ${CPU_PID} 2>/dev/null; do
    sleep 2
    ELAPSED=$((ELAPSED + 2))
    if [ ${ELAPSED} -ge ${LIMIT} ]; then
        echo "Tiempo maximo alcanzado. Se finalizan los procesos."
        break
    fi
done

echo "Ejecucion finalizada o tiempo maximo alcanzado. Revisar registros para validar PMP."
