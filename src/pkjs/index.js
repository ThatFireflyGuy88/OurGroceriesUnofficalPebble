var Clay = require('@rebble/clay');
var clay = new Clay(require('./config'), null, { autoHandleEvents: false });
var C = { LISTS: 1, OPEN: 2, TOGGLE: 3, CLEAR: 4, ROW: 5, END: 6, MSG: 7 };
var MAX = 60, lists = [], items = [], current = null, queue = [], sending = false;

function pump() {
  if (sending || !queue.length) return;
  sending = true;
  var next = function () { sending = false; queue.shift(); pump(); };
  Pebble.sendAppMessage(queue[0], next, next);
}
function push(msg) { queue.push(msg); pump(); }
// screen: 0 = lists, 1 = items (carried in COUNT)
function status(screen, text) { push({ CMD: C.MSG, COUNT: screen, TEXT: text }); }
function rows(screen, data) {
  data.slice(0, MAX).forEach(function (r, i) {
    push({ CMD: C.ROW, COUNT: screen, INDEX: i, TEXT: r.name.slice(0, 40), DONE: r.done ? 1 : 0 });
  });
  push({ CMD: C.END, COUNT: screen, INDEX: Math.min(data.length, MAX) });
}
// JavaScript version of the calls used from ljmerza/py-our-groceries (MIT)
var BASE = 'https://www.ourgroceries.com';
function request(screen, method, path, headers, body, done) {
  var x = new XMLHttpRequest();
  x.open(method, BASE + path);
  Object.keys(headers).forEach(function (k) { x.setRequestHeader(k, headers[k]); });
  x.timeout = 10000;
  x.onload = function () { done(x); };
  x.onerror = x.ontimeout = function () { status(screen, 'No connection'); };
  x.send(body);
}
function login(screen, then) {
  var email = localStorage.getItem('email'), password = localStorage.getItem('password');
  if (!email || !password) return status(screen, 'Open settings');
  var form = 'emailAddress=' + encodeURIComponent(email) + '&password=' + encodeURIComponent(password) + '&action=sign-in';
  request(screen, 'POST', '/sign-in', { 'Content-Type': 'application/x-www-form-urlencoded' }, form, function (x) {
    var m = /ourgroceries-auth=([^;,]+)/.exec(x.getResponseHeader('set-cookie') || '');
    if (!m) return status(screen, 'Login failed');
    var cookie = 'ourgroceries-auth=' + m[1];
    request(screen, 'GET', '/your-lists/', { Cookie: cookie }, null, function (page) {
      var team = /g_teamId = "(.*?)";/.exec(page.responseText);
      if (!team) return status(screen, 'No team ID');
      localStorage.setItem('cookie', cookie);
      localStorage.setItem('teamId', team[1]);
      then();
    });
  });
}
function command(screen, payload, ok, retried) {
  var cookie = localStorage.getItem('cookie');
  var again = function () { login(screen, function () { command(screen, payload, ok, true); }); };
  if (!cookie) return again();
  payload.teamId = localStorage.getItem('teamId');
  request(screen, 'POST', '/your-lists/', { Cookie: cookie, 'Content-Type': 'application/json' },
    JSON.stringify(payload), function (x) {
      if (x.status === 401 && !retried) return again();
      if (x.status < 200 || x.status > 299) return status(screen, 'Error ' + x.status);
      try { ok(JSON.parse(x.responseText)); } catch (e) { status(screen, 'Bad response'); }
    });
}
function loadLists() {
  command(0, { command: 'getOverview' }, function (res) {
    lists = res.shoppingLists.map(function (l) { return { id: l.id, name: l.name }; });
    rows(0, lists);
  });
}
function loadItems() {
  var id = current;
  command(1, { command: 'getList', listId: id }, function (res) {
    if (id !== current) return;
    items = res.list.items.map(function (i) {
      return { id: i.id, name: i.value, done: !!(i.crossedOff || i.crossedOffAt) };
    });
    items.sort(function (a, b) { return a.done - b.done; });
    rows(1, items);
  });
}
Pebble.addEventListener('ready', loadLists);
Pebble.addEventListener('appmessage', function (e) {
  var cmd = e.payload.CMD, i = e.payload.INDEX;
  if (cmd === C.LISTS) loadLists();
  if (cmd === C.OPEN && lists[i]) { current = lists[i].id; items = []; loadItems(); }
  if (cmd === C.TOGGLE && items[i]) {
    command(1, { command: 'setItemCrossedOff', listId: current, itemId: items[i].id, crossedOff: !items[i].done }, loadItems);
  }
  if (cmd === C.CLEAR && current) {
    command(1, { command: 'deleteAllCrossedOffItems', listId: current }, loadItems);
  }
});
Pebble.addEventListener('showConfiguration', function () { Pebble.openURL(clay.generateUrl()); });
Pebble.addEventListener('webviewclosed', function (e) {
  if (!e || !e.response) return;
  var s = clay.getSettings(e.response, false);
  localStorage.removeItem('clay-settings');
  localStorage.removeItem('cookie');
  localStorage.setItem('email', s.Email.value.trim());
  localStorage.setItem('password', s.Password.value);
  loadLists();
});
