import createEngine from './graphite-core.js';
import { Renderer } from './render.js';
import { openRecovery, readDraft, writeDraft } from './recovery.js';

const $ = id => document.getElementById(id);
const canvas = $('art'), overlay = $('overlay'), hud = overlay.getContext('2d');
const renderer = new Renderer(canvas);
const message = text => { $('status').textContent = text; };
function download(blob, filename) {
  const url = URL.createObjectURL(blob);
  const a = Object.assign(document.createElement('a'), { href: url, download: filename });
  document.body.append(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 30000);
}
let installPrompt;
window.addEventListener('beforeinstallprompt', e => {
  e.preventDefault();
  installPrompt = e;
});
$('install').onclick = async () => {
  if (!installPrompt) { $('install-help').showModal(); return; }
  try { await installPrompt.prompt(); }
  finally { installPrompt = null; }
};
if (matchMedia('(display-mode: standalone)').matches || navigator.standalone) $('install').hidden = true;

async function start() {
  const mod = await createEngine();
  const core = new mod.WebSession();
  const nameFor = ext => `${state.name.replace(/[\\/:*?"<>|\x00-\x1f]/g, '_').slice(0, 90) || 'Graphite'}.${ext}`;
  const inputPath = '/graphite-input.gsp', outputPath = '/graphite-output.gsp';
  let db, recoveryError;
  try { db = await openRecovery(); } catch { recoveryError = true; }
  let state, tool = 'brush', gesture, animation, recoveryTimer, generation = 0;
  let busy = false;
  const rgb = () => Number.parseInt($('color').value.slice(1), 16);
  const isLocked = i => i >= 0 && (state.layers[i].locked || isLocked(state.layers[i].parent));

  function serialize() {
    const error = core.saveGsp();
    if (error) throw new Error(error);
    try { return mod.FS.readFile(outputPath); }
    finally { mod.FS.unlink(outputPath); }
  }
  function loadGsp(bytes) {
    mod.FS.writeFile(inputPath, bytes);
    try { return core.openGsp(); }
    finally { mod.FS.unlink(inputPath); }
  }
  function scheduleRecovery() {
    if (!db) return;
    clearTimeout(recoveryTimer);
    const revision = ++generation;
    $('recovery').textContent = 'Saving local draft…';
    recoveryTimer = setTimeout(async () => {
      try {
        if (gesture) { scheduleRecovery(); return; }
        await writeDraft(db, serialize());
        if (revision === generation) $('recovery').textContent = 'Saved on this device';
      } catch { if (revision === generation) $('recovery').textContent = 'Draft not saved. Download a GSP.'; }
    }, 180);
  }
  function draw(view) {
    renderer.draw(core, state, view);
    paintOverlay(view);
  }
  function paintOverlay(view) {
    if (overlay.width !== canvas.width) overlay.width = canvas.width;
    if (overlay.height !== canvas.height) overlay.height = canvas.height;
    const [bx, by] = state.bounds;
    const scale = canvas.getBoundingClientRect().width / canvas.width || 1;
    hud.clearRect(0, 0, overlay.width, overlay.height);
    hud.save();
    hud.translate(-bx, -by);
    if (gesture?.shape && gesture.to) {
      const [x, y] = gesture.from, [u, v] = gesture.to;
      hud.lineWidth = 2 / scale;
      hud.strokeStyle = '#cec6ff';
      hud.fillStyle = `${$('color').value}55`;
      hud.beginPath();
      if (tool === 'rectangle') hud.rect(Math.min(x, u), Math.min(y, v), Math.abs(x - u), Math.abs(y - v));
      else hud.ellipse((x + u) / 2, (y + v) / 2, Math.abs(u - x) / 2, Math.abs(v - y) / 2, 0, 0, 2 * Math.PI);
      hud.fill();
      hud.stroke();
    }
    if (tool === 'nodes') {
      const radius = 4 / scale;
      const shapes = view?.shapes || state.layers[state.selected]?.shapes || [];
      hud.strokeStyle = '#191b1f';
      hud.fillStyle = '#a4d4ff';
      hud.lineWidth = 1.25 / scale;
      for (const { contours } of shapes) for (const { nodes } of contours) for (const [[x, y]] of nodes) {
        hud.fillRect(x - radius, y - radius, radius * 2, radius * 2);
        hud.strokeRect(x - radius, y - radius, radius * 2, radius * 2);
      }
    }
    hud.restore();
  }
  function refresh(save = false) {
    state = core.state();
    const [, , w, h] = state.bounds;
    canvas.parentElement.style.setProperty('--canvas-width', `${w}px`);
    $('dimensions').textContent = `${w} × ${h}`;
    $('undo').disabled = !state.undo;
    $('redo').disabled = !state.redo;
    const rows = state.layers.map((layer, i) => {
      const row = document.createElement('div');
      row.className = 'layer';
      row.style.setProperty('--depth', layer.depth);
      const eye = document.createElement('button');
      eye.textContent = layer.visible ? '◉' : '○';
      eye.setAttribute('aria-label', `${layer.visible ? 'Hide' : 'Show'} ${layer.name}`);
      eye.onclick = () => action(() => core.visible(i, !layer.visible), 'Layer visibility updated');
      const select = document.createElement('button');
      select.className = 'choose';
      select.textContent = layer.name;
      select.title = layer.name;
      select.setAttribute('aria-pressed', String(i === state.selected));
      select.onclick = () => {
        if (gesture || busy) return;
        if (core.select(i)) refresh(true);
        $('layers').children[state.layers.length - i - 1].lastChild.focus();
      };
      row.append(eye, select);
      return row;
    });
    $('layers').replaceChildren(...rows.reverse());
    draw();
    if (save) scheduleRecovery();
  }
  function action(fn, success, failure = 'Action unavailable on this layer.') {
    if (busy || gesture) return;
    try {
      if (fn()) { refresh(true); message(success); }
      else message(failure);
    } catch (error) { message(error.message); }
  }
  function toggleTool(next) {
    if (gesture || busy) return;
    tool = next;
    for (const b of document.querySelectorAll('[data-tool]')) b.setAttribute('aria-pressed', String(b.dataset.tool === next));
    paintOverlay();
  }
  function documentPoint(e) {
    const box = canvas.getBoundingClientRect();
    const [x, y, w, h] = state.bounds;
    return [x + (e.clientX - box.left) * w / box.width, y + (e.clientY - box.top) * h / box.height];
  }
  const pressure = e => e.pointerType === 'pen' ? e.pressure : 1;
  function nearest(point) {
    let best, distance = 20 * canvas.width / canvas.getBoundingClientRect().width;
    state.layers[state.selected]?.shapes?.forEach((s, si) => s.contours.forEach((c, ci) =>
      c.nodes.forEach((n, ni) => {
        const d = Math.hypot(n[0][0] - point[0], n[0][1] - point[1]);
        if (d < distance) { distance = d; best = [si, ci, ni]; }
      })));
    return best;
  }
  const offset = (to, from) => [to[0] - from[0], to[1] - from[1]];
  canvas.addEventListener('pointerdown', e => {
    if (gesture || busy || e.button !== 0) return;
    const point = documentPoint(e), selected = state.layers[state.selected];
    if (tool === 'brush' || tool === 'eraser') {
      if (!core.begin(...point, pressure(e), rgb(), +$('size').value, tool === 'eraser')) {
        message('Select an unlocked, visible paint layer.'); return;
      }
      gesture = { paint: true };
      draw();
    } else if (tool === 'nodes') {
      const node = nearest(point);
      if (!node || isLocked(state.selected) || !selected.visible) { message('Select an unlocked vector layer and drag a node.'); return; }
      gesture = { node };
    } else gesture = { shape: true };
    Object.assign(gesture, { pointer: e.pointerId, from: point });
    canvas.setPointerCapture(e.pointerId);
  });
  canvas.addEventListener('pointermove', e => {
    if (gesture?.pointer !== e.pointerId) return;
    const point = documentPoint(e);
    gesture.to = point;
    if (gesture.paint) {
      const events = e.getCoalescedEvents?.();
      for (const sample of events?.length ? events : [e]) core.stroke(...documentPoint(sample), pressure(sample));
    }
    if (!animation) animation = requestAnimationFrame(() => {
      animation = 0;
      if (!gesture) return;
      if (gesture.node) {
        const shapes = structuredClone(state.layers[state.selected].shapes);
        const [s, c, n] = gesture.node, [dx, dy] = offset(gesture.to, gesture.from);
        shapes[s].contours[c].nodes[n] = shapes[s].contours[c].nodes[n].map(([x, y]) => [x + dx, y + dy]);
        draw({ index: state.selected, shapes });
      } else if (gesture.shape) paintOverlay();
      else draw();
    });
  });
  function finish(e, canceled) {
    if (gesture?.pointer !== e.pointerId) return;
    const g = gesture;
    gesture = null;
    cancelAnimationFrame(animation);
    animation = 0;
    const point = canceled ? g.from : documentPoint(e);
    let changed = false;
    if (g.paint) { core.end(canceled); changed = !canceled; }
    if (!canceled && g.node) {
      const movement = offset(point, g.from);
      if (Math.hypot(...movement) > 0.1) changed = core.moveNode(...g.node, ...movement);
    }
    if (!canceled && g.shape) changed = core.addShape(tool === 'rectangle' ? 0 : 1, ...g.from, ...point, rgb());
    refresh(changed);
    if (changed) message('Edited project');
  }
  canvas.addEventListener('pointerup', e => finish(e, false));
  canvas.addEventListener('pointercancel', e => finish(e, true));
  canvas.addEventListener('lostpointercapture', e => finish(e, true));

  for (const b of document.querySelectorAll('[data-tool]')) b.onclick = () => toggleTool(b.dataset.tool);
  $('undo').onclick = () => action(() => core.history(false), 'Undone');
  $('redo').onclick = () => action(() => core.history(true), 'Redone');
  $('raster').onclick = () => action(() => core.add(false), 'Paint layer added', 'Layer or memory limit reached.');
  $('vector').onclick = () => action(() => core.add(true), 'Vector layer added', 'Layer or memory limit reached.');
  $('new').onclick = () => {
    if (busy || gesture) return;
    $('new-project').returnValue = '';
    $('new-project').showModal();
  };
  $('new-project').addEventListener('close', () => {
    if ($('new-project').returnValue !== 'create') return;
    const { width, height } = $('new-project').querySelector('form').elements;
    action(() => core.reset(+width.value, +height.value), 'Created new project', 'Invalid dimensions.');
  });
  $('open').onclick = () => { if (!busy && !gesture) $('file').click(); };
  $('file').onchange = async () => {
    const [file] = $('file').files;
    $('file').value = '';
    if (!file || busy || gesture) return;
    busy = true;
    try {
      const isSvg = /\.svg$/i.test(file.name);
      if (!isSvg && !/\.gsp$/i.test(file.name)) throw new Error('Choose a GSP or SVG file.');
      if (file.size > (isSvg ? 512 * 1024 : 64 * 1024 * 1024)) throw new Error('File exceeds the web editor limit.');
      const error = isSvg ? core.openSvg(file.name.replace(/\.svg$/i, ''), await file.text())
        : loadGsp(new Uint8Array(await file.arrayBuffer()));
      if (error) throw new Error(error);
      busy = false;
      refresh(true);
      toggleTool(state.layers[state.selected]?.raster ? "brush" : "nodes");
      message(`Opened ${file.name}`);
    } catch (error) { message(`Cannot open: ${error.message}`); }
    finally { busy = false; }
  };
  $('save').onclick = () => {
    if (busy || gesture) return;
    try { download(new Blob([serialize()], { type: 'application/octet-stream' }), nameFor('gsp')); }
    catch (error) { message(`Save failed: ${error.message}`); }
  };
  $('png').onclick = () => {
    if (busy || gesture) return;
    const name = nameFor('png');
    canvas.toBlob(blob => blob ? download(blob, name) : message('PNG export failed.'), 'image/png');
  };
  $('svg').onclick = () => {
    if (busy || gesture) return;
    const svg = core.svg();
    if (svg) download(new Blob([svg], { type: 'image/svg+xml' }), nameFor('svg'));
    else message('Select a non-empty, unmasked vector layer with normal blend and full opacity.');
  };
  window.addEventListener('keydown', e => {
    if (/^(INPUT|TEXTAREA)$/.test(e.target?.tagName) || document.querySelector('dialog[open]')) return;
    if ((e.metaKey || e.ctrlKey) && ['z', 'y'].includes(e.key.toLowerCase())) {
      e.preventDefault();
      if (e.key.toLowerCase() === 'y' || e.shiftKey) $('redo').click(); else $('undo').click();
    } else if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === 's') {
      e.preventDefault(); $('save').click();
    }
  });
  new ResizeObserver(() => { if (state && !gesture) paintOverlay(); }).observe(canvas);
  let recovered = false;
  if (db) {
    try {
      const draft = await readDraft(db);
      if (draft) {
        const error = loadGsp(draft);
        if (error) throw new Error(error);
        recovered = true;
      }
    } catch { recoveryError = true; }
  }
  refresh();
  document.querySelector('main').inert = false;
  if (recovered) {
    if (!state.layers[state.selected]?.raster) toggleTool('nodes');
    $('recovery').textContent = 'Saved on this device';
  } else if (recoveryError) $('recovery').textContent = 'Local recovery unavailable. Download a GSP.';
  message(recovered ? 'Recovered local project' : 'Ready');
}
if ('serviceWorker' in navigator) navigator.serviceWorker.register('./sw.js')
  .catch(() => { document.documentElement.dataset.offline = 'unavailable'; });
start().catch(error => message(`Graphite could not start: ${error.message}`));
