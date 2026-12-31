#!/bin/bash
# tools/cymbalis_identity/processor/run.sh — Cymbalis's processor at REF (default origin/main) against the
# working tree's, in memory (main.cpp here): both are built as programs (CymbalisProcessorIdentity, the
# tree's processor and editor sources with main.cpp, target.cmake), REF's saves its sessions, both run every
# case (REF's sessions loaded in the session cases; REF's presets only) and print a hash per case of every
# output sample's bits, of what the editor reads and of the session saved; the two must print the same.
# Nothing is written but the two builds (in --work, else a temporary directory removed afterwards); no audio
# leaves memory.
#
#   tools/cymbalis_identity/processor/run.sh [--ref REF] [--full] [--lean] [--work DIR] [--juce DIR] [--jobs N]
#                                             [-DVAR=VALUE]... [-- RUN OPTIONS]
#
# --full: the full set (44.1 and 96 kHz, blocks of 1, 37, 64, 128 and 4096); else the reduced set (main.cpp's
# kReduced). --lean: both built without the TUNING page (CYMBALIS_WITH_TUNING=OFF): no tuning cases.
# --work: build there and keep the builds (a second run only rebuilds what changed). --juce: JUCE's source
# (FETCHCONTENT_SOURCE_DIR_JUCE) for both builds; else the working tree's build fetches it and REF's uses
# that. -D...: passed to both configures (e.g. -DCMAKE_OSX_ARCHITECTURES=arm64, a compiler launcher). After
# --: passed to both programs' run (--rate SR, --block N, --case PREFIX).
set -euo pipefail

REF=origin/main
FULL=()
TUNING=ON
WORK=""
JUCE=""
JOBS=""
CMAKE_ARGS=()
RUN_ARGS=()
while [ $# -gt 0 ]; do
  case "$1" in
    --ref) REF=$2; shift 2 ;;
    --full) FULL=(--full); shift ;;
    --lean) TUNING=OFF; shift ;;
    --work) WORK=$2; shift 2 ;;
    --juce) JUCE=$2; shift 2 ;;
    --jobs) JOBS=$2; shift 2 ;;
    -D*) CMAKE_ARGS+=("$1"); shift ;;
    --) shift; RUN_ARGS=("$@"); break ;;
    *) echo "usage: $0 [--ref REF] [--full] [--lean] [--work DIR] [--juce DIR] [--jobs N] [-DVAR=VALUE]... [-- RUN OPTIONS]" >&2; exit 2 ;;
  esac
done

ROOT=$(git rev-parse --show-toplevel)
HERE="$ROOT/tools/cymbalis_identity/processor"
if [ -z "$WORK" ]; then
  WORK=$(mktemp -d)
  trap 'rm -rf "$WORK"' EXIT
fi
mkdir -p "$WORK"
WORK=$(cd "$WORK" && pwd)
NAME=$([ "$TUNING" = ON ] && echo tuning || echo lean)

# REF's tree: its files at REF (git archive: nothing in this repository changes).
REF_SHA=$(git -C "$ROOT" rev-parse --verify "$REF^{commit}")
rm -rf "$WORK/ref-src"
mkdir -p "$WORK/ref-src"
git -C "$ROOT" archive "$REF_SHA" | tar -x -C "$WORK/ref-src"

build () { # source dir, build dir, JUCE source or ""
  local juce_arg=()
  [ -n "$3" ] && juce_arg=(-DFETCHCONTENT_SOURCE_DIR_JUCE="$3")
  cmake -S "$1" -B "$2" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCYMBALIS_WITH_TUNING=$TUNING \
    -DCMAKE_PROJECT_Cymbalis_INCLUDE="$HERE/target.cmake" ${juce_arg[@]+"${juce_arg[@]}"} ${CMAKE_ARGS[@]+"${CMAKE_ARGS[@]}"} > "$2.configure.log" 2>&1 \
    || { tail -40 "$2.configure.log"; return 1; }
  cmake --build "$2" --target CymbalisProcessorIdentity ${JOBS:+--parallel "$JOBS"} > "$2.build.log" 2>&1 \
    || { grep -E "error|FAILED" "$2.build.log" | head -40; return 1; }
}

echo "Building the working tree's processor ($NAME)..." >&2
build "$ROOT" "$WORK/test-$NAME" "$JUCE"
[ -z "$JUCE" ] && JUCE="$WORK/test-$NAME/_deps/juce-src"
echo "Building REF's processor (${REF} = ${REF_SHA:0:7}, $NAME)..." >&2
build "$WORK/ref-src" "$WORK/ref-$NAME" "$JUCE"

BIN=CymbalisProcessorIdentity_artefacts/Release/CymbalisProcessorIdentity
REF_BIN="$WORK/ref-$NAME/$BIN"
TEST_BIN="$WORK/test-$NAME/$BIN"

SESSIONS=$("$REF_BIN" save)
# REF's presets: both runs compare only those (a preset the working tree adds has nothing to match).
PRESETS=$("$REF_BIN" presets)
# A preset whose bake the working tree changes (its own file, a part's, or a part delta's base) sounds different
# on purpose: it is left out of the per-preset cases of both runs, and named. The engine itself is checked on it
# by tools/cymbalis_identity/run.sh, and the change by ear.
CHANGED=$(python3 - "$WORK/ref-src/resources/presets" "$ROOT/resources/presets" "$PRESETS" <<'PY'
import json, os, sys
ref, tree, presets = sys.argv[1], sys.argv[2], [p for p in sys.argv[3].split(',') if p]
def same(name):
    a, b = os.path.join(ref, name), os.path.join(tree, name)
    return os.path.exists(a) and os.path.exists(b) and open(a, 'rb').read() == open(b, 'rb').read()
def files(pid):
    return [f for f in sorted(os.listdir(tree)) if f == pid + '.bake.json' or (f.startswith(pid + '_') and f.endswith('.bake.json'))]
def changed(name):
    if not same(name):
        return True
    try:
        base = json.load(open(os.path.join(tree, name))).get('base')
    except ValueError:
        return True
    return isinstance(base, dict) and isinstance(base.get('file'), str) and not same(base['file'])
print(','.join(p for p in presets if any(changed(f) for f in files(p))))
PY
)
if [ -n "$CHANGED" ]; then
  echo "Left out, their bakes changed on purpose against ${REF}: $CHANGED" >&2
  PRESETS=$(echo "$PRESETS" | tr ',' '\n' | grep -vxF -f <(echo "$CHANGED" | tr ',' '\n') | paste -sd, -)
fi
echo "REF saved $(echo "$SESSIONS" | wc -l | tr -d ' ') sessions; running both on REF's presets ($PRESETS)..." >&2
REF_OUT=$("$REF_BIN" run ${FULL[@]+"${FULL[@]}"} --presets "$PRESETS" ${RUN_ARGS[@]+"${RUN_ARGS[@]}"} <<< "$SESSIONS")
TEST_OUT=$("$TEST_BIN" run ${FULL[@]+"${FULL[@]}"} --presets "$PRESETS" ${RUN_ARGS[@]+"${RUN_ARGS[@]}"} <<< "$SESSIONS")

CASES=$(echo "$TEST_OUT" | grep -c . || true)
if [ "$REF_OUT" = "$TEST_OUT" ] && [ "$CASES" -gt 0 ]; then
  echo "$TEST_OUT"
  echo
  echo "Processor identity ($NAME build, ${FULL[*]:-reduced set}): $CASES cases bit for bit against ${REF} (${REF_SHA:0:7}): output, editor reads and saved session."
  [ -n "$CHANGED" ] && echo "Left out of the per-preset cases (their bakes changed on purpose): $CHANGED"
  exit 0
fi
echo "Processor identity ($NAME build): the working tree differs from ${REF} (${REF_SHA:0:7}). Cases that differ (REF, then working tree):"
diff <(echo "$REF_OUT") <(echo "$TEST_OUT") || true
exit 1
