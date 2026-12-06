/**
 * CarbonCrop power logger -> Google Sheets (Apps Script web app)
 *
 * The gateway (power logger, PowerLogger.h) POSTs one JSON summary per period (default 1 min):
 *   {"gw":"GW-01","boot":123456,"idx":3,"dur_s":60,"age_s":2,"n":5999,
 *    "mAh":0.0206,"mWh":0.068,"avg_mA":1.234,"min_mA":0.05,"max_mA":131.2,
 *    "avg_V":3.301,"max_gap_ms":15}
 * and this script appends it as one row of the "power_log" sheet.
 *
 * Setup:
 *   1. Create a Google Sheet. File -> Settings -> Time zone: (GMT+07:00) Bangkok.
 *   2. Extensions -> Apps Script, replace the code with this file, Save.
 *   3. Deploy -> New deployment -> type "Web app":
 *        Execute as: Me      Who has access: Anyone
 *      Authorize, then copy the Web app URL (https://script.google.com/macros/s/.../exec).
 *   4. Put that URL in firmware/CarbonCrop Gateway/include/Secrets.h as GSHEET_URL
 *      and upload the gateway (normal build): pio run -t upload
 *   After changing this script: Deploy -> Manage deployments -> Edit -> Version: New
 *   version, or the old code keeps running (the URL stays the same).
 */

const SHEET_NAME = 'power_log';
const HEADER = [
  'period_end', 'gateway', 'boot', 'idx', 'duration_s', 'samples',
  'charge_mAh', 'energy_mWh', 'avg_mA', 'min_mA', 'max_mA', 'avg_V',
  'max_gap_ms', 'received_at', 'key',
];
const DUPLICATE_CHECK_ROWS = 200;   // a resend is looked for in the last rows only

function doPost(e) {
  const lock = LockService.getScriptLock();
  lock.waitLock(20000);
  try {
    const d = JSON.parse(e.postData.contents);
    const required = ['gw', 'boot', 'idx', 'dur_s', 'n', 'mAh', 'mWh', 'avg_mA', 'min_mA', 'max_mA', 'avg_V'];
    const missing = required.filter((k) => d[k] === undefined || d[k] === null);
    if (missing.length) return reply({ ok: false, error: 'missing ' + missing.join(', ') });

    const sheet = getSheet();
    const key = d.gw + '-' + d.boot + '-' + d.idx;

    // The gateway resends when it gets no answer: store each summary once
    const last = sheet.getLastRow();
    if (last > 1) {
      const n = Math.min(DUPLICATE_CHECK_ROWS, last - 1);
      const keys = sheet.getRange(last - n + 1, HEADER.length, n, 1).getValues().flat();
      if (keys.indexOf(key) !== -1) return reply({ ok: true, duplicate: true });
    }

    // The gateway has no clock: the period ended age_s seconds before it was sent
    const now = new Date();
    const end = new Date(now.getTime() - (Number(d.age_s) || 0) * 1000);
    sheet.appendRow([
      end, d.gw, d.boot, d.idx, d.dur_s, d.n, d.mAh, d.mWh, d.avg_mA, d.min_mA,
      d.max_mA, d.avg_V, d.max_gap_ms, now, key,
    ]);
    return reply({ ok: true });
  } catch (err) {
    return reply({ ok: false, error: String(err) });
  } finally {
    lock.releaseLock();
  }
}

// Open the web app URL in a browser to check the deployment works
function doGet() {
  return reply({ ok: true, sheet: SHEET_NAME, rows: Math.max(0, getSheet().getLastRow() - 1) });
}

function getSheet() {
  const ss = SpreadsheetApp.getActiveSpreadsheet();
  let sheet = ss.getSheetByName(SHEET_NAME);
  if (!sheet) sheet = ss.insertSheet(SHEET_NAME);
  if (sheet.getLastRow() === 0) {
    sheet.appendRow(HEADER);
    sheet.setFrozenRows(1);
    sheet.getRange('A:A').setNumberFormat('yyyy-mm-dd hh:mm:ss');
    sheet.getRange('N:N').setNumberFormat('yyyy-mm-dd hh:mm:ss');
  }
  return sheet;
}

function reply(obj) {
  return ContentService.createTextOutput(JSON.stringify(obj)).setMimeType(ContentService.MimeType.JSON);
}
