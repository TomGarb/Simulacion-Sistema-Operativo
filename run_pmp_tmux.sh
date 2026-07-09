#!/usr/bin/env bash
set -e

REPO="/home/utnso/Desktop/TP2026/tp-2026-1c-CuervosXeneizes"
LOG_DIR="${REPO}/logs/pmp_run"
CAPTURED_DIR="${LOG_DIR}/captured"

mkdir -p "${LOG_DIR}"
mkdir -p "${CAPTURED_DIR}"

echo "Cleaning up previous execution..."
tmux kill-session -t pmp_test 2>/dev/null || true
rm -f "${REPO}/logs"/*.log
rm -f "${LOG_DIR}"/*.log
rm -f "${CAPTURED_DIR}"/*.log

echo "Starting Kernel Memory..."
tmux new-session -d -s pmp_test -n "KM" "cd ${REPO} && ./kernel_memory/bin/kernel_memory pruebas_configs/4_PRUEBA_PMP/kernel_memory.config 2>&1 | tee ${LOG_DIR}/km_stdout.log"
sleep 3

echo "Starting Swap..."
tmux new-window -t pmp_test:2 -n "Swap" "cd ${REPO} && ./swap/bin/swap pruebas_configs/4_PRUEBA_PMP/swap.config 2>&1 | tee ${LOG_DIR}/swap_stdout.log"
sleep 1

echo "Starting Memory Stick 1 (16 bytes)..."
tmux new-window -t pmp_test:3 -n "MS1" "cd ${REPO} && ./memory_stick/bin/memory_stick pruebas_configs/4_PRUEBA_PMP/memory_stick_1.config 16 2>&1 | tee ${LOG_DIR}/ms_1_stdout.log"
sleep 1

echo "Starting Memory Stick 2 (16 bytes)..."
tmux new-window -t pmp_test:4 -n "MS2" "cd ${REPO} && ./memory_stick/bin/memory_stick pruebas_configs/4_PRUEBA_PMP/memory_stick_2.config 16 2>&1 | tee ${LOG_DIR}/ms_2_stdout.log"
sleep 1

echo "Starting Memory Stick 3 (32 bytes)..."
tmux new-window -t pmp_test:5 -n "MS3" "cd ${REPO} && ./memory_stick/bin/memory_stick pruebas_configs/4_PRUEBA_PMP/memory_stick_3.config 32 2>&1 | tee ${LOG_DIR}/ms_3_stdout.log"
sleep 1

echo "Starting Memory Stick 4 (64 bytes)..."
tmux new-window -t pmp_test:6 -n "MS4" "cd ${REPO} && ./memory_stick/bin/memory_stick pruebas_configs/4_PRUEBA_PMP/memory_stick_4.config 64 2>&1 | tee ${LOG_DIR}/ms_4_stdout.log"
sleep 1

echo "Starting Kernel Scheduler..."
tmux new-window -t pmp_test:7 -n "Scheduler" "cd ${REPO} && ./kernel_scheduler/bin/kernel_scheduler pruebas_configs/4_PRUEBA_PMP/kernel_scheduler.config PMP.prc 2>&1 | tee ${LOG_DIR}/ks_stdout.log"
sleep 2

echo "Starting IO SLEEP..."
tmux new-window -t pmp_test:8 -n "IO_Sleep" "cd ${REPO} && ./io/bin/io pruebas_configs/4_PRUEBA_PMP/io.config SLEEP 2>&1 | tee ${LOG_DIR}/io_sleep_stdout.log"
sleep 1

echo "Starting IO STDIN..."
tmux new-window -t pmp_test:9 -n "IO_Stdin" "cd ${REPO} && ./io/bin/io pruebas_configs/4_PRUEBA_PMP/io.config STDIN 2>&1 | tee ${LOG_DIR}/io_stdin_stdout.log"
sleep 1

echo "Starting IO STDOUT..."
tmux new-window -t pmp_test:10 -n "IO_Stdout" "cd ${REPO} && ./io/bin/io pruebas_configs/4_PRUEBA_PMP/io.config STDOUT 2>&1 | tee ${LOG_DIR}/io_stdout.log"
sleep 1

echo "Starting CPU 0..."
tmux new-window -t pmp_test:11 -n "CPU" "cd ${REPO} && ./cpu/bin/cpu pruebas_configs/4_PRUEBA_PMP/cpu.config 0 2>&1 | tee ${LOG_DIR}/cpu_stdout.log"

echo "Terminals started in tmux session 'pmp_test'."

# Start the python interact script in the background
echo "Starting interaction script to send STDIN inputs..."
python3 "${REPO}/interact_tmux.py" &
INTERACT_PID=$!

# Wait for CPU process to finish
echo "Waiting for CPU to finish execution..."
CPU_PID=""
while [ -z "${CPU_PID}" ]; do
    CPU_PID=$(pgrep -x cpu || true)
    sleep 1
done

echo "CPU PID is ${CPU_PID}. Monitoring process..."
while kill -0 "${CPU_PID}" 2>/dev/null; do
    sleep 2
done

echo "CPU has finished. Waiting 5 more seconds to let other modules finalize and log..."
sleep 5

# Capture and log tmux pane outputs for all 11 windows
echo "Capturing final terminal views..."
for i in {1..11}; do
    tmux capture-pane -p -t "pmp_test:${i}" > "${CAPTURED_DIR}/window_${i}.log" 2>/dev/null || true
done

echo "Cleaning up tmux session..."
tmux kill-session -t pmp_test 2>/dev/null || true

echo "Execution complete. Terminal logs saved in ${CAPTURED_DIR} and module logs in logs/ directory."
