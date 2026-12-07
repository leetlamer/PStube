// The QuickJS process has no browser event loop. Advance React's scheduled cleanup
// from the browsing thread, with a bounded work budget before returning to input.
const tasks = new Map();
let nextTask = 1;
globalThis.setTimeout = (callback, delay = 0) => {
  const id = nextTask++;
  tasks.set(id, {callback, due: Date.now() + Math.max(0, delay)});
  return id;
};
globalThis.clearTimeout = id => tasks.delete(id);
globalThis.setImmediate = callback => globalThis.setTimeout(callback, 0);
export function pump() {
  const now = Date.now();
  let budget = 12;
  for (const [id, task] of tasks) {
    if (task.due > now) continue;
    tasks.delete(id);
    task.callback();
    if (--budget === 0) break;
  }
}
// Adapter between Embedded React's mutation renderer and PStube's existing video surface.
// The committed scene contains geometry, indexes and labels. Pixel buffers stay in C++.
let root;
function detach(parent, child) {
  const index = parent.children.indexOf(child);
  if (index >= 0) parent.children.splice(index, 1);
}
globalThis.NativeUI = {
  createNode: type => ({type, props: {}, children: []}),
  setProps(node, props) { node.props = props; },
  setRoot(node) { root = node; },
  appendChild(parent, child) { detach(parent, child); parent.children.push(child); },
  insertBefore(parent, child, before) {
    if (child === before) return;
    detach(parent, child);
    const pos = parent.children.indexOf(before);
    parent.children.splice(pos < 0 ? parent.children.length : pos, 0, child);
  },
  removeChild: detach,
  destroyNode(node) { node.children.length = 0; },
  now: Date.now,
  commit() {
    const scene = [];
    function visit(node) {
      const p = node.props;
      if (p.op) scene.push([p.op, p.x, p.y, p.w, p.h, p.value, p.index, p.color, p.detail, p.label]);
      for (const child of node.children) visit(child);
    }
    visit(root);
    globalThis.commitPStubeScene(scene);
  }
};
