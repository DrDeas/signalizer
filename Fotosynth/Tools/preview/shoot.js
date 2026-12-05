// Renders the preview page for several settings and saves a PNG of each.
//   node Tools/preview/shoot.js page.html outDir "name:query" ...
const { chromium } = require('playwright');
const path = require('path');
(async () => {
  const [page_, outDir, ...shots] = process.argv.slice(2);
  const browser = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'] });
  const page = await browser.newPage({ viewport: { width: 960, height: 540 } });
  page.on('pageerror', e => console.log('page error:', e.message));
  for (const shot of shots) {
    const [name, query] = shot.split(':');
    await page.goto('file://' + path.resolve(page_) + '?' + (query || ''));
    await page.waitForFunction('window.previewDone || window.previewError', null, { timeout: 300000 });
    const error = await page.evaluate('window.previewError');
    if (error) { console.log(name, 'SHADER ERROR:', error); continue; }
    console.log(name, JSON.stringify(await page.evaluate('window.previewInfo')));
    await page.locator('canvas').screenshot({ path: path.join(outDir, name + '.png') });
  }
  await browser.close();
})();
