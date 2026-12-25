// Black Engine browser controls, shared by all three first-party harnesses.
// Q descends (Ctrl is deliberately not a gameplay binding in a browser).
(function (root) {
  "use strict";
  const movement = new Set([32, 65, 68, 81, 83, 87]); // Space, A, D, Q, S, W

  function keyCode(event) {
    if (event.code === "Space") return 32;
    if (/^Key[A-Z]$/.test(event.code)) return event.code.charCodeAt(3);
    if (/^Digit[0-9]$/.test(event.code)) return event.code.charCodeAt(5);
    return 0;
  }
  function modified(event) {
    return event.ctrlKey || event.metaKey || event.altKey;
  }
  function editable(target) {
    return !!(target && (target.isContentEditable ||
      (typeof target.closest === "function" && target.closest("input, textarea, select, [contenteditable=true]"))));
  }

  root.installBlackEngineInput = function (canvas, getModule, onCameraInput) {
    // Track the module that received each down event so focus loss releases
    // exactly those keys, including if initialization is replaced later.
    const pressed = new Map();
    const doc = root.document;
    function release(code) {
      const module = pressed.get(code);
      if (!module) return;
      pressed.delete(code);
      module._BE_Key(code, 0);
    }
    function releaseAll() {
      for (const code of [...pressed.keys()]) release(code);
    }
    function onKeyDown(event) {
      // Preserve browser/OS shortcuts and never latch Ctrl as movement.
      if (modified(event) || editable(event.target) || doc.hidden) {
        releaseAll();
        return;
      }
      const code = keyCode(event);
      const module = getModule();
      if (!code || !module || typeof module._BE_Key !== "function") return;
      if (movement.has(code) && event.cancelable) event.preventDefault();
      if (pressed.get(code) === module) return; // suppress auto-repeat
      release(code);
      pressed.set(code, module);
      module._BE_Key(code, 1);
      if (movement.has(code) && onCameraInput) onCameraInput();
    }
    function onKeyUp(event) {
      const code = keyCode(event);
      // A modifier may have been pressed after the original keydown.
      // Always release a tracked key; do not cancel modified shortcuts.
      if (pressed.has(code) && movement.has(code) && !modified(event) &&
          event.cancelable && !editable(event.target)) event.preventDefault();
      release(code);
    }
    function onVisibilityChange() { if (doc.hidden) releaseAll(); }
    function onMouseMove(event) {
      const module = getModule();
      if (!doc.hidden && module && typeof module._BE_Look === "function") {
        module._BE_Look(event.movementX, event.movementY);
        if ((event.movementX || event.movementY) && onCameraInput) onCameraInput();
      }
    }

    root.addEventListener("keydown", onKeyDown);
    root.addEventListener("keyup", onKeyUp);
    root.addEventListener("blur", releaseAll);
    root.addEventListener("pagehide", releaseAll);
    doc.addEventListener("visibilitychange", onVisibilityChange);
    canvas.addEventListener("mousemove", onMouseMove);
    return { releaseAll, dispose() {
      releaseAll();
      root.removeEventListener("keydown", onKeyDown);
      root.removeEventListener("keyup", onKeyUp);
      root.removeEventListener("blur", releaseAll);
      root.removeEventListener("pagehide", releaseAll);
      doc.removeEventListener("visibilitychange", onVisibilityChange);
      canvas.removeEventListener("mousemove", onMouseMove);
    } };
  };
})(window);
