// Deterministic input regression for the shared first-party browser host.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import vm from "node:vm";

class EventTargetMock {
  listeners = new Map();
  addEventListener(type, fn) {
    if (!this.listeners.has(type)) this.listeners.set(type, new Set());
    this.listeners.get(type).add(fn);
  }
  removeEventListener(type, fn) { this.listeners.get(type)?.delete(fn); }
  emit(type, fields = {}) {
    const event = {
      code: "", target: this, cancelable: true, ctrlKey: false, altKey: false,
      metaKey: false, defaultPrevented: false,
      preventDefault() { this.defaultPrevented = true; },
      ...fields,
    };
    for (const fn of this.listeners.get(type) ?? []) fn(event);
    return event;
  }
}
const root = new EventTargetMock();
root.document = new EventTargetMock();
root.document.hidden = false;
const canvas = new EventTargetMock();
const events = [], mouse = [];
let cameraInputs = 0;
let module = {
  _BE_Key(code, down) { events.push([code, down]); },
  _BE_Look(x, y) { mouse.push([x, y]); },
};
vm.runInNewContext(readFileSync(new URL("./browser_input.js", import.meta.url), "utf8"),
  {window: root});
const input = root.installBlackEngineInput(canvas, () => module, () => ++cameraInputs);
const down = (code, fields = {}) => root.emit("keydown", {code, ...fields});
const up = (code, fields = {}) => root.emit("keyup", {code, ...fields});

assert.equal(down("KeyW").defaultPrevented, true);
assert.equal(down("KeyQ").defaultPrevented, true);
assert.equal(down("KeyQ", {repeat: true}).defaultPrevented, true);
assert.deepEqual(events, [[87, 1], [81, 1]]);
assert.equal(cameraInputs, 2);
root.emit("blur");
assert.deepEqual(events.splice(0), [[87,1],[81,1],[87,0],[81,0]]);
assert.equal(down("ControlLeft", {ctrlKey: true}).defaultPrevented, false);
assert.equal(down("KeyW", {ctrlKey: true}).defaultPrevented, false);
assert.equal(down("KeyQ", {metaKey: true}).defaultPrevented, false);
assert.deepEqual(events, []);
assert.equal(cameraInputs, 2); // browser shortcuts are not camera input

// A modifier pressed after a game key releases activity rather than
// stealing browser shortcuts; modified keyup still releases if tracked.
down("KeyA");
assert.equal(up("KeyA", {ctrlKey: true}).defaultPrevented, false);
assert.deepEqual(events.splice(0), [[65,1],[65,0]]);
down("Space");
down("AltLeft", {altKey: true});
assert.deepEqual(events.splice(0), [[32,1],[32,0]]);
down("KeyD");
root.document.hidden = true;
root.document.emit("visibilitychange");
assert.deepEqual(events.splice(0), [[68,1],[68,0]]);
assert.equal(down("KeyW").defaultPrevented, false);
root.document.hidden = false;
down("KeyS");
root.emit("pagehide");
assert.deepEqual(events.splice(0), [[83,1],[83,0]]);
assert.equal(down("KeyQ", {target: {isContentEditable:true}}).defaultPrevented, false);
assert.equal(down("Escape").defaultPrevented, false);
assert.deepEqual(events, []);
canvas.emit("mousemove", {movementX:3,movementY:-4});
assert.deepEqual(mouse, [[3,-4]]);
assert.equal(cameraInputs, 7);
canvas.emit("mousemove", {movementX:0,movementY:0});
assert.equal(cameraInputs, 7);

// Focus loss must release against the original module even if the host
// is already replacing it, and disposing removes all input listeners.
down("KeyQ");
module = null;
root.emit("blur");
assert.deepEqual(events.splice(0), [[81,1],[81,0]]);
input.dispose();
down("KeyW");
assert.deepEqual(events, []);
console.log("PASS: Q+W movement, browser shortcuts, focus/visibility/page release, repeat and pointer controls");
