#!/usr/bin/env bash
# Re-export every printable STL from hardware/cad/smartswitch.scad, then run the fit check.
# Pass extra OpenSCAD definitions to fit your switch, e.g.:
#   tools/export_stl.sh -D rocker_high=5.0 -D rocker_low=0.8
set -euo pipefail
cd "$(dirname "$0")/.."
SCAD=hardware/cad/smartswitch.scad
mkdir -p hardware/stl
for p in mount housing cap slider crank; do
  echo "== $p"
  openscad -o "hardware/stl/$p.stl" -D "part=\"$p\"" "$@" "$SCAD"
  # OpenSCAD on Windows writes CRLF; the STLs are stored with LF
  tr -d '\r' < "hardware/stl/$p.stl" > "hardware/stl/$p.stl.tmp" && mv "hardware/stl/$p.stl.tmp" "hardware/stl/$p.stl"
done
python3 tools/check_fit.py "$SCAD" "$@"
