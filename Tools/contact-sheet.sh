#!/bin/zsh
# Copyright (c) 2026 HookStep and contributors. THE LAST GOD.
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# a labelled contact sheet from frames (ffmpeg only), 3 across at 640x360:
#   Tools/contact-sheet.sh out.jpg frame1.png frame2.png ...
# each frame is labelled with its file name (without the extension)
set -e
out=$1; shift
(( $# )) || { echo "usage: contact-sheet.sh out.jpg frames..." >&2; exit 1; }
font=/System/Library/Fonts/Supplemental/Arial.ttf
[[ -f $font ]] || font=/System/Library/Fonts/Helvetica.ttc
tmp=$(mktemp -d "${TMPDIR:-/tmp}/sheet.XXXXXX")
i=0
for f in "$@"; do
  label=${${f:t}:r}
  ffmpeg -loglevel error -y -i "$f" -vf "scale=640:360:force_original_aspect_ratio=decrease,pad=640:360:(ow-iw)/2:(oh-ih)/2,drawtext=fontfile=${font}:text='${label//:/\\:}':x=10:y=h-28:fontsize=18:fontcolor=white:box=1:boxcolor=black@0.55:boxborderw=6" "$tmp/$(printf %03d $i).png"
  i=$((i + 1))
done
# pad to a full last row with black frames
while (( i % 3 )); do ffmpeg -loglevel error -y -f lavfi -i color=c=black:s=640x360 -frames:v 1 "$tmp/$(printf %03d $i).png"; i=$((i + 1)); done
# rows of three side by side, the rows stacked (the tile filter on an image sequence dropped frames)
inputs=(); graph=""; rows=""
for (( k = 0; k < i; k++ )); do inputs+=(-i "$tmp/$(printf %03d $k).png"); done
for (( r = 0; r < i / 3; r++ )); do
  graph+="[$((3 * r))][$((3 * r + 1))][$((3 * r + 2))]hstack=inputs=3[r$r];"; rows+="[r$r]"
done
if (( i / 3 > 1 )); then graph+="${rows}vstack=inputs=$((i / 3))[s]"; else graph=${graph%;}; graph=${graph/\[r0\]/[s]}; fi
ffmpeg -loglevel error -y $inputs -filter_complex "$graph" -map "[s]" -frames:v 1 -q:v 3 "$out"
rm -rf "$tmp"
echo "$out: $# frames"
