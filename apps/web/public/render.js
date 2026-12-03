function context() {
  return document.createElement('canvas').getContext('2d');
}
function reset(ctx, w, h) {
  if (ctx.canvas.width !== w) ctx.canvas.width = w;
  if (ctx.canvas.height !== h) ctx.canvas.height = h;
  ctx.setTransform(1, 0, 0, 1, 0, 0);
  ctx.clearRect(0, 0, w, h);
}
function rgba([r, g, b, a]) { return `rgba(${r},${g},${b},${a / 255})`; }
function drawVectors(ctx, shapes) {
  for (const s of shapes) {
    const path = new Path2D();
    for (const { nodes, closed } of s.contours) {
      path.moveTo(...nodes[0][0]);
      for (let i = 0; i < nodes.length - !closed; ++i) {
        const [, , out] = nodes[i];
        const [point, inward] = nodes[(i + 1) % nodes.length];
        path.bezierCurveTo(...out, ...inward, ...point);
      }
      if (closed) path.closePath();
    }
    if (s.fill[3]) {
      ctx.fillStyle = rgba(s.fill);
      ctx.fill(path, s.rule);
    }
    if (s.stroke[3] && s.width) {
      ctx.strokeStyle = rgba(s.stroke);
      ctx.lineWidth = s.width;
      ctx.lineCap = s.cap;
      ctx.lineJoin = s.join;
      ctx.miterLimit = s.miter;
      ctx.stroke(path);
    }
  }
}

const blends = ['source-over', 'multiply', 'screen', 'overlay', 'soft-light', 'difference'];
export class Renderer {
  #raw = context();
  #mask = context();
  #surfaces = [];
  constructor(canvas) { this.output = canvas.getContext('2d'); }

  draw(core, state, override) {
    const [x, y, w, h] = state.bounds, [sw, sh] = state.size;
    const children = new Map();
    state.layers.forEach((layer, i) => {
      if (!children.has(layer.parent)) children.set(layer.parent, []);
      children.get(layer.parent).push(i);
    });
    const raster = (i, mask) => {
      const view = core.pixels(i, mask);
      const ctx = mask ? this.#mask : this.#raw;
      if (ctx.canvas.width !== sw) ctx.canvas.width = sw;
      if (ctx.canvas.height !== sh) ctx.canvas.height = sh;
      const pixels = ctx.createImageData(sw, sh);
      if (mask) for (let j = 0; j < view.length; ++j) pixels.data[4 * j + 3] = view[j];
      else pixels.data.set(view);
      ctx.putImageData(pixels, 0, 0);
      return ctx.canvas;
    };
    const surface = depth => {
      const ctx = this.#surfaces[depth] ??= context();
      reset(ctx, w, h);
      return ctx;
    };
    const drawChildren = (parent, target, depth) => {
      for (const i of children.get(parent) || []) {
        const layer = state.layers[i];
        if (!layer.visible || !layer.opacity) continue;
        const tile = surface(depth);
        if (layer.group) drawChildren(i, tile, depth + 1);
        tile.save();
        tile.translate(-x, -y);
        if (layer.raster) tile.transform(...layer.matrix);
        if (layer.raster) tile.drawImage(raster(i, false), 0, 0);
        else if (layer.shapes) drawVectors(tile, override?.index === i ? override.shapes : layer.shapes);
        if (layer.mask) {
          tile.globalCompositeOperation = 'destination-in';
          tile.drawImage(raster(i, true), 0, 0);
        }
        tile.restore();
        target.globalAlpha = layer.opacity;
        target.globalCompositeOperation = blends[layer.blend];
        target.drawImage(tile.canvas, 0, 0);
      }
      target.globalAlpha = 1;
      target.globalCompositeOperation = 'source-over';
    };
    reset(this.output, w, h);
    drawChildren(-1, this.output, 0);
  }
}
