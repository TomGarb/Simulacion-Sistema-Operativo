#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TIMEOUT_BIN="${CI_TIMEOUT_BIN:-timeout}"
TIMEOUT_SECONDS="${CI_SMOKE_TIMEOUT_SECONDS:-5}"
MEMORY_STICK_CONFIG="${REPO_ROOT}/scripts/ci/fixtures/memory_stick-smoke.config"
SMOKE_TARGETS=("$@")

if [[ ${#SMOKE_TARGETS[@]} -eq 0 ]]; then
  SMOKE_TARGETS=(utils cpu io kernel_memory kernel_scheduler memory_stick swap)
fi

assert_binary_exists() {
  local binary_path="$1"

  if [[ ! -x "${binary_path}" ]]; then
    echo "Missing binary: ${binary_path}" >&2
    return 1
  fi
}

assert_file_exists() {
  local file_path="$1"

  if [[ ! -f "${file_path}" ]]; then
    echo "Missing file: ${file_path}" >&2
    return 1
  fi
}

run_expected_failure() {
  local name="$1"
  shift

  set +e
  "${TIMEOUT_BIN}" --signal=TERM "${TIMEOUT_SECONDS}" "$@" >/dev/null 2>&1
  local status=$?
  set -e

  if [[ ${status} -eq 0 ]]; then
    echo "Smoke case '${name}' unexpectedly succeeded" >&2
    return 1
  fi

  if [[ ${status} -eq 124 || ${status} -eq 137 ]]; then
    echo "Smoke case '${name}' timed out" >&2
    return 1
  fi

  echo "PASS ${name} (exit=${status})"
}

run_target() {
  local target="$1"

  case "${target}" in
    utils)
      assert_file_exists "${REPO_ROOT}/utils/lib/libutils.a"
      echo "PASS utils-library-built"
      ;;
    cpu)
      assert_binary_exists "${REPO_ROOT}/cpu/bin/cpu"
      run_expected_failure "cpu-missing-args" "${REPO_ROOT}/cpu/bin/cpu"
      ;;
    io)
      assert_binary_exists "${REPO_ROOT}/io/bin/io"
      run_expected_failure "io-missing-args" "${REPO_ROOT}/io/bin/io"
      ;;
    kernel_memory)
      assert_binary_exists "${REPO_ROOT}/kernel_memory/bin/kernel_memory"
      run_expected_failure "kernel_memory-missing-config" "${REPO_ROOT}/kernel_memory/bin/kernel_memory"
      ;;
    kernel_scheduler)
      assert_binary_exists "${REPO_ROOT}/kernel_scheduler/bin/kernel_scheduler"
      run_expected_failure "kernel_scheduler-missing-args" "${REPO_ROOT}/kernel_scheduler/bin/kernel_scheduler"
      ;;
    memory_stick)
      assert_binary_exists "${REPO_ROOT}/memory_stick/bin/memory_stick"
      run_expected_failure "memory_stick-invalid-size" "${REPO_ROOT}/memory_stick/bin/memory_stick" "${MEMORY_STICK_CONFIG}" "0"
      ;;
    swap)
      assert_binary_exists "${REPO_ROOT}/swap/bin/swap"
      run_expected_failure "swap-missing-config" "${REPO_ROOT}/swap/bin/swap"
      ;;
    *)
      echo "Unsupported smoke target: ${target}" >&2
      return 1
      ;;
  esac
}

for target in "${SMOKE_TARGETS[@]}"; do
  run_target "${target}"
done
