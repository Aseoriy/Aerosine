#!/bin/sh
# Regenerate /tmp/wm2/*.json. Needs: /tmp/vr/vicerpf, /tmp/wm (lib.py, weapon_slots.json, finishes.json), /tmp/wc (items.json, cat_sp.json, en text)
set -e
G=${GAME:-$HOME/mnt/GTA6}; S=/tmp/wm2/scripts; R=/tmp/wm2/raw
mkdir -p $R
cp $HOME/mnt/Kerosene/tools/re/cat/catalog_sp.zmt $HOME/mnt/Kerosene/tools/re/shop_swatches.zmt $R/
python3 $S/dec2.py $R/catalog_sp.zmt 756e62e7 $R/cat_sp2.json          # catalog with nested template children resolved
python3 $S/swatches.py $R/shop_swatches.zmt $R/shop_swatches.json       # swatch hash maps
/tmp/vr/vicerpf extract -r -p '*.zmt' -o $R/packs $G/packs.rpf            # weapon_metadata.rpf = packs.rpf/83f6a707e655062f.rpf
/tmp/vr/vicerpf extract -r -p '*.zmt' -o $R/data $G/data.rpf              # (only for the reference scans)
python3 $S/fieldnames.py                                                  # field-name dictionary (case-sensitive joaat)
python3 $S/wmeta.py                                                       # weapon metadata -> named JSON
python3 $S/layouts.py                                                     # layout slot list
python3 $S/build.py                                                       # all outputs
