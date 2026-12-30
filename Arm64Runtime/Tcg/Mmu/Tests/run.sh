#!/bin/sh
set -eu
dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/oc-stage1.XXXXXX")
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cc -std=c11 -Wall -Wextra -Werror "$dir/../Stage1.c" "$dir/Stage1Test.c" -o "$tmp/test"
"$tmp/test"
