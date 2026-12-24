#!/bin/bash
# Runs the PC unit tests and, at the same time, the tests against a fake iPhone (Windows programs, started from WSL).
set -uo pipefail
cd "$(dirname "$0")/.."
UNIT="$(mktemp)"
trap 'rm -f "$UNIT"' EXIT
./dist/icrcpy_tests.exe >"$UNIT" 2>&1 &
UNIT_PID=$!
./spike/.venv/Scripts/python.exe -B -W ignore tests/test_integration.py
INTEGRATION_RESULT=$?
wait "$UNIT_PID"
UNIT_RESULT=$?
cat "$UNIT"
[ "$UNIT_RESULT" = 0 ] && [ "$INTEGRATION_RESULT" = 0 ]
