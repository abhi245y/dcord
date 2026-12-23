// SPDX-License-Identifier: GPL-3.0-or-later
// Dcord PS5 Control Center (NPXS40003) PoC panel.
// Renders the Dcord menu inside the dock button's own popup, using the
// react-native build that Control Center already ships. Falls back to Sony's
// FunctionControl list if the custom view cannot render. Demo data only.
// Pure ASCII so RNPS EvalScript (UTF-16 length) never truncates bytes.
(function (g) {
  if (g.__dcordPanelInstalled) return;

  var ASSETS = "/user/data/dcord-panel-poc/";
  var CONTROL_ID = "dcord";
  var hasOwn = Object.prototype.hasOwnProperty;

  function log(msg) {
    try {
      if (g.console && g.console.log) g.console.log("[dcord] " + msg);
      else if (typeof g.nativeLoggingHook === "function")
        g.nativeLoggingHook("[dcord] " + msg, 1);
    } catch (e) {}
  }

  function ownKeys(obj) {
    try { return Object.getOwnPropertyNames(obj); }
    catch (e) { return []; }
  }

  function has(obj, k) {
    try { return obj != null && hasOwn.call(obj, k); }
    catch (e) { return false; }
  }

  function shallowCopy(obj) {
    var out = {};
    for (var k in obj) {
      if (has(obj, k)) out[k] = obj[k];
    }
    return out;
  }

  function findExports(predicate) {
    var sources = [];
    if (g.base_dll && g.base_dll.c) sources.push(g.base_dll.c);
    if (g.__dcordRequire && g.__dcordRequire.c) sources.push(g.__dcordRequire.c);
    for (var s = 0; s < sources.length; s++) {
      var cache = sources[s];
      var ids = ownKeys(cache);
      for (var i = 0; i < ids.length; i++) {
        var entry = cache[ids[i]];
        var ex = entry && entry.exports;
        if (!ex || (typeof ex !== "object" && typeof ex !== "function")) continue;
        try {
          if (predicate(ex, ids[i])) return ex;
        } catch (e) {}
      }
    }
    return null;
  }

  var React = findExports(function (ex) {
    return typeof ex.createElement === "function" &&
           typeof ex.useState === "function" &&
           typeof ex.useEffect === "function";
  });

  if (!React) {
    log("ERROR: React not found in base_dll or require cache");
    return;
  }
  g.__dcordPanelInstalled = true;

  var h = React.createElement;
  var ControlButton = null;
  var FunctionControlComp = null;
  var waitingButtons = [];

  function findFunctionControl() {
    if (FunctionControlComp) return FunctionControlComp;
    var mod = findExports(function (ex) {
      return has(ex, "FunctionControl") &&
             (typeof ex.FunctionControl === "function" ||
              (ex.FunctionControl && typeof ex.FunctionControl === "object"));
    });
    if (mod && mod.FunctionControl) {
      FunctionControlComp = mod.FunctionControl;
      log("found FunctionControl in module cache");
    }
    return FunctionControlComp;
  }

  function notifyButtonReady() {
    var list = waitingButtons.slice();
    waitingButtons.length = 0;
    for (var i = 0; i < list.length; i++) {
      try { list[i](); } catch (e) {}
    }
  }

  // ---- Demo model (no network, mic or account) ----
  var W = 682, W_VOICE = 701, W_CHAT = 1177;
  var QUALITY = ["720p \u00b7 30 fps", "720p \u00b7 60 fps", "1080p \u00b7 30 fps", "1080p \u00b7 60 fps"];
  var REPLIES = { general: ["Ready!", "5 min", "Next game"], clips: ["On it!", "Nice!", "One sec"] };
  var CHANNELS = ["general", "clips"];

  function member(name) { return { id: name.toLowerCase(), name: name, volume: 100, muted: false }; }
  // Rooms, as in the in-game overlay: a room with people in it is live, the rest are "other".
  // ponytail: six demo rooms fit the popup; real lists (100+) need ListViewPS.
  var ROOMS = [
    { id: "squad", name: "Squad Lounge", server: "Night Shift", people: [member("Nova"), member("Rin"), member("Kai")] },
    { id: "ember", name: "Ember Run", server: "Cinder Circuit", people: [member("Zavi"), member("Pimra")] },
    { id: "midnight", name: "Midnight Crew", server: "Group call", people: [member("Vexa"), member("Orryn")] },
    { id: "lantern", name: "Lantern Loft", server: "Cinder Circuit", people: [] },
    { id: "pier", name: "North Pier", server: "Mosslight", people: [] },
    { id: "freeplay", name: "Free Play", server: "Nimbus Arcade", people: [] }
  ];
  function roomById(id) {
    for (var i = 0; i < ROOMS.length; i++) if (ROOMS[i].id === id) return ROOMS[i];
    return null;
  }
  function inRoom(r) { return state.connected && state.room === r.id; }
  function isLive(r) { return r.people.length > 0 || inRoom(r); }

  // The in-game overlay's settings, same names and choices (overlay/src/app/discord_app.inc).
  var CORNERS = ["Top left", "Top right", "Bottom left", "Bottom right"], HOLD = [];
  for (var t = 3; t <= 15; t++) HOLD.push((t / 10).toFixed(1) + " s");
  var SETTINGS = {
    gain: { title: "Mic volume", max: 200, help: "How loud others hear you." },
    volume: { title: "Call volume", max: 200, help: "How loud other people sound in calls, on every output." },
    headset: { title: "Headset volume", max: 100, help: "Volume of USB and Bluetooth headsets. For the TV or controller, use the PS5\u2019s own volume." },
    input: { title: "Input", names: ["Automatic", "Controller", "USB headset"], help: "The microphone your call uses." },
    output: { title: "Output", names: ["Automatic", "TV", "Controller", "USB headset"], help: "Where you hear the call." },
    callMode: { title: "Bluetooth calls", names: ["High quality", "Low latency"], help: "Low latency has less delay, with phone-quality sound." },
    open: { title: "Overlay button", names: ["Hold Options", "Custom buttons"], help: "How you open the overlay in a game." },
    combo: { title: "Record combo", help: "Records your own button combo. Not part of this demo." },
    hold: { title: "Button hold time", names: HOLD, help: "How long to hold before the overlay opens. Longer avoids opening it by accident." },
    card: { title: "Speaker card", names: ["Off", "When talking", "Always"], help: "A small card in your game showing who is talking." },
    cardPos: { title: "Card position", names: CORNERS, help: "Where the speaker card sits on screen." },
    badgePos: { title: "Badge position", names: CORNERS, help: "Where the live badge sits while you stream." },
    dm: { title: "DMs and mentions", help: "Alerts for direct messages and mentions." },
    server: { title: "Server messages", names: ["Off", "Follow server", "All messages"], help: "Messages in servers that do not mention you." },
    gaming: { title: "Alerts while gaming", help: "PS5 notifications when a game is in front." },
    quiet: { title: "Quiet hours", names: ["Off", "22:00 \u2013 07:00", "23:00 \u2013 08:00", "00:00 \u2013 08:00", "21:00 \u2013 06:00"], help: "No sounds or PS5 notifications during these hours." },
    status: { title: "Status", names: ["Online", "Idle", "Do Not Disturb", "Invisible"], help: "How other people see you on Discord." },
    quality: { title: "Stream quality", names: QUALITY, help: "Above 720p \u00b7 30 fps may need Nitro or a boosted server." }
  };
  var PAGES = {
    "set-voice": { title: "Voice and audio", glyph: "speaker", rows: ["gain", "volume", "headset", "input", "output", "callMode"] },
    "set-overlay": { title: "Overlay", glyph: "live", rows: ["open", "combo", "hold", "card", "cardPos", "badgePos"] },
    "set-alerts": { title: "Alerts", glyph: "bell", rows: ["dm", "server", "gaming", "quiet"] }
  };

  var state = {
    connected: true, muted: false, deaf: false, live: false,
    volume: 100, gain: 80, headset: 100, input: 0, output: 0, callMode: 0,
    open: 0, hold: 3, card: 1, cardPos: 1, badgePos: 1,
    dm: true, server: 1, gaming: true, quiet: 0, quality: 0, status: 0,
    room: "squad", target: null,
    channel: "general", unread: { general: 2, clips: 1 },
    joinedAt: Date.now() - 768000,
    people: ROOMS[0].people,
    messages: {
      general: [["Nova", "2:36 PM", "One more round?"], ["Rin", "2:37 PM", "I\u2019m in"], ["Nova", "2:38 PM", "Kai, you ready?"]],
      clips: [["Rin", "2:33 PM", "Did you save that last play?"], ["Kai", "2:35 PM", "Uploading it now."], ["Rin", "2:38 PM", "Send it here!"]]
    }
  };
  var nav = { view: "home", cursor: "voice", stack: [], picker: null, pickerOpen: false, pickerRun: 0 };
  var ui = { broken: false, listeners: [] };

  function emit() {
    var list = ui.listeners.slice();
    for (var i = 0; i < list.length; i++) {
      try { list[i](); } catch (e) { log("listener: " + e); }
    }
  }

  function useModel() {
    var rev = React.useState(0);
    React.useEffect(function () {
      var cb = function () { rev[1](function (n) { return n + 1; }); };
      ui.listeners.push(cb);
      return function () {
        var at = ui.listeners.indexOf(cb);
        if (at >= 0) ui.listeners.splice(at, 1);
      };
    }, []);
  }

  function person(id) {
    for (var i = 0; i < state.people.length; i++) {
      if (state.people[i].id === id) return state.people[i];
    }
    return null;
  }

  function novaAudible() {
    var nova = state.people[0];
    return state.connected && state.room === "squad" && !state.deaf && state.volume > 0 && !nova.muted && nova.volume > 0;
  }

  function micOff() { return state.muted || state.deaf; }

  function openView(view, focus) {
    nav.picker = null;
    var seen = -1;
    for (var i = 0; i < nav.stack.length; i++) {
      if (nav.stack[i][0] === view) { seen = i; break; }
    }
    if (seen >= 0) nav.stack.splice(seen);
    else if (nav.view !== view) nav.stack.push([nav.view, nav.cursor]);
    nav.view = view;
    nav.cursor = focus;
    if (view === "chat") state.unread[state.channel] = 0;
    emit();
  }

  function goHome() {
    nav.picker = null;
    nav.stack = [];
    nav.view = "home";
    nav.cursor = state.connected ? "voice" : "rooms";
    emit();
  }

  // Back from a call you just joined always leads home, never to a stale Join or Switch page.
  function enterRoom(id) {
    state.connected = true;
    state.live = false;
    state.room = id;
    state.people = roomById(id).people;
    state.joinedAt = Date.now();
    nav.stack = [["home", "voice"]];
    nav.view = "voice";
    nav.cursor = "mic";
    emit();
  }

  function pickRoom(id) {
    if (!state.connected) return enterRoom(id);
    if (state.room === id) return openView("voice", "mic");
    state.target = id;
    openView("switch", "cancel");
  }

  // Returns false on the home view, where Circle should close the menu.
  function goBack() {
    if (nav.picker) {
      if (nav.pickerOpen) shutPicker(); else closePicker();
      return true;
    }
    var last = nav.stack.pop();
    if (!last) return false;
    nav.view = last[0];
    nav.cursor = last[1];
    emit();
    return true;
  }

  function clock() {
    var d = new Date();
    var hh = d.getHours(), mm = d.getMinutes();
    return (hh % 12 || 12) + ":" + (mm < 10 ? "0" : "") + mm + (hh < 12 ? " AM" : " PM");
  }

  function send(text) {
    text = String(text || "").trim();
    if (!text) return;
    var feed = state.messages[state.channel];
    feed.push(["You", clock(), text]);
    if (feed.length > 20) feed.shift();
    emit();
  }

  function adjust(id, delta) {
    var who = person(id);
    if (who) who.volume = Math.max(0, Math.min(200, who.volume + delta * 5));
    else state[id] = Math.max(0, Math.min(SETTINGS[id].max, state[id] + delta * SETTINGS[id].max / 10));
    emit();
  }

  function openPicker(id) {
    if (id === "quality" && state.live) return;
    if (nav.picker) return; // the last list is still closing
    clearTimeout(shutTimer);
    if (hasPicker() && refs[id] && RN.findNodeHandle(refs[id])) { nav.picker = id; nav.pickerOpen = true; nav.pickerRun++; }
    else state[id] = (state[id] + 1) % SETTINGS[id].names.length;
    emit();
  }
  // Asks Sony's list to close. It stays mounted until onClose, because the choice may be
  // reported after the close request; the timer covers an onClose that never comes.
  var shutTimer = 0;
  function shutPicker() {
    if (!nav.pickerOpen) return;
    var run = nav.pickerRun;
    nav.pickerOpen = false;
    emit();
    clearTimeout(shutTimer);
    shutTimer = setTimeout(function () { if (nav.pickerRun === run) closePicker(); }, 1000);
  }
  function closePicker() {
    clearTimeout(shutTimer);
    nav.pickerOpen = false;
    if (!nav.picker) return;
    nav.picker = null;
    emit();
  }

  function select(id) {
    var who = person(id);
    if (who) { who.muted = !who.muted; return emit(); }
    switch (id) {
      case "back": case "cancel": goBack(); return;
      case "voice":
        if (state.connected) return openView("voice", "mic");
        return openView("rooms", "room-squad");
      case "rooms": return openView("rooms", "room-" + (state.connected ? state.room : "squad"));
      case "switch": return enterRoom(state.target);
      case "live":
        if (state.live) { state.live = false; break; }
        return openView("live", state.connected ? "broadcast" : "rooms");
      case "settings": return openView("settings", "set-voice");
      case "chat": return openView("chat", "reply0");
      case "leave": return openView("leave", "cancel");
      case "mic":
        if (state.deaf) { state.deaf = false; state.muted = false; }
        else state.muted = !state.muted;
        break;
      case "ears": state.deaf = !state.deaf; break;
      case "exit":
        state.connected = state.muted = state.deaf = state.live = false;
        return goHome();
      case "broadcast": state.live = true; goBack(); return;
      case "alerts": // the channel's bell; turning it back on restores the old choice
        if (state.server) { state.serverOn = state.server; state.server = 0; }
        else state.server = state.serverOn || 1;
        break;
      case "combo": break;
      case "general": case "clips":
        state.channel = id;
        state.unread[id] = 0;
        break;
      default:
        if (id.indexOf("room-") === 0) return pickRoom(id.slice(5));
        if (PAGES[id]) return openView(id, PAGES[id].rows[0]);
        if (SETTINGS[id] && SETTINGS[id].names) return openPicker(id);
        if (typeof state[id] === "boolean") { state[id] = !state[id]; break; }
        if (id.indexOf("reply") === 0) return send(REPLIES[state.channel][Number(id.slice(5))]);
    }
    emit();
  }

  function menuSize() {
    if (ui.broken) return {};
    var c = state.connected;
    var live = ROOMS.filter(isLive).length;
    if (PAGES[nav.view]) return { menuWidth: W, menuHeight: 215 + PAGES[nav.view].rows.length * 82 };
    switch (nav.view) {
      case "voice": return { menuWidth: W_VOICE, menuHeight: 582 + 70 * Math.max(1, state.people.length) };
      case "rooms": return { menuWidth: W, menuHeight: 215 + live * 96 + (ROOMS.length - live) * 84 };
      case "chat": return { menuWidth: W_CHAT, menuHeight: 635 };
      case "settings": return { menuWidth: W, menuHeight: 625 };
      case "live": return { menuWidth: W, menuHeight: c ? 475 : 285 };
      case "leave": case "switch": return { menuWidth: W, menuHeight: 463 };
      default: return { menuWidth: W, menuHeight: c ? 620 : 376 };
    }
  }

  // ---- View layer (react-native + Sony primitives from NPXS40003's own bundle) ----
  var RN = null;
  var rnTried = false;
  function rn() {
    if (RN || rnTried) return RN;
    rnTried = true;
    // Module 1 is Sony's react-native on FW 13.00; otherwise search by shape.
    var c = g.__dcordRequire && g.__dcordRequire.c;
    var ex = c && c[1] && c[1].exports;
    var ok = function (m) { return m && m.View && m.Text && m.Image && m.StyleSheet; };
    RN = ok(ex) ? ex : findExports(function (m) {
      return has(m, "View") && has(m, "Text") && has(m, "Image") && has(m, "StyleSheet");
    });
    log("react-native " + (RN ? "ready FocusLayerPS=" + typeof RN.FocusLayerPS + " TextInput=" + typeof RN.TextInput : "NOT FOUND"));
    return RN;
  }

  var WHITE = "#f8f9ff", DIM = "#b5bbc8", GREEN = "#5ce698", LINE = "#ffffff1f", BLURPLE = "#535fc5";
  var ROW = { flexDirection: "row", alignItems: "center" };
  var refs = {};
  var focused = null;

  function mix() {
    var out = {};
    for (var i = 0; i < arguments.length; i++) {
      for (var k in arguments[i]) out[k] = arguments[i][k];
    }
    return out;
  }

  // RNPS throws on any fontSize outside FontSizePS, so snap to the nearest one.
  var FONT_ORDER = ["Size4XSmall", "Size3XSmall", "Size2XSmall", "SizeXSmall", "SizeSmall", "SizeNormal", "SizeMedium", "SizeLarge"];
  var fontCache = {};
  function font(px) {
    if (fontCache[px] !== undefined) return fontCache[px];
    var sizes = RN.FontSizePS || {};
    var best, gap = Infinity, seen = [];
    for (var i = 0; i < FONT_ORDER.length; i++) {
      var v = sizes[FONT_ORDER[i]];
      if (v === undefined) continue;
      seen.push(FONT_ORDER[i] + "=" + v);
      if (typeof v === "number" && Math.abs(v - px) < gap) { gap = Math.abs(v - px); best = v; }
    }
    if (best === undefined) best = sizes[px < 25 ? "Size2XSmall" : px < 29 ? "SizeXSmall" : "SizeNormal"];
    log("font " + px + " -> " + best + " (" + seen.join(" ") + ")");
    return (fontCache[px] = best);
  }

  function V(style) {
    var kids = Array.prototype.slice.call(arguments, 1);
    return h.apply(null, [RN.View, { style: style }].concat(kids));
  }
  function T(text, size, style) {
    return h(RN.Text, { style: mix({ color: WHITE, fontSize: font(size || 30) }, style), numberOfLines: 1 }, text);
  }
  function P(name, size, style) {
    return h(RN.Image, { source: { uri: ASSETS + name + ".png" }, style: mix({ width: size, height: size }, style) });
  }
  function spacer() { return V({ flex: 1 }); }
  function hr(style) { return V(mix({ height: 1, backgroundColor: LINE }, style)); }

  // Key handlers return false to consume the press (Sony's own convention).
  function consume(fn) {
    return function (e) {
      try { fn(e); } catch (err) { log("key: " + err); }
      return false;
    };
  }

  // Every focusable thing. The PS5 draws its own focus ring around it.
  function tap(id, label, style, extra) {
    var kids = Array.prototype.slice.call(arguments, 4);
    return h.apply(null, [RN.View, mix({
      key: id,
      name: "dcord-" + id,
      testID: "dcord-" + id,
      ref: function (node) { refs[id] = node; },
      focusable: true,
      accessibilityLabel: label,
      onFocus: function () {
        focused = id;
        if (nav.cursor === id) return;
        nav.cursor = id;
        if (nav.view === "settings" || PAGES[nav.view]) emit(); // the help line follows focus
      },
      onPress: function () { select(id); },
      style: mix({ borderRadius: 8 }, style)
    }, extra)].concat(kids));
  }

  // The button row has a gap at its centre, so moving onto it from a full-width row is
  // unreliable without naming the target.
  function toMute(way) {
    var focus = {};
    focus[way + "Candidate"] = "dcord-mic";
    return { focusCustomSettings: focus };
  }

  // underTiles: first row below the button row, see toMute.
  function slideKeys(change, underTiles) {
    return {
      focusCustomSettings: mix({ canMoveLeft: false, canMoveRight: false }, underTiles ? { upCandidate: "dcord-mic" } : null),
      onLeftKeyDown: consume(function () { change(-1); }),
      onRightKeyDown: consume(function () { change(1); })
    };
  }

  function Wave() {
    var tick = React.useState(0);
    React.useEffect(function () {
      var t = setInterval(function () { tick[1](function (n) { return n + 1; }); }, 220);
      return function () { clearInterval(t); };
    }, []);
    var bars = [];
    for (var i = 0; i < 3; i++) {
      bars.push(h(RN.View, { key: i, style: { width: 5, height: 10 + ((tick[0] + i * 2) % 4) * 5, marginRight: 3, borderRadius: 2, backgroundColor: "#4be58c" } }));
    }
    return V(mix(ROW, { height: 30, marginLeft: 10 }), bars);
  }

  function Duration() {
    var tick = React.useState(0);
    React.useEffect(function () {
      var t = setInterval(function () { tick[1](function (n) { return n + 1; }); }, 1000);
      return function () { clearInterval(t); };
    }, []);
    var s = Math.max(0, Math.floor((Date.now() - state.joinedAt) / 1000));
    return T(Math.floor(s / 60) + ":" + (s % 60 < 10 ? "0" : "") + (s % 60), 25, { color: "#e1e5ed" });
  }

  var FACES = { nova: 1, rin: 1, kai: 1 };
  function initial(name, size) {
    return V({ width: size, height: size, borderRadius: size / 2, alignItems: "center", justifyContent: "center", backgroundColor: "#4a5296" }, T(name.charAt(0), size > 60 ? 30 : 24));
  }
  function avatar(p, size, talking) {
    var inner = size - (talking ? 8 : 0);
    return V({
      width: size, height: size, borderRadius: size / 2, alignItems: "center", justifyContent: "center",
      backgroundColor: talking ? "#40d678" : "transparent"
    }, FACES[p.id] ? P(p.id, inner) : initial(p.name, inner));
  }
  function roomIcon(r, size) { return r.id === "squad" ? P("mountain", size) : initial(r.name, size); }

  function status() {
    var text = core.up === false ? "Offline" : !state.connected ? SETTINGS.status.names[state.status] : state.live ? "Live" : state.deaf ? "Deafened" : state.muted ? "Muted" : "Connected";
    return V(ROW, P("status-" + statusBadge(), 18, { marginRight: 13 }),
      T(text, 25, { color: "#e1e5ed" }));
  }

  function header(title, after, back, height, margin) {
    return V(mix(ROW, { height: height || 85, marginHorizontal: margin === undefined ? 29 : margin, borderBottomWidth: 1, borderColor: "#ffffff27" }),
      back ? tap("back", "Back", { width: 48, height: 48, marginLeft: -8, marginRight: 8, alignItems: "center", justifyContent: "center" }, null, P("back", 34)) : null,
      P("dcord", 58, { marginRight: 16 }), T(title, 31), spacer(), after);
  }

  function row(id, glyph, text, after, extra, height, last) {
    return tap(id, text, mix(ROW, { height: height || 89, paddingHorizontal: 20 }), extra,
      glyph ? P(glyph, 36, { marginRight: 31 }) : null, T(text, 30), spacer(), after,
      last ? null : hr({ position: "absolute", left: glyph ? 88 : 20, right: 16, bottom: 0 }));
  }

  function primary(id, text, danger) {
    return tap(id, text, { height: 61, marginTop: 16, alignItems: "center", justifyContent: "center", backgroundColor: danger ? "#953d4c" : id === "cancel" ? "#ffffff1c" : BLURPLE }, null, T(text, 26));
  }

  function identity(height, r) {
    r = r || roomById(state.room);
    return V(mix(ROW, { height: height || 108, paddingHorizontal: 30 }), roomIcon(r, 72),
      V({ marginLeft: 22 }, T(r.name, 32), T(r.server, 23, { color: DIM })));
  }

  function note(text) {
    return h(RN.Text, { style: { color: "#bec4d0", fontSize: font(23), marginHorizontal: 37, marginTop: 20 } }, text);
  }

  function pad() {
    return h.apply(null, [RN.View, { style: { paddingHorizontal: 14, paddingTop: 9 } }].concat(Array.prototype.slice.call(arguments)));
  }

  function micRow() { return [micOff() ? "muted" : "mic", micOff() ? "Unmute" : "Mute"]; }

  function home() {
    var count = state.unread.general + state.unread.clips;
    var badge = count
      ? V({ minWidth: 44, height: 38, borderRadius: 19, paddingHorizontal: 12, alignItems: "center", justifyContent: "center", backgroundColor: "#5062cd" }, T(String(count), 24))
      : null;
    var top;
    var rooms = row("rooms", "rooms", "Rooms", T(ROOMS.filter(isLive).length + " live", 23, { color: DIM }), state.connected ? toMute("up") : null, 84);
    if (state.connected) {
      var faces = [], here = roomById(state.room);
      for (var i = 0; i < state.people.length; i++) {
        faces.push(h(RN.View, { key: i, style: { marginLeft: i ? -11 : 0 } }, avatar(state.people[i], 62, i === 0 && novaAudible())));
      }
      top = [tap("voice", here.name + ", " + here.server, mix(ROW, { height: 122, paddingHorizontal: 20 }), toMute("down"),
        roomIcon(here, 82), V({ marginLeft: 27 }, T(here.name, 30), T(here.server, 23, { color: DIM })), spacer(), V(ROW, faces)),
        h(RN.View, { key: "actions" }, callTiles()),
        rooms];
    } else top = [rooms];
    return [header("Dcord", status()),
      pad(top, row("chat", "chat", "Messages", badge, null, 84), row("settings", "settings", "Settings", null, null, 84, true))];
  }

  function tile(id, glyph, text, on, red) {
    return tap(id, text, { flex: 1, height: 116, marginHorizontal: 4, alignItems: "center", justifyContent: "center" }, null,
      V({ width: 66, height: 66, borderRadius: 33, alignItems: "center", justifyContent: "center", marginBottom: 5, backgroundColor: on ? "#6571d5" : "#ffffff16" }, P(glyph, 36)),
      T(text, 23, red ? { color: "#ff8585" } : null));
  }

  // Same four actions, same order, on home and in the call.
  function callTiles() {
    return V({ flexDirection: "row", paddingVertical: 6 },
      tile("mic", micRow()[0], micRow()[1], micOff()),
      tile("ears", state.deaf ? "deaf" : "headset", state.deaf ? "Undeafen" : "Deafen", state.deaf),
      tile("live", "live", state.live ? "Stop" : "Go Live", state.live),
      tile("leave", "leave", "Leave", false, true));
  }

  function track(value, dim, max) {
    var left = value * 100 / (max || 200) + "%";
    return V({ flex: 1, height: 26, justifyContent: "center", marginHorizontal: 14, opacity: dim ? 0.62 : 1 },
      V({ height: 6, borderRadius: 3, backgroundColor: "#ffffff36" }, V({ width: left, height: 6, borderRadius: 3, backgroundColor: "#919aff" })),
      V({ position: "absolute", left: left, top: 2, marginLeft: -11, width: 22, height: 22, borderRadius: 11, backgroundColor: "#ffffff" }));
  }

  function percent(value) { return T(value + "%", 26, { width: 84, textAlign: "right" }); }

  function personRow(p, talking) {
    return tap(p.id, p.name + " volume " + p.volume + "%, " + (p.muted ? "muted" : "on"), mix(ROW, { height: 70, paddingLeft: 20, paddingRight: 14 }),
      slideKeys(function (d) { adjust(p.id, d); }, p === state.people[0]),
      avatar(p, 56, talking), V(mix(ROW, { width: 132, marginLeft: 16 }), T(p.name, 26), talking ? h(Wave, {}) : null),
      track(p.volume, p.muted), percent(p.volume), P(p.muted ? "speaker-off" : "speaker", 32, { marginLeft: 22 }));
  }

  function levelRow(id, glyph, text, width) {
    var max = SETTINGS[id].max;
    return tap(id, text + " " + state[id] + "%", mix(ROW, width ? { height: 82, paddingHorizontal: 20 } : { height: 70, paddingLeft: 16, paddingRight: 14 }),
      mix(slideKeys(function (d) { adjust(id, d); }, !width && id === "volume" && !state.people.length), { onPress: function () {} }),
      glyph ? P(glyph, 32, { marginRight: 16 }) : null, T(text, width ? 30 : 26, { width: width || 158 }), track(state[id], false, max), percent(state[id]));
  }

  function voice() {
    var people = [];
    for (var i = 0; i < state.people.length; i++) people.push(personRow(state.people[i], i === 0 && novaAudible()));
    if (!people.length) people = V({ height: 70, justifyContent: "center", paddingHorizontal: 20 }, T("Nobody else is here yet", 26, { color: DIM }));
    return [
      header("Voice Chat", V(ROW, novaAudible() ? h(Wave, {}) : null, V({ width: 10 }), h(Duration, {})), true, 72),
      identity(94),
      V({ paddingHorizontal: 15 }, callTiles()),
      hr({ marginHorizontal: 14, marginTop: 12 }),
      V({ paddingHorizontal: 14, paddingVertical: 6 }, people),
      hr({ marginHorizontal: 14 }),
      pad(levelRow("volume", "speaker", "Call Volume"), levelRow("gain", "mic", "Mic Volume"),
        row("chat", "chat", "Messages", P("next", 34), null, 82, true))
    ];
  }

  function roomRow(r, last) {
    var mine = inRoom(r), names = mine ? ["You"] : [];
    for (var i = 0; i < r.people.length; i++) names.push(r.people[i].name);
    var who = names.slice(0, 3).join(", ") + (names.length > 3 ? " +" + (names.length - 3) : "");
    return tap("room-" + r.id, r.name + ", " + r.server + (mine ? ", in call" : ""), mix(ROW, { height: names.length ? 96 : 84, paddingHorizontal: 20 }), null,
      P(r.server === "Group call" ? "headset" : mine ? "rooms-green" : "rooms", 36, { marginRight: 31 }),
      V({ flex: 1 }, T(r.name, 30), T(r.server + (who ? "  \u00b7  " + who : ""), 23, { color: DIM })),
      names.length ? T(mine ? "In call" : String(names.length), 23, { color: mine ? GREEN : DIM, marginLeft: 16 }) : null,
      last ? null : hr({ position: "absolute", left: 88, right: 16, bottom: 0 }));
  }

  function rooms() {
    var live = ROOMS.filter(isLive), other = ROOMS.filter(function (r) { return !isLive(r); });
    var list = function (all) { return all.map(function (r, i) { return roomRow(r, i === all.length - 1); }); };
    var heading = function (text, color) { return V({ height: 48, justifyContent: "flex-end", paddingHorizontal: 20, paddingBottom: 6 }, T(text, 23, { color: color })); };
    return [header("Rooms", null, true),
      pad(heading("Live rooms \u00b7 " + live.length, GREEN), list(live), heading("Other rooms \u00b7 " + other.length, DIM), list(other))];
  }

  // Square jumps between Live and Other, like the in-game overlay.
  function jumpRooms() {
    var here = roomById(nav.cursor.slice(5)), wantLive = !here || !isLive(here);
    for (var i = 0; i < ROOMS.length; i++) {
      if (isLive(ROOMS[i]) === wantLive) return focusItem("room-" + ROOMS[i].id);
    }
  }

  function settingRow(id, last) {
    var set = SETTINGS[id], value = state[id];
    if (set.max) return levelRow(id, null, set.title, 236);
    if (typeof value === "boolean") {
      return row(id, null, set.title, V({ width: 60, height: 34, borderRadius: 17, padding: 4, alignItems: value ? "flex-end" : "flex-start", backgroundColor: value ? "#6571d5" : "#ffffff40" },
        V({ width: 26, height: 26, borderRadius: 13, backgroundColor: "#ffffff" })), { accessibilityLabel: set.title + (value ? " on" : " off") }, 82, last);
    }
    if (!set.names) return row(id, null, set.title, null, null, 82, last);
    var locked = id === "quality" && state.live;
    var text = locked ? "Live now" : set.names[value];
    return row(id, null, set.title, T(text, 23, { color: DIM }), { accessibilityLabel: set.title + ", " + text }, 82, last);
  }

  // Sony's own list, set up the way its DropdownPS does it: over the row's value, with a
  // check mark on the current choice.
  function hasPicker() {
    return !!(RN && RN.PopupMenuPS && RN.MenuListItemPS && RN.MenuListItemPS.Selectable && RN.findNodeHandle);
  }
  function picker() {
    var id = nav.picker;
    if (!id) return null;
    var target = refs[id] && RN.findNodeHandle(refs[id]);
    // Late events of an earlier list must not touch this one.
    var run = nav.pickerRun;
    function mine(f) { return function (e) { if (nav.pickerRun === run) f(e); }; }
    if (!target) { setTimeout(mine(closePicker), 0); return null; } // its row is gone
    return h(RN.PopupMenuPS, {
      key: "picker-" + run,
      testID: "dcord-picker",
      open: nav.pickerOpen,
      animationType: "dropdown",
      menuStyle: { menuPosition: "center", verticalAlign: "center", horizontalAlign: "right", collision: "fit", verticalOffset: 0 },
      style: { minWidth: 280, maxWidth: 560 },
      targetComponent: target,
      initialFocusItem: { sectionIndex: 0, itemIndex: state[id] },
      soundEffectsEnabled: true,
      contextItems: SETTINGS[id].names.map(function (name, i) {
        return h(RN.MenuListItemPS.Selectable, { key: name, value: i, label: name, checked: i === state[id] });
      }),
      onItemSelect: mine(function (e) {
        var at = e && e.nativeEvent ? e.nativeEvent.position : -1;
        if (typeof at === "number" && at >= 0 && at < SETTINGS[id].names.length) { state[id] = at; emit(); }
        shutPicker();
      }),
      onRequestClose: mine(shutPicker),
      onClose: mine(closePicker)
    });
  }

  function help() { return SETTINGS[nav.cursor] ? note(SETTINGS[nav.cursor].help) : null; }

  function settings() {
    var links = Object.keys(PAGES).map(function (id) { return row(id, PAGES[id].glyph, PAGES[id].title, P("next", 34), null, 82); });
    return [header("Settings", null, true), pad(links, settingRow("status"), settingRow("quality", true)), help()];
  }

  function settingsPage(id) {
    var ids = PAGES[id].rows;
    return function () {
      return [header(PAGES[id].title, null, true),
        pad(ids.map(function (k, i) { return settingRow(k, i === ids.length - 1); })), help()];
    };
  }

  function live() {
    if (!state.connected) return [header("Go Live", null, true), note("Join a room to share your game."), pad(primary("rooms", "Browse Rooms"))];
    return [header("Go Live", status(), true), identity(),
      pad(settingRow("quality", true), primary("broadcast", "Start Streaming")),
      note(state.quality ? "Higher quality may need Discord Nitro." : "Share your game with everyone in " + roomById(state.room).name + ".")];
  }

  function leave() {
    return [header("Leave Voice Chat", null, true), identity(),
      note(state.live ? "Leaving also ends your stream." : "You can join again from Rooms."),
      pad(primary("cancel", "Stay"), primary("exit", "Leave", true))];
  }

  function switchCall() {
    return [header("Switch calls?", null, true), identity(0, roomById(state.target)),
      note("You will leave " + roomById(state.room).name + (state.live ? " and your stream will end." : ".")),
      pad(primary("cancel", "Stay"), primary("switch", "Switch"))];
  }

  function Composer() {
    var draft = React.useRef("");
    // Remounting via key clears the native field after each send.
    var rev = React.useState(0);
    React.useEffect(function () { draft.current = ""; }, [state.channel]);
    var box = mix(ROW, { height: 74, marginTop: 20, paddingHorizontal: 20, borderRadius: 10, borderWidth: 1, borderColor: "#ffffff24", backgroundColor: "#ffffff0d" });
    if (!RN.TextInput) return null;
    return V(box, h(RN.TextInput, {
      key: state.channel + rev[0],
      name: "dcord-compose",
      testID: "dcord-compose",
      style: { flex: 1, height: 56, fontSize: font(26), color: WHITE },
      placeholder: "Message #" + state.channel,
      accessibilityLabel: "Message",
      defaultValue: "",
      maxLength: 2000,
      onChangeText: function (text) { draft.current = text; },
      onSubmitEditing: function () {
        var text = draft.current;
        draft.current = "";
        send(text);
        rev[1](function (n) { return n + 1; });
        setTimeout(function () { focusItem("reply0"); }, 0);
      }
    }), P("send", 34));
  }

  function channelRow(id, glyph, text, active, after, color) {
    return tap(id, text, mix(ROW, { height: 69, paddingHorizontal: 17, backgroundColor: active ? "#ffffff21" : "transparent" }), null,
      P(glyph, 34, { marginRight: 14 }), T(text, 28, color ? { color: color } : null), spacer(), after);
  }

  var NAME_COLOR = { Nova: "#acb2ff", Rin: "#ffb586", You: "#6de6b0", Kai: "#acb2ff" };

  function chat() {
    var channels = [], feed = [], quick = [];
    var i, all = state.messages[state.channel];
    for (i = 0; i < CHANNELS.length; i++) {
      channels.push(channelRow(CHANNELS[i], "hash", CHANNELS[i], CHANNELS[i] === state.channel,
        state.unread[CHANNELS[i]] ? V({ width: 14, height: 14, borderRadius: 7, backgroundColor: "#818df3" }) : null));
    }
    // ponytail: shows the newest three; use ListViewPS when real history needs scrolling.
    for (i = Math.max(0, all.length - 3); i < all.length; i++) {
      var m = all[i];
      feed.push(h(RN.View, { key: i, style: { flexDirection: "row", height: 108, paddingTop: 12 } }, P(m[0].toLowerCase(), 82, { marginRight: 24 }),
        V({ flex: 1 }, V(ROW, T(m[0], 28, { color: NAME_COLOR[m[0]], fontWeight: "bold" }), T(m[1], 22, { color: DIM, marginLeft: 14 })), T(m[2], 28))));
    }
    var words = REPLIES[state.channel];
    for (i = 0; i < words.length; i++) {
      quick.push(tap("reply" + i, words[i], { flex: 1, height: 61, marginLeft: i ? 14 : 0, alignItems: "center", justifyContent: "center", borderWidth: 1, borderColor: "#ffffff36", backgroundColor: "#ffffff08" }, null, T(words[i], 26)));
    }
    var small = { width: 48, height: 48, alignItems: "center", justifyContent: "center" };
    var foot = state.connected
      ? [tap("voice", "Voice Connected", mix(ROW, { flex: 1, height: 48 }), null, novaAudible() ? h(Wave, {}) : null, T("Voice Connected", 23, { color: "#5ce698", marginLeft: 8 })),
        tap("mic", micRow()[1], small, null, P(micRow()[0], 30)), tap("leave", "Leave call", small, null, P("leave", 30))]
      : [tap("rooms", "Rooms", mix(ROW, { flex: 1, height: 48 }), null, P("rooms", 30, { marginHorizontal: 10 }), T("Rooms", 23))];
    return V({ flex: 1, flexDirection: "row", padding: 28 },
      V({ width: 380, paddingRight: 26, borderRightWidth: 1, borderColor: "#ffffff27" },
        header("Dcord", null, true, 67, 0),
        T("Night Shift", 23, { color: DIM, marginLeft: 12, marginTop: 20, marginBottom: 14 }),
        channels,
        channelRow("room-squad", inRoom(ROOMS[0]) ? "speaker-green" : "speaker", ROOMS[0].name, false, null, inRoom(ROOMS[0]) ? GREEN : null),
        spacer(),
        V(mix(ROW, { paddingTop: 14, borderTopWidth: 1, borderColor: "#ffffff25" }), foot)),
      V({ flex: 1, paddingLeft: 30 },
        V(mix(ROW, { height: 67, borderBottomWidth: 1, borderColor: "#ffffff27" }), P("hash", 34, { marginRight: 18 }), T(state.channel, 29), spacer(),
          tap("alerts", "Message alerts " + (state.server ? "on" : "off"), small, null, P(state.server ? "bell" : "off", 34))),
        V({ flex: 1, justifyContent: "flex-end", overflow: "hidden", paddingBottom: 12 }, feed),
        V({ flexDirection: "row" }, quick),
        h(Composer, {})));
  }

  var VIEWS = { home: home, voice: voice, rooms: rooms, chat: chat, settings: settings, live: live, leave: leave, "switch": switchCall };
  for (var page in PAGES) VIEWS[page] = settingsPage(page);

  // Focus the wanted item, or the first mounted one if it no longer exists
  // (for example "join" after joining). Never leave the D-pad without a target.
  function focusItem(id) {
    if (!refs[id]) {
      id = refs.back ? "back" : id;
      for (var k in refs) {
        if (refs[k] && k !== "back") { id = k; break; }
      }
    }
    // Runs from timers, outside React's error boundaries.
    try { if (refs[id]) refs[id].focus(); } catch (e) { log("focus " + id + ": " + e); }
  }

  function isRepeat(e) { return !!e && (e.keyEventType === "Repeat" || e.repeat === true); }

  function DcordMenu() {
    useModel();
    var view = nav.view;
    // Reopening always starts on the home view, like the mockup.
    React.useEffect(function () { return goHome; }, []);
    // Runs whenever rows can appear or disappear. The second attempt covers the
    // popup's open animation and only acts if nothing took focus.
    React.useEffect(function () {
      if (nav.picker) return; // Sony's list has the focus
      var target = nav.cursor;
      focused = null;
      var a = setTimeout(function () { focusItem(target); }, 0);
      var b = setTimeout(function () { if (focused === null) focusItem(target); }, 260);
      return function () { clearTimeout(a); clearTimeout(b); };
    }, [view, state.connected, state.live, nav.picker]);

    var size = menuSize();
    var Layer = RN.FocusLayerPS || RN.View;
    return h(Layer, {
      // No background or border: Sony's popup already draws the rounded panel.
      style: { width: size.menuWidth, height: size.menuHeight },
      focusInBehavior: { type: "lastFocusedItem", initialFocusItem: "dcord-" + nav.cursor }
    }, h.apply(null, [RN.View, {
      key: view,
      style: { flex: 1 },
      onBackKeyDown: function (e) {
        if (isRepeat(e)) return false;
        return !goBack(); // true lets Sony's popup handle Circle and close
      },
      onSquareKeyDown: function (e) {
        if (nav.view !== "rooms") return true;
        if (isRepeat(e)) return false;
        jumpRooms();
        return false;
      }
    }].concat(VIEWS[view]())), picker());
  }

  // Native list used only if the custom view cannot render on this firmware.
  function ListFallback() {
    useModel();
    var FC = findFunctionControl();
    if (!FC) return RN ? h(RN.View, { focusable: true, accessibilityLabel: "Dcord", style: { padding: 40 } }, T("Dcord could not load")) : null;
    var entry = function (id, label) {
      return { id: id, label: label, leftImageUri: { uri: ASSETS + "dcord.png" }, onPress: function () { select(id); } };
    };
    return h(FC, { title: "Dcord", listItems: state.connected
      ? [entry("mic", micRow()[1] + " Mic"), entry("ears", state.deaf ? "Undeafen" : "Deafen"), entry("exit", "Leave Voice Chat")]
      : [entry("room-squad", "Join Squad Lounge")] });
  }

  function markBroken(why) {
    if (ui.broken) return;
    ui.broken = true;
    log("custom view failed, using list: " + why);
    setTimeout(emit, 0);
  }

  function Guard(props) {
    React.Component.call(this, props);
    this.state = { failed: false };
  }
  Guard.prototype = Object.create(React.Component.prototype);
  Guard.prototype.constructor = Guard;
  Guard.getDerivedStateFromError = function () { return { failed: true }; };
  Guard.prototype.componentDidCatch = function (err) { markBroken(err); };
  Guard.prototype.render = function () {
    return this.state.failed ? h(ListFallback, {}) : this.props.children;
  };

  function getMenu() {
    if (!rn()) markBroken("react-native not found");
    log("getMenu view=" + nav.view + " broken=" + ui.broken);
    return ui.broken ? h(ListFallback, {}) : h(Guard, {}, h(DcordMenu, {}));
  }

  // Sony's ControlButton badges have no mic, headset or red style, so the icon itself changes.
  function dockState() {
    if (!state.connected) return [];
    return state.deaf ? ["deaf"] : state.muted ? ["muted"] : [];
  }

  // Discord's status badge. Streaming wins while live, as on Discord; Invisible looks offline.
  var STATUS = ["online", "idle", "dnd", "offline"];
  // The link to the core: the worker answers "pull" by calling __dcordFeed with the state line,
  // before console.log returns. The core changes that line every second, so an unchanged one
  // means it is not running. up stays null while nothing has ever answered (demo).
  var core = { up: null, line: null, at: 0, asked: 0, heard: false };
  function settle() {
    var now = Date.now(), up = core.at > 0 && now >= core.at && now - core.at < 10000;
    if (up === core.up) return;
    core.up = up;
    log("core " + (up ? "running" : "not running"));
    emit();
  }
  g.__dcordFeed = function (line) {
    core.heard = true;
    if (line.indexOf("3|") !== 0) return; // a missed read is not a quit: the 10 s limit covers it
    if (line.charAt(2) === "x") { core.at = 0; core.line = line; return settle(); } // the core quit
    // "3|c7|od|...": the second letter of the third field is your Discord status.
    var fields = line.split("|");
    if (fields.length < 4) return; // cut short: as a missed read
    var status = "oidn".indexOf(fields[2].charAt(1) || "-");
    if (status >= 0 && status !== state.status) { state.status = status; emit(); }
    var first = core.line === null;
    if (!first && line !== core.line) core.at = Date.now();
    core.line = line;
    if (!first) settle(); // running or long dead? the next line tells
  };
  function pull() {
    var now = Date.now(), resumed = now - core.asked > 5000 || now < core.asked;
    var known = core.heard && !resumed;
    core.asked = now;
    if (resumed) { core.line = null; core.at = 0; } // hidden for a while: start over, keep the badge
    var had = core.line !== null; // a first line needs a second one before it can tell
    try { console.log("[dcord] pull"); } catch (e) {}
    if (known && (had || core.line === null)) settle(); // also when nothing answers any more
  }

  function statusBadge() { return core.up === false ? "offline" : state.connected && state.live ? "streaming" : STATUS[state.status]; }

  // Sony tints the icon dark while selected. The status badge is its own view on top, like
  // Sony's badges, so it keeps its colour. Offsets are inside ControlButton's 64x64 icon box.
  function dockIcon(props) {
    return h(React.Fragment, {}, h(RN.Button, props),
      h(RN.View, { renderFrontOfFocus: true, testID: "dcord-status", style: { position: "absolute", left: 39, top: 9.5, width: 16, height: 16 } }, P("status-" + statusBadge(), 16)));
  }

  function DcordControl() {
    var tick = React.useState(0);
    useModel();
    var ready = !!ControlButton;
    React.useEffect(function () {
      pull();
      var t = setInterval(pull, 2000);
      return function () { clearInterval(t); };
    }, []);
    React.useEffect(function () {
      if (ControlButton) {
        // A sibling dock button was sniffed between our render and this effect.
        if (!ready) tick[1](function (n) { return n + 1; });
        return;
      }
      var cb = function () { tick[1](function (n) { return n + 1; }); };
      waitingButtons.push(cb);
      return function () {
        var idx = waitingButtons.indexOf(cb);
        if (idx >= 0) waitingButtons.splice(idx, 1);
      };
    }, []);

    if (!ControlButton || (!rn() && !findFunctionControl())) return null;

    return h(ControlButton, mix({
      label: "Dcord",
      icon: { uri: ASSETS + ["dock"].concat(dockState()).join("-") + ".png" },
      getIcon: RN && RN.Button ? dockIcon : undefined,
      additionalAccessibilityLabel: [core.up === false ? "Offline" : state.connected && state.live ? "Streaming" : SETTINGS.status.names[state.status]].concat(dockState()).join(", ").replace("deaf", "deafened"),
      visible: true,
      getMenu: getMenu
    }, menuSize()));
  }

  var dcordEntry = {
    id: CONTROL_ID,
    Component: DcordControl,
    telemetryName: CONTROL_ID,
    telemetryInteractCta: CONTROL_ID,
    locationScene: "function control:" + CONTROL_ID
  };

  var listCache = typeof WeakMap === "function" ? new WeakMap() : null;

  function withDcordControl(list) {
    if (!Array.isArray(list) || !list.length) return list;
    if (listCache && listCache.has(list)) return listCache.get(list);
    for (var i = 0; i < list.length; i++) {
      if (list[i] && list[i].id === CONTROL_ID) return list;
    }
    var looksLikeControls = false;
    for (var j = 0; j < list.length; j++) {
      var comp = list[j] && list[j].Component;
      if (list[j] && typeof list[j].id === "string" &&
          (typeof comp === "function" || (comp && typeof comp === "object"))) {
        looksLikeControls = true;
        break;
      }
    }
    if (!looksLikeControls) return list;

    var insertAt = 0;
    for (var k = 0; k < list.length; k++) {
      if (list[k] && list[k].id === "nexhen") {
        insertAt = k + 1;
        break;
      }
    }
    var next = list.slice();
    next.splice(insertAt, 0, dcordEntry);
    if (listCache) listCache.set(list, next);
    return next;
  }

  var customizing = false;
  var wasCustomizing = false;

  // Read-only: logs the dock list Control Center has saved, to show Dcord is not in it.
  function logSavedDock(when, userId) {
    try {
      var native = findExports(function (m) {
        return m.User && typeof m.User.getInfo === "function" && typeof m.User.setInfo === "function";
      });
      native.User.getInfo({ userId: userId, keys: ["controlCenterFunctionControlSettings"] }).then(function (res) {
        var v = (res.results[0] && res.results[0].value) || {};
        log("saved dock " + when + ": " + Object.keys(v).map(function (k) { return v[k]; }).join(","));
      }).then(null, function (e) { log("saved dock " + when + ": " + e); });
    } catch (e) { log("saved dock " + when + ": " + e); }
  }
  var stateIn = null;
  var stateOut = null;
  var sliceIn = null;
  var sliceOut = null;
  var loggedStateInject = false;
  var storeWrapped = false;

  function patchState(state) {
    if (!state || typeof state !== "object") return state;
    if (state === stateIn) return stateOut;
    var out = state;
    var keys = ownKeys(state);
    for (var i = 0; i < keys.length; i++) {
      var slice = state[keys[i]];
      if (!slice || typeof slice !== "object" || !Array.isArray(slice.controls)) continue;
      // Customize saves the visible list to the registry. Stay out of it.
      customizing = !!slice.isCustomFCScreen;
      if (customizing) break;
      var list = withDcordControl(slice.controls);
      if (list === slice.controls) continue;
      if (slice !== sliceIn) {
        sliceIn = slice;
        sliceOut = shallowCopy(slice);
        sliceOut.controls = list;
      }
      out = shallowCopy(state);
      out[keys[i]] = sliceOut;
      if (!loggedStateInject) {
        loggedStateInject = true;
        log("injected into state." + keys[i] + ".controls (len=" + list.length + ")");
      }
      break;
    }
    stateIn = state;
    stateOut = out;
    return out;
  }

  function wrapStore(st) {
    if (!st || typeof st !== "object" || st.__dcordStore ||
        typeof st.getState !== "function" ||
        typeof st.dispatch !== "function" ||
        typeof st.subscribe !== "function") return false;
    var origGetState = st.getState;
    st.getState = function () {
      return patchState(origGetState.call(st));
    };
    st.__dcordStore = true;
    storeWrapped = true;
    log("Redux store wrapped");
    return true;
  }

  function scanForStore() {
    if (storeWrapped) return;
    findExports(function (ex) {
      if (wrapStore(ex)) return true;
      if (ex && typeof ex === "object") {
        if (wrapStore(ex.default)) return true;
        if (wrapStore(ex.store)) return true;
      }
      return false;
    });
  }

  var loggedBarProps = false;
  var dcordSelected = false;
  var wrappedSelect = null;
  var origSelect = null;
  var wrappedDeselect = null;
  var origDeselect = null;

  function isDcordArg(arg) {
    return arg === CONTROL_ID || (arg && typeof arg === "object" && arg.id === CONTROL_ID);
  }

  function interceptElement(type, props) {
    if (!props || typeof props !== "object") return props;
    if (typeof props.isCustomFCScreen === "boolean") {
      customizing = props.isCustomFCScreen;
      if (props.userId && customizing !== wasCustomizing) {
        wasCustomizing = customizing;
        if (customizing) logSavedDock("before Customize", props.userId);
        else setTimeout(function () { logSavedDock("after Customize", props.userId); }, 1500);
      }
    }
    if (customizing) return withoutDcord(props);

    // Wrap Redux store on Provider (or any component receiving props.store).
    if (!storeWrapped && props.store) {
      wrapStore(props.store);
    }

    var isComponent = typeof type === "function" || (type && typeof type === "object");

    // Sniff stock ControlButton from any dock item (PSVR, Sound, Mic, nexHEN, etc.).
    if (!ControlButton && isComponent &&
        typeof props.getMenu === "function" && props.icon && props.label) {
      ControlButton = type;
      log("captured ControlButton (" + typeof type + ") from label=" + String(props.label));
      notifyButtonReady();
    }

    // Sniff FunctionControl (may be function, memo, or forwardRef object).
    if (!FunctionControlComp && isComponent &&
        typeof props.title === "string" && Array.isArray(props.listItems)) {
      FunctionControlComp = type;
      log("captured FunctionControl (" + typeof type + ") from title=" + props.title);
    }

    var next = null;
    var isBar = Array.isArray(props.unfilteredFunctionControls) || Array.isArray(props.functionControls);

    if (isBar) {
      if (!loggedBarProps) {
        loggedBarProps = true;
        log("Bar props keys: " + ownKeys(props).join(","));
      }
      if (!storeWrapped) scanForStore();
      if (Array.isArray(props.unfilteredFunctionControls)) {
        var patchedU = withDcordControl(props.unfilteredFunctionControls);
        if (patchedU !== props.unfilteredFunctionControls) {
          next = next || shallowCopy(props);
          next.unfilteredFunctionControls = patchedU;
        }
      }
      if (Array.isArray(props.functionControls)) {
        var patchedF = withDcordControl(props.functionControls);
        if (patchedF !== props.functionControls) {
          next = next || shallowCopy(props);
          next.functionControls = patchedF;
        }
      }
      if (typeof props.selectFunctionControl === "function" && props.selectFunctionControl !== wrappedSelect) {
        if (props.selectFunctionControl !== origSelect) {
          origSelect = props.selectFunctionControl;
          wrappedSelect = function (arg) {
            dcordSelected = isDcordArg(arg);
            log("selectFunctionControl(" + (arg && typeof arg === "object" ? arg.id : String(arg)) + ") dcordSelected=" + dcordSelected);
            return origSelect.apply(this, arguments);
          };
        }
        next = next || shallowCopy(props);
        next.selectFunctionControl = wrappedSelect;
      }
      if (typeof props.deselectFunctionControl === "function" && props.deselectFunctionControl !== wrappedDeselect) {
        if (props.deselectFunctionControl !== origDeselect) {
          origDeselect = props.deselectFunctionControl;
          wrappedDeselect = function () {
            if (dcordSelected) log("deselectFunctionControl()");
            dcordSelected = false;
            return origDeselect.apply(this, arguments);
          };
        }
        next = next || shallowCopy(props);
        next.deselectFunctionControl = wrappedDeselect;
      }
      // Only needed when the store could not be patched; otherwise a stale flag
      // would reopen the popup after Control Center resets its selection.
      if (!loggedStateInject && dcordSelected && !props.selectedFunctionControl) {
        next = next || shallowCopy(props);
        next.selectedFunctionControl = dcordEntry;
        log("supplied selectedFunctionControl=dcord");
      }
    }

    if (Array.isArray(props.controls)) {
      var patchedC = withDcordControl(props.controls);
      if (patchedC !== props.controls) {
        next = next || shallowCopy(props);
        next.controls = patchedC;
      }
    }
    return next || props;
  }

  // While Customize is open, strip Dcord from everything the bar can save.
  function withoutDcord(props) {
    var next = null;
    var keys = ["unfilteredFunctionControls", "functionControls", "visibleControls", "customControls", "controls"];
    var keep = function (c) { return c !== CONTROL_ID && !(c && c.id === CONTROL_ID); };
    for (var i = 0; i < keys.length; i++) {
      var list = props[keys[i]];
      if (!Array.isArray(list) || list.every(keep)) continue;
      next = next || shallowCopy(props);
      next[keys[i]] = list.filter(keep);
    }
    return next || props;
  }

  function wrapJsx(original) {
    var wrapped = function (type, props) {
      var nextProps = props;
      try {
        nextProps = interceptElement(type, props);
      } catch (e) {}
      if (nextProps === props) return original.apply(this, arguments);
      var args = Array.prototype.slice.call(arguments);
      args[1] = nextProps;
      return original.apply(this, args);
    };
    wrapped.__dcordWrapped = true;
    return wrapped;
  }

  var wrappedCount = 0;
  var jsxCaches = [];
  if (g.base_dll && g.base_dll.c) jsxCaches.push(g.base_dll.c);
  if (g.__dcordRequire && g.__dcordRequire.c) jsxCaches.push(g.__dcordRequire.c);
  for (var c = 0; c < jsxCaches.length; c++) {
    var cache = jsxCaches[c];
    var ids = ownKeys(cache);
    for (var i = 0; i < ids.length; i++) {
      try {
        var ex = cache[ids[i]] && cache[ids[i]].exports;
        if (!ex || typeof ex.jsx !== "function" || typeof ex.jsxs !== "function") continue;
        if (!ex.jsx.__dcordWrapped) {
          ex.jsx = wrapJsx(ex.jsx);
          if (ex.jsx.__dcordWrapped) wrappedCount++;
        }
        if (!ex.jsxs.__dcordWrapped) {
          ex.jsxs = wrapJsx(ex.jsxs);
          if (ex.jsxs.__dcordWrapped) wrappedCount++;
        }
      } catch (e) {}
    }
  }
  try {
    if (typeof React.createElement === "function" && !React.createElement.__dcordWrapped) {
      React.createElement = wrapJsx(React.createElement);
      if (React.createElement.__dcordWrapped) wrappedCount++;
    }
  } catch (e) {}

  // Pre-scan FunctionControl and Redux store once at startup.
  findFunctionControl();
  scanForStore();

  g.__dcordPanel = {
    DcordControl: DcordControl,
    DcordMenu: DcordMenu,
    state: state,
    nav: nav,
    ui: ui,
    pull: pull,
    wrapStore: wrapStore,
    getControlButton: function () { return ControlButton; },
    getFunctionControl: findFunctionControl
  };

  log("panel active (wrapped=" + wrappedCount + " req=" + (g.__dcordRequire ? "yes" : "no") + " cap=" + (g.__dcordCapture || "none") + " FC=" + (FunctionControlComp ? "ready" : "lazy") + ")");
})(typeof globalThis !== "undefined" ? globalThis : this);
