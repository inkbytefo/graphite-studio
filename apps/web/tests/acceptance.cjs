const assert = require('node:assert/strict');
const fs = require('node:fs/promises');
const http = require('node:http');
const path = require('node:path');

async function serve(root) {
  const mime = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css',
    '.wasm': 'application/wasm', '.webmanifest': 'application/manifest+json', '.png': 'image/png' };
  const server = http.createServer(async (req, res) => {
    const url = new URL(req.url, 'http://localhost');
    const match = /^\/graphite\/([a-z0-9._-]*)$/i.exec(url.pathname);
    if (match) {
      const name = match[1] || 'index.html';
      if (mime[path.extname(name)]) {
        try {
          const bytes = await fs.readFile(path.join(root, name));
          res.writeHead(200, { 'Content-Type': mime[path.extname(name)], 'Cache-Control': 'no-store' });
          res.end(bytes);
          return;
        } catch {}
      }
    }
    res.writeHead(404).end();
  });
  await new Promise((resolve, reject) => {
    server.once('error', reject);
    server.listen(0, '127.0.0.1', resolve);
  });
  return { url: `http://127.0.0.1:${server.address().port}/graphite/`, stop: async () => {
    if (!server.listening) return;
    const closed = new Promise(resolve => server.close(resolve));
    server.closeAllConnections();
    await closed;
  } };
}
const { chromium, firefox, webkit, devices } = require('playwright');

(async () => {
  const name = process.env.ENGINE || 'chromium';
  const instance = await ({ chromium, firefox, webkit }[name]).launch(
    name === 'chromium' && process.env.CHROMIUM_BIN ? { executablePath: process.env.CHROMIUM_BIN } : {});
  let server;
  try {
    server = await serve(process.env.WEB_BUILD || 'build/web/site');
    const context = await instance.newContext(process.env.MOBILE ?
      { ...devices[process.env.DEVICE || (name === 'webkit' ? 'iPhone 13' : 'Pixel 7')], defaultBrowserType: undefined } :
      { viewport: { width: 1320, height: 900 } });
    const page = await context.newPage();
    const errors = [];
    page.on('pageerror', error => errors.push(error.message));
    await page.goto(server.url, { waitUntil: 'load' });
    await page.getByRole('heading', { name: 'Graphite Studio' }).waitFor({ timeout: 15000 });
    const status = page.locator('#status');
    await page.waitForFunction(() => document.querySelector('#status').textContent === 'Ready');
    await page.waitForFunction(() => !!navigator.serviceWorker.controller);
    const manifest = await page.evaluate(async () => {
      const m = await (await fetch('manifest.webmanifest')).json();
      return { mode: m.display, sizes: m.icons.map(i => i.sizes) };
    });
    assert.deepEqual(manifest, { mode: 'standalone', sizes: ['192x192', '512x512', '512x512'] });
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
    if (name === 'chromium') {
      const cdp = await context.newCDPSession(page);
      const { installabilityErrors } = await cdp.send('Page.getInstallabilityErrors');
      assert.deepEqual(installabilityErrors, []);
    }
    const canvas = page.locator('#art');
    if (process.env.MOBILE) await canvas.tap({ position: { x: 39, y: 40 } });
    else await canvas.click({ position: { x: 55, y: 55 } });
    const changed = await canvas.evaluate(c => c.toDataURL());
    await page.getByRole('button', { name: 'Undo', exact: true }).click();
    const original = await canvas.evaluate(c => c.toDataURL());
    assert.notEqual(changed, original);
    await page.getByRole('button', { name: 'Redo', exact: true }).click();
    assert.equal(await canvas.evaluate(c => c.toDataURL()), changed);
    await page.locator('#file').setInputFiles({
      name: 'signal.svg', mimeType: 'image/svg+xml',
      buffer: Buffer.from('<svg xmlns="http://www.w3.org/2000/svg" width="640" height="480"><path fill="#ef765d" fill-rule="evenodd" d="M80 80H530V400H80Z M190 170H410V320H190Z"/></svg>')
    });
    await status.getByText('Opened signal.svg', { exact: true }).waitFor();
    const before = await canvas.evaluate(c => c.toDataURL());
    assert.deepEqual(await canvas.evaluate(c => [...c.getContext('2d').getImageData(300, 230, 1, 1).data]), [0, 0, 0, 0]);
    await page.getByRole('button', { name: 'Nodes', exact: true }).click();
    await canvas.scrollIntoViewIfNeeded();
    const pos = await canvas.boundingBox();
    if (process.env.MOBILE && name === 'chromium') {
      const cdp = await context.newCDPSession(page);
      const tx = x => pos.x + x * pos.width / 640, ty = y => pos.y + y * pos.height / 480;
      await cdp.send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: tx(80), y: ty(80) }] });
      await cdp.send('Input.dispatchTouchEvent', { type: 'touchMove', touchPoints: [{ x: tx(140), y: ty(35) }] });
      await cdp.send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
    } else {
      await page.mouse.move(pos.x + pos.width / 8, pos.y + pos.height / 6);
      await page.mouse.down();
      await page.mouse.move(pos.x + pos.width * 0.22, pos.y + pos.height * 0.07, { steps: 4 });
      await page.mouse.up();
    }
    const edited = await canvas.evaluate(c => c.toDataURL());
    assert.notEqual(edited, before);
    await page.getByRole('button', { name: 'Undo', exact: true }).click();
    assert.equal(await canvas.evaluate(c => c.toDataURL()), before);
    await page.getByRole('button', { name: 'Redo', exact: true }).click();
    assert.equal(await canvas.evaluate(c => c.toDataURL()), edited);
    if (process.env.NATIVE_GSP) {
      const preview = await context.newPage();
      await preview.goto(server.url);
      await preview.locator('#status').getByText(/Ready|Recovered/).waitFor();
      await preview.locator('#file').setInputFiles(process.env.NATIVE_GSP);
      await preview.locator('#status').getByText('Opened ' + path.basename(process.env.NATIVE_GSP), { exact: true }).waitFor();
      assert(await preview.locator('#layers .layer').count() >= 2);
      assert(await preview.locator('#art').evaluate(c =>
        c.getContext('2d').getImageData(0, 0, c.width, c.height).data.some((byte, i) => i % 4 === 3 && byte)));
      if (process.env.NATIVE_SCREENSHOT) await preview.screenshot({ path: process.env.NATIVE_SCREENSHOT });
      await preview.close();
    }
    const [svg] = await Promise.all([page.waitForEvent('download'), page.getByText('Export SVG', { exact: true }).click()]);
    assert.match(await fs.readFile(await svg.path(), 'utf8'), /fill-rule="evenodd"/);
    const [gsp] = await Promise.all([page.waitForEvent('download'), page.getByText('Save GSP', { exact: true }).click()]);
    const bytes = await fs.readFile(await gsp.path());
    if (process.env.GSP_OUTPUT) await fs.writeFile(process.env.GSP_OUTPUT, bytes);
    const [png] = await Promise.all([page.waitForEvent('download'), page.getByText('Export PNG', { exact: true }).click()]);
    assert.equal((await fs.readFile(await png.path())).toString('base64'), edited.split(',')[1]);
    await page.locator('#file').setInputFiles({ name: 'bad.gsp', mimeType: 'application/octet-stream', buffer: Buffer.from('bad') });
    await status.getByText(/Cannot open/).waitFor();
    assert.equal(await canvas.evaluate(c => c.toDataURL()), edited);
    await page.locator('#file').setInputFiles({ name: 'signal.gsp', mimeType: 'application/octet-stream', buffer: bytes });
    await status.getByText('Opened signal.gsp', { exact: true }).waitFor();
    assert.equal(await canvas.evaluate(c => c.toDataURL()), edited);
    await page.locator('#file').setInputFiles({ name: 'too-big.gsp', mimeType: 'application/octet-stream',
      buffer: Buffer.from(bytes).map((byte, i) => i === 12 ? 1 : i === 13 ? 8 : byte) });
    await status.getByText(/Web limit/).waitFor();
    assert.equal(await canvas.evaluate(c => c.toDataURL()), edited);
    await page.waitForFunction(() => document.querySelector('#recovery').textContent === 'Saved on this device');
    await server.stop();
    await assert.rejects(fetch(server.url));
    await page.goto(server.url + '?offline-reopen', { waitUntil: 'load' });
    await status.getByText('Recovered local project', { exact: true }).waitFor();
    assert.equal(await canvas.evaluate(c => c.toDataURL()), edited);
    if (process.env.SCREENSHOT) await page.screenshot({ path: process.env.SCREENSHOT });
    assert.deepEqual(errors, []);
    console.log(name, process.env.MOBILE ? 'touch viewport' : 'desktop', instance.version(), 'passed');
  } finally { await server?.stop(); await instance.close(); }
})().catch(error => { console.error(error); process.exitCode = 1; });
