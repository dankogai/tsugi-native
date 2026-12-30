#!/bin/sh
# Runs tsugi's golden tests as native programs: each NAME.tsugi there that is
# to run must print NAME.out, and NAME.stderr if there is one, and end with
# NAME.status or 0. Its examples are tested with them. Each runs twice, the
# second time with a collection after every 128 KiB that it makes, and all that
# is taken back wiped, so that none of it can be in use unnoticed.
#
#   sh tests/golden.sh [NAME...]
#
# TSUGI is the command of a checkout of tsugi. With TESTS=K/N it takes every
# Nth test, from the Kth on. TSUGI_COMPILE is a native tsugi compiler to build
# them with, which is faster. CC and CFLAGS are as for bin/tsugi-native, but
# for -O1.
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)

if [ "${1:-}" = --one ]; then
  name=$2
  cd "$WORK/tests"
  source=$name.tsugi
  if [ -f "$name/main.tsugi" ]; then source=$name/main.tsugi; fi
  mine=$WORK/results/$name
  fail() {
    echo "FAIL $name: $1"
    head -8 "$mine.said"
    echo "$name" >>"$WORK/failed"
    exit 0
  }
  if [ -n "${TSUGI_COMPILE:-}" ]; then
    "$TSUGI_COMPILE" build "$source" "$mine.wasm" >"$mine.said" 2>&1 ||
      fail "tsugi does not compile it"
  else
    "$TSUGI" build "$source" "$mine.wasm" >"$mine.said" 2>&1 ||
      fail "tsugi does not compile it"
  fi
  "$root/bin/tsugi-native" "$mine.wasm" "$mine.program" >"$mine.said" 2>&1 ||
    fail "it is not translated"
  set --
  if [ -f "$name.args" ]; then
    while IFS= read -r arg; do set -- "$@" "$arg"; done <"$name.args"
  fi
  input=/dev/null
  if [ -f "$name.in" ]; then input=$name.in; fi
  want=0
  if [ -f "$name.status" ]; then want=$(cat "$name.status"); fi
  errors=/dev/null
  if [ -f "$name.stderr" ]; then errors=$name.stderr; fi
  # It says which directories it is let into, and sys.out is of one alone.
  if [ "$name" = sys ]; then "$TSUGI" run "$source" <"$input" >sys.out; fi
  for step in 0 131072; do
    status=0
    TSUGI_GC_STEP=$step TSUGI_GC_CHECK=${step}000000 "$mine.program" "$@" \
      <"$input" >"$mine.out" 2>"$mine.err" || status=$?
    if ! cmp -s "$mine.out" "$name.out" || ! cmp -s "$mine.err" "$errors" ||
      [ "$status" -ne "$want" ]; then
      {
        diff "$name.out" "$mine.out" || true
        cat "$mine.err"
      } >"$mine.said" 2>&1
      fail "with a step of $step it differs, and ends with $status for $want"
    fi
  done
  echo "$name" >>"$WORK/passed"
  rm -f "$mine".*
  exit 0
fi

TSUGI=${TSUGI:-$root/../tsugi/bin/tsugi}
TSUGI=$(cd "$(dirname "$TSUGI")" && pwd)/$(basename "$TSUGI")
from=$(dirname "$(dirname "$TSUGI")")
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
CFLAGS=${CFLAGS:--O1}
export TSUGI WORK CFLAGS

cp -R "$from/stage0/tests" "$WORK/tests"
cp "$from"/examples/*.tsugi "$from"/examples/*.out "$WORK/tests/"
cp "$from"/compiler/tests/string/* "$WORK/tests/"
cp "$from"/modules/*.tsugi "$WORK/tests/modules/"
mkdir "$WORK/results" "$WORK/tests/forbidden"
chmod 555 "$WORK/tests/forbidden"
: >"$WORK/failed"
: >"$WORK/passed"

cd "$WORK/tests"
if [ $# -gt 0 ]; then
  printf '%s\n' "$@"
else
  # Those that use JavaScript, and libraries for it, are for an engine of that.
  for out in *.out; do
    name=${out%.out}
    case $name in js* | lib* | *.js | world_url | trap) continue ;; esac
    if [ -f "$name.tsugi" ] || [ -f "$name/main.tsugi" ]; then echo "$name"; fi
  done
fi | awk -v tests="${TESTS:-1/1}" '
  BEGIN { split(tests, t, "/") } (NR - 1) % t[2] == t[1] - 1' >"$WORK/names"

jobs=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)}
xargs -n 1 -P "$jobs" sh "$root/tests/golden.sh" --one <"$WORK/names"
passed=$(wc -l <"$WORK/passed")
all=$(wc -l <"$WORK/names")
echo "$((passed)) of $((all)) passed"
[ "$((passed))" -eq "$((all))" ]
