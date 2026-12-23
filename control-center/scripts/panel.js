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

  // ---- Model: the call, its people and the rooms come from the core; messages are still samples ----
  var W = 682, W_VOICE = 701, W_CHAT = 1177;
  var QUALITY = ["720p \u00b7 30 fps", "720p \u00b7 60 fps", "1080p \u00b7 30 fps", "1080p \u00b7 60 fps"];
  var REPLIES = { general: ["Ready!", "5 min", "Next game"], clips: ["On it!", "Nice!", "One sec"] };
  var CHANNELS = ["general", "clips"];

  function roomById(id) {
    for (var i = 0; i < state.rooms.length; i++) if (state.rooms[i].id === id) return state.rooms[i];
    return null;
  }
  function here() { return { id: state.room, name: state.name || "Voice call", server: state.server_name, guild: state.guild, icon: state.icon }; }
  function inRoom(r) { return state.connected && state.room === r.id; }
  function isLive(r) { return r.count > 0 || inRoom(r); }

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
    connected: false, joining: false, muted: false, deaf: false, live: false,
    loaded: false, ready: false, rooms: [], roomsTotal: 0, roomsLive: 0, error: "",
    volume: 100, gain: 80, headset: 100, input: 0, output: 0, callMode: 0,
    open: 0, hold: 3, card: 1, cardPos: 1, badgePos: 1,
    dm: true, server: 1, gaming: true, quiet: 0, quality: 0, status: 0,
    room: "", guild: "", icon: "", name: "", server_name: "", target: null,
    channel: "general", unread: { general: 2, clips: 1 },
    joinedAt: 0,
    people: [],
    messages: {
      general: [["Nova", "2:36 PM", "One more round?"], ["Rin", "2:37 PM", "I\u2019m in"], ["Nova", "2:38 PM", "Kai, you ready?"]],
      clips: [["Rin", "2:33 PM", "Did you save that last play?"], ["Kai", "2:35 PM", "Uploading it now."], ["Rin", "2:38 PM", "Send it here!"]]
    }
  };
  var nav = { view: "home", cursor: "rooms", top: 0, ids: [], order: "", refocus: false, stack: [], picker: null, pickerOpen: false, pickerRun: 0, visit: 0, server: "" };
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

  function talking() {
    if (!state.connected || state.deaf) return false;
    for (var i = 0; i < state.people.length; i++) if (state.people[i].talking) return true;
    return false;
  }

  // ---- Core API: the app's own local HTTP interface ----
  var CORE = "http://127.0.0.1:9041", key = "";
  g.__dcordKey = function (text) { key = /^[0-9a-f]{64}$/.test(text) ? text : ""; };
  // done(status, data, text); status 0: no answer.
  function api(method, path, body, done, again) {
    if (!key) try { console.log("[dcord] key"); } catch (e) {} // answered before this returns
    var over = false, x = null, timer = 0;
    function end(status) {
      if (over) return;
      over = true;
      clearTimeout(timer);
      if (status === 403) { // refused before doing anything: the core restarted and has a new key
        key = "";
        if (!again) return api(method, path, body, done, true);
      }
      var text = "", data = null;
      try { text = status ? String(x.responseText) : ""; data = JSON.parse(text); } catch (e) {}
      try { if (done) done(status, data, text); } catch (e) { log("api " + path + ": " + e); }
    }
    if (!key || !g.XMLHttpRequest) return end(0);
    try {
      x = new g.XMLHttpRequest();
      x.onreadystatechange = function () { if (x.readyState === 4) end(x.status); };
      x.onerror = function () { end(0); };
      x.open(method, CORE + path);
      x.setRequestHeader("X-Discord-Native", "1");
      x.setRequestHeader("X-Dcord-Menu", "1");
      x.setRequestHeader("X-Core-Key", key);
      if (body) x.setRequestHeader("Content-Type", "application/json");
      timer = setTimeout(function () { end(0); try { x.abort(); } catch (e) {} }, 10000);
      x.send(body ? JSON.stringify(body) : null);
    } catch (e) { log("api " + path + ": " + e); end(0); }
  }

  // Values the core does not know yet: a slider that is still moving, and a status that
  // Discord has not confirmed.
  var later = {}, statusAt = 0;
  function fresh(id) { return !!later[id] || (id === "status" && Date.now() - statusAt < 8000); }

  function apply(d) {
    var c = d.call, p = d.prefs || {};
    var had = state.connected;
    state.loaded = true;
    state.ready = d.ready === true;
    state.connected = !!c.channel && c.state !== "idle" && c.state !== "error";
    state.joining = state.connected && c.state !== "connected";
    state.muted = c.mute === true || c.system_mute === true;
    state.deaf = c.deaf === true;
    state.live = state.connected && (c.live === "live" || c.live === "starting");
    state.room = state.connected ? c.channel : "";
    state.guild = state.connected ? c.guild || "" : "";
    state.icon = state.connected ? c.icon || "" : "";
    state.name = c.name;
    state.server_name = c.server || (state.connected ? "Direct call" : "");
    state.joinedAt = c.since_ms || 0;
    var old = {};
    state.people.forEach(function (q) { old[q.id] = q; });
    state.people = c.people.filter(function (q) { return !q.self; }).map(function (q) {
      var keep = fresh(q.id) && old[q.id];
      return { id: q.id, name: q.name, avatar: q.avatar, talking: c.speaking.indexOf(q.id) >= 0, micOff: q.mute || q.deaf,
        volume: keep ? keep.volume : q.volume, muted: q.silenced };
    });
    state.roomsTotal = d.rooms_total;
    state.roomsLive = d.rooms_live;
    var first = d.rooms && !state.rooms.length;
    if (d.rooms) state.rooms = d.rooms.map(function (q) {
      return { id: q.channel, guild: q.guild, name: q.name, server: q.server, names: q.names, count: q.count, owned: q.owned, icon: (d.icons || {})[q.guild || q.channel] || "", faces: q.faces || [] };
    });
    if (first && state.rooms.length && nav.view === "rooms" && nav.cursor === "back") nav.cursor = startRoom();
    for (var id in PREFS) {
      if (typeof p[PREFS[id][0]] === "number" && !fresh(id)) state[id] = p[PREFS[id][0]] * PREFS[id][1];
    }
    if (join.room && c.state === "error") joinFailed(c.error);
    else if (had && c.state === "error") state.error = c.error || "The call ended."; // also a join that failed while connecting
    else if (join.room && state.room === join.room.id) joined();
    if (!state.connected && !(join.room && nav.view === "switch")) leaveCallPages(); // between two calls there may be none
  }
  // A call that ended has no pages left, not even behind Circle.
  var CALL_PAGES = { voice: 1, leave: 1, live: 1, "switch": 1 };
  function leaveCallPages() {
    nav.stack = nav.stack.filter(function (at) { return !CALL_PAGES[at[0]]; });
    if (nav.view === "switch") goBack(true);
    else if (CALL_PAGES[nav.view]) goHome(true);
  }
  // Setting -> the core's name for it, and what one of its steps is worth here.
  var PREFS = { gain: ["mic_gain", 20], volume: ["call_volume", 20], headset: ["headset_volume", 10], quality: ["golive_quality", 1] };

  var ROOM_PAGES = { rooms: 1, server: 1, "switch": 1 };
  // One GET at a time. An answer from before or during a change here is dropped, and asked again.
  var asking = false, more = false, posting = 0, era = 0;
  function sync() {
    if (!ui.open || core.up === false) return; // nobody is looking, or nobody answers
    more = true;
    if (asking || posting) return;
    asking = true;
    more = false;
    var now = era;
    api("GET", "/api/menu" + (ROOM_PAGES[nav.view] ? "?rooms=1" : ""), null, function (status, d) {
      asking = false;
      if (now !== era) return sync();
      if (join.room && Date.now() > join.until) joinFailed();
      if (status === 200 && d && d.call) apply(d);
      emit();
      if (more) sync();
    });
  }
  function act(path, body, done) {
    var visit = nav.visit;
    state.error = "";
    posting++;
    era++;
    api("POST", path, body, function (status, d, text) {
      var ok = status >= 200 && status < 300;
      posting--;
      if (!ok && ui.open) {
        if (path === "/api/status") statusAt = 0;
        if (visit === nav.visit) state.error = status === 409 || status === 400 ? text : "Dcord did not answer. Try again.";
        log("post " + path + " " + status);
      }
      if (done) done(ok);
      sync();
    });
  }
  // Held Left or Right changes a level many times a second: send only where it stops.
  function save(id, path, body) {
    clearTimeout(later[id]);
    later[id] = setTimeout(function () { later[id] = 0; act(path, body); }, 250);
  }

  function micOff() { return state.muted || state.deaf; }

  function openView(view, focus) {
    nav.picker = null;
    var seen = -1;
    for (var i = 0; i < nav.stack.length; i++) {
      if (nav.stack[i][0] === view) { seen = i; break; }
    }
    if (seen >= 0) nav.stack.splice(seen);
    else if (nav.view !== view) nav.stack.push([nav.view, nav.cursor, nav.top]);
    nav.view = view;
    nav.cursor = focus;
    nav.top = 0;
    nav.visit++;
    state.error = "";
    if (view === "chat") state.unread[state.channel] = 0;
    emit();
    if (ROOM_PAGES[view]) sync();
  }

  function goHome(keepError) {
    clearTimeout(shutTimer);
    nav.picker = null;
    nav.pickerOpen = false;
    nav.pickerRun++; // late events of an open list are for nobody
    nav.visit++;
    if (!keepError) state.error = "";
    nav.stack = [];
    nav.view = "home";
    nav.cursor = state.connected ? "voice" : "rooms";
    emit();
  }

  // Joined only when the core names that room: during a switch it still names the old one.
  var join = { room: null, until: 0, visit: 0 };
  function enterRoom(r) {
    if (join.room || !r) return;
    var mine = join = { room: r, until: Date.now() + 20000, visit: nav.visit };
    act("/api/menu/join", { guild: r.guild, channel: r.id }, function (ok) {
      if (!ok && join === mine && mine.room) joinFailed(state.error);
    });
    emit();
  }
  function joinFailed(why) {
    var here = join.visit === nav.visit;
    join.room = null;
    if (here && nav.view === "switch") goBack();
    if (here) state.error = why || "Could not join.";
    emit();
  }
  // Circle in a call you just joined leads home, never to a stale Join or Switch page.
  function joined() {
    var here = join.visit === nav.visit;
    join.room = null;
    if (!here) return; // they went elsewhere meanwhile
    nav.stack = [["home", "voice"]];
    nav.view = "voice";
    nav.cursor = "mic";
    nav.top = 0;
    nav.visit++;
  }

  // Rooms lists the live rooms, the group calls and the servers; a server's page lists its voice channels.
  function servers() {
    var list = [], byId = {};
    state.rooms.forEach(function (q) {
      if (!q.guild) return;
      var s = byId[q.guild];
      if (!s) list.push(s = byId[q.guild] = { id: q.guild, name: q.server, owned: q.owned, icon: q.icon, live: 0, rooms: [] });
      s.rooms.push(q);
      if (isLive(q)) s.live++;
    });
    // Your own first, then those with somebody in a call.
    return list.sort(function (a, b) {
      return (b.owned ? 1 : 0) - (a.owned ? 1 : 0) || (b.live ? 1 : 0) - (a.live ? 1 : 0) || a.name.toLowerCase().localeCompare(b.name.toLowerCase()) || (a.id < b.id ? -1 : 1);
    });
  }
  function serverById(id) { return servers().filter(function (s) { return s.id === id; })[0] || null; }
  // What the open page lists: { id, section, server or room }.
  function roomItems() {
    var items = [];
    function add(section) { return function (q) { items.push({ id: "room-" + q.id, section: section, room: q }); }; }
    if (nav.view === "server") {
      var s = serverById(nav.server), all = s ? s.rooms : [];
      all.filter(isLive).forEach(add("Live now"));
      all.filter(function (q) { return !isLive(q); }).forEach(add("Voice channels"));
      return items;
    }
    state.rooms.filter(function (q) { return q.guild && isLive(q); }).forEach(add("Live now"));
    state.rooms.filter(function (q) { return !q.guild; }).forEach(add("Group calls"));
    servers().forEach(function (q) { items.push({ id: "server-" + q.id, section: "Servers", server: q }); });
    return items;
  }
  function firstRoom() {
    var view = nav.view;
    if (view !== "server") nav.view = "rooms";
    var items = roomItems();
    nav.view = view;
    return items.length ? items[0].id : "back";
  }
  // Your call, when it is listed (one with a single friend is not).
  function startRoom() { return state.connected && roomById(state.room) ? "room-" + state.room : firstRoom(); }
  function openServer(id) {
    var s = serverById(id);
    if (!s) return;
    nav.server = id;
    var live = s.rooms.filter(isLive);
    openView("server", "room-" + (state.connected && state.guild === id && roomById(state.room) ? state.room : (live[0] || s.rooms[0]).id));
  }

  function pickRoom(id) {
    var r = roomById(id);
    if (!r) return;
    if (!state.connected) return enterRoom(r);
    if (state.room === id) return openView("voice", "mic");
    state.target = r;
    openView("switch", "cancel");
  }

  // Returns false on the home view, where Circle should close the menu.
  function goBack(keepError) {
    if (nav.picker) {
      if (nav.pickerOpen) shutPicker(); else closePicker();
      return true;
    }
    var last = nav.stack.pop();
    if (!last) return false;
    if (!keepError) state.error = "";
    nav.visit++;
    nav.view = last[0];
    nav.cursor = last[1];
    nav.top = last[2] || 0;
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
    if (who) {
      who.volume = Math.max(0, Math.min(200, who.volume + delta * 5));
      save(id, "/api/voice/person", { user: id, volume: who.volume });
    } else {
      state[id] = Math.max(0, Math.min(SETTINGS[id].max, state[id] + delta * SETTINGS[id].max / 10));
      if (PREFS[id]) save(id, "/api/prefs", pref(id));
    }
    emit();
  }
  function pref(id) {
    var body = {};
    body[PREFS[id][0]] = Math.round(state[id] / PREFS[id][1]);
    return body;
  }

  function choose(id, at) {
    state[id] = at;
    if (PREFS[id]) act("/api/prefs", pref(id));
    if (id === "status") {
      statusAt = Date.now();
      act("/api/status", { status: ["online", "idle", "dnd", "invisible"][at] });
    }
    emit();
  }
  function openPicker(id) {
    if (id === "quality" && state.live) return;
    if (nav.picker) return; // the last list is still closing
    clearTimeout(shutTimer);
    if (hasPicker() && refs[id] && RN.findNodeHandle(refs[id])) { nav.picker = id; nav.pickerOpen = true; nav.pickerRun++; }
    else choose(id, (state[id] + 1) % SETTINGS[id].names.length);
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
    if (who) {
      who.muted = !who.muted;
      act("/api/voice/person", { user: id, muted: who.muted });
      return emit();
    }
    switch (id) {
      case "back": case "cancel": goBack(); return;
      case "voice":
        if (state.connected) return openView("voice", "mic");
        return openView("rooms", firstRoom());
      case "rooms": return openView("rooms", startRoom());
      case "switch": return enterRoom(state.target);
      case "live":
        if (state.live) { state.live = false; act("/api/voice/broadcast", { on: false }); break; }
        return openView("live", state.connected ? "broadcast" : "rooms");
      case "settings": return openView("settings", "set-voice");
      case "chat": return openView("chat", "reply0");
      case "leave": return openView("leave", "cancel");
      case "mic":
        if (state.deaf) { state.deaf = false; state.muted = false; }
        else state.muted = !state.muted;
        act("/api/voice/set", { mute: state.muted, deaf: state.deaf });
        break;
      case "ears":
        state.deaf = !state.deaf;
        act("/api/voice/set", { deaf: state.deaf });
        break;
      case "exit":
        state.connected = state.muted = state.deaf = state.live = false;
        goHome();
        act("/api/voice/leave", {});
        return;
      case "broadcast":
        state.live = true;
        goBack();
        act("/api/voice/broadcast", { on: true });
        return;
      case "alerts": // the channel's bell; turning it back on restores the old choice
        if (state.server) { state.serverOn = state.server; state.server = 0; }
        else state.server = state.serverOn || 1;
        break;
      case "combo": break;
      case "again": pull(); return;
      case "general": case "clips":
        state.channel = id;
        state.unread[id] = 0;
        break;
      default:
        if (id.indexOf("room-") === 0) return pickRoom(id.slice(5));
        if (id.indexOf("server-") === 0) return openServer(id.slice(7));
        if (PAGES[id]) return openView(id, PAGES[id].rows[0]);
        if (SETTINGS[id] && SETTINGS[id].names) return openPicker(id);
        if (typeof state[id] === "boolean") { state[id] = !state[id]; break; }
        if (id.indexOf("reply") === 0) return send(REPLIES[state.channel][Number(id.slice(5))]);
    }
    emit();
  }

  // Rows on screen at once: the popup is 810 high at most, and longer lists move under the focus.
  var PEOPLE_ROWS = 3;
  function roomRows(sections) { return sections > 2 ? 5 : 6; } // three headings take the place of a row
  function sectionsOf(items) {
    var names = [];
    items.forEach(function (q) { if (names.indexOf(q.section) < 0) names.push(q.section); });
    return names;
  }
  // The rows around the focused one, and key handlers that move the list at its edges.
  function windowed(all, size, idOf) {
    var at = -1, i;
    for (i = 0; i < all.length; i++) if (idOf(all[i]) === nav.cursor) at = i;
    var top = Math.max(0, Math.min(nav.top, all.length - size));
    var was = nav.ids.indexOf(nav.cursor);
    if (at < 0 && was >= 0 && all.length) { // its row is gone: the one in its place
      at = Math.min(was, all.length - 1);
      nav.cursor = idOf(all[at]);
    }
    if (at >= 0) top = Math.max(at - size + 1, Math.min(at, top));
    nav.ids = all.map(idOf);
    nav.top = top;
    function move(to, by) {
      return consume(function () { nav.top = top + by; nav.cursor = idOf(all[to]); emit(); });
    }
    return all.slice(top, top + size).map(function (item, n) {
      var here = top + n, keys = {};
      if (n === size - 1 && here + 1 < all.length) keys.onDownKeyDown = move(here + 1, 1);
      if (n === 0 && here > 0) keys.onUpKeyDown = move(here - 1, -1);
      return { item: item, keys: keys, at: here };
    });
  }

  function menuSize() {
    if (ui.broken) return {};
    var c = state.connected;
    if (PAGES[nav.view]) return { menuWidth: W, menuHeight: 215 + PAGES[nav.view].rows.length * 82 };
    switch (nav.view) {
      case "voice": return { menuWidth: W_VOICE, menuHeight: 582 + 70 * Math.max(1, Math.min(PEOPLE_ROWS, state.people.length)) };
      case "rooms": case "server":
        var items = roomItems(), n = sectionsOf(items).length;
        return { menuWidth: W, menuHeight: items.length ? 106 + n * 48 + Math.min(roomRows(n), items.length) * 96 : 300 };
      case "chat": return { menuWidth: W_CHAT, menuHeight: 635 };
      case "settings": return { menuWidth: W, menuHeight: 625 };
      case "live": return { menuWidth: W, menuHeight: c ? 475 : 285 };
      case "leave": case "switch": return { menuWidth: W, menuHeight: 463 };
      default: return { menuWidth: W, menuHeight: core.up === false ? 300 : (c ? 620 : 376) + (state.error ? 60 : 0) };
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
    if (!state.joinedAt || state.joining) return T("Connecting", 23, { color: DIM });
    var s = Math.max(0, Math.floor((Date.now() - state.joinedAt) / 1000));
    return T(Math.floor(s / 60) + ":" + (s % 60 < 10 ? "0" : "") + (s % 60), 25, { color: "#e1e5ed" });
  }

  function initial(name, size) {
    return V({ width: size, height: size, borderRadius: size / 2, alignItems: "center", justifyContent: "center", backgroundColor: "#4a5296" }, T((/^[\ud800-\udbff][\udc00-\udfff]|\S/.exec(name) || ["?"])[0].toUpperCase(), size > 60 ? 30 : 24));
  }
  function avatar(p, size) {
    var talking = p.talking, inner = size - (talking ? 8 : 0);
    return V({
      width: size, height: size, borderRadius: size / 2, alignItems: "center", justifyContent: "center",
      backgroundColor: talking ? "#40d678" : "transparent"
    }, p.avatar ? picture(p.avatar, inner) : initial(p.name, inner));
  }
  // Fetched and cut round by the core.
  function picture(file, size) {
    return h(RN.Image, { source: { uri: "/user/data/dcord/overlay/av/" + file + ".png" }, style: { width: size, height: size, borderRadius: size / 2 } });
  }
  function roomIcon(r, size) { return r.icon ? picture(r.icon, size) : initial(r.guild && r.server || r.name, size); }
  // Overlapping pictures, and how many more there are.
  function faces(people, show, size, total) {
    var out = people.slice(0, show).map(function (p, i) {
      return h(RN.View, { key: i, style: { marginLeft: i ? -Math.round(size / 5.6) : 0 } }, avatar(p, size));
    });
    return V(ROW, out, total > out.length ? T((out.length ? "+" : "") + (total - out.length), 23, { color: DIM, marginLeft: 10 }) : null);
  }


  function status() {
    var text = core.up === false ? "Offline" : !state.connected ? SETTINGS.status.names[state.status] : state.joining ? "Connecting" : state.live ? "Live" : state.deaf ? "Deafened" : state.muted ? "Muted" : "Connected";
    return V(ROW, P("status-" + statusBadge(), 18, { marginRight: 13 }),
      T(text, 25, { color: "#e1e5ed" }));
  }

  function header(title, after, back, height, margin, art) {
    return V(mix(ROW, { height: height || 85, marginHorizontal: margin === undefined ? 29 : margin, borderBottomWidth: 1, borderColor: "#ffffff27" }),
      back ? tap("back", "Back", { width: 48, height: 48, marginLeft: -8, marginRight: 8, alignItems: "center", justifyContent: "center" }, null, P("back", 34)) : null,
      art ? V({ marginRight: 16 }, art) : P("dcord", 58, { marginRight: 16 }), V({ flex: 1 }, T(title, 31)), after ? V({ marginLeft: 16 }, after) : null);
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
    r = r || here();
    return V(mix(ROW, { height: height || 108, paddingHorizontal: 30 }), roomIcon(r, 72),
      V({ marginLeft: 22, flex: 1 }, T(r.name, 32), T(r.server, 23, { color: DIM })));
  }

  function note(text) {
    return h(RN.Text, { style: { color: "#bec4d0", fontSize: font(23), marginHorizontal: 37, marginTop: 20 } }, text);
  }

  function pad() {
    return h.apply(null, [RN.View, { style: { paddingHorizontal: 14, paddingTop: 9 } }].concat(Array.prototype.slice.call(arguments)));
  }

  function micRow() { return [micOff() ? "muted" : "mic", micOff() ? "Unmute" : "Mute"]; }

  function home() {
    if (core.up === false) return [header("Dcord", status()), note("Dcord is not running. Open the Dcord app to start it."), pad(primary("again", "Check Again"))];
    var count = state.unread.general + state.unread.clips;
    var badge = count
      ? V({ minWidth: 44, height: 38, borderRadius: 19, paddingHorizontal: 12, alignItems: "center", justifyContent: "center", backgroundColor: "#5062cd" }, T(String(count), 24))
      : null;
    var top;
    var rooms = row("rooms", "rooms", "Rooms", T(state.loaded ? state.roomsLive + " live" : "", 23, { color: DIM }), state.connected ? toMute("up") : null, 84);
    if (state.connected) {
      var call = here();
      top = [tap("voice", call.name + ", " + call.server, mix(ROW, { height: 122, paddingHorizontal: 20 }), toMute("down"),
        roomIcon(call, 82), V({ marginLeft: 27, marginRight: 16, flex: 1 }, T(call.name, 30), T(call.server, 23, { color: DIM })), faces(state.people, 4, 62, state.people.length)),
        h(RN.View, { key: "actions" }, callTiles()),
        rooms];
    } else top = [rooms];
    return [header("Dcord", status()),
      pad(top, row("chat", "chat", "Messages", badge, null, 84), row("settings", "settings", "Settings", null, null, 84, true)), state.error ? note(state.error) : null];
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

  function personRow(p, keys, first) {
    return tap(p.id, p.name + " volume " + p.volume + "%, " + (p.muted ? "muted" : "on"), mix(ROW, { height: 70, paddingLeft: 20, paddingRight: 14 }),
      mix(slideKeys(function (d) { adjust(p.id, d); }, first), keys),
      avatar(p, 56), V(mix(ROW, { width: 132, marginLeft: 16 }), T(p.name, 26, { flexShrink: 1 }), p.micOff ? P("muted", 24, { marginLeft: 8 }) : null),
      track(p.volume, p.muted), percent(p.volume), P(p.muted ? "speaker-off" : "speaker", 32, { marginLeft: 22 }));
  }

  function levelRow(id, glyph, text, width) {
    var max = SETTINGS[id].max;
    return tap(id, text + " " + state[id] + "%", mix(ROW, width ? { height: 82, paddingHorizontal: 20 } : { height: 70, paddingLeft: 16, paddingRight: 14 }),
      mix(slideKeys(function (d) { adjust(id, d); }, !width && id === "volume" && !state.people.length), { onPress: function () {} }),
      glyph ? P(glyph, 32, { marginRight: 16 }) : null, T(text, width ? 30 : 26, { width: width || 158 }), track(state[id], false, max), percent(state[id]));
  }

  function voice() {
    var people = windowed(state.people, PEOPLE_ROWS, function (p) { return p.id; }).map(function (w) { return personRow(w.item, w.keys, w.at === 0); });
    if (!people.length) people = V({ height: 70, justifyContent: "center", paddingHorizontal: 20 }, T("Nobody else is here yet", 26, { color: DIM }));
    return [
      header("Voice Chat", state.error ? T(state.error, 23, { color: "#ff9292" }) : V(ROW, talking() ? h(Wave, {}) : null, V({ width: 10 }), h(Duration, {})), true, 72),
      identity(94),
      V({ paddingHorizontal: 15 }, callTiles()),
      hr({ marginHorizontal: 14, marginTop: 12 }),
      V({ paddingHorizontal: 14, paddingVertical: 6 }, people),
      hr({ marginHorizontal: 14 }),
      pad(levelRow("volume", "speaker", "Call Volume"), levelRow("gain", "mic", "Mic Volume"),
        row("chat", "chat", "Messages", P("next", 34), null, 82, true))
    ];
  }

  function listRow(id, label, icon, title, sub, after, keys, last) {
    return tap(id, label, mix(ROW, { height: 96, paddingHorizontal: 20 }), keys,
      V({ width: 56, marginRight: 20, alignItems: "center" }, icon),
      V({ flex: 1 }, T(title, 30), typeof sub === "string" ? T(sub, 23, { color: DIM }) : sub),
      after ? V({ marginLeft: 16 }, after) : null,
      last ? null : hr({ position: "absolute", left: 96, right: 16, bottom: 0 }));
  }
  function roomRow(q, keys, last) {
    var mine = inRoom(q), who = q.names || (mine ? "You" : "Empty");
    if (nav.view === "rooms" && q.guild) who = q.server + "  \u00b7  " + who;
    return listRow("room-" + q.id, q.name + ", " + who, !q.guild ? q.icon ? picture(q.icon, 56) : P("headset", 36) : nav.view === "rooms" ? roomIcon(q, 56) : P(mine ? "rooms-green" : "rooms", 36), q.name,
      mine ? V(ROW, T("In call", 23, { color: GREEN, marginRight: 9 }), V({ flex: 1 }, T("\u00b7  " + who, 23, { color: DIM }))) : who,
      isLive(q) ? faces(q.faces, 3, 40, q.count - (mine ? 1 : 0)) : null, keys, last);
  }
  function serverRow(q, keys, last) {
    var mine = state.connected && state.guild === q.id, n = q.rooms.length;
    var sub = n + (n === 1 ? " voice channel" : " voice channels");
    return listRow("server-" + q.id, q.name + ", " + sub + (q.live ? ", " + q.live + " live" : ""), roomIcon({ icon: q.icon, name: q.name }, 56), q.name, sub,
      V(ROW, mine || q.live ? T(mine ? "In call" : q.live + " live", 23, { color: GREEN, marginRight: 14 }) : null, P("next", 34)), keys, last);
  }

  function roomList(title, art) {
    var out = [], was = null, items = roomItems(), list = windowed(items, roomRows(sectionsOf(items).length), function (q) { return q.id; });
    list.forEach(function (w, i) {
      var q = w.item, last = i === list.length - 1;
      if (q.section !== was) out.push(h(RN.View, { key: q.section, style: { height: 48, justifyContent: "flex-end", paddingHorizontal: 20, paddingBottom: 6 } },
        T(q.section, 23, { color: q.section === "Live now" ? GREEN : DIM })));
      was = q.section;
      out.push(q.server ? serverRow(q.server, w.keys, last) : roomRow(q.room, w.keys, last));
    });
    // A row that moved to another place keeps its highlight here but loses the real focus.
    var order = list.map(function (w) { return w.item.section + w.item.id; }).join();
    if (order !== nav.order) nav.refocus = true;
    nav.order = order;
    if (!list.length) out = [note(state.ready ? "No voice channels to join." : "Loading rooms\u2026")];
    return [header(title, join.room ? T("Joining\u2026", 23, { color: DIM }) : state.error ? T(state.error, 23, { color: "#ff9292" }) : null, true, 0, undefined, art), pad(out)];
  }
  function rooms() { return roomList("Rooms"); }
  function server() {
    var s = serverById(nav.server);
    return roomList(s ? s.name : "Server", s && roomIcon({ icon: s.icon, name: s.name }, 52));
  }

  // Square jumps to the next section of the list, and from the last one to the top.
  function jumpRooms() {
    var items = roomItems(), names = sectionsOf(items);
    var here = items.filter(function (q) { return q.id === nav.cursor; })[0];
    var next = names[(here ? names.indexOf(here.section) + 1 : 0) % names.length];
    for (var i = 0; i < items.length; i++) {
      if (items[i].section !== next) continue;
      nav.cursor = items[i].id;
      nav.top = i; // its section starts the page
      return emit();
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
        if (typeof at === "number" && at >= 0 && at < SETTINGS[id].names.length) choose(id, at);
        shutPicker();
      }),
      onRequestClose: mine(shutPicker),
      onClose: mine(closePicker)
    });
  }

  function help() { return state.error ? note(state.error) : SETTINGS[nav.cursor] ? note(SETTINGS[nav.cursor].help) : null; }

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
      note(state.quality ? "Higher quality may need Discord Nitro." : "Share your game with everyone in " + here().name + ".")];
  }

  function leave() {
    return [header("Leave Voice Chat", null, true), identity(),
      note(state.live ? "Leaving also ends your stream." : "You can join again from Rooms."),
      pad(primary("cancel", "Stay"), primary("exit", "Leave", true))];
  }

  function switchCall() {
    return [header("Switch calls?", null, true), identity(0, state.target),
      note("You will leave " + here().name + (state.live ? " and your stream will end." : ".")),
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
      ref: function (node) { refs.compose = node; },
      onFocus: function () { focused = nav.cursor = "compose"; },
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
      ? [tap("voice", "Voice Connected", mix(ROW, { flex: 1, height: 48 }), null, talking() ? h(Wave, {}) : null, T("Voice Connected", 23, { color: "#5ce698", marginLeft: 8 })),
        tap("mic", micRow()[1], small, null, P(micRow()[0], 30)), tap("leave", "Leave call", small, null, P("leave", 30))]
      : [tap("rooms", "Rooms", mix(ROW, { flex: 1, height: 48 }), null, P("rooms", 30, { marginHorizontal: 10 }), T("Rooms", 23))];
    return V({ flex: 1, flexDirection: "row", padding: 28 },
      V({ width: 380, paddingRight: 26, borderRightWidth: 1, borderColor: "#ffffff27" },
        header("Dcord", null, true, 67, 0),
        T("Night Shift", 23, { color: DIM, marginLeft: 12, marginTop: 20, marginBottom: 14 }),
        channels,
        spacer(),
        V(mix(ROW, { paddingTop: 14, borderTopWidth: 1, borderColor: "#ffffff25" }), foot)),
      V({ flex: 1, paddingLeft: 30 },
        V(mix(ROW, { height: 67, borderBottomWidth: 1, borderColor: "#ffffff27" }), P("hash", 34, { marginRight: 18 }), T(state.channel, 29), spacer(),
          tap("alerts", "Message alerts " + (state.server ? "on" : "off"), small, null, P(state.server ? "bell" : "off", 34))),
        V({ flex: 1, justifyContent: "flex-end", overflow: "hidden", paddingBottom: 12 }, feed),
        V({ flexDirection: "row" }, quick),
        h(Composer, {})));
  }

  var VIEWS = { home: home, voice: voice, rooms: rooms, server: server, chat: chat, settings: settings, live: live, leave: leave, "switch": switchCall };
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
    React.useEffect(function () {
      ui.open = true;
      return function () { ui.open = false; era++; join.room = null; goHome(); };
    }, []);
    // Runs whenever rows can appear or disappear. The second attempt covers the
    // popup's open animation and only acts if nothing took focus.
    React.useEffect(function () {
      if (nav.picker) return; // Sony's list has the focus
      if (focused === "compose" && refs.compose) return; // typing goes on when a call ends
      focused = null;
      var a = setTimeout(function () { focusItem(nav.cursor); }, 0);
      var b = setTimeout(function () { if (focused === null) focusItem(nav.cursor); }, 260);
      return function () { clearTimeout(a); clearTimeout(b); };
    }, [view, state.connected, nav.picker, core.up]);
    // Lists change under the focus: the focus follows the cursor.
    React.useEffect(function () {
      if (!nav.picker && focused !== null && (focused !== nav.cursor || nav.refocus)) focusItem(nav.cursor);
      else if (!nav.picker && !refs[nav.cursor]) focusItem(nav.cursor);
      nav.refocus = false;
    });
    // Every second while the menu is open.
    React.useEffect(function () {
      sync();
      var t = setInterval(function () { sync(); }, 1000);
      return function () { clearInterval(t); };
    }, []);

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
        if (nav.view !== "rooms" && nav.view !== "server") return true;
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
      : [entry("rooms", "Open Dcord to join a call")] });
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
    if (!up) {
      era++; // an answer still on its way is history
      key = "";
      join.room = null;
      state.connected = state.joining = state.muted = state.deaf = state.loaded = state.ready = state.live = false;
      state.rooms = [];
      state.people = [];
      if (nav.view !== "home") goHome();
      state.error = "";
    }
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
    var now = [status < 0 || fresh("status") ? state.status : status, state.connected, state.muted, state.deaf, state.live];
    if (!ui.open) { // the open menu has fuller answers of its own
      now[1] = /[cj]/.test(fields[1].charAt(0));
      now[2] = fields[2].charAt(0) === "m";
      now[3] = fields[2].charAt(0) === "d";
      now[4] = now[1] && !!fields[4];
    }
    if (now.join() !== [state.status, state.connected, state.muted, state.deaf, state.live].join()) {
      state.status = now[0]; state.connected = now[1]; state.muted = now[2]; state.deaf = now[3]; state.live = now[4];
      emit();
    }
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
    sync: sync,
    wrapStore: wrapStore,
    getControlButton: function () { return ControlButton; },
    getFunctionControl: findFunctionControl
  };

  log("panel active (wrapped=" + wrappedCount + " req=" + (g.__dcordRequire ? "yes" : "no") + " cap=" + (g.__dcordCapture || "none") + " FC=" + (FunctionControlComp ? "ready" : "lazy") + ")");
})(typeof globalThis !== "undefined" ? globalThis : this);
