#!/usr/bin/env node
// Kerosene Workshop tool (kws), Node 18+ and nothing to install. kerosene.gg makes the in-game Workshop's list itself,
// from its Workshop listings (the website's src/lib/workshop/game.ts); what you need from here is the key:
//
//   node tools/workshop/kws.mjs keygen                      make the signing key (once) and put its public half in the source
//   node tools/workshop/kws.mjs server-key                  the one-line value for the server's WORKSHOP_SIGNING_KEY secret
//
// The rest is a self-contained Workshop, used by the simulator's tests (tests/sim/workshop_fixture.mjs) and for checking
// a list by hand:
//   node tools/workshop/kws.mjs init <store>                a new store: the Workshop's database and its files
//   node tools/workshop/kws.mjs add <store> <folder>        check an upload (workshop.json + its files) and add it as a version
//   node tools/workshop/kws.mjs scan <store> --vt-key K     VirusTotal: every file not scanned yet
//   node tools/workshop/kws.mjs review <store> <id> <ver> --approve | --reject "why"
//   node tools/workshop/kws.mjs revoke <store> <id> <ver|*> --reason "why"
//   node tools/workshop/kws.mjs feature <store> <id> on|off
//   node tools/workshop/kws.mjs remove <store> <id>         take an item off the list quietly (a test, a mistake); not a revocation
//   node tools/workshop/kws.mjs downloads <store> <counts.json>   download counts (from the web server's logs)
//   node tools/workshop/kws.mjs publish <store> --key <pem> --out <dir>   the signed folder kerosene.gg serves
//   node tools/workshop/kws.mjs verify <dir> --pub <hex>    check a published folder exactly as Kerosene does
//   node tools/workshop/kws.mjs inspect <file.asi>          what an addon is: exports, imports, its manifest
//   node tools/workshop/kws.mjs list <store>                what the store holds
//
// The store is a folder: db.json (every item, every version and its state) and blobs/<sha256> (each file once). The
// signing key is secret: keep it out of every repository; on the web server it lives only as a secret environment
// variable. docs/WORKSHOP.md has the whole flow.
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { themeFileProblem, THEME_EXT, readZip } from './themefiles.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const REPO = path.resolve(HERE, '..', '..');
const KEROSENE_VERSION = (() => {
  try {
    return /KEROSENE_VERSION_STRING\s+"([^"]+)"/.exec(fs.readFileSync(path.join(REPO, 'src', 'version.h'), 'utf8'))[1];
  } catch { return '0.0.0'; }
})();
const ADDON_API_MINOR = (() => {
  try {
    return Number(/KEROSENE_ADDON_ABI_MINOR\s+(\d+)u/.exec(fs.readFileSync(path.join(REPO, 'include', 'kerosene_addon.h'), 'utf8'))[1]);
  } catch { return 3; }
})();

// The same limits Kerosene keeps (src/workshop.cpp): an upload over them would be refused by every player's copy.
const LIMITS = { themeBytes: 8 << 20, addonBytes: 64 << 20, files: 64, thumbBytes: 256 << 10, thumbMaxW: 1280, thumbMaxH: 720,
  pngMaxSide: 2048, name: 48, author: 48, summary: 200, description: 1500, changelog: 1000, tags: 8, tag: 24 };
const DEFAULT_BASE = 'https://kerosene.gg/workshop/v1/';

// ---- small helpers -------------------------------------------------------------------------------------------------
class UserError extends Error {}
const fail = (msg) => { throw new UserError(msg); };
const sha256 = (buf) => crypto.createHash('sha256').update(buf).digest('hex');
const today = () => new Date().toISOString().slice(0, 10);
// JSON as editors save it: a byte order mark (Notepad's) is dropped; a broken file says which file and why.
function readJson(p) {
  const text = fs.readFileSync(p, 'utf8').replace(/^\uFEFF/, '');
  if (!text.trim() || /^\0+$/.test(text)) fail(`${p} is empty`);
  try { return JSON.parse(text); } catch (e) { fail(`${p} isn't valid JSON: ${e.message}`); }
}
function writeAtomic(p, data) {
  fs.mkdirSync(path.dirname(p), { recursive: true });
  const tmp = `${p}.tmp-${process.pid}`;
  fs.writeFileSync(tmp, data);
  fs.renameSync(tmp, p);
}
function args(argv) {
  const pos = [], opt = {};
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a.startsWith('--')) {
      const k = a.slice(2);
      const next = argv[i + 1];
      if (next === undefined || next.startsWith('--')) opt[k] = true;
      else { opt[k] = next; i++; }
    } else pos.push(a);
  }
  return { pos, opt };
}

// ---- versions (semver, as updates.cpp reads them) --------------------------------------------------------------------
function parseVersion(v) {
  const m = /^v?(\d{1,5})\.(\d{1,5})(?:\.(\d{1,5}))?(?:-([0-9A-Za-z.-]+))?(?:\+[0-9A-Za-z.-]+)?$/.exec(String(v).trim());
  return m ? { n: [Number(m[1]), Number(m[2]), Number(m[3] || 0)], pre: m[4] || '' } : null;
}
function cmpVersion(a, b) {
  const x = parseVersion(a), y = parseVersion(b);
  for (let i = 0; i < 3; i++) if (x.n[i] !== y.n[i]) return x.n[i] < y.n[i] ? -1 : 1;
  if (x.pre === y.pre) return 0;
  if (!x.pre) return 1;
  if (!y.pre) return -1;
  const pa = x.pre.split('.'), pb = y.pre.split('.');
  for (let i = 0; i < Math.min(pa.length, pb.length); i++) {
    const na = /^\d+$/.test(pa[i]), nb = /^\d+$/.test(pb[i]);
    if (na && nb) { if (Number(pa[i]) !== Number(pb[i])) return Number(pa[i]) < Number(pb[i]) ? -1 : 1; }
    else if (na !== nb) return na ? -1 : 1;
    else if (pa[i] !== pb[i]) return pa[i] < pb[i] ? -1 : 1;
  }
  return pa.length === pb.length ? 0 : pa.length < pb.length ? -1 : 1;
}

// ---- ids and paths (the same rules as src/workshop.cpp) ------------------------------------------------------------------
function validId(id) {
  return typeof id === 'string' && /^[A-Za-z0-9_][A-Za-z0-9._-]{0,63}$/.test(id) && !['kerosene', 'vicehook'].includes(id.toLowerCase());
}
const RESERVED = /^(con|prn|aux|nul|com[0-9]|lpt[0-9])$/i;
// (addon API 1.3) One KEROSENE_ADDON_REQUIRES line, as Kerosene reads it: [? or !] an addon id, then versions (>= 1.2,
// < 2, = 1.4.1, ^1.2, a version alone: that or later; * any). '' when it's fine, else why not.
function requireProblem(line) {
  const m = /^\s*([?!])?\s*([A-Za-z0-9._-]+)(.*)$/.exec(line);
  if (!m || m[2].startsWith('.') || m[2].endsWith('.') || m[2].includes('..')) return 'it doesn\'t start with an addon id';
  const rest = m[3].replace(/,/g, ' ').trim();
  let conds = 0;
  for (const tok of rest.match(/(>=|<=|==|[<>=^])?\s*[^\s<>=^]+/g) || []) {
    const v = tok.trim().replace(/^(>=|<=|==|[<>=^])\s*/, '');
    if (v === '*') continue;
    if (!/^[vV]?\d[A-Za-z0-9.+-]*$/.test(v)) return `"${v}" isn't a version`;
    conds += tok.trim().startsWith('^') ? 2 : 1;
  }
  if (conds > 8) return 'more than 8 versions';
  return '';
}
function validPath(p) {
  if (typeof p !== 'string' || !p || p.length > 160 || p.endsWith('/')) return false;
  const segs = p.split('/');
  if (segs.length > 6) return false;
  return segs.every((s) => s && s.length <= 64 && s !== '.' && s !== '..' && !/[. ]$/.test(s) && !/^ /.test(s) &&
    /^[A-Za-z0-9._ ()-]+$/.test(s) && !RESERVED.test(s.split('.')[0]));
}

// Where an addon's file may go in the mods folder (Kerosene's addonPathOk, src/workshop.cpp, and the website's game.ts):
// "" when it may, else why not.
const ADDON_EXT = ['.asi', '.dll', '.ini', '.txt', '.json', '.png', '.bin', '.cfg', '.toml', '.lua', '.dat', '.xml', '.csv', '.lsix', '.bc1'];
const SYSTEM_DLLS = new Set(['version', 'winmm', 'winhttp', 'wininet', 'dinput8', 'dinput', 'dsound', 'dxgi', 'd3d9', 'd3d10', 'd3d11', 'd3d12',
  'd3dcompiler_47', 'opengl32', 'xinput1_3', 'xinput1_4', 'xinput9_1_0', 'kernel32', 'user32', 'gdi32', 'advapi32', 'ws2_32', 'bcrypt', 'crypt32',
  'ntdll', 'shell32', 'ole32', 'comctl32', 'dbghelp', 'msvcp140', 'vcruntime140', 'vcruntime140_1', 'ucrtbase', 'amd_ags_x64', 'nvapi64',
  'sl.interposer', 'nvngx_dlss', 'libxess', 'ffx_fsr2_api_x64']);
function addonPathWhy(p) {
  const l = p.toLowerCase(), ext = path.extname(l), top = !l.includes('/');
  if (!ADDON_EXT.includes(ext)) return 'a kind of file an addon may not install';
  if ((ext === '.asi' || ext === '.dll') && !top) return 'an .asi or .dll goes beside Kerosene.asi, not in a folder';
  if (['kerosene.asi', 'vicehook.dll', 'vicehook.ini'].includes(l) || l.startsWith('kerosene-backup/')) return 'Kerosene\'s own file';
  if (l.startsWith('kerosene/') && (!l.startsWith('kerosene/addons/') || l.split('/').length < 4)) return 'an addon\'s files in Kerosene\'s folder go in Kerosene/addons/<its folder>/';
  if (ext === '.dll' && SYSTEM_DLLS.has(l.slice(0, -4))) return 'a DLL named like one of Windows\' or the game\'s';
  return '';
}

function validMetaId(id) {
  return typeof id === 'string' && /^[A-Za-z0-9._-]{1,64}$/.test(id);
}
// Reject duplicate object keys in JSON so JS validation and Kerosene's C++ json.cpp always interpret the same fields.
function findDuplicateJsonKey(text) {
  let i = 0;
  const n = text.length;
  const ws = () => { while (i < n && /[ \t\r\n]/.test(text[i])) i++; };
  const readStr = () => {
    const start = i++;
    while (i < n) {
      if (text[i] === '\\') { i += 2; continue; }
      if (text[i] === '"') { i++; return JSON.parse(text.slice(start, i)); }
      i++;
    }
    return '';
  };
  const scanValue = () => {
    ws();
    if (i >= n) return null;
    const c = text[i];
    if (c === '{') {
      i++;
      const keys = new Set();
      ws();
      if (text[i] === '}') { i++; return null; }
      while (i < n) {
        ws();
        if (text[i] !== '"') break;
        const k = readStr();
        if (keys.has(k)) return k;
        keys.add(k);
        ws();
        if (text[i] === ':') i++;
        const dup = scanValue();
        if (dup !== null) return dup;
        ws();
        if (text[i] === ',') { i++; continue; }
        if (text[i] === '}') { i++; break; }
        break;
      }
      return null;
    }
    if (c === '[') {
      i++;
      ws();
      if (text[i] === ']') { i++; return null; }
      while (i < n) {
        const dup = scanValue();
        if (dup !== null) return dup;
        ws();
        if (text[i] === ',') { i++; continue; }
        if (text[i] === ']') { i++; break; }
        break;
      }
      return null;
    }
    if (c === '"') { readStr(); return null; }
    while (i < n && !/[ \t\r\n,}\]]/.test(text[i])) i++;
    return null;
  };
  return scanValue();
}
// What JSON.parse takes and Kerosene's json.cpp doesn't: half a surrogate pair, a number out of range, more than 64 levels.
function gameCantRead(v, depth = 0) {
  if (depth > 64) return 'nested more than 64 levels deep';
  if (typeof v === 'string') return /\p{Surrogate}/u.test(v) ? 'half of a surrogate pair (\\uD800 to \\uDFFF) in a text' : '';
  if (typeof v === 'number') return Number.isFinite(v) ? '' : 'a number out of range';
  if (!v || typeof v !== 'object') return '';
  for (const [k, x] of Object.entries(v)) {
    const why = gameCantRead(k) || gameCantRead(x, depth + 1);
    if (why) return why;
  }
  return '';
}
// Checks an addon.json; true when it asks for anything (a patch, a tool or a prompt).
function checkAddonMeta(text, file, have, review) {
  const clean = text.replace(/^\uFEFF/, '');
  let meta;
  try { meta = JSON.parse(clean); } catch (e) { fail(`${file} isn't valid JSON: ${e.message}`); }
  const dup = findDuplicateJsonKey(clean);
  if (dup !== null) fail(`${file}: duplicate JSON key "${dup}"`);
  const unread = gameCantRead(meta);
  if (unread) fail(`${file}: Kerosene can't read it: ${unread}`);
  if (!meta || typeof meta !== 'object' || Array.isArray(meta)) fail(`${file} must be a JSON object`);
  if (meta.schema !== 1) fail(`${file}: schema must be 1`);
  const baseDir = file.slice(0, file.lastIndexOf('/') + 1).toLowerCase();
  if (meta.game_patches !== undefined) {
    if (!Array.isArray(meta.game_patches) || meta.game_patches.length > 32) fail(`${file}: game_patches must be an array of at most 32 items`);
    for (const p of meta.game_patches) {
      if (!p || typeof p !== 'object') fail(`${file}: each game_patches entry must be an object`);
      if (!validMetaId(p.id)) fail(`${file}: game_patches entry has invalid id "${p.id}"`);
      if (p.kind !== 'ttpf_texture' && p.kind !== 'game_file') fail(`${file}: game_patches "${p.id}" kind must be "ttpf_texture" or "game_file"`);
      if (!validPath(p.target) || p.target.includes('\\') || p.target.includes(':')) fail(`${file}: game_patches "${p.id}" has invalid target "${p.target}"`);
      if (!validPath(p.source) || p.source.includes('\\') || p.source.includes(':')) fail(`${file}: game_patches "${p.id}" has invalid source "${p.source}"`);
      if (p.kind === 'ttpf_texture' && (typeof p.slot !== 'string' || !p.slot.trim() || Buffer.byteLength(p.slot, 'utf8') > 128))
        fail(`${file}: game_patches "${p.id}" (ttpf_texture) needs a non-empty slot name (at most 128 UTF-8 bytes)`);
      if (p.description !== undefined && (typeof p.description !== 'string' || Buffer.byteLength(p.description, 'utf8') > 256))
        fail(`${file}: game_patches "${p.id}" description must be a string of at most 256 UTF-8 bytes`);
      const srcLower = p.source.toLowerCase();
      if (!have.has(srcLower) && !have.has(baseDir + srcLower))
        fail(`${file}: game_patches "${p.id}" source "${p.source}" isn't in the upload`);
      review.push(`requests game patch (${p.kind}): ${p.target}${p.slot ? ` [${p.slot}]` : ''} from ${p.source}`);
    }
  }
  if (meta.external_tools !== undefined) {
    if (!Array.isArray(meta.external_tools) || meta.external_tools.length > 8) fail(`${file}: external_tools must be an array of at most 8 items`);
    for (const t of meta.external_tools) {
      if (!t || typeof t !== 'object' || !validMetaId(t.id)) fail(`${file}: each external_tools entry needs a valid id`);
      if (t.reason !== undefined && (typeof t.reason !== 'string' || Buffer.byteLength(t.reason, 'utf8') > 256))
        fail(`${file}: external_tools "${t.id}" reason must be a string of at most 256 UTF-8 bytes`);
      review.push(`declares ${t.optional === false ? 'required' : 'optional'} external tool: ${t.id}${t.reason ? ` (${t.reason})` : ''}`);
    }
  }
  if (meta.setup_prompts !== undefined) {
    if (!Array.isArray(meta.setup_prompts) || meta.setup_prompts.length > 16) fail(`${file}: setup_prompts must be an array of at most 16 items`);
    for (const pr of meta.setup_prompts) {
      if (!pr || typeof pr !== 'object' || !validMetaId(pr.id)) fail(`${file}: each setup_prompts entry needs a valid id`);
      if (!['text', 'image', 'folder', 'toggle', 'choice'].includes(pr.kind))
        fail(`${file}: setup_prompts "${pr.id}" kind must be text, image, folder, toggle or choice`);
      if (typeof pr.label !== 'string' || !pr.label.trim() || Buffer.byteLength(pr.label, 'utf8') > 96)
        fail(`${file}: setup_prompts "${pr.id}" needs a label (1..96 UTF-8 bytes)`);
      if (pr.default !== undefined && (typeof pr.default !== 'string' || Buffer.byteLength(pr.default, 'utf8') > 128))
        fail(`${file}: setup_prompts "${pr.id}" default must be a string of at most 128 UTF-8 bytes`);
      if (pr.target_key !== undefined && (typeof pr.target_key !== 'string' || Buffer.byteLength(pr.target_key, 'utf8') > 128))
        fail(`${file}: setup_prompts "${pr.id}" target_key must be a string of at most 128 UTF-8 bytes`);
      if (pr.target_file !== undefined && (!validPath(pr.target_file) || pr.target_file.includes('\\') || pr.target_file.includes(':')))
        fail(`${file}: setup_prompts "${pr.id}" has invalid target_file "${pr.target_file}"`);
    }
  }
  return ['game_patches', 'external_tools', 'setup_prompts'].some((k) => meta[k]?.length);
}

// ---- PNG: dimensions, and a full read (every chunk's CRC; the image data inflates) -------------------------------------
const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; }
  return t;
})();
function crc32(buf, crc = 0) {
  crc = ~crc >>> 0;
  for (let i = 0; i < buf.length; i++) crc = CRC_TABLE[(crc ^ buf[i]) & 0xff] ^ (crc >>> 8);
  return ~crc >>> 0;
}
async function checkPng(buf, what) {
  const sig = Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]);
  if (buf.length < 33 || !buf.subarray(0, 8).equals(sig)) fail(`${what} isn't a PNG`);
  let off = 8, w = 0, h = 0, idat = [], end = false;
  while (off + 12 <= buf.length) {
    const len = buf.readUInt32BE(off), type = buf.toString('latin1', off + 4, off + 8);
    if (off + 12 + len > buf.length) fail(`${what}: a PNG chunk runs past the end`);
    const data = buf.subarray(off + 8, off + 8 + len);
    if (crc32(buf.subarray(off + 4, off + 8 + len)) !== buf.readUInt32BE(off + 8 + len)) fail(`${what}: a PNG chunk is damaged (CRC)`);
    if (type === 'IHDR') { w = data.readUInt32BE(0); h = data.readUInt32BE(4); }
    if (type === 'IDAT') idat.push(data);
    if (type === 'IEND') { end = true; break; }
    off += 12 + len;
  }
  if (!end || !w || !h || !idat.length) fail(`${what}: an incomplete PNG`);
  const zlib = await import('node:zlib');
  try { zlib.inflateSync(Buffer.concat(idat), { maxOutputLength: 4 * (w + 1) * h * 2 + 1024 }); }
  catch { fail(`${what}: its image data doesn't decompress`); }
  return { w, h };
}

// ---- theme .ini: the keys Kerosene reads (data/themes/keys.json, written from src/ui.cpp by tools/theme_keys.py) -------
// Today's keys, corner_radius, and the style engine's <part>_<property> keys (0.13.5: select_radius, footer_top...).
const THEME = JSON.parse(fs.readFileSync(new URL('../../data/themes/keys.json', import.meta.url), 'utf8'));
const THEME_KEYS = new Set([...THEME.keys, ...THEME.global]);
const THEME_PART_NAMES = [...THEME.parts, ...Object.keys(THEME.aliases)];
const IMAGE_KEYS = ['logo_image', 'banner_image', 'background_image', 'selection_image', 'description_image', 'footer_image', 'particle_image'];
const FILE_VALUE = /\.(png|jpe?g|gif|bmp|ttf|otf|ttc|wav|mp3)$/i;  // a value that names a file in the theme's folder
const STYLE_ENGINE = '0.13.5';  // the first Kerosene that reads <part>_<property> keys
const DATA_EXT_KEROSENE = '0.15.0-alpha';  // the first Kerosene that takes .lsix and .bc1 files and reads addon.json (0.15.0 would shut its alpha out)
// A key's part and property (the longest part name that leaves a property), or null.
function themePartKey(k) {
  let best = null;
  for (const p of THEME_PART_NAMES) {
    if (k.length <= p.length + 1 || !k.startsWith(p + '_') || (best && p.length <= best.name.length)) continue;
    const prop = k.slice(p.length + 1);
    if (THEME.properties.includes(prop)) best = { name: p, part: THEME.aliases[p] || p, prop };
  }
  return best;
}
function checkThemeIni(text, file, have, warnings) {
  if (text.includes('\0')) fail(`${file} isn't a text file`);
  const kv = {};
  let styleKeys = false;
  for (const raw of text.split(/\r?\n/)) {
    const line = raw.trim();
    if (!line || line.startsWith('#') || line.startsWith(';')) continue;
    const eq = line.indexOf('=');
    if (eq < 0) { warnings.push(`${file}: a line without = is ignored: ${line.slice(0, 40)}`); continue; }
    const k = line.slice(0, eq).trim().toLowerCase(), v = line.slice(eq + 1).trim();
    kv[k] = v;
    if (THEME_KEYS.has(k)) {
      if (THEME.global.includes(k)) styleKeys = true;
      continue;
    }
    const pk = themePartKey(k);
    if (pk) {
      styleKeys = true;
      if (!THEME.drawnParts.includes(pk.part)) warnings.push(`${file}: ${k}: the ${pk.part} part is drawn by a later Kerosene (read, not drawn yet)`);
      else if (THEME.comingProperties.includes(pk.prop)) warnings.push(`${file}: ${k}: drawn by a later Kerosene (read, not drawn yet)`);
      continue;
    }
    if (k.startsWith('$')) { styleKeys = true; continue; }  // a colour variable ($gold = #D4AF37): read since 0.13.5
    if (THEME.comingKeys.includes(k)) warnings.push(`${file}: ${k} is for a later Kerosene (ignored for now)`);
    else warnings.push(`${file}: unknown key ${k} (Kerosene ignores it)`);
  }
  // Every picture, font and sound a key names is in the upload (a font named without a file ending is an installed one).
  const varOf = (v) => v.replace(/\$(\w+)/g, (m, n) => kv['$' + n.toLowerCase()] ?? m);
  for (const k of Object.keys(kv)) {
    let v = varOf(varOf(kv[k]));
    if (!v || v.toLowerCase() === 'none' || k.startsWith('$')) continue;
    const pk = themePartKey(k);
    const fontKey = k === 'font' || k.startsWith('font_') || (pk && pk.prop === 'font');
    if (fontKey) v = v.split(',')[0].trim();  // a font's file comes before its ", bold"
    const fileKey = IMAGE_KEYS.includes(k) || (pk && pk.prop === 'image' && !THEME_KEYS.has(k)) || (k.startsWith('sound_') && k !== 'sound_volume') ||
      (fontKey && FILE_VALUE.test(v));
    if (!fileKey) continue;
    const p = v.replace(/\\/g, '/');
    if (!have.has(p.toLowerCase())) fail(`${file}: ${k} = ${v}, but the upload has no such file`);
    if (/\.bmp$/i.test(p)) fail(`${file}: ${k} = ${v}: the Workshop takes PNG, JPG and GIF pictures (save it as PNG)`);
  }
  if (kv.requires_kerosene && !parseVersion(kv.requires_kerosene)) fail(`${file}: requires_kerosene isn't a version`);
  // The style engine's keys need 0.13.5: an older Kerosene would show the theme without them, so it's greyed out there.
  if (styleKeys && (!kv.requires_kerosene || cmpVersion(kv.requires_kerosene, STYLE_ENGINE) < 0)) {
    if (kv.requires_kerosene) warnings.push(`${file}: it uses the style engine's keys, so it needs Kerosene ${STYLE_ENGINE}: requires_kerosene raised`);
    kv.requires_kerosene = STYLE_ENGINE;
  }
  return kv;
}

// ---- PE (an addon's .asi) ------------------------------------------------------------------------------------------
// Imports worth a reviewer's look: downloading, starting programs, writing into other processes, hooking input.
const FLAGGED_IMPORTS = {
  'urlmon.dll': 'downloads (URLMon)', 'wininet.dll': 'the network (WinINet)', 'winhttp.dll': 'the network (WinHTTP)', 'ws2_32.dll': 'raw sockets',
  CreateProcessA: 'starts programs', CreateProcessW: 'starts programs', WinExec: 'starts programs', ShellExecuteA: 'starts programs',
  ShellExecuteW: 'starts programs', ShellExecuteExW: 'starts programs', WriteProcessMemory: 'writes into other processes',
  CreateRemoteThread: 'starts threads in other processes', VirtualAllocEx: 'allocates in other processes', OpenProcess: 'opens other processes',
  SetWindowsHookExA: 'hooks input system-wide', SetWindowsHookExW: 'hooks input system-wide', RegSetValueExA: 'writes the registry',
  RegSetValueExW: 'writes the registry', CryptEncrypt: 'encrypts data', BCryptEncrypt: 'encrypts data', URLDownloadToFileA: 'downloads files',
  URLDownloadToFileW: 'downloads files', GetAsyncKeyState: 'reads keys directly (Kerosene has events for that)',
};
function parsePe(buf) {
  const u16 = (o) => buf.readUInt16LE(o), u32 = (o) => buf.readUInt32LE(o);
  if (buf.length < 512 || u16(0) !== 0x5a4d) fail('not a Windows program (no MZ header)');
  const pe = u32(0x3c);
  if (pe + 24 > buf.length || u32(pe) !== 0x00004550) fail('not a Windows program (no PE header)');
  const machine = u16(pe + 4), nsec = u16(pe + 6), optSize = u16(pe + 20), chars = u16(pe + 22);
  const opt = pe + 24;
  if (machine !== 0x8664 || u16(opt) !== 0x20b) fail('not a 64-bit Windows DLL (Kerosene addons are x64)');
  if (!(chars & 0x2000)) fail('not a DLL');
  const nDirs = u32(opt + 108);
  const dir = (i) => (i < nDirs ? { rva: u32(opt + 112 + i * 8), size: u32(opt + 116 + i * 8) } : { rva: 0, size: 0 });
  const secs = [];
  for (let i = 0, s = opt + optSize; i < nsec; i++, s += 40) {
    secs.push({ name: buf.toString('latin1', s, s + 8).replace(/\0+$/, ''), vsize: u32(s + 8), va: u32(s + 12), rawSize: u32(s + 16),
      raw: u32(s + 20), chars: u32(s + 36) });
  }
  const off = (rva) => {
    for (const s of secs) if (rva >= s.va && rva < s.va + Math.max(s.vsize, s.rawSize)) return rva - s.va + s.raw;
    return -1;
  };
  const cstr = (rva, max = 256) => {
    const o = off(rva);
    if (o < 0) return '';
    let e = o;
    while (e < buf.length && buf[e] && e - o < max) e++;
    return buf.toString('latin1', o, e);
  };
  const exports = {};
  const ed = dir(0);
  if (ed.rva) {
    const o = off(ed.rva);
    if (o >= 0) {
      const nNames = u32(o + 24), funcs = off(u32(o + 28)), names = off(u32(o + 32)), ords = off(u32(o + 36));
      for (let i = 0; i < nNames && i < 4096; i++) {
        const name = cstr(u32(names + i * 4));
        exports[name] = u32(funcs + u16(ords + i * 2) * 4);
      }
    }
  }
  const imports = [];
  const id = dir(1);
  if (id.rva) {
    for (let d = off(id.rva); d >= 0 && d + 20 <= buf.length; d += 20) {
      const oft = u32(d), nameRva = u32(d + 12), ft = u32(d + 16);
      if (!nameRva) break;
      const dll = cstr(nameRva).toLowerCase();
      const fns = [];
      for (let t = off(oft || ft); t >= 0 && t + 8 <= buf.length; t += 8) {
        const lo = u32(t), hi = u32(t + 4);
        if (!lo && !hi) break;
        if (hi & 0x80000000) fns.push(`#${lo & 0xffff}`);
        else fns.push(cstr(lo + 2));
        if (fns.length > 4096) break;
      }
      imports.push({ dll, fns });
    }
  }
  // Packers: their section names, or executable sections that look like compressed data.
  const entropy = (o, n) => {
    if (o < 0 || n <= 0) return 0;
    const c = new Array(256).fill(0);
    const end = Math.min(buf.length, o + n);
    for (let i = o; i < end; i++) c[buf[i]]++;
    let e = 0;
    for (const k of c) if (k) { const p = k / (end - o); e -= p * Math.log2(p); }
    return e;
  };
  const packed = secs.some((s) => /^(UPX\d|\.aspack|\.adata|\.packed|\.MPRESS\d|\.themida|\.vmp\d)$/i.test(s.name)) ||
    secs.some((s) => (s.chars & 0x20000000) && s.rawSize > 4096 && entropy(s.raw, s.rawSize) > 7.4);
  // (addon API 1.3) KEROSENE_ADDON_REQUIRES: rows of 128 bytes, up to 32, ended by an empty one
  let requires = null;
  if (exports.kerosene_addon_requires !== undefined) {
    const o = off(exports.kerosene_addon_requires);
    requires = [];
    for (let r = 0; o >= 0 && r < 32 && o + (r + 1) * 128 <= buf.length; r++) {
      const row = buf.subarray(o + r * 128, o + (r + 1) * 128), z = row.indexOf(0);
      const line = row.toString('utf8', 0, z < 0 ? 128 : z).trim();
      if (!line) break;
      requires.push(line);
    }
  }
  let manifest = null;
  if (exports.kerosene_addon_manifest !== undefined) {
    const o = off(exports.kerosene_addon_manifest);
    if (o >= 0 && o + 16 + 65 + 97 + 33 <= buf.length) {
      const str = (a, n) => { const s = buf.subarray(a, a + n); const z = s.indexOf(0); return s.toString('utf8', 0, z < 0 ? n : z); };
      manifest = { magic: u32(o), size: u32(o + 4), abiMajor: u32(o + 8), abiMinor: u32(o + 12), id: str(o + 16, 65),
        name: str(o + 81, 97), version: str(o + 178, 33) };
    }
  }
  return { exports, imports, sections: secs.map((s) => s.name), packed, manifest, requires };
}
function reviewNotes(pe) {
  const notes = [];
  for (const imp of pe.imports) {
    if (FLAGGED_IMPORTS[imp.dll]) notes.push(`imports ${imp.dll}: ${FLAGGED_IMPORTS[imp.dll]}`);
    for (const f of imp.fns) if (FLAGGED_IMPORTS[f]) notes.push(`imports ${f} (${imp.dll}): ${FLAGGED_IMPORTS[f]}`);
  }
  if (pe.imports.some((i) => i.dll === 'vicehook.dll')) notes.push('calls ViceHook directly (natives): changes the game itself');
  return [...new Set(notes)];
}

// ---- the store -------------------------------------------------------------------------------------------------------
function openStore(dir) {
  const dbPath = path.join(dir, 'db.json');
  if (!fs.existsSync(dbPath)) fail(`${dir} isn't a Workshop store (no db.json): kws init ${dir}`);
  const db = readJson(dbPath);
  return { dir, db, save: () => writeAtomic(dbPath, JSON.stringify(db, null, 2) + '\n'), blob: (sha) => path.join(dir, 'blobs', sha) };
}
function putBlob(store, buf) {
  const sha = sha256(buf);
  const p = store.blob(sha);
  if (!fs.existsSync(p)) writeAtomic(p, buf);
  return sha;
}
function latest(item, ok = () => true) {
  const vs = Object.values(item.versions).filter(ok);
  return vs.sort((a, b) => cmpVersion(b.version, a.version))[0];
}
function listFiles(dir, base = dir) {
  const out = [];
  for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
    const p = path.join(dir, e.name);
    if (e.isDirectory()) out.push(...listFiles(p, base));
    else if (e.isFile()) out.push(path.relative(base, p).split(path.sep).join('/'));
    else fail(`${p}: links and special files aren't allowed in an upload`);
  }
  return out;
}

// ---- commands --------------------------------------------------------------------------------------------------------
// The signing key as one line (base64 of the .pem), for Coolify's secret WORKSHOP_SIGNING_KEY. Printed, never written.
function cmdServerKey(opt) {
  const file = opt.key || path.join(os.homedir(), '.kerosene-workshop', 'workshop-key.pem');
  if (!fs.existsSync(file)) fail(`no key at ${file}: make it once with kws keygen (or give --key <file.pem>)`);
  const pem = fs.readFileSync(file, 'utf8');
  const key = crypto.createPrivateKey(pem);
  if (key.asymmetricKeyType !== 'ed25519') fail('that key isn\'t an Ed25519 key');
  const pub = crypto.createPublicKey(key).export({ format: 'der', type: 'spki' }).subarray(-32).toString('hex');
  const inc = fs.existsSync(path.join(REPO, 'src', 'workshop_keys.inc')) ? fs.readFileSync(path.join(REPO, 'src', 'workshop_keys.inc'), 'utf8') : '';
  console.log('WORKSHOP_SIGNING_KEY (a secret: paste it into Coolify > the website > Environment Variables, marked secret;');
  console.log('never into a file in a repository):\n');
  console.log(Buffer.from(pem.trim() + '\n').toString('base64'));
  console.log(`\nIts public key: ${pub}`);
  console.log(inc.includes(pub) ? 'Kerosene has it built in (src/workshop_keys.inc): OK.' : 'WARNING: src/workshop_keys.inc doesn\'t list this public key, so Kerosene would refuse lists it signs.');
}

async function cmdKeygen(opt) {
  const out = opt.out || path.join(os.homedir(), '.kerosene-workshop', 'workshop-key.pem');
  if (fs.existsSync(out) && !opt.force) fail(`${out} already exists: that is your signing key. --force makes a new one (builds that trust the old one keep working only while it stays listed in src/workshop_keys.inc)`);
  const { publicKey, privateKey } = crypto.generateKeyPairSync('ed25519');
  const pub = publicKey.export({ format: 'der', type: 'spki' }).subarray(-32).toString('hex');
  fs.mkdirSync(path.dirname(out), { recursive: true });
  fs.writeFileSync(out, privateKey.export({ format: 'pem', type: 'pkcs8' }), { mode: 0o600 });
  console.log(`Signing key written to ${out}`);
  console.log('Keep it secret and backed up, off the web server and out of the repository.');
  console.log(`Public key: ${pub}`);
  if (!opt['no-source']) {
    const inc = path.join(REPO, 'src', 'workshop_keys.inc');
    let s = fs.readFileSync(inc, 'utf8');
    if (!s.includes(pub)) {
      s = s.replace(/(\n\s*)nullptr,/, `$1"${pub}",  // kerosene.gg workshop key, ${today()}$1nullptr,`);
      fs.writeFileSync(inc, s);
      console.log(`Added to ${path.relative(process.cwd(), inc)}: builds from now on trust it.`);
    }
  }
}

function cmdInit(storeDir) {
  if (fs.existsSync(path.join(storeDir, 'db.json'))) fail(`${storeDir} already is a store`);
  fs.mkdirSync(path.join(storeDir, 'blobs'), { recursive: true });
  writeAtomic(path.join(storeDir, 'db.json'), JSON.stringify({ kerosene_workshop_store: 1, sequence: 0, items: {}, revoked: [] }, null, 2) + '\n');
  console.log(`Store ready: ${storeDir}`);
}

// An upload: a folder with workshop.json and the item's files.
//   theme: every .ini and .png in the folder (subfolders too), the theme file(s) at its top
//   addon: laid out as in the mods folder: its .asi (and a DLL it loads) at the top, its data in Kerosene/addons/<folder>/
//          or a folder of its own (MyAddon/settings.ini). Documents (.md, .pdf, ...) are left out.
async function cmdAdd(storeDir, folder, opt) {
  const store = openStore(storeDir);
  const metaPath = path.join(folder, 'workshop.json');
  if (!fs.existsSync(metaPath)) fail(`${folder} has no workshop.json`);
  const meta = readJson(metaPath);
  const warnings = [];
  const id = meta.id, type = meta.type;
  if (!validId(id)) fail(`id "${id}": letters, digits, . _ - only, at most 64 (reverse domain: io.github.you.name)`);
  if (type !== 'theme' && type !== 'addon') fail('type is "theme" or "addon"');
  if (!parseVersion(meta.version)) fail(`version "${meta.version}" isn't a version (1.0.0)`);
  for (const k of ['name', 'author', 'summary']) if (!meta[k] || typeof meta[k] !== 'string') fail(`workshop.json needs ${k}`);
  for (const [k, max] of [['name', LIMITS.name], ['author', LIMITS.author], ['summary', LIMITS.summary], ['description', LIMITS.description],
    ['changelog', LIMITS.changelog]])
    if (meta[k] && [...meta[k]].length > max) fail(`${k} is longer than ${max} characters`);
  const tags = (meta.tags || []).map(String);
  if (tags.length > LIMITS.tags || tags.some((t) => !t || [...t].length > LIMITS.tag)) fail(`at most ${LIMITS.tags} tags of up to ${LIMITS.tag} characters`);
  if (meta.min_kerosene && !parseVersion(meta.min_kerosene)) fail('min_kerosene isn\'t a version');
  for (const k of ['homepage', 'source']) if (meta[k] && !/^https:\/\/[^\s]+$/.test(meta[k])) fail(`${k} must be an https:// address`);

  const existing = store.db.items[id];
  if (existing) {
    if (existing.type !== type) fail(`${id} is a ${existing.type}, not a ${type}`);
    if (existing.owner && opt.owner && existing.owner !== opt.owner) fail(`${id} belongs to ${existing.owner}`);
    const top = latest(existing);
    if (top && cmpVersion(meta.version, top.version) <= 0) fail(`${id} already has ${top.version}: a new upload needs a higher version`);
  }

  // The files.
  const thumbRel = meta.thumbnail ? String(meta.thumbnail).replace(/\\/g, '/') : '';
  const all = listFiles(folder).filter((f) => f !== 'workshop.json' && f !== thumbRel && !/(^|\/)(\.|Thumbs\.db$|desktop\.ini$)/i.test(f));
  const files = [];
  if (type === 'theme') {
    for (const f of all) {
      const ext = path.extname(f).toLowerCase();
      if (!THEME_EXT.includes(ext)) { warnings.push(`${f}: not a theme file, left out`); continue; }
      files.push({ path: f, src: path.join(folder, f) });
    }
    if (!files.some((f) => !f.path.includes('/') && f.path.toLowerCase().endsWith('.ini'))) fail('a theme needs its .ini at the top of the folder');
  } else {
    for (const f of all) {
      const ext = path.extname(f).toLowerCase();
      if (['.md', '.pdf', '.html', '.htm', '.url', '.rtf'].includes(ext) || /^(readme|license|licence|credits|changelog|install)/i.test(path.basename(f)) && !f.includes('/')) {
        if (!['.asi', '.dll'].includes(ext)) { warnings.push(`${f}: a document, left out`); continue; }
      }
      const why = addonPathWhy(f);
      if (why) fail(`${f}: ${why}`);
      files.push({ path: f, src: path.join(folder, f) });
    }
    if (!files.some((f) => !f.path.includes('/') && f.path.toLowerCase().endsWith('.asi'))) fail('an addon needs its .asi at the top of the folder (as it sits in the mods folder)');
  }
  if (files.length > LIMITS.files) fail(`more than ${LIMITS.files} files`);
  const seen = new Set();
  let total = 0;
  const have = new Set(files.map((f) => f.path.toLowerCase()));
  const review = [];
  let manifest = null, api = Number(meta.api ?? 0), requires = [], usesNewDataExt = false, addonMeta = '', addonAsks = false;
  for (const f of files) {
    if (!validPath(f.path)) fail(`${f.path}: a path Kerosene won't accept (plain names, at most 5 folders deep)`);
    if (seen.has(f.path.toLowerCase())) fail(`${f.path} twice (Windows doesn't tell upper and lower case apart)`);
    seen.add(f.path.toLowerCase());
    f.buf = fs.readFileSync(f.src);
    total += f.buf.length;
    const ext = path.extname(f.path).toLowerCase();
    if (type === 'addon' && (ext === '.lsix' || ext === '.bc1')) usesNewDataExt = true;
    if (type === 'theme') {
      const why = themeFileProblem(f.path, f.buf);
      if (why) fail(`${f.path}: ${why}`);
    }
    if (ext === '.png' && type !== 'theme') {
      const { w, h } = await checkPng(f.buf, f.path);
      if (w > LIMITS.pngMaxSide || h > LIMITS.pngMaxSide) fail(`${f.path} is ${w}x${h}: at most ${LIMITS.pngMaxSide} a side`);
    }
    if (ext === '.ini' && type === 'theme' && !f.path.includes('/')) {
      const kv = checkThemeIni(f.buf.toString('utf8'), f.path, have, warnings);
      // requires_kerosene in the theme file: the catalog's min_kerosene, so an older Kerosene greys it out
      if (kv.requires_kerosene && (!meta.min_kerosene || cmpVersion(kv.requires_kerosene, meta.min_kerosene) > 0)) meta.min_kerosene = kv.requires_kerosene;
    } else if (ext === '.asi') {
      const pe = parsePe(f.buf);
      for (const e of ['kerosene_addon_info', 'kerosene_addon_init'])
        if (pe.exports[e] === undefined) fail(`the .asi doesn't export ${e}: it isn't a Kerosene addon`);
      if (pe.packed) fail('the .asi is packed or obfuscated (UPX and the like): upload a plain build, so it can be reviewed and antivirus leaves it alone');
      if (pe.exports.kerosene_addon_init !== undefined && /kerosene/i.test(Object.keys(pe.exports).join(' ').replace(/kerosene_addon_\w+/g, '')))
        warnings.push('the .asi exports other kerosene_* names: make sure it isn\'t a build of Kerosene itself');
      manifest = pe.manifest;
      if (manifest) {
        if (manifest.magic !== 0x314d414b) fail('kerosene_addon_manifest isn\'t a manifest (wrong magic)');
        if (manifest.id !== id) fail(`the .asi's manifest says it is ${manifest.id}, not ${id}`);
        if (cmpVersion(manifest.version, meta.version) !== 0) fail(`the .asi's manifest says version ${manifest.version}, not ${meta.version}`);
        api = Math.max(api, manifest.abiMinor);
      } else {
        warnings.push('no KEROSENE_ADDON_MANIFEST in the .asi (addon API 1.3): its id and version can\'t be checked against workshop.json');
      }
      // (addon API 1.3) what it needs: checked now, so a line Kerosene can't read (and won't start the addon with) never ships
      for (const l of pe.requires || []) {
        const why = requireProblem(l);
        if (why) fail(`KEROSENE_ADDON_REQUIRES "${l}": ${why}`);
        if (/^\s*[?!]?\s*([A-Za-z0-9._-]+)/.exec(l)[1] === id) fail(`KEROSENE_ADDON_REQUIRES "${l}" names the addon itself`);
      }
      if (pe.requires) { requires = pe.requires; api = Math.max(api, 3); }
      review.push(...reviewNotes(pe));
    } else if (ext === '.txt' || ext === '.ini' || ext === '.json') {
      if (f.buf.includes(0)) fail(`${f.path} isn't a text file`);
      if (ext === '.json') {
        const text = f.buf.toString('utf8');
        try { JSON.parse(text.replace(/^\uFEFF/, '')); } catch { fail(`${f.path} isn't valid JSON`); }
        const lowerPath = f.path.toLowerCase();
        if (type === 'addon' && lowerPath.startsWith('kerosene/addons/') && lowerPath.endsWith('/addon.json') && lowerPath.split('/').length === 4) {
          if (addonMeta) fail(`${addonMeta} and ${f.path}: an addon has one addon.json at most`);
          addonMeta = f.path;
          if (f.buf.length > (256 << 10)) fail(`${f.path} is ${(f.buf.length / 1024).toFixed(0)} KB: addon.json is at most 256 KB`);
          addonAsks = checkAddonMeta(text, f.path, have, review);
        }
      }
    }
  }
  if (total > (type === 'theme' ? LIMITS.themeBytes : LIMITS.addonBytes)) fail(`the upload is ${(total / 1048576).toFixed(1)} MB: a ${type} is at most ${(type === 'theme' ? LIMITS.themeBytes : LIMITS.addonBytes) >> 20} MB`);
  if (api > ADDON_API_MINOR) fail(`it needs addon API 1.${api}; this Kerosene has 1.${ADDON_API_MINOR}`);
  if (usesNewDataExt) {
    warnings.push(`uses .lsix/.bc1 files: Kerosene builds before ${DATA_EXT_KEROSENE} skip items with these extensions when reading the catalog`);
  }
  if ((usesNewDataExt || addonAsks) && (!meta.min_kerosene || cmpVersion(meta.min_kerosene, DATA_EXT_KEROSENE) < 0)) meta.min_kerosene = DATA_EXT_KEROSENE;

  let thumb = '';
  if (thumbRel) {
    const buf = fs.readFileSync(path.join(folder, thumbRel));
    if (buf.length > LIMITS.thumbBytes) fail(`the picture is ${(buf.length / 1024).toFixed(0)} KB: at most ${LIMITS.thumbBytes >> 10} KB`);
    const { w, h } = await checkPng(buf, thumbRel);
    if (w > LIMITS.thumbMaxW || h > LIMITS.thumbMaxH) fail(`the picture is ${w}x${h}: at most ${LIMITS.thumbMaxW}x${LIMITS.thumbMaxH} (16:9 looks best)`);
    thumb = putBlob(store, buf);
  } else warnings.push('no thumbnail: the item shows without a picture');

  const version = {
    version: String(meta.version), added: today(), status: type === 'addon' ? 'pending' : 'approved',
    files: files.map((f) => ({ path: f.path, sha256: putBlob(store, f.buf), size: f.buf.length })),
    thumb, changelog: meta.changelog || '', min_kerosene: meta.min_kerosene || '', api: type === 'addon' ? api : 0,
    requires: type === 'addon' ? requires : [], review_notes: review, warnings, scans: {},
  };
  const item = existing || (store.db.items[id] = { id, type, owner: opt.owner || '', created: today(), downloads: 0, featured: false, versions: {} });
  Object.assign(item, { name: meta.name, author: meta.author, summary: meta.summary, description: meta.description || '', tags,
    homepage: meta.homepage || '', source: meta.source || '' });
  item.versions[version.version] = version;
  store.save();
  console.log(`${id} ${version.version} added (${type}, ${files.length} file${files.length === 1 ? '' : 's'}, ${(total / 1024).toFixed(0)} KB): ${version.status}`);
  for (const w of warnings) console.log(`  note: ${w}`);
  for (const r of review) console.log(`  for the reviewer: ${r}`);
  if (type === 'addon') console.log(`  next: kws scan ${storeDir} --vt-key ...; then kws review ${storeDir} ${id} ${version.version} --approve`);
}

async function vt(key, method, url, body) {
  const r = await fetch(`https://www.virustotal.com/api/v3${url}`, { method, headers: { 'x-apikey': key }, body });
  if (r.status === 429) return { wait: true };
  if (r.status === 404) return { missing: true };
  if (!r.ok) fail(`VirusTotal answered ${r.status}`);
  return r.json();
}
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
// The public API allows 4 requests a minute (and 500 a day): one every 15.5 s.
async function cmdScan(storeDir, opt) {
  const key = opt['vt-key'] || process.env.VT_API_KEY;
  if (!key) fail('--vt-key (or VT_API_KEY): a VirusTotal API key');
  const store = openStore(storeDir);
  const pace = Number(opt.pace || 15500);
  let calls = 0;
  const call = async (...a) => {
    for (;;) {
      if (calls++) await sleep(pace);
      const r = await vt(key, ...a);
      if (!r.wait) return r;
      console.log('  VirusTotal says wait (rate limit)...');
    }
  };
  for (const item of Object.values(store.db.items)) {
    for (const v of Object.values(item.versions)) {
      if (!['pending', 'approved'].includes(v.status)) continue;
      for (const f of v.files) {
        if (v.scans[f.sha256]?.done && !opt.again) continue;
        process.stdout.write(`${item.id} ${v.version} ${f.path}: `);
        let report = await call('GET', `/files/${f.sha256}`);
        if (report.missing) {
          const form = new FormData();
          form.append('file', new Blob([fs.readFileSync(store.blob(f.sha256))]), path.basename(f.path));
          const up = await call('POST', '/files', form);
          const aid = up.data.id;
          for (let n = 0; n < 40; n++) {
            const a = await call('GET', `/analyses/${aid}`);
            if (a.data?.attributes?.status === 'completed') break;
          }
          report = await call('GET', `/files/${f.sha256}`);
        }
        const st = report.data?.attributes?.last_analysis_stats || {};
        const scan = { done: true, date: today(), malicious: st.malicious || 0, suspicious: st.suspicious || 0, harmless: st.harmless || 0,
          undetected: st.undetected || 0, link: `https://www.virustotal.com/gui/file/${f.sha256}` };
        v.scans[f.sha256] = scan;
        console.log(`${scan.malicious} malicious, ${scan.suspicious} suspicious, ${scan.undetected + scan.harmless} clean`);
        if (scan.malicious > 0) {
          v.status = 'blocked';
          v.blocked_reason = `VirusTotal: ${scan.malicious} engine(s) call ${f.path} malicious`;
          console.log(`  BLOCKED: ${v.blocked_reason} (a reviewer can look at ${scan.link} and approve it if it's a false positive)`);
        }
        store.save();
      }
    }
  }
}

function cmdReview(storeDir, id, ver, opt) {
  const store = openStore(storeDir);
  const v = store.db.items[id]?.versions[ver];
  if (!v) fail(`${id} ${ver} isn't in the store`);
  if (opt.approve) {
    if (store.db.items[id].type === 'addon' && !Object.keys(v.scans).length && !opt['without-scan'])
      fail('not scanned yet (kws scan); --without-scan approves it anyway');
    v.status = 'approved';
    v.reviewed = true;
    v.reviewed_on = today();
    v.reviewed_by = opt.by || os.userInfo().username;
  } else if (opt.reject) {
    v.status = 'rejected';
    v.rejected_reason = String(opt.reject);
  } else fail('--approve or --reject "why"');
  store.save();
  console.log(`${id} ${ver}: ${v.status}`);
}

function cmdRevoke(storeDir, id, ver, opt) {
  const store = openStore(storeDir);
  const item = store.db.items[id];
  if (!item) fail(`${id} isn't in the store`);
  if (!opt.reason) fail('--reason "why" (players see it)');
  if (ver !== '*' && !item.versions[ver]) fail(`${id} has no version ${ver}`);
  store.db.revoked = store.db.revoked.filter((r) => !(r.id === id && r.version === ver));
  store.db.revoked.push({ id, version: ver, reason: String(opt.reason), date: today() });
  for (const v of Object.values(item.versions)) if (ver === '*' || v.version === ver) v.status = 'revoked';
  store.save();
  console.log(`${id} ${ver} revoked: Kerosene switches it off and says why once the next catalog is published (kws publish)`);
}

// Off the Workshop without a word to anyone: the next catalog doesn't list it, and players who installed it keep it
// (Workshop > Installed still removes it). For something wrong with it, use revoke: that switches it off everywhere.
function cmdRemove(storeDir, id) {
  const store = openStore(storeDir);
  if (!store.db.items[id]) fail(`${id} isn't in the store (kws list shows what is)`);
  delete store.db.items[id];
  store.db.revoked = store.db.revoked.filter((r) => r.id !== id);
  store.save();
  console.log(`${id} removed from the store: the next kws publish leaves it out`);
}

function cmdFeature(storeDir, id, on) {
  const store = openStore(storeDir);
  if (!store.db.items[id]) fail(`${id} isn't in the store`);
  store.db.items[id].featured = on === 'on';
  store.save();
  console.log(`${id}: ${on === 'on' ? 'featured' : 'not featured'}`);
}

function cmdDownloads(storeDir, file) {
  const store = openStore(storeDir);
  const counts = readJson(file);
  for (const [id, n] of Object.entries(counts)) if (store.db.items[id]) store.db.items[id].downloads = Math.max(0, Math.floor(Number(n) || 0));
  store.save();
  console.log('download counts updated');
}

// A plain zip (stored, no compression) for players who install by hand.
function zip(entries) {
  const local = [], central = [];
  let offset = 0;
  const dosTime = 0, dosDate = (2026 - 1980) << 9 | 1 << 5 | 1;
  for (const e of entries) {
    const name = Buffer.from(e.name, 'utf8'), crc = crc32(e.data);
    const h = Buffer.alloc(30);
    h.writeUInt32LE(0x04034b50, 0); h.writeUInt16LE(20, 4); h.writeUInt16LE(0x0800, 6); h.writeUInt16LE(0, 8);
    h.writeUInt16LE(dosTime, 10); h.writeUInt16LE(dosDate, 12); h.writeUInt32LE(crc, 14); h.writeUInt32LE(e.data.length, 18);
    h.writeUInt32LE(e.data.length, 22); h.writeUInt16LE(name.length, 26); h.writeUInt16LE(0, 28);
    local.push(h, name, e.data);
    const c = Buffer.alloc(46);
    c.writeUInt32LE(0x02014b50, 0); c.writeUInt16LE(20, 4); c.writeUInt16LE(20, 6); c.writeUInt16LE(0x0800, 8); c.writeUInt16LE(0, 10);
    c.writeUInt16LE(dosTime, 12); c.writeUInt16LE(dosDate, 14); c.writeUInt32LE(crc, 16); c.writeUInt32LE(e.data.length, 20);
    c.writeUInt32LE(e.data.length, 24); c.writeUInt16LE(name.length, 28); c.writeUInt32LE(offset, 42);
    central.push(c, name);
    offset += 30 + name.length + e.data.length;
  }
  const cd = Buffer.concat(central);
  const end = Buffer.alloc(22);
  end.writeUInt32LE(0x06054b50, 0); end.writeUInt16LE(entries.length, 8); end.writeUInt16LE(entries.length, 10);
  end.writeUInt32LE(cd.length, 12); end.writeUInt32LE(offset, 16);
  return Buffer.concat([...local, cd, end]);
}

function cmdPublish(storeDir, opt) {
  const store = openStore(storeDir);
  if (!opt.key) fail('--key <your signing key .pem> (kws keygen made it)');
  if (!opt.out) fail('--out <folder>: what kerosene.gg serves at /workshop/v1/');
  const key = crypto.createPrivateKey(fs.readFileSync(opt.key));
  if (key.asymmetricKeyType !== 'ed25519') fail('that key isn\'t an Ed25519 key');
  const pub = crypto.createPublicKey(key).export({ format: 'der', type: 'spki' }).subarray(-32).toString('hex');
  const base = String(opt.base || DEFAULT_BASE).replace(/\/?$/, '/');
  const out = opt.out;
  const items = [];
  for (const item of Object.values(store.db.items).sort((a, b) => a.id.localeCompare(b.id))) {
    const v = latest(item, (x) => x.status === 'approved');
    if (!v) continue;
    const scanned = Object.values(v.scans).filter((s) => s.done).map((s) => s.date).sort().pop() || '';
    items.push({
      id: item.id, type: item.type, name: item.name, author: item.author, summary: item.summary, description: item.description,
      tags: item.tags, version: v.version, min_kerosene: v.min_kerosene || undefined, api: item.type === 'addon' ? v.api : undefined,
      created: item.created, updated: v.added, downloads: item.downloads || 0, featured: !!item.featured || undefined,
      reviewed: !!v.reviewed || undefined, scanned: scanned || undefined, homepage: item.homepage || undefined,
      source: item.source || undefined, changelog: v.changelog || undefined, thumb: v.thumb || undefined,
      page: `https://kerosene.gg/workshop/#${item.id}`, files: v.files.map((f) => ({ path: f.path, sha256: f.sha256, size: f.size })),
      requires: v.requires?.length ? v.requires : undefined,
    });
  }
  const sequence = (store.db.sequence || 0) + 1;
  const catalog = { kerosene_workshop: 1, sequence, generated: Math.floor(Date.now() / 1000), base, revoked: store.db.revoked.map(({ id, version, reason }) => ({ id, version, reason })), items };
  const index = Buffer.from(JSON.stringify(catalog), 'utf8');
  const sig = crypto.sign(null, index, key).toString('hex');
  // Files first, then the catalog that points at them: a player never sees a catalog whose files aren't there yet.
  let copied = 0;
  for (const it of items) {
    for (const f of it.files) {
      const dst = path.join(out, 'files', f.sha256);
      if (!fs.existsSync(dst)) { writeAtomic(dst, fs.readFileSync(store.blob(f.sha256))); copied++; }
    }
    if (it.thumb) {
      const dst = path.join(out, 'thumbs', `${it.thumb}.png`);
      if (!fs.existsSync(dst)) writeAtomic(dst, fs.readFileSync(store.blob(it.thumb)));
    }
    // The zip for a manual install: the same places the Workshop puts the files.
    const zp = path.join(out, 'zips', `${it.id}-${it.version}.zip`);
    if (!fs.existsSync(zp)) {
      const entries = it.files.map((f) => ({
        name: it.type === 'theme' ? `Kerosene/themes/${f.path}` : f.path,
        data: fs.readFileSync(store.blob(f.sha256)),
      }));
      writeAtomic(zp, zip(entries));
    }
  }
  writeAtomic(path.join(out, 'index.json.sig'), sig + '\n');  // the signature lands just before the catalog it signs
  writeAtomic(path.join(out, 'index.json'), index);
  writeAtomic(path.join(out, 'index.html'), page(catalog));
  writeAtomic(path.join(out, '_headers'), HEADERS);
  store.db.sequence = sequence;
  store.save();
  console.log(`Published catalog ${sequence}: ${items.length} item(s), ${copied} new file(s), signed by ${pub.slice(0, 16)}...`);
  console.log(`Serve ${out} at ${base} (docs/WORKSHOP.md: the cache headers in _headers).`);
}

// Cache rules for the web server (Cloudflare Pages and Netlify read _headers; docs/WORKSHOP.md has nginx's and Astro's).
const HEADERS = `/workshop/v1/index.json
  Cache-Control: public, max-age=60, must-revalidate
/workshop/v1/index.json.sig
  Cache-Control: public, max-age=60, must-revalidate
/workshop/v1/files/*
  Cache-Control: public, max-age=31536000, immutable
  Content-Type: application/octet-stream
/workshop/v1/thumbs/*
  Cache-Control: public, max-age=31536000, immutable
/workshop/v1/zips/*
  Cache-Control: public, max-age=31536000, immutable
`;

function esc(s) { return String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]); }
// A browsable page of the catalog (kerosene.gg/workshop/v1/): for people without the game open, and for search engines.
function page(cat) {
  const cards = cat.items.map((it) => `<article id="${esc(it.id)}" data-type="${esc(it.type)}" data-text="${esc([it.name, it.author, it.summary, ...(it.tags || [])].join(' ').toLowerCase())}">
  <div class="pic">${it.thumb ? `<img loading="lazy" src="thumbs/${it.thumb}.png" alt="">` : '<span>No picture</span>'}</div>
  <div class="body"><h2>${esc(it.name)}</h2><p class="by">${esc(it.type === 'addon' ? 'Addon' : 'Theme')} &middot; v${esc(it.version)} &middot; by ${esc(it.author)}</p>
  <p>${esc(it.summary)}</p>
  <p class="tags">${(it.tags || []).map((t) => `<span>${esc(t)}</span>`).join('')}${it.reviewed ? '<span class="ok">Reviewed</span>' : ''}${it.scanned ? '<span class="ok">Scanned</span>' : ''}</p>
  <p class="act"><a href="zips/${esc(it.id)}-${esc(it.version)}.zip">Download zip</a>${it.source ? ` <a href="${esc(it.source)}" rel="nofollow">Source</a>` : ''}</p></div>
</article>`).join('\n');
  return `<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Kerosene Workshop</title><meta name="description" content="Themes and addons for Kerosene, the GTA VI story-mode menu.">
<style>
:root{color-scheme:dark;--bg:#0d0b14;--card:#17131f;--line:#2a2338;--text:#ece8f4;--dim:#a39cb3;--accent:#ff3ea5;--ok:#3ddc97}
*{box-sizing:border-box}body{margin:0;font:15px/1.5 system-ui,Segoe UI,sans-serif;background:var(--bg);color:var(--text)}
header{padding:32px 24px 8px;max-width:1100px;margin:auto}h1{margin:0 0 4px;font-size:28px}header p{margin:0;color:var(--dim)}
.bar{display:flex;gap:8px;flex-wrap:wrap;padding:16px 24px;max-width:1100px;margin:auto}
.bar input{flex:1;min-width:200px;padding:10px 12px;border-radius:8px;border:1px solid var(--line);background:var(--card);color:var(--text)}
.bar button{padding:10px 14px;border-radius:8px;border:1px solid var(--line);background:var(--card);color:var(--text);cursor:pointer}
.bar button.on{border-color:var(--accent);color:var(--accent)}
main{display:grid;grid-template-columns:repeat(auto-fill,minmax(300px,1fr));gap:16px;padding:8px 24px 48px;max-width:1100px;margin:auto}
article{background:var(--card);border:1px solid var(--line);border-radius:12px;overflow:hidden;display:flex;flex-direction:column}
.pic{aspect-ratio:16/9;background:#100d17;display:flex;align-items:center;justify-content:center;color:var(--dim)}.pic img{width:100%;height:100%;object-fit:cover}
.body{padding:14px 16px 16px}h2{margin:0;font-size:18px}.by{margin:2px 0 8px;color:var(--dim);font-size:13px}
.tags span{display:inline-block;margin:0 6px 6px 0;padding:2px 8px;border-radius:99px;background:#221c2e;color:var(--dim);font-size:12px}
.tags .ok{color:var(--ok)}.act a{color:var(--accent);margin-right:12px;text-decoration:none;font-weight:600}
footer{color:var(--dim);text-align:center;padding:0 24px 32px;font-size:13px}
</style></head><body>
<header><h1>Kerosene Workshop</h1><p>Themes and addons for Kerosene. In the game: Main Menu &gt; Workshop installs, updates and removes them for you.</p></header>
<div class="bar"><input id="q" type="search" placeholder="Search by name, author or tag" aria-label="Search">
<button data-f="" class="on">All</button><button data-f="theme">Themes</button><button data-f="addon">Addons</button></div>
<main>
${cards || '<p>Nothing on the Workshop yet.</p>'}
</main>
<footer>Catalog ${cat.sequence} &middot; ${cat.items.length} item(s) &middot; every file is signed and checked by Kerosene before it's installed.</footer>
<script>
const q=document.getElementById('q'),bs=[...document.querySelectorAll('.bar button')];let f='';
function show(){const t=q.value.trim().toLowerCase().split(/\\s+/).filter(Boolean);for(const a of document.querySelectorAll('article')){const ok=(!f||a.dataset.type===f)&&t.every(w=>a.dataset.text.includes(w));a.hidden=!ok;}}
q.addEventListener('input',show);bs.forEach(b=>b.addEventListener('click',()=>{f=b.dataset.f;bs.forEach(x=>x.classList.toggle('on',x===b));show();}));
</script></body></html>
`;
}

// The checks Kerosene makes, on a published folder.
function cmdVerify(dir, opt) {
  if (!opt.pub) fail('--pub <the public key, 64 hex digits> (src/workshop_keys.inc has it)');
  const index = fs.readFileSync(path.join(dir, 'index.json'));
  const sig = Buffer.from(fs.readFileSync(path.join(dir, 'index.json.sig'), 'utf8').trim(), 'hex');
  const spki = Buffer.concat([Buffer.from('302a300506032b6570032100', 'hex'), Buffer.from(opt.pub, 'hex')]);
  const pubKey = crypto.createPublicKey({ key: spki, format: 'der', type: 'spki' });
  if (sig.length !== 64 || !crypto.verify(null, index, pubKey, sig)) fail('the signature does not check out with that key');
  const cat = JSON.parse(index.toString('utf8'));
  let bad = 0, n = 0;
  for (const it of cat.items) {
    for (const f of it.files) {
      n++;
      const p = path.join(dir, 'files', f.sha256);
      if (!fs.existsSync(p)) { console.log(`MISSING ${it.id} ${f.path}`); bad++; continue; }
      const b = fs.readFileSync(p);
      if (b.length !== f.size || sha256(b) !== f.sha256) { console.log(`DIFFERS ${it.id} ${f.path}`); bad++; }
      if (!validPath(f.path)) { console.log(`BAD PATH ${it.id} ${f.path}`); bad++; }
    }
    if (it.thumb && !fs.existsSync(path.join(dir, 'thumbs', `${it.thumb}.png`))) { console.log(`MISSING picture of ${it.id}`); bad++; }
  }
  if (bad) fail(`${bad} problem(s)`);
  console.log(`OK: catalog ${cat.sequence}, ${cat.items.length} item(s), ${n} file(s), signature good`);
}

// A theme's release zip (what the Theme Studio's Export as Workshop Theme writes, or one made by hand): what the
// Workshop would take from it, each file checked, and the theme's keys checked. Exits 1 on the first problem.
function inspectThemeZip(file) {
  const entries = readZip(fs.readFileSync(file));
  // The theme's folder: mods/, Kerosene/themes/ and a single top folder are taken off, as the website does.
  let names = entries.map((e) => e.name), root = '';
  for (let depth = 0; depth < 5; depth++) {
    const here = names.filter((n) => n.startsWith(root)).map((n) => n.slice(root.length));
    if (here.some((n) => !n.includes('/'))) break;
    const tops = new Set(here.map((n) => n.split('/')[0]));
    if (tops.size !== 1) break;
    root += `${[...tops][0]}/`;
  }
  const files = [], left = [];
  for (const e of entries) {
    if (!e.name.startsWith(root)) continue;
    const rel = e.name.slice(root.length);
    if (!THEME_EXT.includes(path.extname(rel).toLowerCase()) || /^(readme|license|licence|credits)/i.test(path.basename(rel))) { left.push(rel); continue; }
    if (!validPath(rel)) fail(`${rel}: a path Kerosene won't accept (plain names, at most 5 folders deep)`);
    const why = themeFileProblem(rel, e.data);
    if (why) fail(`${rel}: ${why}`);
    files.push({ path: rel, buf: e.data });
  }
  const tops = files.filter((f) => !f.path.includes('/') && /\.ini$/i.test(f.path));
  if (!tops.length) fail('no theme .ini at the top of the theme\'s folder in the zip');
  const ini = tops.find((f) => f.path.toLowerCase() === 'theme.ini') || tops[0];
  const total = files.reduce((n, f) => n + f.buf.length, 0);
  if (files.length > LIMITS.files) fail(`more than ${LIMITS.files} files`);
  if (total > LIMITS.themeBytes) fail(`${(total / 1048576).toFixed(1)} MB: a theme may be ${LIMITS.themeBytes >> 20} MB at most`);
  const warnings = [];
  const kv = checkThemeIni(ini.buf.toString('utf8'), ini.path, new Set(files.map((f) => f.path.toLowerCase())), warnings);
  console.log(`theme: ${kv.name || ini.path} (${root || 'the zip\'s top'})`);
  for (const f of files) console.log(`  ${f.path}  ${(f.buf.length / 1024).toFixed(1)} KB`);
  for (const l of left) console.log(`  left out: ${l}`);
  console.log(`requires_kerosene: ${kv.requires_kerosene || '(any)'}`);
  for (const w of warnings) console.log(`warning: ${w}`);
  console.log(warnings.length ? `the Workshop takes it, with ${warnings.length} warning(s)` : 'the Workshop takes it: no warnings');
}

function cmdInspect(file) {
  if (/\.zip$/i.test(file)) return inspectThemeZip(file);
  const pe = parsePe(fs.readFileSync(file));
  console.log(`exports: ${Object.keys(pe.exports).join(', ') || '(none)'}`);
  console.log(`imports: ${pe.imports.map((i) => `${i.dll} (${i.fns.length})`).join(', ')}`);
  console.log(`sections: ${pe.sections.join(' ')}${pe.packed ? '  PACKED' : ''}`);
  console.log(`manifest: ${pe.manifest ? JSON.stringify(pe.manifest) : '(none)'}`);
  if (pe.requires) for (const l of pe.requires) console.log(`requires: ${l}${requireProblem(l) ? `  (can't be read: ${requireProblem(l)})` : ''}`);
  for (const n of reviewNotes(pe)) console.log(`note: ${n}`);
  console.log(`kerosene addon: ${pe.exports.kerosene_addon_info !== undefined && pe.exports.kerosene_addon_init !== undefined ? 'yes' : 'no'}`);
}

function cmdList(storeDir) {
  const store = openStore(storeDir);
  console.log(`store ${storeDir}: catalog ${store.db.sequence} published last`);
  for (const it of Object.values(store.db.items)) {
    console.log(`${it.id} (${it.type}) ${it.name}${it.featured ? ' [featured]' : ''}`);
    for (const v of Object.values(it.versions).sort((a, b) => cmpVersion(b.version, a.version)))
      console.log(`  ${v.version}  ${v.status}${v.reviewed ? ', reviewed' : ''}${Object.keys(v.scans).length ? ', scanned' : ''}  ${v.added}`);
  }
  for (const r of store.db.revoked) console.log(`revoked: ${r.id} ${r.version}: ${r.reason}`);
}

// ---- main ------------------------------------------------------------------------------------------------------------
export { parsePe, validPath, validId, cmpVersion, checkPng, zip, crc32, requireProblem };
async function main() {
  const [cmd, ...rest] = process.argv.slice(2);
  const { pos, opt } = args(rest);
  switch (cmd) {
    case 'keygen': return cmdKeygen(opt);
    case 'server-key': return cmdServerKey(opt);
    case 'init': return cmdInit(pos[0] || fail('kws init <store folder>'));
    case 'add': return cmdAdd(pos[0], pos[1] || fail('kws add <store> <upload folder>'), opt);
    case 'scan': return cmdScan(pos[0] || fail('kws scan <store> --vt-key <key>'), opt);
    case 'review': return cmdReview(pos[0], pos[1], pos[2] || fail('kws review <store> <id> <version> --approve | --reject "why"'), opt);
    case 'revoke': return cmdRevoke(pos[0], pos[1], pos[2] || fail('kws revoke <store> <id> <version or *> --reason "why"'), opt);
    case 'feature': return cmdFeature(pos[0], pos[1], pos[2] || fail('kws feature <store> <id> on|off'));
    case 'remove': return cmdRemove(pos[0], pos[1] || fail('kws remove <store> <id>'));
    case 'downloads': return cmdDownloads(pos[0], pos[1] || fail('kws downloads <store> <counts.json: {"id": n}>'));
    case 'publish': return cmdPublish(pos[0] || fail('kws publish <store> --key <pem> --out <folder>'), opt);
    case 'verify': return cmdVerify(pos[0] || fail('kws verify <published folder> --pub <hex>'), opt);
    case 'inspect': return cmdInspect(pos[0] || fail('kws inspect <file.asi | theme.zip>'));
    case 'list': return cmdList(pos[0] || fail('kws list <store>'));
    default:
      console.log(fs.readFileSync(fileURLToPath(import.meta.url), 'utf8').split('\n').slice(1, 23).map((l) => l.replace(/^\/\/ ?/, '')).join('\n'));
  }
}
if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  main().catch((e) => {
    console.error(e instanceof UserError ? `kws: ${e.message}` : e);
    process.exit(1);
  });
}
