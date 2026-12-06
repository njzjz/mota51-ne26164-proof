#!/usr/bin/env bash
# One-command full reproduction: builds the verified C++20 engine, runs unit tests,
# and executes every C++20 & Python HiGHS theorem verifier for BOTH NE (26,164 HP)
# and TE (41,477 HP) with hard assertions.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

echo "=== [1/4] Configuring & building C++20 engine + NE & TE proof verifiers ==="
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

echo ""
echo "=== [2/4] Running CTest regression suite (core tests + NE & TE replays) ==="
ctest --test-dir build --output-on-failure

echo ""
echo "=== [3/4] Running Part I: Normal Ending (NE 26,164 HP) Theorems N1-N6 ==="
./build/mota51 verify routes/ne26164.tokens
./build/exact_ledger routes/ne26164.tokens
./build/theorem1_census routes/ne26164.tokens
./build/theorem2_tools
./build/theorem3_phase1cd_dp routes/ne26164.tokens
./build/theorem4_phase2cd_dp routes/ne26164.tokens
./build/theorem6_altar_global routes/ne26164.tokens
python3 proofs/theorem3_area1_milp.py
python3 proofs/theorem4_area2_milp.py
python3 proofs/theorem5_area34_milp.py

echo ""
echo "=== [4/4] Running Part II: True Ending (TE 41,477 HP) Theorems T1-T6 ==="
./build/mota51 verify routes/te41477.tokens
./build/te_theorem1_census routes/te41477.tokens
./build/te_theorem2_tools_keys routes/te41477.tokens
./build/te_theorem3_phase1cd_dp routes/te41477.tokens
./build/te_theorem4_phase2cd_dp routes/te41477.tokens
./build/te_theorem6_altar_global routes/te41477.tokens
python3 proofs/te_theorem3_area1_milp.py
python3 proofs/te_theorem4_area2_milp.py
python3 proofs/te_theorem5_area34_milp.py

echo ""
echo "========================================================================"
echo "ALL DUAL-THEOREM PROOFS PASSED (NE 26,164 HP & TE 41,477 HP, 0 FAILURES)"
echo "========================================================================"
