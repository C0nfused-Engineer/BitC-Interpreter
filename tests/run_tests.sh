#!/usr/bin/env bash
# Runs the BitC test suite.
#   tests/run_tests.sh [path/to/BitC]
# 1. tests/regression.bc must print exactly tests/regression.expected.
# 2. Each tests/errors/*.bc with a "// expect: <text>" first line must fail
#    with an error message containing <text>.
# 3. Every program in examples/ that doesn't read input must run cleanly.
set -u
cd "$(dirname "$0")/.."
BITC="${1:-./BitC}"
pass=0; fail=0

if diff -u tests/regression.expected <("$BITC" tests/regression.bc 2>&1); then
    echo "PASS regression.bc"; pass=$((pass + 1))
else
    echo "FAIL regression.bc"; fail=$((fail + 1))
fi

for f in tests/errors/*.bc; do
    expect=$(sed -n '1s|^// expect: ||p' "$f")
    [ -z "$expect" ] && continue
    out=$("$BITC" "$f" 2>&1 >/dev/null); status=$?
    if [ $status -ne 0 ] && [[ "$out" == *"$expect"* ]]; then
        echo "PASS $f"; pass=$((pass + 1))
    else
        echo "FAIL $f"
        echo "     expected: $expect"
        echo "     got:      $out (exit $status)"
        fail=$((fail + 1))
    fi
done

for f in examples/*.bc; do
    grep -q 'in()' "$f" && continue
    if "$BITC" "$f" >/dev/null 2>&1; then
        echo "PASS $f"; pass=$((pass + 1))
    else
        echo "FAIL $f"; fail=$((fail + 1))
    fi
done

echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
