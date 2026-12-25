#!/usr/bin/env node
// Self-test of the Workshop tool: a theme and an addon go through add, review, publish and verify in a temporary folder,
// and every refusal the tool promises is tried. `node tools/workshop/test.mjs` (no network, nothing outside a temp folder).
// `--keep <dir>` leaves the published folder there (the simulator's Workshop run serves it: tests/sim/run_sim.sh).
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { parsePe, validPath, cmpVersion, requireProblem } from './kws.mjs';
import { png, dll, folder, wav, mp3, gif, ttf, zip } from './fixtures.mjs';
import { themeFileProblem } from './themefiles.mjs';

const KWS = path.join(path.dirname(fileURLToPath(import.meta.url)), 'kws.mjs');
let pass = 0, failed = 0;
const check = (ok, what) => { ok ? pass++ : failed++; console.log(`  ${ok ? 'PASS' : 'FAIL'}  ${what}`); };
const kws = (...a) => {
  try { return { ok: true, out: execFileSync(process.execPath, [KWS, ...a], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }) }; }
  catch (e) { return { ok: false, out: `${e.stdout || ''}${e.stderr || ''}` }; }
};

// ---- the run -----------------------------------------------------------------------------------------------------
const keepAt = (() => { const i = process.argv.indexOf('--keep'); return i > 0 ? process.argv[i + 1] : ''; })();
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'kws-test-'));
const store = path.join(tmp, 'store'), out = keepAt || path.join(tmp, 'out'), up = path.join(tmp, 'up');
const keyFile = path.join(tmp, 'key.pem');
try {
  console.log('== the tool\'s helpers');
  check(validPath('theme.ini') && validPath('img/banner.png') && !validPath('../x.ini') && !validPath('a/./b.png') && !validPath('con.png') &&
    !validPath('/abs.ini') && !validPath('a\\b.ini') && !validPath('x.png.') && validPath('a/b/c/d/e.png') && !validPath('a/b/c/d/e/f/g.png'), 'paths: the same rules as Kerosene');
  check(cmpVersion('1.2.0', '1.10.0') < 0 && cmpVersion('1.0.0-alpha', '1.0.0') < 0 && cmpVersion('1.0', '1.0.0') === 0, 'versions compare as semver');
  const pe = parsePe(dll({ manifest: { id: 'a.b', version: '2.0.0', name: 'AB' }, imports: [{ dll: 'KERNEL32.dll', fns: ['CreateProcessW'] }] }));
  check(pe.exports.kerosene_addon_init !== undefined && pe.manifest?.id === 'a.b' && pe.manifest.version === '2.0.0', 'PE: exports and the manifest are read');
  check(pe.imports[0]?.fns[0] === 'CreateProcessW', 'PE: imports are read');
  const reqs = ['kerosene >= 0.13.5', 'io.x.lib ^1.2', '? io.x.voice', '! io.x.old < 2'];
  check(JSON.stringify(parsePe(dll({ requires: reqs })).requires) === JSON.stringify(reqs) && parsePe(dll()).requires === null,
    'PE: KEROSENE_ADDON_REQUIRES\'s lines are read (none: null)');
  check(['io.x >= 1.2', '? io.x', '! io.x < 2', 'io.x ^1.2', 'io.x>=1.2,<2', 'io.x *', 'io.x v1.2', 'io.x 1.2'].every((l) => requireProblem(l) === '') &&
    requireProblem('io.x >= banana') === '"banana" isn\'t a version' && requireProblem('>= 1.2') !== '' && requireProblem('.io.x') !== '' &&
    requireProblem('io.x 1 2 3 4 5 6 7 8 9') === 'more than 8 versions', 'requirement lines: read as Kerosene reads them');

  console.log('== keygen, init');
  let r = kws('keygen', '--out', keyFile, '--no-source');
  const pub = /Public key: ([0-9a-f]{64})/.exec(r.out)?.[1];
  check(r.ok && pub && fs.existsSync(keyFile), 'a signing key is made');
  check(!kws('keygen', '--out', keyFile, '--no-source').ok, 'an existing key is never overwritten without --force');
  check(kws('init', store).ok && fs.existsSync(path.join(store, 'db.json')), 'a store is made');

  console.log('== a theme');
  const theme = folder(path.join(up, 'neon'), {
    'workshop.json': JSON.stringify({ id: 'test.neon-nights', type: 'theme', name: 'Neon Nights', author: 'Tester', version: '1.0.0',
      summary: 'Pink and blue, after dark.', tags: ['dark', 'neon'], thumbnail: 'thumb.png', changelog: 'First version.' }),
    'neon.ini': 'name = Neon Nights\nbase = Neon Pink\naccent = #FF3EA5\nbanner_image = img/banner.png\n',
    'img/banner.png': png(64, 16, [255, 62, 165]),
    'thumb.png': png(160, 90, [40, 10, 60]),
  });
  r = kws('add', store, theme);
  check(r.ok && /approved/.test(r.out), `the theme is added and approved (${r.out.trim().split('\n')[0]})`);
  check(!kws('add', store, theme).ok, 'the same version twice is refused');
  const bad = (name, files, why) => {
    const d = folder(path.join(up, name), files);
    const res = kws('add', store, d);
    check(!res.ok, `refused: ${why}${res.ok ? '' : ` (${res.out.trim().split('\n').pop().replace(/^kws: /, '')})`}`);
  };
  const meta = (o) => JSON.stringify({ id: 'test.bad', type: 'theme', name: 'Bad', author: 'T', version: '1.0.0', summary: 'x', ...o });
  bad('b1', { 'workshop.json': meta({}), 'x.ini': 'banner_image = missing.png\n' }, 'an image the .ini names but the upload lacks');
  bad('b2', { 'workshop.json': meta({}), 'x.ini': 'a=1\n', 'p.png': Buffer.from('not a png') }, 'a .png that isn\'t one');
  bad('b3', { 'workshop.json': meta({ id: '../evil' }), 'x.ini': 'a=1\n' }, 'an id with ../');
  bad('b4', { 'workshop.json': meta({ id: 'Kerosene' }), 'x.ini': 'a=1\n' }, 'Kerosene\'s own name as an id');
  bad('b5', { 'workshop.json': meta({}), 'sub/x.ini': 'a=1\n' }, 'a theme without an .ini at its top');
  bad('b6', { 'workshop.json': meta({ homepage: 'http://insecure' }), 'x.ini': 'a=1\n' }, 'a homepage that isn\'t https');
  const big = png(4200, 8, [1, 2, 3]);
  bad('b7', { 'workshop.json': meta({}), 'x.ini': 'a=1\n', 'big.png': big }, 'a picture wider than 4096');
  // 0.13.5: pictures, fonts and sounds a theme may carry, each checked
  check(!themeFileProblem('a.wav', wav(0.2)) && !themeFileProblem('a.mp3', mp3(20)) && !themeFileProblem('a.gif', gif(3)) &&
    !themeFileProblem('a.ttf', ttf()) && !themeFileProblem('a.png', png(8, 8, [1, 2, 3])), 'a WAV, an MP3, a GIF, a font and a PNG pass their checks');
  check(/seconds/.test(themeFileProblem('a.wav', wav(6))) && /seconds/.test(themeFileProblem('a.mp3', mp3(220))), 'a sound over 5 seconds is refused (WAV and MP3)');
  check(/120 frames/.test(themeFileProblem('a.gif', gif(121))) && /TrueType/.test(themeFileProblem('a.ttf', Buffer.from('not a font at all'))) &&
    /isn't a GIF/.test(themeFileProblem('a.gif', png(4, 4, [1, 1, 1]))), 'a GIF of 121 frames, a font that isn\'t one, a PNG named .gif: refused');
  check(/a theme holds only/.test(themeFileProblem('a.bmp', Buffer.alloc(10))) && /KB at most/.test(themeFileProblem('a.wav', Buffer.alloc(2 << 20))),
    'a BMP, and a sound over 1 MB: refused');
  bad('b9', { 'workshop.json': meta({}), 'x.ini': 'sound_nav = gone.wav\n' }, 'a sound the .ini names but the upload lacks');
  bad('b10', { 'workshop.json': meta({}), 'x.ini': 'sound_nav = long.wav\n', 'long.wav': wav(6) }, 'a sound over 5 seconds');
  bad('b11', { 'workshop.json': meta({}), 'x.ini': 'font = f.ttf\n', 'f.ttf': 'not a font' }, 'a font file that isn\'t one');
  bad('b12', { 'workshop.json': meta({}), 'x.ini': 'font_body = gone.otf, bold\n' }, 'a group font (with its style) whose file the upload lacks');
  // 0.13.5: the style engine's <part>_<property> keys
  const glass = folder(path.join(up, 'glass'), {
    'workshop.json': JSON.stringify({ id: 'test.glass', type: 'theme', name: 'Glass', author: 'Tester', version: '1.0.0', summary: 'Rounded.' }),
    'glass.ini': 'name = Glass\ncorner_radius = 10\nmenu_radius = 16\nselection_top = #2EF2FF55\nfooter_image = img/f.png\n' +
      'desc_image = img/f.png\ndesc_image_fit = cover\ntoggle_on_color = #00FF00\nselect_style = pill\nrow_image_tint = #FFFFFF\n' +
      'sound_nav = nav.wav\nparticles = snow\nparticle_image = flake.gif\nfont = Glass.ttf\nfont_headers = Glass.ttf, bold, italic\nbackdrop_image = flake.gif\n$pic = img/f.png\nbanner_image = $pic\n' +
      'mystery_color = #FFFFFF\n',
    'img/f.png': png(32, 8, [1, 2, 3]),
    'nav.wav': wav(0.3), 'flake.gif': gif(4), 'Glass.ttf': ttf(), 'notes.txt': 'left out',
  });
  const store2 = path.join(tmp, 'store2');  // its own store: the catalog checks below count the first one's items
  kws('init', store2);
  r = kws('add', store2, glass);
  const notes = r.out;
  check(r.ok && !/unknown key (corner_radius|menu_radius|selection_top|footer_image|desc_image)/.test(notes) && /unknown key mystery_color/.test(notes),
    'a theme with the style engine\'s keys: known (an unknown key is still a note)');
  check(!/toggle_on_color|select_style|particle/.test(notes) && /row_image_tint: drawn by a later Kerosene/.test(notes),
    '... a property a later Kerosene draws is a note saying so (the rest, particles too, are known)');
  const glassFiles = JSON.parse(fs.readFileSync(path.join(store2, 'db.json'), 'utf8')).items['test.glass']?.versions['1.0.0']?.files?.map((f) => f.path) ?? [];
  check(['nav.wav', 'flake.gif', 'Glass.ttf', 'img/f.png'].every((f) => glassFiles.includes(f)) && !glassFiles.includes('notes.txt') && /notes.txt: not a theme file/.test(notes),
    `... its sound, GIF and font file are carried, a text file left out (${glassFiles.join(', ')})`);
  const glassDb = JSON.parse(fs.readFileSync(path.join(store2, 'db.json'), 'utf8')).items['test.glass'];
  check(glassDb && glassDb.versions['1.0.0'].min_kerosene === '0.13.5', '... and it needs Kerosene 0.13.5 (min_kerosene set)');
  bad('b8', { 'workshop.json': meta({}), 'x.ini': 'select_image = nope.png\n' }, 'a style engine picture the upload lacks');
  // kws inspect on a theme zip, laid out as the Theme Studio's Export writes it
  const zipFile = path.join(tmp, 'Studio-1.0.0.zip');
  fs.writeFileSync(zipFile, zip({ 'Kerosene/themes/My Studio/theme.ini': "# Made in Kerosene's Theme Studio\nname = My Studio\nrequires_kerosene = 0.13.5\n" +
    'corner_radius = 8\nbanner_image = b.png\nsound_select = s.mp3\nparticles = image\nparticle_image = p.gif\n',
    'Kerosene/themes/My Studio/b.png': png(16, 8, [1, 2, 3]), 'Kerosene/themes/My Studio/s.mp3': mp3(8), 'Kerosene/themes/My Studio/p.gif': gif(2) }));
  r = kws('inspect', zipFile);
  check(r.ok && /no warnings/.test(r.out) && /requires_kerosene: 0.13.5/.test(r.out) && /p\.gif/.test(r.out), `kws inspect: a Studio export is taken with no warnings`);
  fs.writeFileSync(zipFile, zip({ 'My Studio/theme.ini': 'name = X\nsound_select = s.mp3\n' }));
  check(!kws('inspect', zipFile).ok, 'kws inspect: a zip missing a file its theme names is refused');

  console.log('== an addon');
  const addonMeta = { id: 'test.hello-addon', type: 'addon', name: 'Hello Addon', author: 'Tester', version: '1.0.0', summary: 'Says hello.' };
  const addon = folder(path.join(up, 'hello'), {
    'workshop.json': JSON.stringify(addonMeta),
    'Hello.asi': dll({ manifest: { id: 'test.hello-addon', name: 'Hello Addon', version: '1.0.0', api: 3 }, imports: [{ dll: 'WININET.dll', fns: ['InternetOpenW'] }] }),
    'Kerosene/addons/hello/vehicles.txt': 'Hello|buffalo\n',
    'README.md': '# Hello\n',
  });
  r = kws('add', store, addon);
  check(r.ok && /pending/.test(r.out), 'the addon is added, waiting for review');
  check(/README\.md: a document, left out/.test(r.out), 'its README is left out');
  check(/wininet\.dll/i.test(r.out), 'its network import is pointed out to the reviewer');
  bad('a1', { 'workshop.json': JSON.stringify({ ...addonMeta, version: '1.0.1' }), 'Hello.asi': dll({ manifest: { id: 'someone.else', version: '1.0.1' } }) }, 'a manifest with another id');
  bad('a2', { 'workshop.json': JSON.stringify({ ...addonMeta, version: '1.0.1' }), 'Hello.asi': dll({ exports: ['DllMain'] }) }, 'a DLL that isn\'t an addon');
  bad('a3', { 'workshop.json': JSON.stringify({ ...addonMeta, version: '1.0.1' }), 'Hello.asi': dll({ sectionName: 'UPX0' }) }, 'a packed .asi');
  bad('a4', { 'workshop.json': JSON.stringify({ ...addonMeta, version: '1.0.1' }), 'Hello.asi': dll(), 'evil.bat': 'x' }, 'a script');
  bad('a5', { 'workshop.json': JSON.stringify({ ...addonMeta, version: '1.0.1' }), 'Hello.asi': dll(), 'Kerosene/settings.ini': 'x' }, 'a file in Kerosene\'s own folder');
  bad('a6', { 'workshop.json': JSON.stringify({ ...addonMeta, version: '1.0.1' }), 'Hello.asi': dll(), 'version.dll': dll() }, 'a DLL named like Windows\' own');
  bad('a7', { 'workshop.json': JSON.stringify({ ...addonMeta, version: '1.0.1' }), 'Hello.asi': dll(), 'sub/Other.asi': dll() }, 'an .asi in a folder');
  bad('a8', { 'workshop.json': JSON.stringify({ ...addonMeta, version: '1.0.1' }), 'Hello.asi': dll({ requires: ['io.x >= soon'] }) }, 'a requirement Kerosene can\'t read');
  bad('a9', { 'workshop.json': JSON.stringify({ ...addonMeta, version: '1.0.1' }), 'Hello.asi': dll({ requires: ['test.hello-addon'] }) }, 'a requirement on itself');
  // Data extensions (.lsix, .bc1) and declarative addon.json metadata (game_patches, external_tools, setup_prompts)
  const metaAddon = folder(path.join(up, 'meta-addon'), {
    'workshop.json': JSON.stringify({ ...addonMeta, id: 'test.meta-addon', name: 'Meta Addon', version: '1.0.0' }),
    'MetaAddon.asi': dll({ manifest: { id: 'test.meta-addon', name: 'Meta Addon', version: '1.0.0', api: 4 } }),
    'Kerosene/addons/meta/index.lsix': Buffer.from([1, 2, 3, 4]),
    'Kerosene/addons/meta/icon.bc1': Buffer.from([5, 6, 7, 8]),
    'Kerosene/addons/meta/addon.json': JSON.stringify({
      schema: 1,
      game_patches: [{ id: 'radio-icon', kind: 'ttpf_texture', target: 'data/ttdb/ui/ttdb_ui.ttpf', slot: 'RADIO_STATION_WKTT', source: 'icon.bc1' }],
      external_tools: [{ id: 'ffmpeg', optional: true, reason: 'Audio decoding' }],
      setup_prompts: [{ id: 'station_name', kind: 'text', label: 'Station Name', default: 'ViceWave', target_file: 'station.ini', target_key: 'name' }],
    }),
  });
  r = kws('add', store, metaAddon);
  check(r.ok && /requests game patch \(ttpf_texture\)/.test(r.out) && /declares optional external tool: ffmpeg/.test(r.out),
    'an addon with .lsix, .bc1 and valid addon.json is accepted and noted for review');
  const metaDb = JSON.parse(fs.readFileSync(path.join(store, 'db.json'), 'utf8')).items['test.meta-addon'];
  check(metaDb && metaDb.versions['1.0.0'].min_kerosene === '0.15.0-alpha', '... and it needs Kerosene 0.15.0-alpha, the first that takes those files');
  bad('a10', {
    'workshop.json': JSON.stringify({ ...addonMeta, id: 'test.bad-meta', version: '1.0.0' }),
    'Bad.asi': dll({ manifest: { id: 'test.bad-meta', name: 'Bad', version: '1.0.0', api: 4 } }),
    'Kerosene/addons/bad/addon.json': JSON.stringify({ schema: 1, game_patches: [{ id: 'p1', kind: 'game_file', target: '../escape.bin', source: 'a.dat' }], }),
    'Kerosene/addons/bad/a.dat': 'x',
  }, 'addon.json with path traversal in target');
  bad('a11', {
    'workshop.json': JSON.stringify({ ...addonMeta, id: 'test.bad-meta2', version: '1.0.0' }),
    'Bad2.asi': dll({ manifest: { id: 'test.bad-meta2', name: 'Bad2', version: '1.0.0', api: 4 } }),
    'Kerosene/addons/bad2/addon.json': JSON.stringify({ schema: 1, game_patches: [{ id: 'p1', kind: 'ttpf_texture', target: 'data/ttdb/ui/ttdb_ui.ttpf', slot: 'SLOT_A', source: 'missing.bc1' }] }),
  }, 'addon.json naming a patch source not in the upload');
  bad('a12', {
    'workshop.json': JSON.stringify({ ...addonMeta, id: 'test.bad-meta3', version: '1.0.0' }),
    'Bad3.asi': dll({ manifest: { id: 'test.bad-meta3', name: 'Bad3', version: '1.0.0', api: 4 } }),
    'Kerosene/addons/bad3/addon.json': '{"schema":1,"game_patches":[{"id":"p1","kind":"game_file","target":"data/a.bin","source":"a.dat"}],"game_patches":[]}',
    'Kerosene/addons/bad3/a.dat': 'x',
  }, 'addon.json with duplicate JSON keys');
  bad('a13', {
    'workshop.json': JSON.stringify({ ...addonMeta, id: 'test.bad-meta4', version: '1.0.0' }),
    'Bad4.asi': dll({ manifest: { id: 'test.bad-meta4', name: 'Bad4', version: '1.0.0', api: 4 } }),
    'Kerosene/addons/bad4/addon.json': '{"schema":1}' + ' '.repeat(256 * 1024),
  }, 'addon.json exceeding the 256 KB runtime limit');
  bad('a14', {
    'workshop.json': JSON.stringify({ ...addonMeta, id: 'test.bad-meta5', version: '1.0.0' }),
    'Bad5.asi': dll({ manifest: { id: 'test.bad-meta5', name: 'Bad5', version: '1.0.0', api: 4 } }),
    'Kerosene/addons/one/addon.json': '{"schema":1}',
    'Kerosene/addons/two/addon.json': '{"schema":1}',
  }, 'two addon.json files in one upload');
  for (const [n, key] of ['game_patches', 'external_tools', 'setup_prompts'].entries())
    bad(`a${15 + n}`, {
      'workshop.json': JSON.stringify({ ...addonMeta, id: `test.bad-meta${6 + n}`, version: '1.0.0' }),
      'Bad.asi': dll({ manifest: { id: `test.bad-meta${6 + n}`, name: 'Bad', version: '1.0.0', api: 4 } }),
      'Kerosene/addons/bad/addon.json': JSON.stringify({ schema: 1, [key]: {} }),
    }, `addon.json whose ${key} isn't an array`);
  for (const [n, json, why] of [
    [18, '{"schema":1,"setup_prompts":[{"id":"a","kind":"text","label":"\\uD800"}]}', 'half a surrogate pair'],
    [19, '{"schema":1,"extra":' + '['.repeat(70) + ']'.repeat(70) + '}', '70 levels of nesting'],
    [20, '{"schema":1.5}', 'a schema that isn\'t 1'],
  ])
    bad(`a${n}`, {
      'workshop.json': JSON.stringify({ ...addonMeta, id: `test.unread${n}`, version: '1.0.0' }),
      'Bad.asi': dll({ manifest: { id: `test.unread${n}`, name: 'Bad', version: '1.0.0', api: 4 } }),
      'Kerosene/addons/bad/addon.json': json,
    }, `addon.json with ${why}, which the game can't read`);
  for (const [id, json, want] of [['test.asks', { schema: 1, external_tools: [{ id: 'ffmpeg' }] }, '0.15.0-alpha'], ['test.asks-nothing', { schema: 1 }, '']]) {
    r = kws('add', store, folder(path.join(up, id), {
      'workshop.json': JSON.stringify({ ...addonMeta, id, name: id, version: '1.0.0' }),
      'Asks.asi': dll({ manifest: { id, name: id, version: '1.0.0', api: 3 } }),
      'Kerosene/addons/asks/addon.json': JSON.stringify(json),
    }));
    const got = r.ok && (JSON.parse(fs.readFileSync(path.join(store, 'db.json'), 'utf8')).items[id].versions['1.0.0'].min_kerosene ?? '');
    check(r.ok && got === want, want ? 'an addon.json that asks for something needs 0.15.0-alpha, on API 1.3 too' : '... and one that asks for nothing needs no version');
  }
  check(!kws('review', store, 'test.hello-addon', '1.0.0', '--approve').ok, 'an addon can\'t be approved before it\'s scanned');
  check(kws('review', store, 'test.hello-addon', '1.0.0', '--approve', '--without-scan', '--by', 'tester').ok, '... unless the reviewer says so');

  console.log('== publish and verify');
  r = kws('publish', store, '--key', keyFile, '--out', out);
  check(r.ok && /catalog 1: 2 item/.test(r.out), 'catalog 1 is published with both items');
  check(kws('verify', out, '--pub', pub).ok, 'verify: the signature and every file check out');
  const cat = JSON.parse(fs.readFileSync(path.join(out, 'index.json'), 'utf8'));
  check(cat.items.find((i) => i.id === 'test.hello-addon')?.api === 3, 'the addon\'s API version comes from its manifest');
  check(fs.existsSync(path.join(out, 'zips', 'test.neon-nights-1.0.0.zip')) && fs.existsSync(path.join(out, 'index.html')), 'a zip per item and a web page');
  const other = crypto.generateKeyPairSync('ed25519').publicKey.export({ format: 'der', type: 'spki' }).subarray(-32).toString('hex');
  check(!kws('verify', out, '--pub', other).ok, 'verify: another key is refused');
  const idx = path.join(out, 'index.json'), saved = fs.readFileSync(idx);
  fs.writeFileSync(idx, saved.toString().replace('Neon Nights', 'Neon Nightz'));
  check(!kws('verify', out, '--pub', pub).ok, 'verify: a changed catalog is refused');
  fs.writeFileSync(idx, saved);

  console.log('== an update and a revocation');
  fs.writeFileSync(path.join(theme, 'workshop.json'), JSON.stringify({ ...JSON.parse(fs.readFileSync(path.join(theme, 'workshop.json'))), version: '1.1.0', changelog: 'Bluer.' }));
  fs.writeFileSync(path.join(theme, 'neon.ini'), 'name = Neon Nights\nbase = Ocean Cyan\naccent2 = #2EE6FF\nbanner_image = img/banner.png\n');
  check(kws('add', store, theme).ok, 'version 1.1.0 of the theme');
  check(kws('revoke', store, 'test.hello-addon', '1.0.0', '--reason', 'Testing revocation').ok, 'the addon\'s 1.0.0 is revoked');
  r = kws('publish', store, '--key', keyFile, '--out', out);
  const cat2 = JSON.parse(fs.readFileSync(path.join(out, 'index.json'), 'utf8'));
  check(r.ok && cat2.sequence === 2 && cat2.items.find((i) => i.id === 'test.neon-nights')?.version === '1.1.0', 'catalog 2 has the new theme');
  check(cat2.revoked.some((x) => x.id === 'test.hello-addon') && !cat2.items.some((i) => i.id === 'test.hello-addon'), '... and lists the revocation, not the addon');
  check(kws('verify', out, '--pub', pub).ok, 'verify catalog 2');
  check(kws('remove', store, 'test.neon-nights').ok, 'an item is taken off quietly');
  kws('publish', store, '--key', keyFile, '--out', out);
  const cat3 = JSON.parse(fs.readFileSync(path.join(out, 'index.json'), 'utf8'));
  check(cat3.sequence === 3 && !cat3.items.some((i) => i.id === 'test.neon-nights') && !cat3.revoked.some((r) => r.id === 'test.neon-nights'), '... the next catalog leaves it out, without a revocation');
  if (keepAt) fs.writeFileSync(path.join(out, 'PUBLIC_KEY'), pub + '\n');
} finally {
  if (!keepAt || !out.startsWith(tmp)) fs.rmSync(tmp, { recursive: true, force: true });
}
console.log(`\n${pass} passed, ${failed} failed`);
process.exit(failed ? 1 : 0);
