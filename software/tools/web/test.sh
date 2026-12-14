#!/bin/sh
# The web app's tests: the page's JavaScript (Node's test runner) and serve.py (Python unittest).
# Nothing to install beyond Node and Python. ./test.sh --build also builds firmware in a test workspace
# (slow, needs arm-none-eabi-gcc). ./test.sh -v shows every test.
cd "$(dirname "$0")" || exit 1
for a in "$@"; do
  case $a in --build) export PEDAL_TEST_BUILD=1 ;; -v) verbose=1 ;; esac
done
echo "== JavaScript"
out=$(node --test tests/js/*.test.mjs 2>&1); js=$?
if [ -n "$verbose" ] || [ $js -ne 0 ]; then echo "$out"; else echo "$out" | grep -E '^# (pass|fail)'; fi
echo "== serve.py"
python3 -W error::ResourceWarning -m unittest discover -s tests ${verbose:+-v}; py=$?
if [ $js -eq 0 ] && [ $py -eq 0 ]; then echo "== all passed"; else echo "== FAILED"; exit 1; fi
