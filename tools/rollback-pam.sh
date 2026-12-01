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

restored=0
for name in sudo omarchy-lock-password omarchy-lock-fingerprint; do
  backup=$backup_dir/$name.original
  absent=$backup_dir/$name.absent
  installed=$backup_dir/$name.installed
  target=$pam_dir/$name
  if [[ -e $installed && -e $target ]] && ! cmp -s -- "$target" "$installed"; then
    echo "Refusing to overwrite changed PAM stack: $target" >&2
    exit 1
  fi
  if [[ -f $backup ]]; then
    tmp=$(mktemp "$pam_dir/.$name.t2.XXXXXX")
    place -m 0644 "$backup" "$tmp"
    mv -f -- "$tmp" "$target"
    rm -f -- "$backup" "$absent" "$installed"
    restored=1
  elif [[ -f $absent ]]; then
    rm -f -- "$target"
    rm -f -- "$absent" "$installed"
    restored=1
  fi
done

target=$pam_dir/system-auth
backup=$backup_dir/system-auth.original
gate='auth [success=ignore default=1] pam_succeed_if.so quiet service = sudo'
hook='auth optional pam_exec.so quiet seteuid /usr/local/sbin/t2-pam-unlock'
legacy_hook='auth optional pam_exec.so quiet expose_authtok seteuid /usr/local/sbin/t2-pam-unlock'
if [[ -f $backup ]]; then
  [[ -f $target ]] || {
    echo "Refusing to alter a system-auth stack without the exact managed hook." >&2
    exit 1
  }
  gate_count=$(grep -Fxc "$gate" "$target" || true)
  hook_count=$(grep -Fxc "$hook" "$target" || true)
  legacy_count=$(grep -Fxc "$legacy_hook" "$target" || true)
  if [[ $gate_count == 0 && $hook_count == 0 && $legacy_count == 0 ]]; then
    rm -f -- "$backup"
    restored=1
  elif [[ $gate_count == 1 && $((hook_count + legacy_count)) == 1 ]]; then
    tmp=$(mktemp "$pam_dir/.system-auth.t2.XXXXXX")
    trap 'rm -f -- "$tmp"' EXIT
    removed=0
    while IFS= read -r line || [[ -n $line ]]; do
      if [[ $line == "$gate" || $line == "$hook" || $line == "$legacy_hook" ]]; then
        removed=$((removed + 1))
      else
        printf '%s\n' "$line" >>"$tmp"
      fi
    done <"$target"
    [[ $removed == 2 ]] || {
      echo "Refusing to alter a system-auth stack without the exact managed hook." >&2
      exit 1
    }
    if [[ $EUID -eq 0 ]]; then
      chown root:root "$tmp"
    fi
    chmod 0644 "$tmp"
    mv -f -- "$tmp" "$target"
    rm -f -- "$backup"
    trap - EXIT
    restored=1
  else
    echo "Refusing to alter a system-auth stack without the exact managed hook." >&2
    exit 1
  fi
fi
[[ $restored == 1 ]] || { echo "No PAM backups found." >&2; exit 1; }
if [[ ${T2_PAM_TEST:-} != 1 ]]; then
  rm -f -- /etc/security/t2-touchid-sudo-prompt
fi
echo "Original PAM files restored."
