#!/bin/bash
# Runs the finished PS5 app (make ps5) with a console's /data/soundshaper, and the same buttons on the computer's build of the PS4's
# (make preview, built here for Linux): the screens and what is installed must be the same.
#   tests/ps5_test.sh <root> <results>
# root has mods/ and game/<title ID>/, and is left alone. Needs Docker, and the x86-64 build of vitals-ps5-sdk (PS5_TEST_IMAGE).
set -eu
ROOT=$(cd "$1" && pwd) RESULTS=$(mkdir -p "$2" && cd "$2" && pwd)
cd "$(dirname "$0")/.."
inside() {
  docker run --rm --network none --platform linux/amd64 -v "$PWD":/src:ro -v "$ROOT":/root-data:ro -v "$RESULTS":/results \
    --entrypoint bash "${PS5_TEST_IMAGE:-vitals-ps5-sdk:amd64}" /src/tests/ps5_test_inside.sh "$1"
}
rm -rf "$RESULTS/bin"
inside build
failed=0 jobs=()
for group in install choices failures download; do
  inside $group > "$RESULTS/$group.txt" 2>&1 & jobs+=($!)
done
for job in "${jobs[@]}"; do wait "$job" || failed=1; done
for group in install choices failures download; do echo "-- $group"; cat "$RESULTS/$group.txt"; done
[ $failed = 0 ] && echo "All right" || echo "NOT right"
exit $failed
