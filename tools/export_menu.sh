#!/bin/sh
# Writes docs/menu.json: the whole menu as the code builds it (every page from the main menu, each row's English label,
# description, kind, value, EXP / N/A and NEW), from the simulator. The website's menu replica and its "What's in it"
# are built from this file, so run it before a release when the menu changed. Needs what tests/sim/run_sim.sh needs
# (VICEHOOK=path to a ViceHook checkout, /tmp/veh_names.txt, and KEROSENE_SIM_KITS or /tmp/kits.txt).
set -e
cd "$(dirname "$0")/../tests/sim"
VICEHOOK=${VICEHOOK:-../../../vicehook}
python3 gen_native_db.py "$VICEHOOK/data/natives-1794606036.json"
g++ -std=c++17 -O1 -w -Ishim -I"$VICEHOOK/sdk/inc" -I../../src -I../../include sim.cpp training_test.cpp hashspawn_test.cpp addons_test.cpp bodyshape_test.cpp dump_test.cpp workshop_test.cpp hud_test.cpp input_test.cpp noclip_test.cpp events_test.cpp apitest_test.cpp services_test.cpp theme_test.cpp ../../src/*.cpp -o sim -ldl
rm -rf run_menu && mkdir -p run_menu/mods/Kerosene && cp -r ../../data/* run_menu/mods/Kerosene/
KEROSENE_SIM_ROOT="$PWD/run_menu/" KEROSENE_SIM_DUMP=json KEROSENE_SIM_MENU_JSON="$PWD/../../docs/menu.json" ./sim | grep '^menu json'
python3 ../../tools/fix_menu_export.py  # the rows only the Windows build can run aren't N/A there
rm -rf run_menu
