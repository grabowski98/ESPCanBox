// Test of the page-independent logic of the web panel (web/app.js, object LOGIC).
// Run:  node tools/test_panel_logic.js     (from firmware/; Node only, no packages)
// tools/run_host_tests.sh runs it when Node is installed. Under Node app.js has no "document", so it
// returns right after its word tables and exports LOGIC; nothing of the page itself is executed here.
'use strict';
const fs = require('fs');
const path = require('path');
const web = path.join(__dirname, '..', 'web');
const L = require(path.join(web, 'app.js'));

let checks = 0, failed = 0;
function ok(cond, name) {
  checks++;
  if (!cond) { failed++; console.log('FAIL   panel_logic: ' + name); }
}
function eq(got, want, name) { ok(got === want, name + ' (got ' + JSON.stringify(got) + ', want ' + JSON.stringify(want) + ')'); }

// --- ID filter of the CAN preview: the device sends three hex digits
eq(L.idMatch('0E1', ''), true, 'empty filter shows every ID');
eq(L.idMatch('0E1', '0E1'), true, 'exact ID');
eq(L.idMatch('0E1', 'E1'), true, 'ID typed without the leading zero');
eq(L.idMatch('0E1', '0E'), true, 'ID being typed');
eq(L.idMatch('0F6', 'E1'), false, 'other ID');
eq(L.idMatch('1E1', '0E1'), false, 'three digits match one ID only');

// --- end of a live view
eq(L.atEnd(640, 360, 1000), true, 'at the end');
eq(L.atEnd(633, 360, 1000), true, 'within 8 px of the end');
eq(L.atEnd(600, 360, 1000), false, 'scrolled up');
eq(L.atEnd(0, 360, 200), true, 'content shorter than the view');

// --- auto-scroll of a live view
eq(L.follow(true, true, true), true, 'same size, at the end: follow');
eq(L.follow(true, true, false), false, 'same size, user scrolled up: stop following');
eq(L.follow(false, true, true), true, 'same size, user scrolled back to the end: follow again');
eq(L.follow(true, false, false), true, 'view resized while following: keep following');
eq(L.follow(false, false, true), false, 'view resized while reading older rows: stay there');

// --- key swap table signature
eq(L.mapSig([]), '', 'empty table');
eq(L.mapSig([['12', '15'], ['02', '13']]), L.mapSig([['02', '13'], ['12', '15']]), 'row order does not matter');
ok(L.mapSig([['12', '15']]) !== L.mapSig([['12', '16']]), 'different target, different signature');

// --- swap editor: when it is refilled from the device
const oldMap = L.mapSig([['12', '15']]);
const newMap = L.mapSig([['12', '16'], ['02', '13']]);
eq(L.editorReload(oldMap, oldMap, false), false, 'same table: nothing to do');
eq(L.editorReload(newMap, oldMap, false), true, 'table changed on the device (import, "map", late write): refill');
eq(L.editorReload(newMap, oldMap, true), false, 'unsaved rows of the user are never replaced');
// Save while the car needs the device: the first answers still carry the old table, the editor keeps the
// typed rows (editorSig = table seen at the time of the save); the refill comes with the stored table.
let editorSig = oldMap;
eq(L.editorReload(oldMap, editorSig, false), false, 'save queued, old table still reported: rows stay');
eq(L.editorReload(newMap, editorSig, false), true, 'write landed: editor follows the device');

// --- queued command confirmed by the state (volume, arming)
eq(L.wantState(40, 40, 0, 3000), 'done', 'value seen at once');
eq(L.wantState(30, 40, 500, 3000), 'wait', 'not yet, within the limit');
eq(L.wantState(30, 40, 3001, 3000), 'failed', 'skipped by the device');
eq(L.wantState(40, 40, 9999, 3000), 'done', 'seen late is still done');

// --- bounded list
const list = [];
for (let i = 0; i < 305; i++) L.pushKeep(list, i, 300);
eq(list.length, 300, 'list is bounded');
eq(list[0], 5, 'oldest items fall out');
eq(list[299], 304, 'newest item is last');

// --- supply voltage calibration (vcal), same limits as lib/core/vbat_cal.h
eq(L.vcalVolts('12'), 12, 'whole volts');
eq(L.vcalVolts(' 12,00 '), 12, 'decimal comma and spaces');
eq(L.vcalVolts('11.95 V'), 11.95, 'unit typed after the number');
eq(L.vcalVolts('5.9'), null, 'below 6 V');
eq(L.vcalVolts('20.01'), null, 'above 20 V');
eq(L.vcalVolts('-12'), null, 'no sign');
eq(L.vcalVolts('1e1'), null, 'no exponent');
eq(L.vcalVolts('12.0001'), null, 'at most three decimals');
eq(L.vcalVolts(''), null, 'empty');
eq(L.vcalCmd(12), 'vcal 12.00', 'command: dot and two decimals');
eq(L.vcalCmd(11.955), 'vcal 11.96', 'command rounded to 10 mV');
eq(L.vcalRail({ batteryRailV: 11.51, batteryV: 12.01, vbatCal: 491 }), 11.51, 'reading without the offset');
eq(L.vcalRail({ batteryV: 11.4 }), 11.4, 'older image without batteryRailV, not calibrated');
eq(L.vcalRail({ batteryV: 12.0, vbatCal: 500 }), null, 'older image, calibrated: no raw reading');
eq(L.vcalRail({ batteryRailV: null, batteryV: null, vbatCal: 0 }), null, 'no 12 V');
eq(L.vcalOffset(11.51, 12.0), 490, 'offset = meter minus the reading');
eq(L.vcalOffset(11.51, 13.6), null, 'offset above 2000 mV refused');
eq(L.vcalOffset(12.6, 12.0), null, 'offset below -500 mV refused');
eq(L.vcalOffset(null, 12.0), null, 'no 12 V refused');
eq(L.vcalCheck('12,00', 11.51), null, 'valid form');
eq(L.vcalCheck('abc', 11.51)[0], 'vcal.err.input', 'not a number');
eq(L.vcalCheck('12', null)[0], 'vcal.err.no_12v', 'USB power only');
eq(JSON.stringify(L.vcalCheck('14', 11.5)), '["vcal.err.range",{"diff":"2.50"}]', 'difference out of range, with the value');
eq(L.vcalSeen(491, 490), true, 'stored offset close to the expected one');
eq(L.vcalSeen(0, 490), false, 'not stored yet');
eq(L.vcalSeen(700, 490), false, 'an older, different calibration');
eq(L.vcalSeen(0, 0), true, 'removal seen');
eq(L.vcalSeen(491, 0), false, 'removal not seen yet');

// --- beep tone command
eq(L.toneCmd(800), 'tone 800', 'tone in Hz');
eq(L.toneCmd(799.6), 'tone 800', 'whole Hz');
eq(L.restartHeldByCar({ sys: { restartPending: true }, car: { acc: true, busy: false } }), true, 'restart held: ACC on');
eq(L.restartHeldByCar({ sys: { restartPending: true }, car: { acc: false, busy: true } }), true, 'restart held: car needs the device');
eq(L.restartHeldByCar({ sys: { restartPending: true }, car: { acc: false, busy: false } }), false, 'restart pending, car free: not held');
eq(L.restartHeldByCar({ sys: { restartPending: false }, car: { acc: true } }), false, 'no restart planned');
eq(L.restartHeldByCar({ sys: {} }), false, 'older firmware: fields missing');
eq(L.restartHeldByCar(null), false, 'status not read');
eq(L.toneCmd(0), 'tone default', 'back to the car tone');

// --- firmware variant (same names as lib/core/fw_variant.h and the platformio.ini environments)
eq(L.fwVariant(true, true, true, 0x02), 'decoder_tx_wifi_v2', 'tx build, board v2');
eq(L.fwVariant(true, true, true, 0x02 | (2 << 2)), 'decoder_tx1a9r_wifi_v2', 'full build: 1A9 with the release frame');
eq(L.fwVariant(true, true, false, 0x01), 'decoder_wifi', 'basic build, proto v1');
eq(L.fwVariant(false, true, false, 0x01 | 0x10), 'listen_generic_wifi', 'generic profile');
eq(L.fwVariant(false, false, false, 0x01), 'listen', 'no network');
eq(L.fwVariant(true, true, true, 0), '', 'image up to 2.1.0: not known');
eq(L.variantDiffers('decoder_wifi_v2', 'decoder_tx1a9r_wifi_v2'), true, 'basic file on a full board');
eq(L.variantDiffers('decoder_tx_wifi_v2', 'decoder_tx_wifi_v2'), false, 'same variant');
eq(L.variantDiffers('', 'decoder_tx_wifi_v2'), false, 'file not known: no question (the device checks mode and canTx)');
// Another set of transmitted frames (mode=1) and another board (board=1), as lib/core/ota_accept.h.
eq(L.framesDiffer('decoder_tx1a9r_wifi_v2', 'decoder_tx_wifi_v2'), true, '15B only -> with 1A9: consent');
eq(L.framesDiffer('decoder_tx_wifi_v2', 'decoder_tx1a9r_wifi_v2'), true, 'fewer frames too');
eq(L.framesDiffer('decoder_tx1a9_wifi_v2', 'decoder_tx1a9r_wifi_v2'), true, 'with and without the release frame');
eq(L.framesDiffer('decoder_tx_custom_wifi_v2', 'decoder_tx_wifi_v2'), true, 'own profile');
eq(L.framesDiffer('decoder_tx1a9r_wifi_v2', 'decoder_tx1a9r_wifi_v2'), false, 'same frames');
eq(L.framesDiffer('decoder_wifi_v2', 'decoder_tx_wifi_v2'), false, 'one does not transmit: that is the canTx question');
eq(L.framesDiffer('', 'decoder_tx_wifi_v2'), false, 'file not known');
eq(L.boardDiffers('decoder_wifi', 'decoder_wifi_v2'), true, 'proto_v1 file on a v2 board');
eq(L.boardDiffers('listen_custom_wifi_other', 'listen_wifi_v2'), true, 'another board');
eq(L.boardDiffers('listen_wifi_v2', 'decoder_tx_wifi_v2'), false, 'same board');
eq(L.boardDiffers('', 'decoder_wifi_v2'), false, 'file not known: no board question');
eq(L.boardDiffers('decoder_wifi_v2', undefined), false, 'running program not known');
eq(L.asksFramesBoard({ moving: false }), true, 'firmware since 2.10.0: these consents are sent');
eq(L.asksFramesBoard({ moving: true }), true, 'also while the car moves');
eq(L.asksFramesBoard({ carBusy: false }), false, 'older firmware: not sent, it does not ask');
eq(L.asksFramesBoard(null), false, 'no status');

// --- "Roll back" unavailable: the reason (GET /api/ota/status), and every reason has a text in every dictionary
const RB = function (canRollback, image, scanned, known, bootable) {
  return { canRollback: canRollback, other: { image: image, scanned: scanned, known: known, bootable: bootable } };
};
eq(L.rollbackWhy(RB(true, true, true, true, true)), null, 'rollback possible: no reason');
eq(L.rollbackWhy(RB(true, false, false, false, false)), null, 'pending image (canRollback true): no reason even with an empty slot');
eq(L.rollbackWhy(RB(false, false, true, false, false)), 'ota.rb.why.empty', 'empty other slot');
eq(L.rollbackWhy(RB(false, true, false, false, false)), 'ota.rb.why.not_scanned', 'slot not scanned yet');
eq(L.rollbackWhy(RB(false, true, true, false, true)), 'ota.rb.why.foreign', 'firmware without the marker');
eq(L.rollbackWhy(RB(false, true, true, true, false)), 'ota.rb.why.not_bootable', 'firmware that will not boot');
eq(L.rollbackWhy(RB(false, true, true, true, true)), 'ota.rb.why.check', 'refused by the image check');
eq(L.rollbackWhy({ canRollback: false }), 'ota.rb.why.empty', 'no "other" object: treated as empty');
eq(L.rollbackWhy(null), null, 'no status yet: no reason');
fs.readdirSync(path.join(web, 'i18n')).filter(function (f) { return /\.json$/.test(f); }).forEach(function (f) {
  const dict = JSON.parse(fs.readFileSync(path.join(web, 'i18n', f), 'utf8'));
  ['empty', 'not_scanned', 'foreign', 'not_bootable', 'check'].forEach(function (k) {
    ok(typeof dict['ota.rb.why.' + k] === 'string' && dict['ota.rb.why.' + k].length > 0, f + ': ota.rb.why.' + k);
  });
});

// --- API words: every word has a text in every dictionary
const words = L.words;
['ok', 'error'].forEach(function (w) { ok(Object.prototype.hasOwnProperty.call(words.OTA_RESULT, w), 'last.result "' + w + '" has a text'); });
['user', 'ota', 'rollback'].forEach(function (w) { ok(Object.prototype.hasOwnProperty.call(words.RESTART_REASON, w), 'restartReason "' + w + '" has a text'); });
ok(Object.prototype.hasOwnProperty.call(words.ERRORS, 'aborted'), 'error word "aborted" has a text');
['no_saved', 'saving'].forEach(function (w) {   // GET /api/canarchive.log?saved=1
  ok(Object.prototype.hasOwnProperty.call(words.ERRORS, w), 'error word "' + w + '" has a text');
});
fs.readdirSync(path.join(web, 'i18n')).filter(function (f) { return /\.json$/.test(f); }).forEach(function (f) {
  const dict = JSON.parse(fs.readFileSync(path.join(web, 'i18n', f), 'utf8'));
  Object.keys(words).forEach(function (m) {
    Object.keys(words[m]).forEach(function (w) {
      ok(typeof dict[words[m][w]] === 'string' && dict[words[m][w]].length > 0, f + ': ' + words[m][w]);
    });
  });
});

// --- CAN archive download in pages (GET /api/canarchive.log, X-Archive-Next / X-Archive-Head)
eq(L.archiveNext(0, '33', '100'), 33, 'archive: first page, next 33 of head 100');
eq(L.archiveNext(33, '65', 100), 65, 'archive: middle page (head as a number from the first page)');
eq(L.archiveNext(97, '101', 100), null, 'archive: next past the head of the first page = done');
eq(L.archiveNext(0, '2', '1'), null, 'archive: a single block = one page');
eq(L.archiveNext(5, '5', 100), null, 'archive: a next that does not advance ends the loop');
eq(L.archiveNext(5, '3', 100), null, 'archive: a next that goes back ends the loop');
eq(L.archiveNext(0, null, '100'), null, 'archive: no X-Archive-Next header (older firmware) = one page');
eq(L.archiveNext(0, '33', null), null, 'archive: no X-Archive-Head header = one page');
eq(L.archiveNext(0, 'x', '100'), null, 'archive: a header that is not a number ends the loop');

// --- Car and radio choice (GET / POST /api/profile)
{
  const P = { locked: false, active: { car: 'psa_aee2010', radio: 'xp', bitrate: 125000 }, stored: null,
    cars: [{ id: 'psa_aee2010' }, { id: 'vw_mqb' }], radios: [{ id: 'xp' }, { id: 'raise' }],
    bitrates: [50000, 100000, 125000, 250000, 500000, 1000000] };
  eq(JSON.stringify(L.profileForm('vw_mqb', 'raise', '0')), '{"car":"vw_mqb","radio":"raise"}', 'profile: bitrate 0 is not sent');
  eq(JSON.stringify(L.profileForm('vw_mqb', 'raise', '500000')), '{"car":"vw_mqb","radio":"raise","bitrate":"500000"}', 'profile: bitrate sent');
  eq(L.profileCheck(P, 'vw_mqb', 'raise', '0'), null, 'profile: valid choice');
  eq(L.profileCheck(P, 'bmw', 'raise', '0'), 'prof.err.car', 'profile: unknown car');
  eq(L.profileCheck(P, 'vw_mqb', 'foo', '0'), 'prof.err.radio', 'profile: unknown radio');
  eq(L.profileCheck(P, 'vw_mqb', 'xp', '83333'), 'prof.err.bitrate', 'profile: bitrate not in the list');
  eq(L.profileCheck(Object.assign({}, P, { locked: true }), 'vw_mqb', 'xp', '0'), 'prof.err.locked', 'profile: transmitting build');
  eq(L.profileCheck(null, 'vw_mqb', 'xp', '0'), 'prof.err.locked', 'profile: no data yet');
  eq(L.profileNext(P), null, 'profile: nothing stored = build default');
  const S2 = Object.assign({}, P, { stored: { car: 'vw_mqb', radio: 'raise', bitrate: 0 } });
  eq(L.profileSame(S2, 'vw_mqb', 'raise', '0'), true, 'profile: same as stored');
  eq(L.profileSame(S2, 'vw_mqb', 'raise', '500000'), false, 'profile: other bitrate');
  eq(L.profileSame(P, 'psa_aee2010', 'xp', '0'), false, 'profile: nothing stored, saving makes sense');
}

// --- Small window (car launcher, about 400 x 240): the compact layout exists and keeps the login and the tabs usable
{
  const css = fs.readFileSync(path.join(web, 'app.css'), 'utf8');
  const i = css.indexOf('@media (max-height: 420px) {');
  ok(i >= 0, 'app.css has the compact layout for a low window');
  const block = css.slice(i, css.indexOf('\n}\n', i));
  ['.top { position: static; }', '#login-pw { grid-row: 3; grid-column: 1; }', '.login .btn.primary { margin: 0; grid-row: 3; grid-column: 2; }']
    .forEach(function (r) { ok(block.indexOf(r) >= 0, 'compact layout: ' + r); });
  ok(/@media \(max-height: 420px\) and \(max-width: 899px\) \{[\s\S]*?\.tabs-in \{ overflow-x: auto;/.test(css), 'compact layout: the tab row scrolls instead of overflowing');
}

// --- CAN tab beside the frame table: the live view starts about 380 px from the top of the page (header, status
// tiles, toolbar card) and must end inside the window, or the newest rows are out of sight
{
  const css = fs.readFileSync(path.join(web, 'app.css'), 'utf8');
  const m = /\.g2 \.mono-view \{[^}]*max-height: calc\(100vh - (\d+)px\)/.exec(css);
  ok(!!m && Number(m[1]) >= 390, 'app.css: the CAN preview ends inside the window');
}

// --- question dialog: a second question while one is open answers the first with "no"; one OK click = one "yes"
{
  const js = fs.readFileSync(path.join(web, 'app.js'), 'utf8');
  const a = js.indexOf('  let askCancel = null;'), b = js.indexOf('  // ---------- requests ----------');
  ok(a > 0 && b > a, 'app.js: the question dialog code was found');
  function button() {
    const l = [];
    return { l: l, addEventListener: function (e, f) { l.push(f); },
      removeEventListener: function (e, f) { const i = l.indexOf(f); if (i >= 0) l.splice(i, 1); },
      click: function () { l.slice().forEach(function (f) { f(); }); }, focus: function () {} };
  }
  const nodes = { 'modal': { hidden: true }, 'modal-title': {}, 'modal-text': { appendChild: function () {} },
    'modal-ok': button(), 'modal-cancel': button() };
  const ask = new Function('$', 'clear', 'el', 't', js.slice(a, b) + '\nreturn ask;')(
    function (id) { return nodes[id]; }, function () {}, function () { return {}; }, function (k) { return k; });
  const got = [];
  ask('first', 'x').then(function (v) { got.push('first=' + v); });
  ask('second', 'y').then(function (v) { got.push('second=' + v); });
  ok(nodes['modal-ok'].l.length === 1 && nodes['modal-cancel'].l.length === 1, 'dialog: one question holds the buttons');
  nodes['modal-ok'].click();
  setImmediate(function () {
    ok(got.join(',') === 'first=false,second=true', 'dialog: the first question got "no", one click confirmed only the second');
    ok(nodes.modal.hidden === true && nodes['modal-ok'].l.length === 0, 'dialog: closed, no listener left');
    finish();
  });
}

// --- frame names and VIN frames belong to one car profile: with another car no foreign names and a note
{
  const js = fs.readFileSync(path.join(web, 'app.js'), 'utf8');
  const a = js.indexOf('  let namesOk = true;'), b = js.indexOf('  function masked(id)');
  ok(a > 0 && b > a, 'app.js: the frame name code was found');
  const note = { hidden: true }, cell = { textContent: 'LIGHTING', title: 'x' };
  const api = new Function('$', 'show', 't', 'CAN_NAMES', 'PROFILE', 'tableRows', js.slice(a, b) + '\nreturn { r: renderCanProfile, n: carNames };')(
    function () { return note; }, function (n, on) { n.hidden = !on; }, function (k) { return 'T:' + k; },
    { '036': ['LIGHTING', 'psa.frame.036'] }, { id: 'psa_aee2010' }, { '036': { cells: [null, cell] } });
  api.r({ sys: {} });
  ok(note.hidden && !!api.n('036'), 'a device without sys.carProfile: names as before');
  api.r({ sys: { carProfile: 'other_car' } });
  ok(!note.hidden && api.n('036') === undefined && cell.textContent === '', 'another car: note shown, names gone, also from the open table');
  api.r({ sys: { carProfile: 'psa_aee2010' } });
  ok(note.hidden && cell.textContent === 'LIGHTING' && cell.title === 'T:psa.frame.036', 'back to the own profile: names are back');
}

function finish() {
if (failed) { console.log('FAIL   panel_logic: ' + failed + ' of ' + checks + ' checks'); process.exit(1); }
console.log('OK     panel_logic (' + checks + ' checks)');
}
