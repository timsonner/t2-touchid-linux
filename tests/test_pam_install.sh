#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail

root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
installer=$root/tools/install-pam.sh
rollback=$root/tools/rollback-pam.sh
keep=()
trap 'rm -rf -- "${keep[@]}"' EXIT

fail() {
  printf 'FAIL: %s\n' "$*" >&2
  exit 1
}

scratch() {
  tmp=$(mktemp -d)
  keep+=("$tmp")
  mkdir -p "$tmp/pam" "$tmp/backup"
}

pam_install() {
  T2_PAM_TEST=1 T2_PAM_DIR="$1/pam" T2_PAM_BACKUP_DIR="$1/backup" "$installer"
}

pam_rollback() {
  T2_PAM_TEST=1 T2_PAM_DIR="$1/pam" T2_PAM_BACKUP_DIR="$1/backup" "$rollback"
}

write_hooked_system_auth() {
  local dest=$1 hook_line=$2
  cat >"$dest" <<EOF
auth required pam_faillock.so preauth
auth required pam_faillock.so authsucc
auth [success=ignore default=1] pam_succeed_if.so quiet service = sudo
$hook_line
account include system-auth
EOF
}

assert_hook_removed() {
  local file=$1
  if grep -F 'pam_succeed_if.so quiet service = sudo' "$file" >/dev/null; then
    fail "system-auth still has the sudo gate"
  fi
  if grep -F 't2-pam-unlock' "$file" >/dev/null; then
    fail "system-auth still has the unlock helper"
  fi
  grep -Fqx 'auth required pam_faillock.so authsucc' "$file" || fail "lost a neighboring auth line"
  grep -Fqx 'account include system-auth' "$file" || fail "lost a neighboring account line"
}

assert_sudo_hook_follows_include() {
  local file=$1
  awk '
    found && !checked {
      checked = 1
      if ($0 ~ /auth[[:space:]]+optional[[:space:]]+pam_exec\.so quiet seteuid \/usr\/local\/sbin\/t2-pam-unlock[[:space:]]*$/) {
        ok = 1
      }
    }
    $0 ~ /^auth[[:space:]]+include[[:space:]]+system-auth[[:space:]]*$/ { found = 1 }
    END { exit ok ? 0 : 1 }
  ' "$file" || fail "sudo unlock helper is not the line after auth include system-auth"
  count=$(grep -Fc 't2-pam-unlock' "$file" || true)
  [[ $count == 1 ]] || fail "sudo stack should name the unlock helper once"
}

scratch
write_hooked_system_auth "$tmp/pam/system-auth" \
  'auth optional pam_exec.so quiet seteuid /usr/local/sbin/t2-pam-unlock'
printf '%s\n' '# original sudo' 'auth include system-auth' >"$tmp/pam/sudo"
cp -- "$root/pam/omarchy-lock-password" "$tmp/pam/omarchy-lock-password"
pam_install "$tmp"
assert_hook_removed "$tmp/pam/system-auth"
assert_sudo_hook_follows_include "$tmp/pam/sudo"
[[ -f $tmp/backup/system-auth.original ]] || fail "missing system-auth backup"
grep -Fqx 'auth include system-auth' "$tmp/backup/sudo.original" || fail "sudo backup is not the previous stack"
cmp -s -- "$root/pam/omarchy-lock-password" "$tmp/pam/omarchy-lock-password" || fail "lock password stack changed"
if grep -F 't2-pam-unlock' "$tmp/pam/omarchy-lock-password" >/dev/null; then
  fail "lock password stack gained the root helper"
fi
pam_install "$tmp"
assert_hook_removed "$tmp/pam/system-auth"
assert_sudo_hook_follows_include "$tmp/pam/sudo"
printf '\n# local edit\n' >>"$tmp/pam/sudo"
before=$(cat "$tmp/pam/system-auth")
if pam_install "$tmp"; then
  fail "a locally edited sudo stack was overwritten"
fi
[[ $(cat "$tmp/pam/system-auth") == "$before" ]] || fail "failed sudo check rewrote system-auth"
grep -F '# local edit' "$tmp/pam/sudo" >/dev/null || fail "local sudo edit was discarded"

scratch
printf '%s\n' 'auth required pam_env.so' >"$tmp/pam/system-auth"
printf '%s\n' 'auth include system-auth' >"$tmp/pam/sudo"
pam_install "$tmp"
write_hooked_system_auth "$tmp/pam/system-auth" \
  'auth optional pam_exec.so quiet seteuid /usr/local/sbin/t2-pam-unlock'
printf '\n# local edit\n' >>"$tmp/pam/sudo"
if pam_install "$tmp"; then
  fail "installer accepted a locally edited sudo stack"
fi
assert_hook_removed "$tmp/pam/system-auth"
grep -F '# local edit' "$tmp/pam/sudo" >/dev/null || fail "migration discarded the local sudo edit"

scratch
write_hooked_system_auth "$tmp/pam/system-auth" \
  'auth optional pam_exec.so quiet expose_authtok seteuid /usr/local/sbin/t2-pam-unlock'
printf '%s\n' 'auth include system-auth' >"$tmp/pam/sudo"
pam_install "$tmp"
assert_hook_removed "$tmp/pam/system-auth"

scratch
cat >"$tmp/pam/system-auth" <<'EOF'
auth required pam_faillock.so authsucc
account include system-auth
EOF
cp -- "$tmp/pam/system-auth" "$tmp/pam/system-auth.before"
printf '%s\n' 'auth include system-auth' >"$tmp/pam/sudo"
pam_install "$tmp"
cmp -s -- "$tmp/pam/system-auth.before" "$tmp/pam/system-auth" || fail "untouched system-auth was rewritten"
[[ ! -e $tmp/backup/system-auth.original ]] || fail "clean system-auth was backed up as a managed hook"
assert_sudo_hook_follows_include "$tmp/pam/sudo"
pam_rollback "$tmp"
grep -Fqx 'auth include system-auth' "$tmp/pam/sudo" || fail "rollback did not restore the previous sudo stack"
if grep -F 't2-pam-unlock' "$tmp/pam/sudo" >/dev/null; then
  fail "restored sudo still has the unlock helper"
fi
[[ ! -e $tmp/backup/sudo.original ]] || fail "rollback left the sudo backup"
cmp -s -- "$tmp/pam/system-auth.before" "$tmp/pam/system-auth" || fail "rollback rewrote a clean system-auth"

scratch
printf '%s\n' 'auth required pam_env.so' >"$tmp/pam/system-auth"
pam_install "$tmp"
[[ -f $tmp/backup/sudo.absent ]] || fail "missing sudo was not recorded as absent"
[[ -f $tmp/pam/sudo ]] || fail "sudo template was not installed"
pam_rollback "$tmp"
[[ ! -e $tmp/pam/sudo ]] || fail "rollback left a sudo stack that did not exist before install"
[[ ! -e $tmp/backup/sudo.absent ]] || fail "rollback left the absent marker"

scratch
printf '%s\n' \
  'auth required pam_faillock.so authsucc' \
  'auth optional pam_exec.so quiet seteuid /usr/local/sbin/t2-pam-unlock' \
  'account include system-auth' >"$tmp/pam/system-auth"
cp -- "$tmp/pam/system-auth" "$tmp/pam/system-auth.before"
printf '%s\n' 'auth include system-auth' >"$tmp/pam/sudo"
if pam_install "$tmp"; then
  fail "partial system-auth hook was accepted"
fi
cmp -s -- "$tmp/pam/system-auth.before" "$tmp/pam/system-auth" || fail "refused migration changed system-auth"
grep -Fqx 'auth include system-auth' "$tmp/pam/sudo" || fail "refused migration changed sudo"

scratch
write_hooked_system_auth "$tmp/pam/system-auth" \
  'auth optional pam_exec.so quiet seteuid /usr/local/sbin/t2-pam-unlock'
printf '%s\n' 'auth optional pam_exec.so quiet seteuid /usr/local/sbin/t2-pam-unlock' >>"$tmp/pam/system-auth"
cp -- "$tmp/pam/system-auth" "$tmp/pam/system-auth.before"
printf '%s\n' 'auth include system-auth' >"$tmp/pam/sudo"
if pam_install "$tmp"; then
  fail "duplicated system-auth hook was accepted"
fi
cmp -s -- "$tmp/pam/system-auth.before" "$tmp/pam/system-auth" || fail "duplicated hook changed system-auth"

scratch
printf '%s\n' '# original sudo' >"$tmp/pam/sudo"
write_hooked_system_auth "$tmp/pam/system-auth" \
  'auth optional pam_exec.so quiet seteuid /usr/local/sbin/t2-pam-unlock'
pam_install "$tmp"
pam_rollback "$tmp"
grep -Fqx '# original sudo' "$tmp/pam/sudo" || fail "rollback did not restore sudo"
if grep -F 't2-pam-unlock' "$tmp/pam/sudo" >/dev/null; then
  fail "restored sudo still unlocks keybags"
fi
assert_hook_removed "$tmp/pam/system-auth"
[[ ! -e $tmp/backup/system-auth.original ]] || fail "rollback left the migrated system-auth backup"

scratch
write_hooked_system_auth "$tmp/pam/system-auth" \
  'auth optional pam_exec.so quiet seteuid /usr/local/sbin/t2-pam-unlock'
printf '%s\n' 'managed' >"$tmp/backup/system-auth.original"
pam_rollback "$tmp"
assert_hook_removed "$tmp/pam/system-auth"
[[ ! -e $tmp/backup/system-auth.original ]] || fail "rollback left a system-auth backup after stripping"

printf 'pam install tests passed\n'
