#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
STRICT="${CI_STATIC_STRICT:-0}"
FAILED=0

mark_failed() {
  FAILED=1
}

run_shellcheck() {
  if ! command -v shellcheck >/dev/null 2>&1; then
    echo "SKIP shellcheck (not installed)"
    return 0
  fi

  echo "Running shellcheck"
  if ! shellcheck "${REPO_ROOT}"/scripts/ci/*.sh; then
    mark_failed
  fi
}

run_cppcheck() {
  if ! command -v cppcheck >/dev/null 2>&1; then
    echo "SKIP cppcheck (not installed)"
    return 0
  fi

  echo "Running cppcheck"
  if ! cppcheck \
      --enable=warning,style,performance,portability \
      --inline-suppr \
      --suppress=missingIncludeSystem \
      --error-exitcode=1 \
      --std=c11 \
      --quiet \
      "${REPO_ROOT}"/utils/src \
      "${REPO_ROOT}"/cpu/src \
      "${REPO_ROOT}"/io/src \
      "${REPO_ROOT}"/kernel_memory/src \
      "${REPO_ROOT}"/kernel_scheduler/src \
      "${REPO_ROOT}"/memory_stick/src \
      "${REPO_ROOT}"/swap/src; then
    mark_failed
  fi
}

run_shellcheck
run_cppcheck

if [[ "${FAILED}" -ne 0 ]]; then
  if [[ "${STRICT}" == "1" ]]; then
    echo "Static analysis found issues"
    exit 1
  fi

  echo "Static analysis found issues (advisory; CI_STATIC_STRICT=0)"
fi

exit 0
