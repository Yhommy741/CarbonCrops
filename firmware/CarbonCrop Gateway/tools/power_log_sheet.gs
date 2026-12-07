/**
 * CarbonCrop power logger -> Google Sheets (Apps Script web app)
 *
 * The gateway (power logger, PowerLogger.h) POSTs one JSON summary per minute:
 *   {"gw":"GW-01","boot":123456,"idx":3,"age_s":2,"V":3.301,"mA":1.234,"total_mAh":0.0823}
 *   V, mA     = low-pass filtered voltage and current, averaged over the minute
 *   total_mAh = charge the sensor node used since the gateway started
 * and this script appends it as one row of the "power_log" sheet:
 *   time | voltage_V | current_mA | total_mAh | key
 * (key = gateway-boot-idx, used to store a resent summary only once).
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
const HEADER = ['time', 'voltage_V', 'current_mA', 'total_mAh', 'key'];
const DUPLICATE_CHECK_ROWS = 200;   // a resend is looked for in the last rows only

function doPost(e) {
  const lock = LockService.getScriptLock();
  lock.waitLock(20000);
  try {
    const d = JSON.parse(e.postData.contents);
    const required = ['gw', 'boot', 'idx', 'V', 'mA', 'total_mAh'];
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

    // The gateway has no clock: the minute ended age_s seconds before it was sent
    const end = new Date(Date.now() - (Number(d.age_s) || 0) * 1000);
    sheet.appendRow([end, d.V, d.mA, d.total_mAh, key]);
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
  }
  return sheet;
}

function reply(obj) {
  return ContentService.createTextOutput(JSON.stringify(obj)).setMimeType(ContentService.MimeType.JSON);
}
