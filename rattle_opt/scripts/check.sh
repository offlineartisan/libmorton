#!/usr/bin/env bash
# End-to-end verification gate for Forceflow/libmorton rattle-opt + native backport.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
RATTLE_OPT="$REPO_ROOT/rattle_opt"
DISK_CACHE="${RATTLE_BAZEL_DISK_CACHE:-$HOME/.cache/rattle-bazel-disk-cache}"
TOPIC_REF="${1:-perf/morton3d-constexpr-magicbits}"
BASE_REF="${2:-upstream/dev}"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/libmorton-check.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

echo "=== [1/7] Rattle proofs (dsp_core, base, opt) & bridge build ==="
(
    cd "$RATTLE_OPT"
    bazel test --override_module=rattle="${RATTLE_DSP:-$HOME/rattle}/rattle" --override_module=rattle_dsp_proofs="${RATTLE_DSP:-$HOME/rattle}/proofs" --disk_cache="$DISK_CACHE" @rattle_dsp_proofs//dsp_core:dsp_core_test //base/... //opt/...
    bazel build --override_module=rattle="${RATTLE_DSP:-$HOME/rattle}/rattle" --override_module=rattle_dsp_proofs="${RATTLE_DSP:-$HOME/rattle}/proofs" --disk_cache="$DISK_CACHE" //:libmorton_bridge //:liblibmorton_rattle.so
    bazel shutdown
)

echo "=== [2/7] 0 axioms & 0 dsp_core duplicates ==="
if grep -rnE '\baxiom\b|\bpostulate\b|proved\s*=\s*False|\bunproved\b' \
    "$RATTLE_OPT/base" "$RATTLE_OPT/opt" "$RATTLE_OPT/src" "$RATTLE_OPT/proofs"; then
    echo "FAIL: found axiom/postulate/unproved/proved=False" >&2
    exit 1
fi
dup_out="$(python3 ${RATTLE_DSP:-$HOME/rattle}/docs/dsp/tools/dup_scan.py --min 2 --extra "$RATTLE_OPT")"
echo "$dup_out"
if echo "$dup_out" | grep -q "libmorton"; then
    echo "FAIL: dup_scan reported duplicate in libmorton" >&2
    exit 1
fi

echo "=== [3/7] Direct C++ FFI parity (Rattle vs upstream & native backport) ==="
cp -f "$RATTLE_OPT/bazel-bin/liblibmorton_rattle.so" "$WORK/"
mkdir -p "$WORK/topic_tree"
git -C "$REPO_ROOT" archive "$TOPIC_REF" | tar -x -C "$WORK/topic_tree"
if [[ -d "$WORK/topic_tree/rattle_opt" ]]; then
    echo "FAIL: rattle_opt/ leaked onto $TOPIC_REF" >&2
    exit 1
fi
g++ -O3 -std=c++17 -Wall -Wextra -Werror \
    -I"$WORK/topic_tree/include" -I"$RATTLE_OPT/include" \
    "$RATTLE_OPT/harness/test_rattle_ffi.cpp" \
    -L"$WORK" -Wl,-rpath,"$WORK" -llibmorton_rattle -o "$WORK/test_rattle_ffi"
"$WORK/test_rattle_ffi"

echo "=== [4/7] GCC & Clang CMake Release + CTest on $TOPIC_REF ==="
for comp in g++ clang++; do
    cmake -S "$WORK/topic_tree" -B "$WORK/build-$comp" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER="$comp" >/dev/null
    cmake --build "$WORK/topic_tree/../build-$comp" -j"$(nproc)" >/dev/null
    ctest --test-dir "$WORK/build-$comp" --output-on-failure
done

echo "=== [5/7] C++11/14/17/20 -Werror & ASan+UBSan ==="
for comp in g++ clang++; do
    for std in c++11 c++14 c++17 c++20; do
        "$comp" -O3 -std="$std" -Wall -Wextra -Wpedantic -Werror \
            -I"$WORK/topic_tree/include" "$WORK/topic_tree/test/test3D_morton_parity.cpp" \
            -o "$WORK/p_${comp}_${std}"
        "$WORK/p_${comp}_${std}" >/dev/null
    done
    "$comp" -O2 -g -fsanitize=address,undefined -fno-omit-frame-pointer -march=haswell \
        -Wall -Wextra -Wpedantic -Werror \
        -I"$WORK/topic_tree/include" "$WORK/topic_tree/test/test3D_morton_parity.cpp" \
        -o "$WORK/san_${comp}"
    "$WORK/san_${comp}" >/dev/null
done
echo "PASS: C++11-20 & ASan+UBSan (GCC & Clang)"

echo "=== [6/7] ARM64 cross-compile (zig c++) + qemu-aarch64-static parity ==="
zig c++ -target aarch64-linux-musl -O3 -std=c++17 -Wall -Wextra -Wpedantic -Werror \
    -I"$WORK/topic_tree/include" "$WORK/topic_tree/test/test3D_morton_parity.cpp" \
    -o "$WORK/arm64_parity"
qemu-aarch64-static "$WORK/arm64_parity"

echo "=== [7/7] Stack usage audit (-fstack-usage) ==="
g++ -O3 -std=c++17 -fstack-usage -I"$WORK/topic_tree/include" \
    -c "$WORK/topic_tree/test/test3D_morton_parity.cpp" -o "$WORK/parity.o"
awk -F'\t' '$2+0 > 4096 { print "FAIL stack > 4KB:", $0; exit 1 }' "$WORK/parity.su"
echo "PASS: all stack frames within budget (max $(awk -F'\t' 'BEGIN{m=0} $2+0>m{m=$2+0} END{print m}' "$WORK/parity.su") B)"

echo "=== ALL CHECKS PASSED ==="
