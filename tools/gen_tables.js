#!/usr/bin/env node
/* Generates src/c/tables.h and resources/data/repertoire.bin from the mock-up.
 *
 * mockups/index.html is the source of truth: the repertoire, who is on stage,
 * the season decks, the holidays and the premiere dates all live in its
 * script. Edit the mock-up, run `node tools/gen_tables.js`, rebuild.
 *
 * It also bakes the tables that depend only on x (the window's arch, the
 * hills, the ground line, the lamp pools) and the fallback day lengths, so
 * the watch never has to call sqrt or sin for them and its pixels match the
 * mock-up's exactly. */
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm');
const ROOT = path.join(__dirname, '..');
const html = fs.readFileSync(path.join(ROOT, 'mockups/index.html'), 'utf8');
const script = html.slice(html.indexOf('<script>') + 8, html.lastIndexOf('</script>'));
const a = script.indexOf('const G0='), b = script.indexOf('/* ---------- calendar');
if (a < 0 || b < 0) throw new Error('mock-up layout changed: cannot find the data section');
const pre = script.slice(script.indexOf('const W=200'), script.indexOf('/* ---------- 3x5 font'));
const src = pre.replace(/const cv=.*\n/, '') + script.slice(a, b) +
  '\n;({G0,LD,P,BAND,INS,SOLO,CHOIR,LEAD,CHAMBER,SOLOIST,BIG,SEASONS,HOL,PREM,POOL,board,strip,tw})';
/* The slices are the insides of the page's script block; run them as a program and take the last expression. */
const X = vm.runInNewContext(src, {});

const { G0, LD, P, BAND, INS, SOLO, CHOIR, LEAD, CHAMBER, SOLOIST, BIG, SEASONS, HOL, PREM, POOL, board, strip, tw } = X;
const IDS = Object.keys(P);
const IDX = Object.fromEntries(IDS.map((k, i) => [k, i]));
const need = id => { if (!(id in IDX)) throw new Error('unknown piece ' + id); return IDX[id]; };

/* ------------------------------------------------------------ band ---- */
const KINDS = ['tpt', 'tbn', 'tuba', 'timp', 'perc', 'pno', 'sax', 'sax2', 'perc2', 'perc3', 'wtb', 'cel',
  'hrn', 'fl', 'ob', 'cl', 'bsn', 'harp', 'vn', 'va', 'vc', 'cb', 'hpsi'];
function band(p) { /* mockups/index.html band(), verbatim */
  let set = new Set(BAND[p.size].split(' ')); const ins = INS[p.id] || '';
  if (ins.startsWith('=')) set = new Set(ins.slice(1).trim().split(/\s+/));
  else for (const t of ins.split(/\s+/).filter(Boolean)) t[0] === '-' ? set.delete(t.slice(1)) : set.add(t.slice(1));
  if (p.all.includes('h') && !ins.startsWith('=')) set.add('harp'); if (p.all.includes('l') && !ins.startsWith('=')) set.add('perc');
  if (BIG.includes(p.id)) { set.add('perc'); set.add('perc2'); set.add('perc3'); }
  let m = 0; for (const k of set) { const i = KINDS.indexOf(k); if (i < 0) throw new Error(p.id + ': unknown section ' + k); m |= 1 << i; }
  return m >>> 0;
}
const letters = s => { let m = 0; for (const ch of s) { const i = ch.charCodeAt(0) - 97; if (i < 0 || i > 25) throw new Error('flag ' + ch); m |= 1 << i; } return m >>> 0; };
const TRIPLE = 1 << 26;

/* ------------------------------------------------------------ text ---- */
const GL = Object.keys(G0);
const clean = s => {
  const t = strip(s).toUpperCase().replace(/[‘’]/g, "'");
  return t;
};

/* ------------------------------------------------------- repertoire ---- */
const SIZES = ['bar', 'cla', 'rom', 'late'], SOLOK = { pno: 1, vn: 2, vc: 3 }, VOICES = ['sop', 'alt', 'ten', 'bar', 'bass'];
const numbered = p => !!p.n || !!SOLOIST[p.id] || ['vwi', 'vsp', 'vsu', 'vau'].includes(p.id);
const chunks = []; let maxLabel = 0, maxName = 0, maxMv = 0;
for (const id of IDS) {
  const p = P[id], out = [];
  const u8 = v => { if (v < 0 || v > 255) throw new Error(id + ' u8 ' + v); out.push(v); };
  const u32 = v => { out.push(v & 255, (v >>> 8) & 255, (v >>> 16) & 255, (v >>> 24) & 255); };
  const str = s => { for (const ch of s) { const c = ch.charCodeAt(0); if (c > 126) throw new Error(id + ': non-ASCII ' + JSON.stringify(s)); out.push(c); } out.push(0); };
  u8(SIZES.indexOf(p.size));
  u8((LEAD.has(id) ? 1 : 0) | (CHAMBER.has(id) ? 2 : 0) | (p.concert ? 4 : 0) | (numbered(p) ? 8 : 0));
  u8(SOLOIST[id] ? SOLOK[SOLOIST[id]] : 0);
  u8({ mixed: 0, m: 1, f: 2 }[CHOIR[id] || 'mixed']);
  const v = SOLO[id] || ['sop']; u8(v.length); for (let i = 0; i < 3; i++) u8(i < v.length ? VOICES.indexOf(v[i]) : 0);
  u32(band(p)); u32(letters(p.all)); u8(p.dur); u8(p.m.length); maxMv = Math.max(maxMv, p.m.length);
  const names = [board(p, true), board(p, false), p.q || board(p, false)].map(clean);
  for (const n of names) { str(n); maxName = Math.max(maxName, n.length); }
  for (const [label, min, bpm, fl] of p.m) {
    u8(min); u8(bpm); u32(letters(fl) | (/WALTZ|MINUET|SCHERZO|SLEIGH|DANUBE|SKATERS/.test(label) ? TRIPLE : 0));
    const l = clean(label); str(l); maxLabel = Math.max(maxLabel, l.length);
  }
  chunks.push(Buffer.from(out));
}
{
  const head = Buffer.alloc(2 + 4 * (IDS.length + 1));
  head.writeUInt16LE(IDS.length, 0);
  let off = head.length;
  chunks.forEach((c, i) => { head.writeUInt32LE(off, 2 + 4 * i); off += c.length; });
  head.writeUInt32LE(off, 2 + 4 * IDS.length);
  fs.mkdirSync(path.join(ROOT, 'resources/data'), { recursive: true });
  fs.writeFileSync(path.join(ROOT, 'resources/data/repertoire.bin'), Buffer.concat([head, ...chunks]));
}
const maxRec = Math.max(...chunks.map(c => c.length));

/* ------------------------------------------------------------ decks ---- */
const SEAS = ['winter', 'spring', 'summer', 'autumn'];
const HOLS = ['valentines', 'stpat', 'memorial', 'july4', 'labor', 'halloween', 'thanksgiving', 'christmas', 'newyear'];
const arr = (name, type, xs, per = 16) => {
  let s = `static const ${type} ${name}[${xs.length}] = {\n`;
  for (let i = 0; i < xs.length; i += per) s += '    ' + xs.slice(i, i + per).join(', ') + ',\n';
  return s + '};\n';
};

/* ------------------------------------------------------- x tables ---- */
const archTop = x => 34 - 17 * Math.sqrt(Math.max(0, 1 - ((x - 99.5) / 65.5) ** 2));
const hill = x => Math.round(62 - 3 * Math.sin(x / 23) - 2 * Math.sin(x / 9 + 1));
const ARCH = [], HILL = [], GROUND = [];
for (let x = 0; x < 200; x++) { ARCH.push(Math.round(archTop(x))); HILL.push(hill(x)); GROUND.push(66 + Math.round(Math.sin(x / 17 + 2))); }
/* Lamp pools: rows 136..169, two masks (the middle three lamps; all five). */
const CANS = [30, 65, 100, 135, 170], POOLS = [[], []];
for (let y = 136; y <= 169; y++) for (const [k, lamps] of [[0, CANS.slice(1, 4)], [1, CANS]]) {
  const row = new Array(25).fill(0);
  for (let x = 0; x < 200; x++) { if ((x + y) & 1) continue; if (lamps.some(cx => ((x - cx) / 22) ** 2 + ((y - 158) / 14) ** 2 < 1)) row[x >> 3] |= 1 << (x & 7); }
  POOLS[k].push(...row);
}
/* Fallback day length (minutes from noon to sunset) at 40°N by day of year, the mock-up's sun(). */
const HALF = [];
for (let d = 0; d < 366; d++) {
  const decl = 23.44 * Math.sin(2 * Math.PI * (284 + d) / 365) * Math.PI / 180, lat = 40 * Math.PI / 180;
  const w = Math.acos(Math.max(-1, Math.min(1, -Math.tan(lat) * Math.tan(decl)))) * 180 / Math.PI;
  HALF.push(w / 15 * 60);
}
/* The 3x5 font, Mission Control's; bit i of a row is column i. */
let font = `#define FONT_N ${GL.length}\nstatic const char FONT_CHARS[FONT_N + 1] = ${JSON.stringify(GL.join(''))};\n` +
  'typedef struct { uint8_t w; uint8_t r[5]; } Glyph;\nstatic const Glyph FONT35[FONT_N] = {\n';
for (const k of GL) { const rows = G0[k].split('|'); font += `    {${rows[0].length}, {${rows.map(r => [...r].reduce((m, c, i) => m | (c === 'X' ? 1 << i : 0), 0)).join(', ')}}}, /* ${JSON.stringify(k)} */\n`; }
font += '};\n';
let ld = 'static const uint8_t LD_W[11] = {' + '0123456789:'.split('').map(k => LD[k][0].length).join(', ') + '};\n';
ld += 'static const uint8_t LD_ROWS[11][7] = {\n' + '0123456789:'.split('').map(k => '    {' + LD[k].map(r => [...r].reduce((m, c, i) => m | (c === 'X' ? 1 << i : 0), 0)).join(', ') + '},').join('\n') + '\n};\n';

const premRows = Object.entries(PREM).map(([id, [m, d, y, h]]) => `    {${m}, ${d}, ${h}, ${y}, ${need(id)}}, /* ${id} */`);
const holRows = HOLS.map(h => `    {${need(HOL[h].concert)}, ${HOL[h].lead ? need(HOL[h].lead) : -1}}, /* ${h} */`);

let H = `/* GENERATED by tools/gen_tables.js from mockups/index.html. Do not edit. */
#pragma once
#include <stdint.h>

${font}
/* The mock-up's stand-in for LECO, used only by the desktop check (tests/). */
${ld}
#define N_PIECES ${IDS.length}
#define PIECE_MAX_MV ${maxMv}
#define PIECE_MAX_NAME ${maxName + 1}
#define PIECE_MAX_LABEL ${maxLabel + 1}
#define PIECE_MAX_RECORD ${maxRec}
${['h45', 'b9'].map(id => `#define PID_${id.toUpperCase()} ${need(id)}`).join('\n')}

/* Seat kinds, in band-mask bit order. */
enum { ${KINDS.map(k => 'K_' + k.toUpperCase()).join(', ')}, K_COUNT };
enum { MF_TRIPLE = ${TRIPLE} };
#define MF(c) (1u << ((c) - 'a'))

enum { SEA_WINTER = 0, SEA_SPRING, SEA_SUMMER, SEA_AUTUMN };
enum { HOL_NONE = 0, ${HOLS.map(h => 'HOL_' + h.toUpperCase()).join(', ')} };

`;
SEAS.forEach((s, i) => {
  const sea = SEASONS[s].list.map(need), oth = POOL.filter(k => !SEASONS[s].list.includes(k)).map(need);
  H += arr('DECK_' + s.toUpperCase(), 'uint16_t', sea) + arr('REST_' + s.toUpperCase(), 'uint16_t', oth);
});
H += `static const uint16_t *const SEA_LIST[4] = {DECK_WINTER, DECK_SPRING, DECK_SUMMER, DECK_AUTUMN};
static const uint16_t SEA_LEN[4] = {${SEAS.map(s => SEASONS[s].list.length).join(', ')}};
static const uint16_t *const OTH_LIST[4] = {REST_WINTER, REST_SPRING, REST_SUMMER, REST_AUTUMN};
static const uint16_t OTH_LEN[4] = {${SEAS.map(s => POOL.filter(k => !SEASONS[s].list.includes(k)).length).join(', ')}};
/* The season deck's shuffle salt: the mock-up's s.length*7919+1. */
static const uint32_t SEA_SALT[4] = {${SEAS.map(s => s.length * 7919 + 1).join(', ')}};

typedef struct { uint8_t month, day, hour; uint16_t year; uint16_t piece; } Premiere;
#define N_PREM ${premRows.length}
static const Premiere PREM[N_PREM] = {
${premRows.join('\n')}
};

/* Per holiday (HOL_x - 1): the concert, and the holiday's own symphony (-1: none). */
static const int16_t HOL_PIECES[${HOLS.length}][2] = {
${holRows.join('\n')}
};

${arr('ARCH_TOP', 'uint8_t', ARCH, 20)}${arr('HILL', 'uint8_t', HILL, 20)}${arr('GROUND', 'uint8_t', GROUND, 20)}
/* Lamp pools, rows 136..169, 25 bytes a row: [0] the middle three lamps, [1] all five. */
${arr('POOL_MIDDLE', 'uint8_t', POOLS[0], 25)}${arr('POOL_ALL', 'uint8_t', POOLS[1], 25)}
/* Minutes from solar noon to sunset at 40°N, by day of year: the fallback before the phone sends real times. */
${arr('HALFDAY', 'double', HALF.map(v => JSON.stringify(v)), 6)}`;
fs.writeFileSync(path.join(ROOT, 'src/c/tables.h'), H);
console.log(`${IDS.length} pieces, repertoire.bin ${chunks.reduce((s, c) => s + c.length, 0)} bytes, longest record ${maxRec}, ` +
  `longest name ${maxName}, label ${maxLabel}, most movements ${maxMv}, ${premRows.length} premieres`);
