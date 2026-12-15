#!/bin/bash
# Host test of the real eBUS arbitration / CRC code in xsns_53_sml.ino (no hardware, no PlatformIO).
# The functions are cut out of the .ino by extract.py, so the test always runs the code that is in the file.
#   ./run.sh           test the working tree
#   ./run.sh <rev>     test an older revision (CRC part only, the arbitration code did not exist before)
set -e
cd "$(dirname "$0")"
INO=../../tasmota/tasmota_xsns_sensor/xsns_53_sml.ino
OUT=${TMPDIR:-/tmp}/ebus_arb_test.$$; mkdir -p "$OUT"; trap 'rm -rf "$OUT"' EXIT
if [ -n "$1" ]; then
  git show "$1:tasmota/tasmota_xsns_sensor/xsns_53_sml.ino" > "$OUT/old.ino"
  python3 extract.py "$OUT/old.ino" "$OUT/extracted.inc" crc
  c++ -std=c++17 -DCRC_ONLY -DOLD_SOURCE -Wno-unused-function -I"$OUT" -o "$OUT/t" test.cpp
else
  python3 extract.py "$INO" "$OUT/extracted.inc" full
  c++ -std=c++17 -Wall -Wextra -Wno-unused-function -I"$OUT" -o "$OUT/t" test.cpp
fi
"$OUT/t"
