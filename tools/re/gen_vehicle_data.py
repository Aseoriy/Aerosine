"""Vehicle data for Kerosene 0.11.1's Vehicles overhaul, from the game's own files (build 1.0.2.1).

Writes, into the data folder:
  vehicle_parts.txt        slot names and groups (S), part names (P), every model's kits and presets (K)
  vehicle_model_parts.txt  each model's parts across all its kits (Mod Shop > Parts for This Vehicle)
and rewrites vehicles.txt: the game's English name on every row (title=), and every kit version the catalog sells
that no row has yet (Police Rhode, Lifeguard Verus...).

Inputs (see tools/re/README.md):
  inputs/catalog_all.json, inputs/text_en_all.json   make_catalog_inputs.py (catalog_sp.zmt + the English text)
  vehicle_metadata.rpf folder                        research/vehicles/extract_vehicle_metadata.cmd
  names.txt.gz                                       ViceViewerVI's public name list (research/vehicles)

usage: python3 gen_vehicle_data.py CATALOG_ALL TEXT_EN META_DIR NAMES_GZ VEHICLES_TXT OUT_DIR
"""
import collections
import gzip
import json
import os
import re
import struct
import sys


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xffffffff
        h = (h + (h << 10)) & 0xffffffff
        h ^= h >> 6
    h = (h + (h << 3)) & 0xffffffff
    h ^= h >> 11
    h = (h + (h << 15)) & 0xffffffff
    return h


CATALOG, TEXT, META, NAMES, VEHICLES, OUT = sys.argv[1:7]
COMMON = os.path.join(META, '_common')
cat = json.load(open(CATALOG))
text = json.load(open(TEXT))


def clean(s):
    s = re.sub(r'\s+', ' ', (s or '').replace('|', '/')).strip()
    return s


# ---- slots: names from _common's table names (a slot's hash is joaat of its name) -----------------------------------
SLOT_WORDS = set('engine brakes transmission suspension boost tracker livery wheels paint1_colour paint2_colour '
                 'paint3_colour paint4_colour paint5_colour'.split())
for f in os.listdir(COMMON):
    w = f[:-4].replace('_recipes', '')
    for v in {w, re.sub('s$', '', w), re.sub('es$', '', w), re.sub('ies$', 'y', w), w.replace('s_', '_')}:
        SLOT_WORDS.add(v)
SLOT_BY_HASH = {joaat(w): w for w in SLOT_WORDS}
b = open(os.path.join(COMMON, 'modtypes.zmt'), 'rb').read()
slots = []
for o in range(0, len(b) - 4, 4):
    v = struct.unpack_from('<I', b, o)[0]
    if v in SLOT_BY_HASH and SLOT_BY_HASH[v] not in slots:
        slots.append(SLOT_BY_HASH[v])
# 0.14.5 (D-E-N-U's #262, #240): the armour slots, which no kit lists, so their parts were numbers under Advanced
for extra in ('engine', 'brakes', 'transmission', 'suspension', 'boost', 'tracker', 'paint1_colour', 'paint2_colour',
              'paint3_colour', 'livery', 'body_armour', 'tyre_armour'):
    if extra not in slots:
        slots.append(extra)

NAME = {  # what the menu calls a slot (the rest: its own name, tidied)
    'engine': 'Engine', 'brakes': 'Brakes', 'transmission': 'Transmission', 'suspension': 'Suspension',
    'boost': 'Nitrous / Boost', 'tracker': 'Tracker', 'handling': 'Engine Tune', 'weight': 'Weight', 'drive': 'Drivetrain',
    'induction': 'Induction', 'intakes': 'Air Intakes', 'race_prep': 'Race Prep', 'probuild_presets': 'Pro Builds',
    'power_mod_air_filter': 'Air Filter', 'power_mod_camshafts': 'Camshafts', 'power_mod_cooling': 'Cooling',
    'power_mod_cylinder_head': 'Cylinder Head', 'power_mod_exhaust': 'Performance Exhaust',
    'power_mod_exhaust_manifold': 'Exhaust Manifold', 'power_mod_fuel_system': 'Fuel System',
    'power_mod_ignition': 'Ignition', 'power_mod_intake_manifold': 'Intake Manifold', 'power_mod_pistons': 'Pistons',
    'power_mod_valves': 'Valves',
    'bonnet': 'Hood', 'boot': 'Trunk', 'bumper_f': 'Front Bumper', 'bumper_r': 'Rear Bumper', 'skirts': 'Side Skirts',
    'spoiler': 'Spoiler', 'wings': 'Fenders', 'roof': 'Roof', 'doors': 'Doors', 'aero': 'Aero', 'aerials': 'Aerials',
    'bullbars': 'Bull Bars', 'snorkel': 'Snorkel', 'towing': 'Towing', 'truckbed': 'Truck Bed',
    'cargo_container': 'Cargo', 'curbfeelers': 'Curb Feelers', 'badges': 'Badges', 'plaques': 'Plaques',
    'exhaust': 'Exhaust', 'exhaust_vfx': 'Exhaust Flames', 'propset_exterior': 'Exterior Props',
    'manufacturer_bodywork_layout': 'Bodywork', 'manufacturer_chassis_layout': 'Chassis', 'mod_styling': 'Styling',
    'windows': 'Windows',
    'paint1_colour': 'Primary Paint', 'paint2_colour': 'Secondary Paint', 'paint3_colour': 'Pearlescent / Third Paint',
    'paint4_colour': 'Fourth Paint', 'paint5_colour': 'Fifth Paint', 'paint1_premix': 'Primary Premix',
    'paint2_premix': 'Secondary Premix', 'paint3_premix': 'Third Premix', 'paint4_premix': 'Fourth Premix',
    'paint5_premix': 'Fifth Premix', 'manufacturer_paint': 'Factory Paint', 'manufacturer_paint_type': 'Paint Type',
    'livery': 'Livery / Wrap', 'livery_layer_2': 'Livery Layer 2', 'manufacturer_trim_presets': 'Trim',
    'stickers': 'Stickers', 'sticker': 'Sticker', 'vehicle_tags_partner': 'Partner Tags',
    'wheels': 'Rims', 'wheel_size': 'Wheel Size', 'wheel_size_front': 'Wheel Size (Front)',
    'wheel_size_rear': 'Wheel Size (Rear)', 'wheel_rim_size': 'Rim Size', 'wheel_rim_size_front': 'Rim Size (Front)',
    'wheel_rim_size_rear': 'Rim Size (Rear)', 'wheel_width': 'Wheel Width', 'wheel_width_front': 'Wheel Width (Front)',
    'wheel_width_rear': 'Wheel Width (Rear)', 'wheel_camber': 'Camber', 'wheel_camber_front': 'Camber (Front)',
    'wheel_camber_rear': 'Camber (Rear)', 'wheel_spacing': 'Track Width', 'wheel_spacing_front': 'Track Width (Front)',
    'wheel_spacing_rear': 'Track Width (Rear)', 'wheel_rim_offset': 'Rim Offset', 'wheel_rim_offset_front': 'Rim Offset (Front)',
    'wheel_rim_offset_rear': 'Rim Offset (Rear)', 'wheel_suspension_spacing': 'Wheel Spacing',
    'wheel_suspension_spacing_front': 'Wheel Spacing (Front)', 'wheel_suspension_spacing_rear': 'Wheel Spacing (Rear)',
    'suspension_front': 'Ride Height (Front)', 'suspension_rear': 'Ride Height (Rear)',
    'tyre_presets': 'Tires', 'tyre_presets_rear': 'Tires (Rear)', 'tyres_wall': 'Tire Sidewall', 'tyres_tread': 'Tire Tread',
    'tyres_performance': 'Tire Grip', 'tyre_remove': 'Tire Removal', 'tyres_sidewall_sticker': 'Tire Lettering',
    'rims_stickers_centercap': 'Center Caps', 'wheel_rim_cap_sticker': 'Rim Cap Stickers', 'livery_wheel_rims': 'Rim Livery',
    'manufacturer_wheel_colourway': 'Rim Colorway', 'manufacturer_wheel_layouts': 'Factory Rims',
    'manufacturer_wheel_paint_type': 'Rim Paint Type', 'brakediscs': 'Brake Discs', 'calipers': 'Calipers',
    'calipers_sticker': 'Caliper Stickers', 'caliper_front_angle': 'Caliper Angle (Front)',
    'caliper_rear_angle': 'Caliper Angle (Rear)', 'brake_presets': 'Brake Sets',
    'lights_front': 'Headlights', 'lights_rims': 'Rim Lights', 'lights_roof': 'Roof Lights', 'lights_truckbed': 'Bed Lights',
    'light_tint_front': 'Headlight Tint', 'light_tint_rear': 'Tail Light Tint', 'searchlight': 'Searchlight',
    'window_tint_f_windows': 'Window Tint (Front)', 'window_tint_f_windscreen': 'Windscreen Tint',
    'window_tint_r_windows': 'Window Tint (Rear)', 'window_tint_r_windscreen': 'Rear Windscreen Tint',
    'window_tints_layouts': 'Window Tint Layout', 'window_tints_tint1': 'Window Tint 1', 'window_tints_tint2': 'Window Tint 2',
    'window_tints_tint3': 'Window Tint 3', 'manufacturer_window_tints': 'Factory Window Tint', 'interior': 'Interior',
    'seats': 'Seats', 'steering': 'Steering Wheel', 'steering_stickers': 'Steering Wheel Stickers', 'steerrack': 'Steering Rack',
    'speakers': 'Speakers', 'radio': 'Radio', 'propset_interior': 'Interior Props', 'propset_interior_door': 'Door Props',
    'sirens_ext': 'Sirens', 'sirens_interior': 'Interior Sirens', 'sirens_roof': 'Light Bar', 'siren_sfx': 'Siren Sound',
    'plate_text': 'Plate Text', 'plate_text_control': 'Plate Style',
    'sign_boat_name': 'Boat Name', 'sign_boat_number': 'Boat Number', 'sign_boat_number_remove': 'Boat Number Removal',
    'sign_colour_override': 'Sign Colour', 'sign_emg_number': 'Emergency Number', 'sign_flight_number': 'Flight Number',
    'sign_taxi_number': 'Taxi Number', 'sign_train_number': 'Train Number', 'stickers_bus_routes': 'Bus Route Signs',
    'stickers_dealership_fwin_banner': 'Dealer Window Banner', 'stickers_dealership_fwin_price': 'Dealer Price Sticker',
    'stickers_dealership_fwin_right': 'Dealer Window Sticker', 'stickers_headlight': 'Headlight Stickers',
    'stickers_outboard': 'Outboard Stickers', 'stickers_train_routes': 'Train Route Signs', 'stickers_truckback': 'Truck Back Stickers',
    'stickers_warning': 'Warning Stickers', 'stickers_wear_l_plate': 'L Plate', 'stickers_windows_side': 'Side Window Stickers',
    'stickers_windscreen_front': 'Windscreen Stickers', 'stickers_windscreen_rear': 'Rear Window Stickers',
    'stickers_windscreen_sunstrip': 'Sun Strip', 'stickers_windscreen_x_rear_1_pickup': 'Rear Window Decal (Pickup)',
    'stickers_windscreen_x_rear_2_small': 'Rear Window Decal (Small)', 'stickers_windscreen_x_rear_3_medium': 'Rear Window Decal (Medium)',
    'stickers_windscreen_x_rear_4_large': 'Rear Window Decal (Large)', 'stickers_windscreen_x_rear_5_full': 'Rear Window Decal (Full)',
    'manufacturer_mc_a_full_colorway': 'Bike Colorway', 'manufacturer_mc_engine_colorway': 'Bike Engine Colorway',
    'manufacturer_mc_exhaust_colorway': 'Bike Exhaust Colorway', 'manufacturer_mc_trim_colorway': 'Bike Trim Colorway',
    'manufacturer_paints_boat_layouts': 'Boat Paint Layout', 'aerocovers_sticker': 'Aero Cover Stickers',
    'badges_sticker': 'Badge Stickers', 'spoiler_stickers': 'Spoiler Stickers', 'stickerpack_override': 'Sticker Pack',
    'manufacturer_suspension_layout': 'Factory Suspension', 'manufacturer_truckbed_layout': 'Factory Truck Bed',
    'manufacturer_engine_colorway': 'Engine Bay Colorway', 'manufacturer_engine_layout': 'Engine Bay Layout',
    'manufacturer_engine_material': 'Engine Bay Finish', 'manufacturer_interior_colourway': 'Interior Colorway',
    'manufacturer_interior_layout_full': 'Interior Layout',
}
GROUPS = [  # (group, rule) in the order the Mod Shop lists them; the first that matches a slot takes it
    ('Performance', r'^(engine|brakes|transmission|suspension|boost|handling|weight|drive|induction|intakes|race_prep|'
                    r'probuild_presets|power_mod_.*|body_armour|tyre_armour)$'),  # armour: 0.14.5 (#262), before tyre.*
    ('Wheels & Tires', r'^(wheels|wheel_.*|tyre.*|rims_.*|livery_wheel_rims|manufacturer_wheel_.*|brakediscs|calipers.*|'
                       r'caliper_.*|brake_presets|suspension_front|suspension_rear)$'),
    ('Paint & Wraps', r'^(paint\d_.*|manufacturer_paint.*|livery|livery_layer_2|manufacturer_trim_presets|manufacturer_mc_.*|'
                      r'stickers.*|sticker|stickerpack_override|aerocovers_sticker|badges_sticker|spoiler_stickers|'
                      r'vehicle_tags_partner|sign_.*)$'),
    ('Body', r'^(bonnet|boot|bumper_f|bumper_r|skirts|spoiler|wings|roof|doors|aero|aerials|bullbars|snorkel|towing|'
             r'truckbed|cargo_container|curbfeelers|badges|plaques|exhaust|exhaust_vfx|propset_exterior|'
             r'manufacturer_bodywork_layout|manufacturer_chassis_layout|mod_styling|windows|manufacturer_truckbed_layout|'
             r'manufacturer_suspension_layout)$'),
    ('Lights', r'^(lights_.*|light_tint_.*|searchlight)$'),
    ('Windows & Interior', r'^(window_tint.*|window_tints_.*|manufacturer_window_tints|interior|seats|steering.*|steerrack|'
                           r'speakers|radio|propset_interior.*|manufacturer_interior_.*|manufacturer_engine_.*)$'),
    ('Police & Emergency', r'^(sirens_.*|siren_sfx|tracker)$'),
    ('Plates', r'^(plate_text.*)$'),
]


def slot_name(w):
    if w in NAME:
        return NAME[w]
    t = w.replace('manufacturer_', 'factory_').replace('_mc_', '_bike_').replace('colorway', 'colourway')
    return ' '.join(x.capitalize() for x in t.split('_') if x)


def slot_group(w):
    for g, rx in GROUPS:
        if re.match(rx, w):
            return g
    return 'Advanced'  # dirt, wear, damage, rental, spec level, taxi ads, animations...


# ---- part names --------------------------------------------------------------------------------------------------
parts = {}
for c in cat:
    if c['cls'] != '7A5E4819':
        continue
    L = c['labels']
    name = clean((L.get('1E32A1BB') or [''])[0])
    var = clean((L.get('73186832') or [''])[0])
    if name and var and var != name:
        name = '%s (%s)' % (name, var)
    name = name or var
    if name and not name.startswith('0x'):
        parts[int(c['h40'], 16)] = name


def table_records(t):
    """(hash, inline floats) of a _common table's 0x48-byte records."""
    data = open(os.path.join(COMMON, t + '.zmt'), 'rb').read()
    W = lambda o: struct.unpack_from('<I', data, o)[0]
    out, o = [], 0x68
    ty = W(o + 4)
    while o + 0x48 <= len(data) and W(o + 4) == ty and W(o):
        ref = W(o + 0x30)
        val = struct.unpack_from('<f', data, o + 0x18)[0] if not ref else None
        out.append((W(o), val))
        o += 0x48
    return out


def inches(v):
    n = round(v / 0.0125)
    return '%+d in' % n


NUMERIC = {  # table: (word, how a known value reads)
    'wheel_sizes': ('Wheel Size', 'inch'), 'wheel_size_fronts': ('Wheel Size', 'inch'), 'wheel_size_rears': ('Wheel Size', 'inch'),
    'wheel_rim_offsets': ('Rim Offset', 'cm'), 'wheel_rim_offset_fronts': ('Rim Offset', 'cm'),
    'wheel_rim_offset_rears': ('Rim Offset', 'cm'), 'wheel_widths': ('Width', None), 'wheel_width_fronts': ('Width', None),
    'wheel_width_rears': ('Width', None), 'wheel_cambers': ('Camber', None), 'wheel_camber_fronts': ('Camber', None),
    'wheel_camber_rears': ('Camber', None), 'wheel_spacings': ('Track', None), 'wheel_spacing_fronts': ('Track', None),
    'wheel_spacing_rears': ('Track', None), 'wheel_suspension_spacings': ('Spacing', None),
    'wheel_suspension_spacing_fronts': ('Spacing', None), 'wheel_suspension_spacing_rears': ('Spacing', None),
    'wheel_rim_sizes': ('Rim Size', None), 'wheel_rim_size_fronts': ('Rim Size', None), 'wheel_rim_size_rears': ('Rim Size', None),
    'tyres_walls': ('Sidewall', None), 'tyres_treads': ('Tread', None), 'tyres_performances': ('Grip', None),
    'suspension_fronts': ('Height', None), 'suspension_rears': ('Height', None), 'weights': ('Weight', None),
    'drives': ('Drive', None),
}
numeric = 0
for t, (word, kind) in NUMERIC.items():
    if not os.path.isfile(os.path.join(COMMON, t + '.zmt')):
        continue
    recs = table_records(t)
    for i, (h, v) in enumerate(recs):
        if h in parts:
            continue
        if kind == 'inch' and v is not None and abs(v) < 0.5:
            parts[h] = '%s %s' % (word, inches(v))
        elif kind == 'inch' and v is not None:
            parts[h] = '%s x%.1f' % (word, v)
        elif kind == 'cm' and v is not None:
            parts[h] = '%s %+d cm' % (word, round(v * 100))
        else:
            parts[h] = '%s %d' % (word, i + 1)
        numeric += 1

# Names from the public name list for the rest (a model's own parts: "lowline_bullbar_light_03" -> "Bullbar Light 03").
names = {}
for line in gzip.open(NAMES, 'rt', errors='replace'):
    base = line.split('\t')[0].rsplit('/', 1)[-1].split('.')[0]
    if base and '@' not in base and len(base) < 60:
        names[joaat(base)] = base

WORDS = [('dmg mod', 'Damaged'), ('bumper f', 'Front Bumper'), ('bumper r', 'Rear Bumper'), ('bumf', 'Front Bumper'),
         ('bumr', 'Rear Bumper'), ('bonnet', 'Hood'), ('boot', 'Trunk'), ('wing lf', 'Front Left Fender'),
         ('wing rf', 'Front Right Fender'), ('wing lr', 'Rear Left Fender'), ('wing rr', 'Rear Right Fender'),
         ('dmg', 'Damaged'), ('std', 'Standard'), ('hrmu', 'Hot Rod'), ('mu', 'Muscle')]


def asset_name(n, model):
    """A part's file name made readable: "buccaneer_dmg_mod_bumper_f_003" -> "Damaged Front Bumper 3"."""
    n = n[len(model) + 1:] if model and n.startswith(model + '_') else n
    n = re.sub(r'^(cmn|common)_', '', n)
    t = ' ' + ' '.join(x for x in n.lower().split('_') if x) + ' '
    for a, b in WORDS:
        t = t.replace(' ' + a + ' ', ' ' + b + ' ')
    out = []
    for x in t.split():
        out.append(str(int(x)) if x.isdigit() else (x if x[:1].isupper() else x.capitalize()))
    return ' '.join(out)


# ---- models: kits and presets (vehicleinfo.zmt) ----------------------------------------------------------------
veh_items = {int(c['id'], 16): c for c in cat if c['cls'] == 'DD245B9C'}
models = sorted(m for m in os.listdir(META) if os.path.isfile(os.path.join(META, m, 'vehicleinfo.zmt')))
kits = collections.OrderedDict()   # model -> [(kit, name)] in file order (the first is the model's own)
presets = collections.defaultdict(list)  # (model, kit) -> [preset]
model_parts = {}
for m in models:
    data = open(os.path.join(META, m, 'vehicleinfo.zmt'), 'rb').read()
    W = lambda o: struct.unpack_from('<I', data, o)[0]
    Q = lambda o: struct.unpack_from('<Q', data, o)[0]
    jm = joaat(m)
    ks = []
    kit_recs = []
    for o in range(0, len(data) - 48, 4):
        if W(o + 8) == 1 and W(o + 12) in veh_items and W(o):
            c = veh_items[W(o + 12)]
            ks.append(('%08X' % W(o), clean((c['labels'].get('1E32A1BB') or [''])[0])))
            kit_recs.append(o)
    kits[m] = ks
    base = None
    for o in range(0, len(data) - 16, 8):
        if W(o) == 0x4a and 0x50000000 <= Q(o + 8) < 0x50000000 + len(data):
            base = Q(o + 8) - 0x50000000
            break
    mp = []
    seen = set()
    # Each kit's own item list (the kit record +32 count, +40 (offset << 20) | x into the same pool): what the game's
    # slot lists offer for a car on that kit.
    for o in kit_recs:
        n, ref = W(o + 32), Q(o + 40)
        s0 = (ref >> 20) + base if base is not None else None
        if s0 is None or not (0 < n < 4096) or s0 + 4 * n > len(data):
            continue
        for x in range(s0, s0 + 4 * n, 4):
            h = W(x)
            if h and h not in seen:
                seen.add(h)
                mp.append(h)
    if base is not None:
        for o in range(12, len(data) - 0x90, 4):
            e = o - 12
            if not (W(o) == jm and W(o - 8) == 0 and W(o - 4) not in (0, 1, 0x101, jm) and W(e)):
                continue
            q20, q30 = Q(e + 0x20), Q(e + 0x30)
            if not (q20 & 0xfff00000 and q20 & 0xfffff == q30 & 0xfffff and q20 & 0xfffff < 0x100):
                continue
            s, en = (q20 >> 20) + base, (q30 >> 20) + base
            if not (0 < s < en <= len(data)) or (en - s) // 4 != W(e + 0x18):
                continue
            kit = '%08X' % W(e + 8)
            if '%08X' % W(e) not in presets[(m, kit)]:
                presets[(m, kit)].append('%08X' % W(e))
            for x in range(s, en, 4):
                h = W(x)
                if h not in seen:
                    seen.add(h)
                    mp.append(h)
    model_parts[m] = mp
    for h in mp:  # a model's own part with no catalog name: its file name, tidied
        if h not in parts and h in names:
            parts[h] = asset_name(names[h], m)

# Parts of the game's shared tables (_common) with no name of their own: the table's kind and its place in it ("Rim
# Colorway 12", "Livery 37"). A paint gets its colour in game instead (the paint RGB native, vehshop.cpp).
TABLE_WORD = {'paint1': 'Paint', 'paint2': 'Paint', 'paint3': 'Paint', 'paint4': 'Paint', 'paint5': 'Paint',
              'liverys': 'Livery', 'plate_texts': 'Plate Text', 'respray_interior_options': 'Interior Respray',
              'respray_exterior_options': 'Exterior Respray', 'respray_interior_options_boat': 'Boat Interior Respray',
              'respray_exterior_options_boat': 'Boat Respray', 'respray_wheel_options': 'Rim Respray',
              'respray_chassis_suspension_options': 'Chassis Respray', 'propsets_cargo': 'Cargo', 'wear_locks': 'Wear',
              'modgroupings': 'Style', 'modcategories': 'Style', 'colours': 'Colour', 'stickers': 'Sticker',
              'manufacturer_paints_wear_recipes': 'Paint Wear', 'manufacturer_paints_recipes': 'Factory Paint',
              'manufacturer_paints': 'Factory Paint', 'manufacturer_paint_types': 'Paint Type'}
all_model_parts = set(h for mp in model_parts.values() for h in mp)
unnamed = all_model_parts - set(parts)
tabled = 0
for f in sorted(os.listdir(COMMON)):
    t = f[:-4]
    data = open(os.path.join(COMMON, f), 'rb').read()
    found = []
    for o in range(0, len(data) - 3, 4):
        h = struct.unpack_from('<I', data, o)[0]
        if h in unnamed:
            found.append(h)
            unnamed.discard(h)
    if not found:
        continue
    word = TABLE_WORD.get(t)
    if not word:
        w = t.replace('_recipes', '')
        w = re.sub('ies$', 'y', w) if w.endswith('ies') else re.sub('s$', '', w)
        word = slot_name(w)
    for i, h in enumerate(found):
        parts[h] = '%s %d' % (word, i + 1)
        tabled += 1
print('%d parts named by their table, %d of the models\' parts still unnamed (their own, no name in the files)' % (tabled, len(unnamed)))

# ---- English model names: the game's text (label = joaat(model)), else its catalog product, tidied --------------
def tidy_title(t):
    m = re.match(r"^'(\d\d) (.+)$", t)  # "'90 Elegy" -> "Elegy (1990)", as the locale files have it
    if m:
        yy = int(m.group(1))
        return '%s (%d)' % (m.group(2), 1900 + yy if yy >= 30 else 2000 + yy)
    return t


title = {'apc': 'APC', 'inflatabletowring': 'Inflatable Towring', 'bus2_dmg': 'Bus (Damaged)', 'bus2_frag': 'Bus (Wrecked)'}
for m in models:
    if m in title:
        continue
    t = text.get('0x%08X' % joaat(m)) or ''
    if not t and kits.get(m):
        named = [n for _, n in kits[m] if n]
        t = named[0] if named else ''
    if t:
        title[m] = tidy_title(clean(t))

# ---- vehicles.txt: titles on every row, and every kit version not yet listed ----------------------------------
lines = open(VEHICLES, encoding='utf-8').read().splitlines()
out, listed = [], collections.defaultdict(set)
for l in lines:
    if not l.strip() or l.startswith('#'):
        out.append(l)
        continue
    p = l.split('|')
    while len(p) < 4:
        p.append('')
    model = p[1].strip()
    setup = [x for x in p[3].split(';') if x.strip() and not x.strip().startswith('title=')]
    for x in setup:
        if x.startswith('presets=') or x.startswith('preset='):
            for h in x.split('=', 1)[1].split(','):
                listed[model].add(h.strip().upper().replace('0X', ''))
    if model in title and not any(x.startswith('name=') for x in setup):
        setup.append('title=' + title[model])
    p[3] = ';'.join(setup)
    out.append('|'.join(p).rstrip('|'))

KIND = [('Police', r'police|cutter|sheriff|garda|riot'), ('Taxi', r'taxi'), ('Ambulance', r'ambulance|paramedic'),
        ('Fire', r'fire'), ('Lifeguard', r'lifeguard'), ('Military', r'military|army')]
added = []
for m, ks in kits.items():
    for i, (kit, kname) in enumerate(ks):
        if i == 0:
            continue  # the model's own kit: the plain row
        ps = presets.get((m, kit), [])
        if not ps or any(x in listed[m] for x in ps):
            continue
        name = kname or '%s (Version %d)' % (title.get(m, m), i + 1)
        if kname and kname == title.get(m):
            name = '%s (Version %d)' % (kname, i + 1)
        cat_name = 'Police & Service' if any(re.search(rx, name.lower()) for _, rx in KIND) else 'Special Versions'
        key = '0x%016X' % 0  # the plugin computes the key from the name
        row = '%s|%s||name=%s;presets=%s' % (cat_name, m, name, ','.join('0x' + x for x in ps))
        added.append(row)
        listed[m].update(ps)
if added:
    out.append('# Kit versions from the game\'s catalog (gen_vehicle_data.py): a model on another mod kit, spawned with that')
    out.append('# kit\'s presets in turn.')
    out.extend(sorted(added))
open(os.path.join(OUT, 'vehicles.txt'), 'w', encoding='utf-8', newline='\n').write('\n'.join(out) + '\n')

# 0.14.5 (D-E-N-U's #262, #240): parts the handling table numbered as "Engine Tune N" that the game fits in another
# slot (31 suspension, 4 engine, 3 brakes, the armour parts...), named by that slot, as vehicle_metadata.rpf's presets
# put them; and the armour parts by what they are (body_armour has five, part 4 06F8B9A9 the strongest).
BY_SLOT = {
    0x06F8B9A9: "Body Armour 4",
    0xF9951EE2: "Body Armour 3",
    0x46564C08: "Body Armour 5",
    0x075449EB: "Brakes (extra 1)",
    0x0944B4CD: "Suspension (extra 1)",
    0x13910C13: "Engine (extra 1)",
    0x1890EC64: "Brakes (extra 2)",
    0x194A586E: "Engine Upgrade Stage 3 (Emancipator Stallion)",
    0x1AE61FFD: "Suspension (extra 2)",
    0x1BF8DA35: "Suspension (extra 3)",
    0x203B4013: "Suspension (extra 4)",
    0x21D5A89C: "Engine (extra 2)",
    0x2E337EAA: "Suspension (extra 5)",
    0x31C205C7: "Suspension (extra 6)",
    0x37106DBD: "Suspension (extra 7)",
    0x390A5705: "Engine (extra 3)",
    0x4BEF977B: "Suspension (extra 8)",
    0x502A439B: "Suspension (extra 9)",
    0x51EF8E13: "Suspension (extra 10)",
    0x597180F7: "Suspension (extra 11)",
    0x5A7A3490: "Suspension (extra 12)",
    0x5AAC579B: "Suspension (extra 13)",
    0x5C912476: "Suspension (extra 14)",
    0x5D36DE10: "Suspension (extra 15)",
    0x602D2A8E: "Suspension (extra 16)",
    0x6A52D3B9: "Suspension (extra 17)",
    0x6D067DAF: "Suspension (extra 18)",
    0x756154F6: "Suspension (extra 19)",
    0x814A5969: "Bulletproof Tyres",
    0x87D10EB5: "Suspension (extra 20)",
    0x96B2AC78: "Suspension (extra 21)",
    0xA2250F50: "Engine Bay Layout (extra 1)",
    0xA43DC78E: "Suspension (extra 22)",
    0xB6A20F91: "Suspension (extra 23)",
    0xB7E8DB30: "Suspension (extra 24)",
    0xB8F23806: "Bulletproof Glass",
    0xBCB963A5: "Suspension (extra 25)",
    0xCDFB47AB: "Body Armour 1",
    0xCF4C59E0: "Brakes (extra 3)",
    0xD32F48AB: "Suspension (extra 26)",
    0xDB37E224: "Body Armour 2",
    0xDF853EA8: "Suspension (extra 27)",
    0xE46BEB24: "Suspension (extra 28)",
    0xEAB2BA57: "Engine (extra 4)",
    0xED21C475: "Suspension (extra 29)",
    0xF5A5D6A5: "Suspension (extra 30)",
    0xF865130E: "Suspension (extra 31)",
}
parts.update(BY_SLOT)

# ---- vehicle_parts.txt ---------------------------------------------------------------------------------------
with open(os.path.join(OUT, 'vehicle_parts.txt'), 'w', encoding='utf-8', newline='\n') as f:
    f.write('# Kerosene vehicle parts (0.11.1), from the game files (tools/re/gen_vehicle_data.py; build 1.0.2.1).\n'
            '# S|slot hash|group|name: a mod slot (the hash is joaat of its name in _common/modtypes)\n'
            '# P|item hash|name: a part (catalog English names; wheel and tyre steps; a model\'s own part files)\n'
            '# K|model|kit|name|presets: a model\'s mod kits (the first is its own) and each kit\'s presets\n')
    order = [g for g, _ in GROUPS] + ['Advanced']
    named = list(NAME)  # within a group: the order NAME lists them in (Engine, Brakes...), then the rest as found
    rank = lambda w: (named.index(w) if w in NAME else 1000 + slots.index(w))
    for g in order:
        for w in sorted((w for w in slots if slot_group(w) == g), key=rank):
            f.write('S|%08X|%s|%s\n' % (joaat(w), g, slot_name(w)))
    for h in sorted(parts):
        f.write('P|%08X|%s\n' % (h, parts[h]))
    for m, ks in kits.items():
        for kit, kname in ks:
            f.write('K|%s|%s|%s|%s\n' % (m, kit, tidy_title(kname), ','.join(presets.get((m, kit), []))))
        # presets on a kit with no catalog product (rare): listed under the model's own kit name
        known = {k for k, _ in ks}
        for (mm, kit), ps in presets.items():
            if mm == m and kit not in known:
                f.write('K|%s|%s||%s\n' % (m, kit, ','.join(ps)))

with open(os.path.join(OUT, 'vehicle_model_parts.txt'), 'w', encoding='utf-8', newline='\n') as f:
    f.write('# Kerosene: each model\'s parts across all its kits\' presets (gen_vehicle_data.py), for Mod Shop > Parts for\n'
            '# This Vehicle. model|item hashes (hex, no 0x)\n')
    for m in models:
        f.write('%s|%s\n' % (m, ','.join('%X' % h for h in model_parts.get(m, []))))

print('%d slots, %d part names (%d wheel/tyre steps), %d models, %d with a title, %d kit versions added' % (
    len(slots), len(parts), numeric, len(models), len(title), len(added)))
