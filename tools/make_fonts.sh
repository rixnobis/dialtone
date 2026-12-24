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
# TEXT is ink on paper (2bpp, soft edges); LABEL is the same face in white with a black outline, tinted
# when drawn; CASH is gold digits. Both are OFL 1.1
R=${ROBOTO:-/usr/share/fonts/truetype/roboto/unhinted/RobotoCondensed-Bold.ttf}
L=${LATO:-/usr/share/fonts/truetype/lato/Lato-Black.ttf}
$BAKE "$R" 14 --bpp 2 -o assets/FONTS/TEXT.FNT
$BAKE "$R" 14 --bpp 4 --fill FFFFFF --outline 1 --outline-colour 100A0C -o assets/FONTS/LABEL.FNT
$BAKE "$L" 20 --bpp 4 --fill FFF4D0 --gradient F0C060 --outline 1 --outline-colour 201008 \
	--chars 0x20,0x24,0x2B-0x2E,0x30-0x39,0x42,0x4D,0x54,0x65 -o assets/FONTS/CASH.FNT
# the icons, in the order of ui.hh's names
mkdir -p build/icons
LATO="$L" python3 -I tools/make_icons.py build/icons
ICONS="" CODE=33
for i in cross circle square triangle l1 r1 l2 r2 select start ring sold nosale dud boss arrow slash; do
	ICONS="$ICONS --icon $CODE=build/icons/$i.png" CODE=$((CODE + 1))
done
$BAKE "$L" 13 --bpp 4 --chars 0x20 $ICONS -o assets/FONTS/ICON.FNT
# a new bake can be taller: none may run into the next one in VRAM
python3 -I tools/check_fonts.py
