#!/usr/bin/env bash
# One-command full reproduction: builds the verified C++20 engine, runs unit tests,
# and executes every C++20 & Python HiGHS theorem verifier with hard assertions.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

echo "=== [1/4] Configuring & building C++20 engine + proof verifiers ==="
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

echo ""
echo "=== [2/4] Running CTest regression suite ==="
ctest --test-dir build --output-on-failure

echo ""
echo "=== [3/4] Running C++20 exact theorem verifiers ==="
./build/mota51 verify routes/ne26164.tokens
./build/exact_ledger routes/ne26164.tokens
./build/theorem1_census routes/ne26164.tokens
./build/theorem2_tools
./build/theorem3_phase1cd_dp routes/ne26164.tokens
./build/theorem4_phase2cd_dp routes/ne26164.tokens
./build/theorem6_altar_global routes/ne26164.tokens

echo ""
echo "=== [4/4] Running Python HiGHS MILP theorem verifiers (mip_rel_gap = 0.0) ==="
python3 proofs/theorem3_area1_milp.py
python3 proofs/theorem4_area2_milp.py
python3 proofs/theorem5_area34_milp.py

echo ""
echo "========================================================================"
echo "ALL LEMMAS AND THEOREMS 1-6 VERIFIED SUCCESSFULLY (0 FAILURES)!"
echo "========================================================================"
