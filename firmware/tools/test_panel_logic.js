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

// --- API words: every word has a text in every dictionary
const words = L.words;
['ok', 'error'].forEach(function (w) { ok(Object.prototype.hasOwnProperty.call(words.OTA_RESULT, w), 'last.result "' + w + '" has a text'); });
['user', 'ota', 'rollback'].forEach(function (w) { ok(Object.prototype.hasOwnProperty.call(words.RESTART_REASON, w), 'restartReason "' + w + '" has a text'); });
ok(Object.prototype.hasOwnProperty.call(words.ERRORS, 'aborted'), 'error word "aborted" has a text');
fs.readdirSync(path.join(web, 'i18n')).filter(function (f) { return /\.json$/.test(f); }).forEach(function (f) {
  const dict = JSON.parse(fs.readFileSync(path.join(web, 'i18n', f), 'utf8'));
  Object.keys(words).forEach(function (m) {
    Object.keys(words[m]).forEach(function (w) {
      ok(typeof dict[words[m][w]] === 'string' && dict[words[m][w]].length > 0, f + ': ' + words[m][w]);
    });
  });
});

if (failed) { console.log('FAIL   panel_logic: ' + failed + ' of ' + checks + ' checks'); process.exit(1); }
console.log('OK     panel_logic (' + checks + ' checks)');
