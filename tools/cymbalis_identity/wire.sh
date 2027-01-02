#!/bin/bash
# tools/cymbalis_identity/wire.sh — the wireframe cymbal's colours from the CPU path (wire::bronze,
# segmentColour, surfaceColour) of the working tree against REF (default origin/main), in memory
# (wire.cpp): every shape at rest and after hits, and bronze() over a grid of its inputs. Every shape
# but 20" MEDIUM NOVA RIDE and the shapes redrawn since REF (wire.cpp's `redrawn`: 20" THIN FLAT RIDE
# and 20" PAPER-THIN RIDE since 2026-12-04) bit for bit; those differ (NOVA: CymbalShape::roseK
# 0.62), and the two rose ends bronze() gives are checked (20" MEDIUM NOVA RIDE #452E24 and #8A6D5D; the others #704A3A and #DEB096),
# and each shape's copper colour (PRIMAL STACK's four pieces colour B #806858, new since 2026-12-12, and the CHIME STACKS'
# four chimes, since 2026-12-13; the three SPLASHES' grey-brown #9A8066, since 2026-12-15; the others, 18" CHINA LOW's
# and 18" THIN DARK CRASH's included, COPPER #C46E42).
# REF's and the working tree's model (shared/cymbal_ui since 2026-12-08, plugin/ui before) are each
# compiled with wire.cpp into a temporary directory, with the plugin's optimisation (-O3); nothing
# else is written.
#
#   tools/cymbalis_identity/wire.sh [--ref REF] [--arch arm64|x86_64] [--flags "EXTRA FLAGS"]
#
# --flags: more compiler flags for both, e.g. "-march=haswell" (fused multiply-add on x86, as on
# arm64) or "-ffp-contract=fast".
set -euo pipefail

REF=origin/main
ARCH=""
EXTRA=""
while [ $# -gt 0 ]; do
  case "$1" in
    --ref) REF=$2; shift 2 ;;
    --arch) ARCH=$2; shift 2 ;;
    --flags) EXTRA=$2; shift 2 ;;
    *) echo "usage: $0 [--ref REF] [--arch arm64|x86_64] [--flags \"EXTRA FLAGS\"]" >&2; exit 2 ;;
  esac
done

ROOT=$(git rev-parse --show-toplevel)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/ref/ui" "$TMP/new/ui" "$TMP/ref/out" "$TMP/new/out"
# The model's folder in REF and in the working tree: shared/cymbal_ui, or plugin/ui before it moved.
REFDIR=shared/cymbal_ui
git -C "$ROOT" cat-file -e "$REF:$REFDIR/CymbalModel.cpp" 2>/dev/null || REFDIR=plugin/ui
NEWDIR=shared/cymbal_ui
[ -f "$ROOT/$NEWDIR/CymbalModel.cpp" ] || NEWDIR=plugin/ui
for F in CymbalModel.h CymbalModel.cpp CymbalShapes.h; do
  git -C "$ROOT" show "$REF:$REFDIR/$F" > "$TMP/ref/ui/$F"
  cp "$ROOT/$NEWDIR/$F" "$TMP/new/ui/$F"
done

CXX=${CXX:-clang++}
# shellcheck disable=SC2206
FLAGS=(-std=gnu++17 -O3 -DNDEBUG $EXTRA)
RUN=()
if [ -n "$ARCH" ]; then
  FLAGS+=(-arch "$ARCH")
  if [ "$ARCH" = x86_64 ] && [ "$(uname -m)" = arm64 ]; then RUN=(arch -x86_64); fi
fi

# A REF from before 18" MEDIUM-THIN CRASH has no kCrash18Shape: wire.cpp leaves it out of REF's list.
REFDEFS=()
grep -q kCrash18Shape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_CRASH18)
# A REF from before 2026-12-04 has no kStineShape: wire.cpp gives it SMOKE's shape in that place.
grep -q kStineShape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_STINE)
# A REF from before 2026-12-12 has no PRIMAL STACK pieces: wire.cpp leaves them out of REF's list.
grep -q kStackBellShape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_STACK)
# A REF from before 2026-12-13 has no CHIME STACKS: wire.cpp leaves their chimes out of REF's list.
grep -q kChimeStack96Shape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_CHIME_STACKS)
# A REF from before 2026-12-15 has no SPLASHES: wire.cpp leaves them out of REF's list.
grep -q kSplash10Shape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_SPLASHES)
# A REF from before 18" CHINA LOW (2026-12-15) has no kChina18LowShape: wire.cpp leaves it out of REF's list.
grep -q kChina18LowShape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_CHINA18)
# A REF from before 18" THIN DARK CRASH (2026-12-16) has no kThinDarkCrash18Shape: wire.cpp leaves it out of REF's list.
grep -q kThinDarkCrash18Shape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_THIN_DARK_CRASH18)
# A REF from before 15" RAVEN HIHATS (2026-12-19) has no kRavenHiHatTopShape: wire.cpp leaves its two cymbals out of REF's list.
grep -q kRavenHiHatTopShape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_RAVEN_HIHATS15)
# A REF from before the PRIMAL STACK's 22" china (2026-12-21) has no kStackChina22Shape: wire.cpp leaves it out of REF's list.
grep -q kStackChina22Shape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_STACK_CHINA22)
# A REF from before 20" HEAVY EARTH RIDE (2026-12-22) has no kHeavyEarthRideShape: wire.cpp leaves it out of REF's list.
grep -q kHeavyEarthRideShape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_HEAVY_EARTH_RIDE)
# A REF from before 14" THIN DARK HI HATS (2026-12-25) has no kThinDarkHiHatTopShape: wire.cpp leaves its two cymbals out of REF's list.
grep -q kThinDarkHiHatTopShape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_THIN_DARK_HIHATS14)
# A REF from before 14" MEDIUM-THIN HI HATS (2026-12-29) has no kMediumThinHiHatTopShape: wire.cpp leaves its two cymbals out of REF's list.
grep -q kMediumThinHiHatTopShape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_MEDIUM_THIN_HIHATS14)
# A REF from before 21" MEDIUM TURK RIDE (2026-12-30) has no kMediumTurkRideShape: wire.cpp leaves it out of REF's list.
grep -q kMediumTurkRideShape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_MEDIUM_TURK_RIDE21)
# A REF from before 24" MEDIUM SWISH (2027-01-01) has no kMediumSwish24Shape: wire.cpp leaves it out of REF's list.
grep -q kMediumSwish24Shape "$TMP/ref/ui/CymbalShapes.h" || REFDEFS+=(-DWIRE_REF_WITHOUT_MEDIUM_SWISH24)

"$CXX" "${FLAGS[@]}" ${REFDEFS[@]+"${REFDEFS[@]}"} -I"$TMP/ref" "$TMP/ref/ui/CymbalModel.cpp" "$ROOT/tools/cymbalis_identity/wire.cpp" -o "$TMP/ref/wire" &
"$CXX" "${FLAGS[@]}" -I"$TMP/new" "$TMP/new/ui/CymbalModel.cpp" "$ROOT/tools/cymbalis_identity/wire.cpp" -o "$TMP/new/wire" &
wait

echo "Wireframe colours of the working tree against $REF ($(git -C "$ROOT" rev-parse --short "$REF"))${ARCH:+, $ARCH}${EXTRA:+, $EXTRA}"
${RUN[@]+"${RUN[@]}"} "$TMP/ref/wire" dump "$TMP/ref/out"
${RUN[@]+"${RUN[@]}"} "$TMP/new/wire" dump "$TMP/new/out"
${RUN[@]+"${RUN[@]}"} "$TMP/new/wire" compare "$TMP/ref/out" "$TMP/new/out"
