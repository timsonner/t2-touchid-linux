#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail

if [[ ${T2_PAM_TEST:-} == 1 ]]; then
  pam_dir=${T2_PAM_DIR:?}
  backup_dir=${T2_PAM_BACKUP_DIR:?}
else
  pam_dir=/etc/pam.d
  backup_dir=/var/lib/t2-touchid/pam-backups
fi

place() {
  if [[ $EUID -eq 0 ]]; then
    install -o root -g root "$@"
  else
    install "$@"
  fi
}

if [[ ${T2_PAM_TEST:-} != 1 ]]; then
  [[ $EUID -eq 0 ]] || { echo "Run with sudo." >&2; exit 1; }
  exec 9>/run/lock/t2-touchid-pam.lock
  flock -x 9
fi
source_dir=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
place -d -m 0700 "$backup_dir"

install_one() {
  local source=$2 target=$pam_dir/$1 backup=$backup_dir/$1.original
  local absent=$backup_dir/$1.absent installed=$backup_dir/$1.installed tmp
  local mode=${3:-apply} managed_before=0
  [[ -f $source ]] || { echo "Missing template: $source" >&2; exit 1; }
  [[ -e $backup || -e $absent ]] && managed_before=1
  if [[ $managed_before == 1 && -e $target && ! -e $installed ]]; then
    cmp -s -- "$target" "$source" || {
      echo "Refusing to overwrite changed PAM stack: $target" >&2
      exit 1
    }
    place -m 0600 "$target" "$installed"
  fi
  if [[ -e $installed && -e $target ]] && ! cmp -s -- "$target" "$installed"; then
    echo "Refusing to overwrite changed PAM stack: $target" >&2
    exit 1
  fi
  [[ $mode == check ]] && return
  if [[ ! -e $backup && ! -e $absent ]]; then
    if [[ -e $target ]]; then
      place -m 0600 "$target" "$backup"
    else
      place -m 0600 /dev/null "$absent"
    fi
  fi
  tmp=$(mktemp "$(dirname -- "$target")/.$1.t2.XXXXXXXXXX")
  place -m 0644 "$source" "$tmp"
  mv -f -- "$tmp" "$target"
  place -m 0600 "$source" "$installed"
}

migrate_system_auth_hook() {
  local mode=${1:-apply}
  local target=$pam_dir/system-auth backup=$backup_dir/system-auth.original
  local gate='auth [success=ignore default=1] pam_succeed_if.so quiet service = sudo'
  local hook='auth optional pam_exec.so quiet seteuid /usr/local/sbin/t2-pam-unlock'
  local legacy_hook='auth optional pam_exec.so quiet expose_authtok seteuid /usr/local/sbin/t2-pam-unlock'
  local gate_count hook_count legacy_count tmp line removed

  [[ -f $target ]] || return 0
  gate_count=$(grep -Fxc "$gate" "$target" || true)
  hook_count=$(grep -Fxc "$hook" "$target" || true)
  legacy_count=$(grep -Fxc "$legacy_hook" "$target" || true)
  if [[ $gate_count == 0 && $hook_count == 0 && $legacy_count == 0 ]]; then
    return 0
  fi
  if [[ $gate_count != 1 || $((hook_count + legacy_count)) != 1 ]]; then
    echo "Refusing to repair a partial system-auth hook automatically." >&2
    exit 1
  fi
  [[ $mode == check ]] && return 0
  if [[ ! -e $backup ]]; then
    place -m 0600 "$target" "$backup"
  fi
  tmp=$(mktemp "$pam_dir/.system-auth.t2.XXXXXX")
  trap 'rm -f -- "$tmp"' RETURN
  removed=0
  while IFS= read -r line || [[ -n $line ]]; do
    if [[ $line == "$gate" || $line == "$hook" || $line == "$legacy_hook" ]]; then
      removed=$((removed + 1))
      continue
    fi
    printf '%s\n' "$line" >>"$tmp"
  done <"$target"
  [[ $removed == 2 ]] || {
    rm -f -- "$tmp"
    echo "Refusing to alter a system-auth stack without the exact managed hook." >&2
    exit 1
  }
  if [[ $EUID -eq 0 ]]; then
    chown root:root "$tmp"
  fi
  chmod 0644 "$tmp"
  mv -f -- "$tmp" "$target"
  trap - RETURN
}

migrate_system_auth_hook check
migrate_system_auth_hook
install_one sudo "$source_dir/pam/sudo" check
if [[ -e $pam_dir/omarchy-lock-password ]]; then
  install_one omarchy-lock-password "$source_dir/pam/omarchy-lock-password" check
  install_one omarchy-lock-fingerprint "$source_dir/pam/omarchy-lock-fingerprint" check
fi

install_one sudo "$source_dir/pam/sudo"
if [[ -e $pam_dir/omarchy-lock-password ]]; then
  install_one omarchy-lock-password "$source_dir/pam/omarchy-lock-password"
  install_one omarchy-lock-fingerprint "$source_dir/pam/omarchy-lock-fingerprint"
fi
if [[ ${T2_PAM_TEST:-} != 1 ]]; then
  rm -f -- /etc/security/t2-touchid-sudo-prompt
fi

echo "PAM templates installed; originals are in $backup_dir."
echo "Keep this terminal open and validate password fallback before closing it."
