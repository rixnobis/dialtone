#!/bin/sh
# Bakes assets/FONTS from the DejaVu fonts (Bitstream Vera licence) with the engine's font baker.
# The baker's size is the EM in pixels, not the cell height: check the --preview before shipping.
set -e
cd "$(dirname "$0")/.."
D=${DEJAVU:-/usr/share/fonts/truetype/dejavu}
BAKE="python3 -I madnight_engine/tools/font_baker.py"
mkdir -p assets/FONTS
$BAKE "$D/DejaVuSerif-Bold.ttf" 30 --bpp 4 --fill FFC040 --gradient C05010 --outline 1 \
	--outline-colour 200800 --chars 0x20-0x5A -o assets/FONTS/TITLE.FNT
$BAKE "$D/DejaVuSansMono.ttf" 12 -o assets/FONTS/UI.FNT
$BAKE "$D/DejaVuSans.ttf" 12 -o assets/FONTS/BODY.FNT
