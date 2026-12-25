#!/usr/bin/env python3
"""Kerosene ViceHook check: Kerosene.asi still loads on every older ViceHook, and src/vhx_calls.inc is right. Also that
has_feature knows every new addon call.

    python tools/check_vicehook_calls.py                         # build/Kerosene.asi and src/vhx_calls.inc
    python tools/check_vicehook_calls.py path/to/Kerosene.asi    # another build
    python tools/check_vicehook_calls.py --vicehook ../vicehook  # also each call's version, from the release tags of a
                                                                 # git checkout of ViceHook (only read)

Windows doesn't load a plugin at all when one call it imports isn't in ViceHook.dll. So Kerosene.asi imports only the
calls every ViceHook it supports has (OLD_CALLS), and looks the newer ones up while it runs (src/vhx.h).
Exit code 1 on a problem.
"""
import argparse, os, re, struct, subprocess, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
ASI = os.path.join(ROOT, 'build', 'Kerosene.asi')
CALLS = os.path.join(ROOT, 'src', 'vhx_calls.inc')
SDK = os.path.join(ROOT, 'sdk', 'vicehook')

# In every ViceHook since 0.3.1. Don't add a newer call here to make the check pass: Kerosene would stop loading on
# the ViceHooks without it (tests/old_vicehook shows that).
OLD_CALLS = set('''
    scriptRegister scriptUnregister scriptWait nativeInit nativePush64 nativeCall nativeExists
    keyboardHandlerRegister keyboardHandlerUnregister blockGameInput drawRect drawText createTexture drawImage
    spawnObject spawnVehicle spawnPed getGameVersion getHookVersion logLine getGameBase'''.split())

def read(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        return f.read()

def ver(v):
    return '.'.join(map(str, v))

def no_comments(text):
    return re.sub(r'//[^\n]*|/\*.*?\*/', '', text, flags=re.S)

def declared(header):
    """The calls a ViceHook main.h declares (not the ones its comments name)."""
    return set(re.findall(r'^\s*VH_API\b[^;{]*?\b(\w+)\s*\([^;{]*\)\s*;', no_comments(header), re.M))

def imports(path):
    """What a 64-bit DLL imports, delay-loaded or not: [(dll, call)]."""
    with open(path, 'rb') as f:
        d = f.read()
    def u(fmt, at):
        return struct.unpack_from('<' + fmt, d, at)[0]
    pe = u('I', 0x3C)
    if d[:2] != b'MZ' or d[pe:pe + 4] != b'PE\0\0' or u('H', pe + 24) != 0x20B:
        raise ValueError('not a 64-bit Windows DLL')
    opt = pe + 24
    first = opt + u('H', pe + 20)
    sections = [struct.unpack_from('<4I', d, first + 40 * i + 8) for i in range(u('H', pe + 6))]
    def at(rva):
        for vsize, va, size, raw in sections:
            if va <= rva < va + max(vsize, size):
                return raw + rva - va
        raise ValueError(f'address {rva:#x} is in no section')
    def text(rva):
        o = at(rva)
        return d[o:d.index(b'\0', o)].decode('ascii', 'replace')
    out = []
    # (directory, entry size, where the DLL's name is, where the names of the calls are)
    for directory, size, name_at, names_at in ((1, 20, 12, 0), (13, 32, 4, 16)):
        rva = u('I', opt + 112 + 8 * directory) if directory < u('I', opt + 108) else 0
        if not rva:
            continue
        entry = at(rva)
        while u('I', entry + name_at):
            dll = text(u('I', entry + name_at))
            # A linker may leave the list of names out: the address table then holds the same until the DLL is loaded.
            thunk = at(u('I', entry + names_at) or u('I', entry + 16))
            while u('Q', thunk):
                v = u('Q', thunk)
                out.append((dll, f'#{v & 0xFFFF}' if v >> 63 else text((v & 0x7FFFFFFF) + 2)))
                thunk += 8
            entry += size
    return out

def check_asi(path, bad):
    try:
        names = sorted({n for dll, n in imports(path) if dll.lower() == 'vicehook.dll'})
    except (ValueError, struct.error) as e:
        bad.append(f'{path} can\'t be read ({e}). Build it again.')
        return
    new = [n for n in names if n not in OLD_CALLS]
    for n in new:
        bad.append(f'Kerosene.asi imports {n} from ViceHook.dll, so it won\'t load on a ViceHook without it. Give it a '
                   f'line in src/vhx_calls.inc and call vhx::calls().{n}(...) once vhx::ready says yes (src/vhx.h).')
    if not names:
        bad.append(f'{path} imports nothing from ViceHook.dll: is it a Kerosene.asi?')
    print(f'{os.path.normpath(path)}: {len(names)} calls imported from ViceHook.dll, {len(new)} of them too new')

def read_calls(bad):
    """src/vhx_calls.inc: [(feature, call, version)]."""
    out, feature, features = [], None, []
    for i, line in enumerate(read(CALLS).splitlines(), 1):
        line = line.split('//')[0].strip()
        where = f'src/vhx_calls.inc line {i}'
        f = re.fullmatch(r'VHX_FEATURE\((\w+),\s*"[^"]+"\)', line)
        c = re.fullmatch(r'VHX_CALL\((\w+),\s*(\d+),\s*(\d+),\s*(\d+)\)', line)
        if f:
            feature = f[1]
            features.append((feature, where))
        elif c:
            if not feature:
                bad.append(f'{where}: {c[1]} is above the first VHX_FEATURE. Move it under the feature that needs it.')
            if any(x[:2] == (feature, c[1]) for x in out):
                bad.append(f'{where}: {c[1]} is in {feature} twice. Delete one of the two lines.')
            out.append((feature, c[1], (int(c[2]), int(c[3]), int(c[4]))))
        elif line:
            bad.append(f'{where}: can\'t read "{line}". Write VHX_FEATURE(id, "name") or VHX_CALL(name, 0, 29, 0).')
    for name, where in features:
        if not any(x[0] == name for x in out):
            bad.append(f'{where}: {name} has no calls. Add a VHX_CALL under it, or delete it.')
    return out

def check_sdk(calls, bad):
    exported = set(re.findall(r'^\s+(\w+)', read(os.path.join(SDK, 'ViceHook.def')).split('EXPORTS', 1)[-1], re.M))
    header = declared(read(os.path.join(SDK, 'inc', 'main.h')))
    sdk = tuple(map(int, read(os.path.join(SDK, 'VERSION')).split()[0].split('.')))
    for _, name, version in calls:
        if name not in exported:
            bad.append(f'{name} (src/vhx_calls.inc) isn\'t in sdk/vicehook/ViceHook.def: a typing mistake, or run '
                       'update_vicehook.cmd for a newer ViceHook.')
        if name not in header:
            bad.append(f'{name} (src/vhx_calls.inc) isn\'t declared in sdk/vicehook/inc/main.h: a typing mistake, or run '
                       'update_vicehook.cmd for a newer ViceHook.')
        if version > sdk:
            bad.append(f'{name} says ViceHook {ver(version)}, but sdk/vicehook is {ver(sdk)}. Correct the version in '
                       'src/vhx_calls.inc.')
    print(f'src/vhx_calls.inc: {len(calls)} calls in {len({c[0] for c in calls})} features, checked against the ViceHook '
          f'{ver(sdk)} SDK')

def check_tags(repo, calls, bad):
    def git(*args):
        r = subprocess.run(['git', '-C', repo, *args], capture_output=True, encoding='utf-8', errors='replace')
        return r.stdout if r.returncode == 0 else None
    tags = sorted(tuple(map(int, t[1:].split('.'))) for t in (git('tag', '--list') or '').split()
                  if re.fullmatch(r'v\d+\.\d+\.\d+', t))
    releases = []
    for t in tags:
        header = git('show', f'v{ver(t)}:sdk/inc/main.h')
        if header is not None:
            releases.append((t, declared(header)))
    if not releases:
        bad.append(f'{repo} has no release tags with sdk/inc/main.h. Give --vicehook a git checkout of ViceHook with its '
                   'tags (git fetch --tags).')
        return
    wrong = 0
    for _, name, version in calls:
        first = next((t for t, names in releases if name in names), None)
        if first != version:
            wrong += 1
            is_in = f'the first release with it is {ver(first)}' if first else 'no release has it'
            bad.append(f'{name} says ViceHook {ver(version)}, but {is_in}. Correct the version in src/vhx_calls.inc.')
    print(f'{repo}: {len(releases)} releases, {ver(releases[0][0])} to {ver(releases[-1][0])}: {len(calls) - wrong} of '
          f'{len(calls)} versions right')

def check_has_feature(bad):
    """kParts in src/addons.cpp (has_feature's names) against include/kerosene_addon.h and docs/ADDONS.md."""
    source = no_comments(read(os.path.join(ROOT, 'src', 'addons.cpp')))
    table = re.search(r'constexpr Part kParts\[\] = \{(.*?)\n\};', source, re.S)
    parts = re.findall(r'\{"(\w+)",\s*(CALLS\(([^)]*)\)|true|false)', table[1]) if table else []
    if not parts:
        bad.append('src/addons.cpp: can\'t find has_feature\'s names (constexpr Part kParts[]).')
        return
    header = re.findall(r'\(KEROSENE_CALL\*\s*(\w+)\)\(void\* ctx', no_comments(read(os.path.join(ROOT, 'include', 'kerosene_addon.h'))))
    docs = dict(re.findall(r'^\| `(\w+)` \|[^|\n]*\| ([^|\n]*) \|\s*$', read(os.path.join(ROOT, 'docs', 'ADDONS.md')).split('| Name | For | Calls', 1)[-1].split('\n\n', 1)[0], re.M))
    page = dict(re.findall(r'^\s*\{(?:nullptr|"[^"]*"), "(\w+)", "([^"]*)"\}', read(os.path.join(ROOT, 'examples', 'api-test-addon', 'api_test_addon.cpp')), re.M))
    named, there = set(), 0
    for name, kind, calls in parts:
        calls = re.findall(r'\bt\.(\w+)', calls)
        named.update(calls)
        missing = [c for c in calls if c not in header]
        there += kind == 'true' or bool(calls and not missing)
        if missing and len(missing) < len(calls):
            bad.append(f'has_feature "{name}" stays no: {", ".join(missing)} isn\'t in include/kerosene_addon.h, but its other '
                       'calls are. Add it there, or correct the row in kParts (src/addons.cpp).')
        for where, text in (('docs/ADDONS.md\'s table of names', docs.get(name)), ('kFeatures in api_test_addon.cpp', page.get(name))):
            if text is None:
                bad.append(f'has_feature "{name}" isn\'t in {where}.')
            elif calls and re.findall(r'\w+', text) != calls:
                bad.append(f'has_feature "{name}": {where} has other calls than kParts (src/addons.cpp): {text}')
    for c in header[header.index('has_feature') + 1:]:
        if c not in named:
            bad.append(f'{c} (include/kerosene_addon.h) is in no row of kParts (src/addons.cpp), so has_feature can\'t tell addons '
                       'about it. Add it to a row, or give it one.')
    print(f'has_feature: {len(parts)} names, {there} with their calls in this Kerosene')

def declarations(path):
    """What a kerosene_addon.h declares, without comments and spacing: {'KEROSENE_LIMIT': '7', 'KeroCallV1': 'uint32_t size; ...'}."""
    text = no_comments(read(path)).replace('\\\n', ' ')
    found = re.findall(r'^[ \t]*#define (\w+)(.*)$', text, re.M)
    found += re.findall(r'\b(KEROSENE_\w+)\s*=\s*([^,}]+)', text)
    found += re.findall(r'\btypedef struct (\w+) \{(.*?)\n\}', text, re.S)
    found += [(name, kind + args) for kind, name, args in re.findall(r'\btypedef ([^{;]*?)(\w+)(\)\([^;]*\))?;', text)]
    found += [('#pragma', line) for line in re.findall(r'^[ \t]*#pragma(.*)$', text, re.M)]
    found += [('enum', head) for head in sorted(set(re.findall(r'\benum\b([^{;]*)\{', text)))]
    out = {'#pragma': '', 'enum': ''}
    for name, what in found:  # one name can have two: a macro on Windows and elsewhere
        out[name] = (out[name] + ' / ' if out.get(name) else '') + ' '.join(what.split())
    return out

def check_every_call(bad):
    """Every call of include/kerosene_addon.h is set in Kerosene's table and is in docs/ADDONS.md."""
    calls = re.findall(r'\(KEROSENE_CALL\*\s*(\w+)\)\(void\* ctx', no_comments(read(os.path.join(ROOT, 'include', 'kerosene_addon.h'))))
    source, docs = no_comments(read(os.path.join(ROOT, 'src', 'addons.cpp'))), read(os.path.join(ROOT, 'docs', 'ADDONS.md')).split('### Does it work here?')
    docs = docs[0] + docs[1].split('\n### ', 1)[1]  # has_feature's table names calls that aren't there yet
    for c in calls:
        if not re.search(rf'\bt\.{c} = ', source):
            bad.append(f'{c} (include/kerosene_addon.h) isn\'t set in Kerosene\'s table: add t.{c} = api_{c}; to fillApi in src/addons.cpp.')
        if f'`{c}`' not in docs:
            bad.append(f'{c} (include/kerosene_addon.h) isn\'t in docs/ADDONS.md\'s table of calls.')
    print(f'addon API: {len(calls)} calls')

def check_old_headers(bad):
    """Every addon header Kerosene was released with, against today's: nothing an addon was built with has changed."""
    now = declarations(os.path.join(ROOT, 'include', 'kerosene_addon.h'))
    folder, counts = os.path.join(ROOT, 'examples', 'api-test-addon', 'old_api'), []
    minor = int(re.match(r'\d+', now['KEROSENE_ADDON_ABI_MINOR'])[0])
    for version in sorted({f'1.{m}' for m in range(1, minor)} | set(os.listdir(folder))):
        if not os.path.isdir(os.path.join(folder, version)):
            bad.append(f'examples/api-test-addon/old_api/{version} is missing: put include/kerosene_addon.h there as addon API {version} was released.')
            continue
        old = declarations(os.path.join(folder, version, 'kerosene_addon.h'))
        for name, was in old.items():
            # The table grows at its end, and the version says so. Nothing else may differ.
            same = now.get(name) == was or (name == 'KEROSENE_ADDON_ABI_MINOR' and minor >= int(re.match(r'\d+', was)[0])) or (name == 'KeroseneApiV1' and now.get(name, '').startswith(was))
            if not same:
                bad.append(f'{name} isn\'t what it was in addon API {version}, so an addon built for that breaks. Put it back '
                           f'as it is in examples/api-test-addon/old_api/{version}/kerosene_addon.h, and add something new instead.')
        counts.append(f'{version}: {len(old)}')
    print(f'old addon headers, declarations still the same: {", ".join(counts)}')

def main():
    ap = argparse.ArgumentParser(description='Kerosene.asi still loads on every older ViceHook, and src/vhx_calls.inc is right.')
    ap.add_argument('asi', nargs='?', help='the Kerosene.asi to check (build/Kerosene.asi)')
    ap.add_argument('--vicehook', metavar='FOLDER', help='a git checkout of ViceHook: checks the versions by its release tags')
    args = ap.parse_args()
    bad = []
    if args.asi or os.path.isfile(ASI):
        if os.path.isfile(args.asi or ASI):
            check_asi(args.asi or ASI, bad)
        else:
            bad.append(f'{args.asi} not found.')
    else:
        print('build/Kerosene.asi: SKIPPED, not built yet (build.bat makes it), so what it imports was not checked')
    calls = read_calls(bad)
    check_sdk(calls, bad)
    check_has_feature(bad)
    check_every_call(bad)
    check_old_headers(bad)
    if args.vicehook:
        check_tags(args.vicehook, calls, bad)
    for b in bad:
        print('PROBLEM: ' + b)
    print(f'{len(bad)} problem{"" if len(bad) == 1 else "s"}' if bad else 'All good')
    return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main())
