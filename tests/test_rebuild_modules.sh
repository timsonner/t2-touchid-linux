#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail

root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
script=$root/packaging/pacman-hook/t2-touchid-rebuild-modules
hook=$root/packaging/pacman-hook/t2-touchid-modules.hook
keep=()
trap 'rm -rf -- "${keep[@]}"' EXIT

fail() {
  printf 'FAIL: %s\n' "$*" >&2
  exit 1
}

if grep -E -n 'rmmod|modprobe' "$script"; then
  fail "rebuild script must not unload a module"
fi
grep -F 'Operation = Install' "$hook" >/dev/null
grep -F 'Operation = Upgrade' "$hook" >/dev/null
grep -F 'Type = Path' "$hook" >/dev/null
grep -F 'Target = usr/lib/modules/*/vmlinuz' "$hook" >/dev/null
grep -F 'When = PostTransaction' "$hook" >/dev/null
grep -F 'NeedsTargets' "$hook" >/dev/null
grep -F 'Exec = /usr/local/sbin/t2-touchid-rebuild-modules' "$hook" >/dev/null
grep -F '/etc/pacman.d/hooks/t2-touchid-modules.hook' "$root/install.sh" >/dev/null
grep -F '/usr/local/sbin/t2-touchid-rebuild-modules' "$root/install.sh" >/dev/null
grep -F 'rebuild-source-path' "$root/install.sh" >/dev/null
grep -F '/etc/pacman.d/hooks/t2-touchid-modules.hook' "$root/uninstall.sh" >/dev/null
grep -F '/usr/local/sbin/t2-touchid-rebuild-modules' "$root/uninstall.sh" >/dev/null
grep -F 'rebuild-source-path' "$root/uninstall.sh" >/dev/null

scratch() {
  tmp=$(mktemp -d)
  keep+=("$tmp")
  mkdir -p "$tmp/bin" "$tmp/modules"
  cat >"$tmp/bin/make" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
dir=.
while [[ $# -gt 0 ]]; do
  case $1 in
    -C) dir=$2; shift 2 ;;
    *) shift ;;
  esac
done
if [[ -f $dir/t2_sep_transport.c ]]; then
  if [[ $(cat "$dir/t2_sep_transport.c") == fail ]]; then
    printf 'transport build failed\n' >&2
    exit 1
  fi
  cp -- "$dir/t2_sep_transport.c" "$dir/t2_sep_transport.ko"
elif [[ -f $dir/applesmc.c ]]; then
  if [[ $(cat "$dir/applesmc.c") == fail ]]; then
    printf 'applesmc build failed\n' >&2
    exit 1
  fi
  cp -- "$dir/applesmc.c" "$dir/applesmc.ko"
else
  printf 'fake make: no source in %s\n' "$dir" >&2
  exit 1
fi
EOF
  cat >"$tmp/bin/depmod" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' "$*" >>"${DEPMOD_LOG:?}"
EOF
  chmod 0755 "$tmp/bin/make" "$tmp/bin/depmod"
}

write_tree() {
  local base=$1 transport=$2 applesmc=$3
  mkdir -p "$base/src" "$base/packaging/applesmc-t2-sep-boot"
  printf '%s\n' 'obj-m += t2_sep_transport.o' >"$base/src/Makefile"
  printf '%s\n' "$transport" >"$base/src/t2_sep_transport.c"
  : >"$base/src/t2_acm_lifecycle.h"
  : >"$base/src/t2_aks_protocol.h"
  : >"$base/src/t2_sep_transport_uapi.h"
  printf '%s\n' 'obj-m += applesmc.o' >"$base/packaging/applesmc-t2-sep-boot/Makefile"
  printf '%s\n' "$applesmc" >"$base/packaging/applesmc-t2-sep-boot/applesmc.c"
}

add_headers() {
  local root_dir=$1 kver=$2
  mkdir -p "$tmp/modules/$root_dir/modules/$kver/build"
  printf '%s\n' '# headers' >"$tmp/modules/$root_dir/modules/$kver/build/Makefile"
}

write_conf() {
  local project=$1 warm=$2
  cat >"$tmp/conf" <<EOF
T2_TOUCHID_PROJECT_DIR=$project
T2_TOUCHID_MBA91_WARM_SEP=$warm
EOF
}

run_rebuild() {
  DEPMOD_LOG=$tmp/depmod.log \
    PATH="$tmp/bin:$PATH" \
    T2_REBUILD_TEST=1 \
    T2_TOUCHID_CONF="$tmp/conf" \
    T2_REBUILD_SOURCE_PATH_FILE="$tmp/source-path" \
    T2_MODULES_PREFIX="$tmp/modules" \
    "$script"
}

ko_for() {
  printf '%s\n' "$tmp/modules/lib/modules/$1/updates/t2_sep_transport.ko"
}

smc_for() {
  printf '%s\n' "$tmp/modules/lib/modules/$1/updates/applesmc.ko"
}

if [[ $EUID -ne 0 ]] && "$script" </dev/null; then
  fail "a non-root production run should fail before touching the module tree"
fi

scratch
write_tree "$tmp/project" project-transport project-applesmc
write_tree "$tmp/fallback" fallback-transport fallback-applesmc
printf '%s\n' "$tmp/fallback" >"$tmp/source-path"
write_conf "$tmp/project" 1
add_headers usr/lib 6.1.0-test
: >"$tmp/depmod.log"
run_rebuild <<'EOF'
usr/lib/modules/6.1.0-test/vmlinuz
EOF
cmp -s -- "$tmp/project/src/t2_sep_transport.c" "$(ko_for 6.1.0-test)" || fail "built the fallback tree instead of T2_TOUCHID_PROJECT_DIR"
cmp -s -- "$tmp/project/packaging/applesmc-t2-sep-boot/applesmc.c" "$(smc_for 6.1.0-test)" || fail "patched applesmc was not installed"
grep -Fx -- '-a 6.1.0-test' "$tmp/depmod.log" >/dev/null || fail "depmod was not run for the built kernel"
: >"$tmp/depmod.log"
stderr=$(printf '%s\n' \
  not-a-kernel \
  /usr/lib/modules/6.1.0-test/vmlinuz \
  usr/lib/modules/9.9.9-missing/vmlinuz | run_rebuild 2>&1 >/dev/null)
[[ -f "$(ko_for 6.1.0-test)" ]] || fail "a good kernel was skipped because another target had no headers"
[[ ! -e "$(ko_for 9.9.9-missing)" ]] || fail "a kernel without headers was given a module"
grep -Fx -- '-a 6.1.0-test' "$tmp/depmod.log" >/dev/null || fail "depmod skipped the kernel that did build"
[[ $stderr == *'Skipping unrecognized kernel target'* ]] || fail "unrecognized target was not reported: $stderr"
[[ $stderr == *'No kernel headers for 9.9.9-missing'* ]] || fail "missing headers were not reported: $stderr"
stdout=$(run_rebuild </dev/null)
[[ $stdout == *'No kernel targets'* ]] || fail "empty target list was not reported: $stdout"

scratch
write_tree "$tmp/project" project-transport project-applesmc
write_tree "$tmp/fallback" fallback-transport fallback-applesmc
printf '%s\n' "$tmp/fallback" >"$tmp/source-path"
rm -- "$tmp/project/src/t2_sep_transport.c"
write_conf "$tmp/project" 0
add_headers lib 6.2.0-libheaders
: >"$tmp/depmod.log"
printf '%s\n' 'lib/modules/6.2.0-libheaders/vmlinuz' | run_rebuild
cmp -s -- "$tmp/fallback/src/t2_sep_transport.c" "$(ko_for 6.2.0-libheaders)" || fail "fallback repo path was not used"
[[ ! -e "$(smc_for 6.2.0-libheaders)" ]] || fail "applesmc was built while T2_TOUCHID_MBA91_WARM_SEP=0"

scratch
write_tree "$tmp/project" fail fail
printf '%s\n' "$tmp/nowhere" >"$tmp/source-path"
write_conf "$tmp/project" 1
add_headers usr/lib 6.3.0-fail
: >"$tmp/depmod.log"
stderr=$(run_rebuild <<<'usr/lib/modules/6.3.0-fail/vmlinuz' 2>&1 >/dev/null)
[[ $stderr == *'Failed to build t2_sep_transport'* ]] || fail "transport build failure was not reported: $stderr"
[[ $stderr == *'transport build failed'* ]] || fail "compiler output was not surfaced: $stderr"
[[ ! -e "$(ko_for 6.3.0-fail)" ]] || fail "a failed transport build was installed"
[[ ! -s $tmp/depmod.log ]] || fail "depmod ran after a failed transport build"

scratch
write_tree "$tmp/project" project-transport fail
printf '%s\n' "$tmp/nowhere" >"$tmp/source-path"
write_conf "$tmp/project" 1
add_headers usr/lib 6.4.0-smc-fail
: >"$tmp/depmod.log"
stderr=$(run_rebuild <<<'usr/lib/modules/6.4.0-smc-fail/vmlinuz' 2>&1 >/dev/null)
[[ $stderr == *'Failed to build patched applesmc'* ]] || fail "applesmc build failure was not reported: $stderr"
cmp -s -- "$tmp/project/src/t2_sep_transport.c" "$(ko_for 6.4.0-smc-fail)" || fail "transport was dropped when applesmc failed"
[[ ! -e "$(smc_for 6.4.0-smc-fail)" ]] || fail "failed applesmc module was installed"
grep -Fx -- '-a 6.4.0-smc-fail' "$tmp/depmod.log" >/dev/null || fail "depmod did not record the transport that did install"

scratch
mkdir -p "$tmp/empty"
printf '%s\n' "$tmp/missing" >"$tmp/source-path"
write_conf "$tmp/empty" 1
stderr=$(printf '%s\n' 'usr/lib/modules/6.5.0-nosource/vmlinuz' | run_rebuild 2>&1 >/dev/null)
[[ $stderr == *'module source was not found'* ]] || fail "missing source was not reported: $stderr"

printf 'rebuild module tests passed\n'
