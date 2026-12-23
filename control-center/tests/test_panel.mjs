// Host unit test for scripts/capture.js and scripts/panel.js
// Simulates PS5 Control Center (NPXS40003) with nexHEN + native FunctionControl.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import vm from "node:vm";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const captureSrc = fs.readFileSync(path.join(here, "../scripts/capture.js"), "utf8");
const panelSrc = fs.readFileSync(path.join(here, "../scripts/panel.js"), "utf8");
assert.equal(Buffer.byteLength(captureSrc, "utf8"), captureSrc.length, "capture.js must be pure ASCII");
assert.equal(Buffer.byteLength(panelSrc, "utf8"), panelSrc.length, "panel.js must be pure ASCII");

function makeFakeReact() {
  let activeHookStates = [];
  let hookIndex = 0;
  function createElement(type, props, ...children) {
    return { type, props: { ...(props || {}), children } };
  }
  function useState(init) {
    const states = activeHookStates;
    const idx = hookIndex++;
    if (states.length <= idx) states.push(typeof init === "function" ? init() : init);
    const set = (v) => { states[idx] = typeof v === "function" ? v(states[idx]) : v; };
    return [states[idx], set];
  }
  function useEffect() {}
  const useRef = (current) => useState({ current })[0];
  function Component(props) { this.props = props; }
  // Expands components (state kept per component type) into host elements.
  function renderTree(el, stateStore) {
    if (Array.isArray(el)) return el.map((e) => renderTree(e, stateStore));
    if (!el || typeof el !== "object") return el;
    if (el.type.prototype?.render) return renderTree(new el.type(el.props).render(), stateStore);
    if (typeof el.type === "function") {
      const prev = [activeHookStates, hookIndex];
      if (!stateStore.has(el.type)) stateStore.set(el.type, []);
      activeHookStates = stateStore.get(el.type);
      hookIndex = 0;
      const out = el.type(el.props || {});
      [activeHookStates, hookIndex] = prev;
      return renderTree(out, stateStore);
    }
    return { ...el, props: { ...el.props, children: renderTree(el.props.children, stateStore) } };
  }
  return { React: { createElement, useState, useEffect, useRef, Component }, renderTree };
}

const { React, renderTree } = makeFakeReact();
const jsxRuntime = {
  jsx: (type, props) => React.createElement(type, props),
  jsxs: (type, props) => React.createElement(type, props)
};
function FakeFunctionControl(props) { return { type: "FunctionControl", props }; }

let now = null;
class FakeDate extends Date { static now() { return now ?? Date.now(); } }
const sandbox = {
  console: { log: () => {} },
  Date: FakeDate, Math, Object, Array, String, Number, setTimeout: () => 0, clearTimeout() {}, setInterval: () => 0, clearInterval() {},
  HermesInternal: {},
  base_dll: {
    c: {
      1: { exports: React },
      2: { exports: jsxRuntime }
    }
  },
  WeakMap
};
sandbox.globalThis = sandbox;
vm.createContext(sandbox);

// 1. Capture webpack require containing Sony's FunctionControl export.
vm.runInContext(captureSrc, sandbox);
const fakeReq = Object.assign(() => ({}), {
  c: { 1: { exports: { View: "View", Text: "Text", Image: "Image", TextInput: "TextInput", Button: "Button", PopupMenuPS: "PopupMenuPS", MenuListItemPS: { Selectable: "Selectable" }, findNodeHandle: () => 1, FocusLayerPS: "FocusLayerPS", StyleSheet: {}, FontSizePS: { SizeXSmall: 24, SizeNormal: 30 } } }, 42: { l: true, exports: { FunctionControl: FakeFunctionControl } } },
  m: { 42: () => {} }
});
vm.runInContext(`(function(req){ var m = { exports: {} }; (function(a,b,c){}).call(m.exports, m, m.exports, req); })`, sandbox)(fakeReq);
assert.equal(sandbox.__dcordRequire, fakeReq);

// 2. Early run without React must not permanently disable install.
const earlySandbox = { console: { log: () => {} }, Object, Array, String, Date, Math };
earlySandbox.globalThis = earlySandbox;
vm.createContext(earlySandbox);
vm.runInContext(panelSrc, earlySandbox);
assert.equal(earlySandbox.__dcordPanelInstalled, undefined);

// 3. Install panel.js in simulated Control Center.
vm.runInContext(panelSrc, sandbox);
assert.ok(sandbox.__dcordPanelInstalled);
assert.equal(sandbox.__dcordPanel.getFunctionControl(), FakeFunctionControl);

function StockControlButton(props) { return jsxRuntime.jsx("StockControlButton", props); }
function FunctionControlBar(props) { return jsxRuntime.jsx("Bar", props); }
function NexHenControl() {
  return jsxRuntime.jsx(StockControlButton, {
    label: "nexHEN",
    icon: { uri: "/system_ex/vsh_asset/nexHENic.png" },
    visible: true,
    getMenu: () => jsxRuntime.jsx(FakeFunctionControl, { title: "nexHEN", listItems: [] })
  });
}
function SoundControl() {
  return jsxRuntime.jsx(StockControlButton, {
    label: "Sound",
    icon: { uri: "sound" },
    visible: true,
    getMenu: () => jsxRuntime.jsx(FakeFunctionControl, { title: "Sound", listItems: [] })
  });
}

NexHenControl();

// Simulate Redux Provider + store.getState() where stock Components are React.memo objects (not functions!)
const fakeReduxState = {
  controlBar: {
    controls: [{ id: "sound", Component: { $$typeof: "react.memo", type: SoundControl } }],
    selectedFunctionControlId: "dcord"
  }
};
const fakeStore = {
  getState: () => fakeReduxState,
  dispatch: () => {},
  subscribe: () => () => {}
};
function Provider(props) { return jsxRuntime.jsx("Provider", props); }
jsxRuntime.jsx(Provider, { store: fakeStore });
const mappedControls = fakeStore.getState().controlBar.controls;
assert.deepEqual(mappedControls.map((c) => c.id), ["dcord", "sound"], "store.getState() must inject dcord even when stock Components are React.memo objects");
const foundSelected = mappedControls.find((c) => c.id === fakeStore.getState().controlBar.selectedFunctionControlId);
assert.equal(foundSelected?.id, "dcord", "mapper controls.find() must find dcord");

const barEl = jsxRuntime.jsx(FunctionControlBar, {
  unfilteredFunctionControls: [
    { id: "nexhen", Component: NexHenControl },
    { id: "sound", Component: SoundControl }
  ],
  functionControls: [
    { id: "nexhen", Component: NexHenControl },
    { id: "sound", Component: SoundControl }
  ],
  selectedFunctionControl: undefined,
  selectFunctionControl: () => {},
  deselectFunctionControl: () => {}
});
assert.deepEqual(barEl.props.unfilteredFunctionControls.map((c) => c.id), ["nexhen", "dcord", "sound"]);
assert.deepEqual(barEl.props.functionControls.map((c) => c.id), ["nexhen", "dcord", "sound"]);

// Simulate user pressing Cross on Dcord -> selectFunctionControl("dcord") -> next render gets selectedFunctionControl.
barEl.props.selectFunctionControl("dcord");
const barSelected = jsxRuntime.jsx(FunctionControlBar, {
  unfilteredFunctionControls: [{ id: "nexhen", Component: NexHenControl }],
  functionControls: [{ id: "nexhen", Component: NexHenControl }],
  selectedFunctionControl: undefined
});
assert.equal(barSelected.props.selectedFunctionControl, undefined, "patched store owns the selection; a stale flag must not reopen the popup");

const barNoNex = jsxRuntime.jsx(FunctionControlBar, {
  unfilteredFunctionControls: [{ id: "sound", Component: SoundControl }]
});
assert.deepEqual(barNoNex.props.unfilteredFunctionControls.map((c) => c.id), ["dcord", "sound"]);

// 4. Customize saves the visible list to the registry: Dcord must not be in it.
const customizing = jsxRuntime.jsx(FunctionControlBar, {
  isCustomFCScreen: true,
  unfilteredFunctionControls: [{ id: "dcord", Component: NexHenControl }, { id: "sound", Component: SoundControl }],
  functionControls: [{ id: "sound", Component: SoundControl }]
});
assert.deepEqual(customizing.props.unfilteredFunctionControls.map((c) => c.id), ["sound"]);
assert.deepEqual(customizing.props.functionControls.map((c) => c.id), ["sound"]);
const customState = { controlBar: { controls: [{ id: "sound", Component: SoundControl }], isCustomFCScreen: true } };
const customStore = { getState: () => customState, dispatch() {}, subscribe() {} };
sandbox.__dcordPanel.wrapStore(customStore);
assert.deepEqual(customStore.getState().controlBar.controls.map((c) => c.id), ["sound"]);

const customPanel = jsxRuntime.jsx("CustomPanel", { functionControls: [{ id: "sound", label: "Sound" }] });
assert.deepEqual(customPanel.props.functionControls.map((c) => c.id), ["sound"], "Customize panel items have no Component; never inject there");

// 5. Drive the real menu: every view renders, and each control does its job.
const { state, nav, ui } = sandbox.__dcordPanel;
const stateStore = new Map();
const btnEl = barEl.props.unfilteredFunctionControls[1].Component();
assert.equal(btnEl.props.label, "Dcord");
assert.ok(btnEl.props.icon.uri.endsWith("/dock.png"));

const icon = () => path.basename(barEl.props.unfilteredFunctionControls[1].Component().props.icon.uri);
const assets = new Set(fs.readdirSync(path.join(here, "../assets")));
function screen() {
  const found = { text: [], tap: {}, back: null, picker: null };
  (function walk(el) {
    if (Array.isArray(el)) return el.forEach(walk);
    if (typeof el === "string") return void found.text.push(el);
    if (!el || typeof el !== "object") return;
    if (el.type === "Text") assert.ok([24, 30].includes(el.props.style.fontSize), `unsupported fontSize ${el.props.style.fontSize}`);
    if (el.type === "Image") assert.ok(assets.has(path.basename(el.props.source.uri)), `missing asset ${el.props.source.uri}`);
    if (el.type === "PopupMenuPS") return void (found.picker = el.props);
    if (el.props.ref) el.props.ref({ focus() {} });
    if (el.props.focusable) found.tap[el.props.testID.replace("dcord-", "")] = el.props;
    if (el.props.onBackKeyDown) found.back = el.props.onBackKeyDown;
    walk(el.props.children);
  })(renderTree(btnEl.props.getMenu(), stateStore));
  assert.equal(ui.broken, false);
  assert.ok(Object.keys(found.tap).length, `nothing focusable in ${nav.view}`);
  const { menuWidth, menuHeight } = barEl.props.unfilteredFunctionControls[1].Component().props;
  assert.ok(menuWidth >= 652 && menuWidth <= 1536 && menuHeight >= 216 && menuHeight <= 810, `${nav.view} exceeds Sony popup limits`);
  return found;
}
const press = (id) => { const s = screen(); assert.ok(s.tap[id], `${id} not in ${nav.view}`); s.tap[id].onFocus(); s.tap[id].onPress(); };
// Worst-case order: Sony asks to close before it reports the choice.
const choose = (i) => {
  const { onRequestClose, onItemSelect, onClose } = screen().picker;
  onRequestClose({}); assert.equal(screen().picker.open, false, "list stays mounted while closing");
  onItemSelect({ nativeEvent: { position: i } }); onClose({});
};
const pick = (id, i) => {
  press(id);
  const items = screen().picker.contextItems;
  assert.deepEqual(items.map((x) => x.props.checked), items.map((x, n) => n === state[id]), "current choice is checked");
  choose(i);
  assert.equal(screen().picker, null, "list closes after a choice");
};
const back = (e) => screen().back(e);

assert.ok(screen().text.includes("Connected") && screen().text.includes("3"));
press("mic"); assert.ok(screen().text.includes("Unmute"));
press("ears"); press("mic"); assert.equal(state.deaf || state.muted, false, "unmuting while deafened clears both");

press("voice");
assert.equal(screen().tap.nova.onRightKeyDown({}), false, "slider must consume left/right");
assert.equal(state.people[0].volume, 105);
for (let i = 0; i < 50; i++) screen().tap.nova.onLeftKeyDown({});
assert.equal(state.people[0].volume, 0, "volume clamps at 0");
press("rin"); assert.equal(state.people[1].muted, true); assert.equal(state.people[1].volume, 100);
screen().tap.gain.onRightKeyDown({}); assert.equal(state.gain, 100);

press("chat"); assert.equal(state.unread.general, 0);
press("reply0"); assert.equal(state.messages.general.at(-1)[2], "Ready!");
press("clips"); assert.ok(screen().text.includes("Send it here!"));
assert.equal(back({ keyEventType: "Repeat" }), false); assert.equal(nav.view, "chat", "held Circle must not skip views");
assert.equal(back({}), false); assert.equal(nav.view, "voice");
assert.equal(back({}), false); assert.equal(nav.view, "home");
assert.equal(back({}), true, "Circle on home falls through so Sony closes the popup");

press("live"); pick("quality", 1); assert.equal(state.quality, 1); press("broadcast");
assert.equal(state.live, true); assert.equal(nav.view, "home");
press("live"); assert.equal(state.live, false, "Stop Stream stops at once"); assert.equal(nav.view, "home");
press("live"); press("broadcast");

// Dock icon follows the call.
for (const [muted, deaf, isLive, want] of [[0, 0, 0, "dock"], [1, 0, 0, "dock-muted"], [1, 1, 0, "dock-deaf"], [0, 0, 1, "dock"], [1, 0, 1, "dock-muted"], [0, 1, 1, "dock-deaf"]]) {
  Object.assign(state, { muted: !!muted, deaf: !!deaf, live: !!isLive });
  for (const [i, name] of ["online", "idle", "dnd", "offline"].entries()) {
    state.status = i;
    const want = `status-${isLive ? "streaming" : name}.png`;
    assert.ok(JSON.stringify(barEl.props.unfilteredFunctionControls[1].Component().props.getIcon({})).includes(want), want);
    assert.ok(assets.has(want));
  }
  state.status = 0;
  assert.equal(icon(), want + ".png"); assert.ok(assets.has(icon()));
}
Object.assign(state, { muted: false, deaf: false, live: true });

// Rooms: own room opens the call, another one asks first, joining leads back home.
press("rooms"); assert.ok(screen().text.includes("Live rooms \u00b7 3")); assert.ok(screen().text.includes("In call"));
press("room-squad"); assert.equal(nav.view, "voice"); back({});
press("room-ember"); assert.equal(nav.view, "switch"); assert.equal(state.room, "squad");
press("cancel"); assert.equal(nav.view, "rooms");
press("room-lantern"); press("switch");
assert.equal(state.room, "lantern"); assert.equal(state.live, false); assert.ok(screen().text.includes("Nobody else is here yet"));
back({}); assert.equal(nav.view, "home"); press("rooms"); assert.ok(screen().text.includes("Live rooms \u00b7 4")); back({});

// Settings: every overlay setting is there and changes.
press("settings"); state.live = false; pick("quality", 2); assert.equal(state.quality, 2);
press("quality"); assert.equal(back({}), false); assert.equal(screen().picker.open, false, "Circle closes the list first"); assert.equal(nav.view, "settings");
press("status"); assert.equal(nav.picker, "quality", "no second list while one is closing");
back({}); assert.equal(screen().picker, null, "a list Sony never finished closing is dropped"); assert.equal(nav.view, "settings");
press("quality"); screen().picker.onItemSelect({ nativeEvent: { position: 1 } }); assert.equal(screen().picker.open, false, "a choice alone closes the list"); assert.equal(state.quality, 1);
screen().picker.onClose({}); assert.equal(screen().picker, null);
state.live = true; press("quality"); assert.equal(screen().picker, null, "quality is locked while live"); state.live = false;
const seen = [];
for (const page of ["set-voice", "set-overlay", "set-alerts"]) {
  press(page);
  for (const id of Object.keys(screen().tap).filter((k) => k !== "back")) {
    seen.push(id);
    const before = state[id], tap = screen().tap[id];
    if (tap.onLeftKeyDown) tap.onLeftKeyDown({});
    else { tap.onPress(); if (screen().picker) choose((before + 1) % screen().picker.contextItems.length); }
    if (id !== "combo") assert.notEqual(state[id], before, `${id} did not change`);
  }
  back({});
}
assert.equal(seen.length, 16);
back({}); assert.equal(nav.view, "home");

state.server = 2; press("chat"); press("alerts"); assert.equal(state.server, 0); press("alerts"); assert.equal(state.server, 2, "bell restores the old choice"); back({});
press("voice"); press("leave"); press("exit");
assert.equal(icon(), "dock.png"); assert.equal(state.connected || state.live, false); assert.equal(nav.view, "home");
assert.deepEqual(Object.keys(screen().tap), ["rooms", "chat", "settings"]);
press("chat"); press("rooms"); press("room-squad"); assert.equal(state.connected, true); assert.equal(nav.view, "voice");
back({}); assert.equal(nav.view, "home");

// Offline while the core is down: its line must keep changing. answer: what the worker says to a pull.
let answer;
sandbox.console.log = (m) => { if (m === "[dcord] pull" && answer !== undefined) sandbox.__dcordFeed(answer); };
const pullAt = (sec, line) => { now = 1e6 + sec * 1000; answer = line; sandbox.__dcordPanel.pull(); return shown(); };
const shown = () => JSON.stringify(barEl.props.unfilteredFunctionControls[1].Component().props.getIcon({})).match(/status-(\w+)/)[1];
state.live = false;
assert.equal(pullAt(0), "online"); assert.equal(pullAt(2), "online", "no link: demo status");
assert.equal(pullAt(4, "3|-1|o|"), "online", "one line proves nothing");
assert.equal(pullAt(6, "3|-1|o|"), "offline", "a dead core's line does not change"); assert.ok(screen().text.includes("Offline"));
assert.equal(pullAt(8, "3|-2|od|"), "dnd", "your own Discord status");
assert.equal(pullAt(10, "3|-3|oi|"), "idle"); assert.equal(pullAt(12, "3|-4|on|"), "offline", "invisible"); assert.equal(pullAt(14, "3|-5|oo|"), "online");
assert.equal(pullAt(16, "3|-6|o|"), "online", "a core without the status letter");
assert.equal(pullAt(18, ""), "online", "one missed read"); assert.equal(pullAt(20, "3|-6|o|"), "online");
assert.equal(pullAt(24, "3|-6|o|"), "online"); assert.equal(pullAt(27, "3|-6|o|"), "offline", "beat stopped");
assert.equal(pullAt(29, "3|-7|o|"), "online"); assert.equal(pullAt(31, "3|x|o|0||"), "offline", "clean quit shows at once");
assert.equal(pullAt(33, "3|-8|o|"), "online");
assert.equal(pullAt(60, "3|-8|o|"), "online", "hidden for a while: same digit is no proof"); assert.equal(pullAt(62, "3|-9|o|"), "online");
for (const t of [64, 66, 68, 70]) assert.equal(pullAt(t), "online"); assert.equal(pullAt(73), "offline", "nothing answers any more");
assert.equal(pullAt(75, "3|-1|o|"), "online"); assert.equal(pullAt(100), "online", "resumed, no answer yet");
assert.equal(pullAt(102, "3|-2|o|"), "online", "first answer after a gap proves nothing"); assert.equal(pullAt(104, "3|-3|o|"), "online");
assert.equal(pullAt(106, "3|x|o|0||"), "offline"); assert.equal(pullAt(108, "3|c7"), "offline", "a cut line is no beat");

// A late event of an earlier list leaves the next one alone.
nav.view = "settings"; press("quality"); const old = screen().picker; back({}); back({}); press("status");
old.onClose({}); old.onItemSelect({ nativeEvent: { position: 0 } }); assert.equal(screen().picker?.open, true);
screen().picker.onItemSelect({ nativeEvent: { position: null } }); assert.equal(typeof state.status, "number"); screen().picker.onClose({});

console.log("PASS: capture, injection, Customize guard, rooms, settings, and every menu view");
