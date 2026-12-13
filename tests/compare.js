#!/usr/bin/env node
/* Renders scenes in the mock-up (headless Chromium) and in the desktop build
 * of the C face (build/host), and counts the pixels that differ.
 *   node tests/compare.js            the standard scenes
 *   node tests/compare.js 2026-12-13T20:30   one scene
 * Writes build/compare/<scene>.png: mock-up | C | differences in red. */
'use strict';
const fs = require('fs'), path = require('path'), { execFileSync } = require('child_process');
const { chromium } = require('playwright');
const { PNG } = (() => { try { return require('pngjs'); } catch (e) { return {}; } })();
const ROOT = path.join(__dirname, '..'), OUT = path.join(ROOT, 'build/compare');
fs.mkdirSync(OUT, { recursive: true });

const SCENES = process.argv.slice(2).length ? process.argv.slice(2) : [
  '2026-12-13T20:30', '2026-12-13T12:55', '2026-12-13T12:58.5', '2026-12-24T20:10', '2026-12-31T23:52',
  '2027-01-01T00:20', '2027-02-14T20:30', '2027-03-17T20:05', '2027-04-20T07:15', '2027-05-31T19:20',
  '2027-07-04T21:40', '2027-07-15T14:30', '2027-08-02T05:50', '2027-09-06T16:30', '2027-10-15T10:10',
  '2027-10-31T20:15', '2027-10-31T23:47', '2027-11-25T19:10', '2026-12-13T23:44', '2027-06-21T03:33',
  '2027-03-01T09:00', '2027-01-20T18:49'];

function parse(s) { const [d, t] = s.split('T'); const [y, m, dd] = d.split('-').map(Number); const [h, mi] = t.split(':').map(Number); return { y, m, d: dd, min: h * 60 + mi }; }

(async () => {
  let html = fs.readFileSync(path.join(ROOT, 'mockups/index.html'), 'utf8');
  html = html.replace('tick();requestAnimationFrame(loop);', 'window.__mock={state,render,compute};');
  const browser = await chromium.launch(), page = await browser.newPage();
  await page.setContent(html);
  let worst = 0;
  for (const sc of SCENES) {
    const { y, m, d, min } = parse(sc);
    const mock = await page.evaluate(([y, m, d, min]) => {
      const { state, render } = window.__mock;
      state.live = false; state.animate = false; state.fmt = '24'; state.season = 'auto'; state.holiday = 'auto'; state.pick = '';
      state.date = new Date(y, m - 1, d); state.minute = min; render();
      return Array.from(document.getElementById('scr').getContext('2d').getImageData(0, 0, 200, 228).data);
    }, [y, m, d, min]);
    const ppm = path.join(OUT, 'c.ppm');
    const info = execFileSync(path.join(ROOT, 'build/host'), [y, m, d, min, ppm].map(String), { cwd: ROOT }).toString().trim();
    const buf = fs.readFileSync(ppm), off = buf.length - 200 * 228 * 3;
    let diff = 0; const bad = [];
    for (let i = 0; i < 200 * 228; i++) {
      const a = [mock[i * 4], mock[i * 4 + 1], mock[i * 4 + 2]], b = [buf[off + i * 3], buf[off + i * 3 + 1], buf[off + i * 3 + 2]];
      if (a[0] !== b[0] || a[1] !== b[1] || a[2] !== b[2]) { diff++; if (bad.length < 6) bad.push(`(${i % 200},${Math.floor(i / 200)})`); }
    }
    worst = Math.max(worst, diff);
    console.log(`${sc.padEnd(18)} ${String(diff).padStart(5)} px differ  ${info}${diff ? '  e.g. ' + bad.join(' ') : ''}`);
    if (PNG) {
      const png = new PNG({ width: 600, height: 228 });
      for (let i = 0; i < 200 * 228; i++) {
        const x = i % 200, yy = Math.floor(i / 200);
        const a = [mock[i * 4], mock[i * 4 + 1], mock[i * 4 + 2]], b = [buf[off + i * 3], buf[off + i * 3 + 1], buf[off + i * 3 + 2]];
        const same = a[0] === b[0] && a[1] === b[1] && a[2] === b[2];
        const set = (px, c) => { const j = (yy * 600 + px) * 4; png.data[j] = c[0]; png.data[j + 1] = c[1]; png.data[j + 2] = c[2]; png.data[j + 3] = 255; };
        set(x, a); set(200 + x, b); set(400 + x, same ? a.map(v => v >> 2) : [255, 0, 0]);
      }
      fs.writeFileSync(path.join(OUT, sc.replace(/[:.]/g, '') + '.png'), PNG.sync.write(png));
    }
  }
  await browser.close();
  process.exit(worst ? 1 : 0);
})();
