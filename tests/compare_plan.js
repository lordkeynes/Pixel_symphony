#!/usr/bin/env node
/* Checks the C schedule against the mock-up's plan(), hour by hour, for every day in a range.
 *   node tests/compare_plan.js [first-day] [days]      default 2026-01-01, 800 days */
'use strict';
const fs = require('fs'), path = require('path'), { execFileSync } = require('child_process');
const { chromium } = require('playwright');
const ROOT = path.join(__dirname, '..');
const [first = '2026-01-01', n = '800'] = process.argv.slice(2);
(async () => {
  let html = fs.readFileSync(path.join(ROOT, 'mockups/index.html'), 'utf8');
  html = html.replace('tick();requestAnimationFrame(loop);', 'window.__mock={state,plan,P};');
  const browser = await chromium.launch(), page = await browser.newPage();
  await page.setContent(html);
  const [y0, m0, d0] = first.split('-').map(Number);
  let bad = 0, hours = 0;
  for (let k = 0; k < +n; k++) {
    const dt = new Date(y0, m0 - 1, d0 + k), y = dt.getFullYear(), m = dt.getMonth() + 1, d = dt.getDate();
    const mock = await page.evaluate(([y, m, d]) => {
      const { state, plan, P } = window.__mock, ids = Object.keys(P);
      state.season = 'auto'; state.holiday = 'auto';
      return plan(new Date(y, m - 1, d)).slots.map(s => ids.indexOf(s.p.id) + ' ' + ({ season: 0, other: 1, holiday: 2, anniv: 3, closer: 4 })[s.why]);
    }, [y, m, d]);
    const c = execFileSync(path.join(ROOT, 'build/host'), [y, m, d, 0, '/dev/null', 'plan'].map(String), { cwd: ROOT })
      .toString().trim().split('\n').map(l => l.split(' ').slice(1).join(' '));
    for (let h = 0; h < 24; h++) { hours++; if (mock[h] !== c[h]) { bad++; if (bad < 10) console.log(`${y}-${m}-${d} ${h}:00 mock ${mock[h]} C ${c[h]}`); } }
  }
  console.log(`${hours} hours compared, ${bad} differ`);
  await browser.close();
  process.exit(bad ? 1 : 0);
})();
