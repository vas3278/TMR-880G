#!/usr/bin/env bash
# Source once per CI step, before compiling. The source tree (including
# headers) must remain unchanged during this step. No persistent cache.
# Only supports the simple C compile/link commands used by the host tests.
_host_objdir=$(mktemp -d)
trap 'rm -rf "$_host_objdir"' EXIT
host_cc() {
  local src out= key obj
  local -a flags=() sources=() libs=() objects=()
  while (( $# )); do
    case "$1" in
      -o) out=${2:?missing output}; shift ;;
      *.c) sources+=("$1") ;;
      -l*) libs+=("$1") ;;
      -std=*|-O*|-W*|-D*|-f*) flags+=("$1") ;;
      *) printf 'host_cc: unsupported argument: %s\n' "$1" >&2; return 2 ;;
    esac
    shift
  done
  [[ -n "$out" && ${#sources[@]} -gt 0 ]] || return 2
  for src in "${sources[@]}"; do
    # Include the exact input path and flags; separate object for every
    # sanitizer, ABI, feature macro and optimization variant.
    key=$(printf '%s\0' "$PWD" "$src" "${flags[@]}" | sha256sum)
    obj="$_host_objdir/${key%% *}.o"
    if [[ ! -f "$obj" ]]; then
      cc "${flags[@]}" -c "$src" -o "$obj" || return
    fi
    objects+=("$obj")
  done
  cc "${flags[@]}" "${objects[@]}" "${libs[@]}" -o "$out"
}
