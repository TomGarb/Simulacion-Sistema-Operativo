#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
CACHE_DIR="${CI_CACHE_DIR:-${REPO_ROOT}/.ci-cache}"
COMMONS_DIR="${CI_COMMONS_DIR:-${CACHE_DIR}/so-commons-library}"
COMMONS_REPO="${CI_COMMONS_REPO:-https://github.com/sisoputnfrba/so-commons-library.git}"
COMMONS_REF="${CI_COMMONS_REF:-master}"
CSPECS_SRC="${REPO_ROOT}/scripts/ci/vendor/cspec/compat.c"
SUDO="${CI_SUDO:-sudo}"
DRY_RUN="${CI_DRY_RUN:-0}"

run() {
  if [[ "${DRY_RUN}" == "1" ]]; then
    printf '+ %q' "$@"
    printf '\n'
    return 0
  fi

  "$@"
}

install_apt_packages() {
  if [[ "${CI_SKIP_APT:-0}" == "1" ]]; then
    echo "Skipping apt dependencies (CI_SKIP_APT=1)"
    return 0
  fi

  run "${SUDO}" apt-get update
  run "${SUDO}" apt-get install -y build-essential git libreadline-dev libssl-dev
}

install_commons() {
  if [[ "${CI_SKIP_COMMONS:-0}" == "1" ]]; then
    echo "Skipping so-commons-library installation (CI_SKIP_COMMONS=1)"
    return 0
  fi

  run mkdir -p "${CACHE_DIR}"

  if [[ ! -d "${COMMONS_DIR}/.git" ]]; then
    run rm -rf "${COMMONS_DIR}"
    run git clone --depth 1 --branch "${COMMONS_REF}" "${COMMONS_REPO}" "${COMMONS_DIR}"
  fi

  run make -C "${COMMONS_DIR}" debug
  run "${SUDO}" make -C "${COMMONS_DIR}" install
}

install_cspecs() {
  if [[ "${CI_SKIP_CSPECS:-0}" == "1" ]]; then
    echo "Skipping CSpec compatibility install (CI_SKIP_CSPECS=1)"
    return 0
  fi

  run gcc -c -o "${CACHE_DIR}/compat.o" "${CSPECS_SRC}"
  run ar rcs "${CACHE_DIR}/libcspecs.a" "${CACHE_DIR}/compat.o"
  run "${SUDO}" install -d /usr/local/lib
  run "${SUDO}" install -m 0644 "${CACHE_DIR}/libcspecs.a" /usr/local/lib/libcspecs.a
}

main() {
  run mkdir -p "${CACHE_DIR}"
  install_apt_packages
  install_commons
  install_cspecs
}

main "$@"
