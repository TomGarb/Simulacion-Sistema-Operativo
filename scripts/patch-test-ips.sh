#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'USAGE'
Uso:
  bash scripts/patch-test-ips.sh --test <carpeta-prueba> \
    --kernel-memory-ip <ip> \
    --kernel-scheduler-ip <ip> \
    --memory-stick-ip <ip>

Atajo si todos los módulos usan la misma IP:
  bash scripts/patch-test-ips.sh --test <carpeta-prueba> --all-same-ip <ip>

Ejemplos:
  bash scripts/patch-test-ips.sh --test 4_PRUEBA_PMP \
    --kernel-memory-ip 192.168.0.10 \
    --kernel-scheduler-ip 192.168.0.11 \
    --memory-stick-ip 192.168.0.12

  bash scripts/patch-test-ips.sh --test 1_PRUEBA_BASE --all-same-ip 192.168.0.10

Notas:
  - Modifica in-place los .config dentro de pruebas_configs/<carpeta-prueba>.
  - IP_ESCUCHA corresponde a la IP publicada por memory_stick.
  - No cambia puertos ni parámetros funcionales de las pruebas.
USAGE
}

die() {
  echo "ERROR: $*" >&2
  exit 1
}

test_name=""
kernel_memory_ip=""
kernel_scheduler_ip=""
memory_stick_ip=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --test)
      [[ $# -ge 2 ]] || die "Falta valor para --test"
      test_name="$2"
      shift 2
      ;;
    --kernel-memory-ip)
      [[ $# -ge 2 ]] || die "Falta valor para --kernel-memory-ip"
      kernel_memory_ip="$2"
      shift 2
      ;;
    --kernel-scheduler-ip)
      [[ $# -ge 2 ]] || die "Falta valor para --kernel-scheduler-ip"
      kernel_scheduler_ip="$2"
      shift 2
      ;;
    --memory-stick-ip)
      [[ $# -ge 2 ]] || die "Falta valor para --memory-stick-ip"
      memory_stick_ip="$2"
      shift 2
      ;;
    --all-same-ip)
      [[ $# -ge 2 ]] || die "Falta valor para --all-same-ip"
      kernel_memory_ip="$2"
      kernel_scheduler_ip="$2"
      memory_stick_ip="$2"
      shift 2
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      die "Argumento desconocido: $1"
      ;;
  esac
done

[[ -n "$test_name" ]] || die "Falta --test"
[[ -n "$kernel_memory_ip" ]] || die "Falta --kernel-memory-ip o --all-same-ip"
[[ -n "$kernel_scheduler_ip" ]] || die "Falta --kernel-scheduler-ip o --all-same-ip"
[[ -n "$memory_stick_ip" ]] || die "Falta --memory-stick-ip o --all-same-ip"

test_dir="pruebas_configs/$test_name"
[[ -d "$test_dir" ]] || die "No existe $test_dir"

replace_key() {
  local file="$1"
  local key="$2"
  local value="$3"

  if grep -q "^${key}=" "$file"; then
    sed -i "s|^${key}=.*|${key}=${value}|" "$file"
  fi
}

while IFS= read -r -d '' config_file; do
  replace_key "$config_file" "IP_KERNEL_MEMORY" "$kernel_memory_ip"
  replace_key "$config_file" "IP_KERNEL_SCHEDULER" "$kernel_scheduler_ip"
  replace_key "$config_file" "IP_ESCUCHA" "$memory_stick_ip"
done < <(find "$test_dir" -type f -name '*.config' -print0)

echo "IPs actualizadas en $test_dir"
echo "  IP_KERNEL_MEMORY=$kernel_memory_ip"
echo "  IP_KERNEL_SCHEDULER=$kernel_scheduler_ip"
echo "  IP_ESCUCHA=$memory_stick_ip"
