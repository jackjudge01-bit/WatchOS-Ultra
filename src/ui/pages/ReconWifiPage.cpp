// ============================================================================
//  Monarch Recon → WiFi dashboard
//
//  A passive 2.4 GHz reconnaissance instrument. Three panels, every value
//  backed by real hardware (no fabricated data):
//    * Live Signal   — RSSI-over-time waveform. While Monitor is on the trace
//                      is fed by the RSSI of frames captured in promiscuous
//                      mode (wifi.promiscuous_status); otherwise it tracks the
//                      strongest network from the last scan. Scrolls smoothly.
//    * Networks/Ch   — bar per channel 1..13, height = APs seen on that
//                      channel (from wifi.scan). Tap a bar to select a channel.
//    * Drill         — the networks on the selected channel (SSID, vendor from
//                      the BSSID OUI, RSSI).
//
//  Field-Op (Deauth / Beacon / Raw TX) are intentionally BLANK STUBS — they
//  transmit nothing — and the row is hidden unless the device is in ORCA mode.
//
//  Entering the page drops any STA association (channel work can't coexist with
//  staying joined); leaving it restores the previous connection.
// ============================================================================
#include "ui/Pages.h"
#include "ui/UiKit.h"
#include "ui/Navigator.h"
#include "MonarchCommandBus.h"
#include "SettingsStorage.h"
#include "DisplayEngine.h"
#include "Config.h"

using namespace ui;

namespace pages {
namespace {

// ---- model ----------------------------------------------------------------
constexpr int MAX_APS   = 32;
constexpr int WAVE_N    = 44;     // waveform samples
constexpr int MAX_ROWS  = 5;      // drill rows rendered (keeps object count low)

struct Ap {
    char ssid[33];
    char bssid[18];
    int8_t rssi;
    uint8_t ch;
};

Ap  sAps[MAX_APS];
int sApCount = 0;
int sChCount[14] = {0};           // APs per channel, index 1..13
int8_t sChBest[14];               // strongest RSSI per channel
int8_t sBestOverall = -90;        // strongest RSSI anywhere (waveform fallback)
int sSelCh = 6;
bool sMonitor = false;
bool sWasConnected = false;
bool sOrca = false;

int8_t sRssiBuf[WAVE_N];
lv_point_precise_t sWavePts[WAVE_N];

// ---- widgets --------------------------------------------------------------
lv_obj_t* sMonBtn   = nullptr;
lv_obj_t* sWaveLine = nullptr;
lv_obj_t* sDbmLbl   = nullptr;
lv_obj_t* sBar[14]  = {nullptr};
lv_obj_t* sDrillHdr = nullptr;
lv_obj_t* sList     = nullptr;
lv_obj_t* sFieldRow = nullptr;

// ===========================================================================
//  OUI → vendor (small built-in table; public IEEE assignments). Unknown
//  prefixes fall back to the raw OUI bytes — honest, never guessed.
// ===========================================================================
struct Oui { const char* p; const char* v; };
static const Oui OUIS[] = {
    {"A483E7","Apple"}, {"ACBC32","Apple"}, {"F01898","Apple"}, {"001B63","Apple"},
    {"240AC4","Espressif"}, {"246F28","Espressif"}, {"30AEA4","Espressif"},
    {"7CDFA1","Espressif"}, {"A4CF12","Espressif"}, {"ECFABC","Espressif"},
    {"0012FB","Samsung"}, {"5C0A5B","Samsung"}, {"3423BA","Samsung"},
    {"3C5AB4","Google"}, {"546009","Google"}, {"F4F5D8","Google"},
    {"14CC20","TP-Link"}, {"50C7BF","TP-Link"},
    {"44650D","Amazon"}, {"FCA667","Amazon"},
    {"B827EB","Raspberry Pi"}, {"DCA632","Raspberry Pi"}, {"E45F01","Raspberry Pi"},
};

static void vendorForBssid(const char* bssid, char* out, size_t cap) {
    // bssid "aa:bb:cc:dd:ee:ff" -> OUI "AABBCC"
    char oui[7] = {0};
    int n = 0;
    for (const char* c = bssid; *c && n < 6; c++) {
        if (*c == ':') continue;
        char u = *c;
        if (u >= 'a' && u <= 'z') u -= 32;
        oui[n++] = u;
    }
    oui[n] = 0;
    for (const Oui& o : OUIS) {
        if (strncmp(o.p, oui, 6) == 0) { snprintf(out, cap, "%s", o.v); return; }
    }
    // unknown: show the OUI bytes, not a guess
    snprintf(out, cap, "%c%c:%c%c:%c%c", oui[0], oui[1], oui[2], oui[3], oui[4], oui[5]);
}

// ===========================================================================
//  command-bus helpers
// ===========================================================================
static void dispatch(const char* tool, const char* args, char* out, size_t cap) {
    char request[160];
    snprintf(request, sizeof(request), "{\"tool\":\"%s\",\"args\":%s}", tool, args);
    out[0] = 0;
    MonarchCommandBus::dispatchJson(request, out, cap);
}

// value after "key": — handles "quoted" and bare (possibly negative) numbers.
static const char* jsonVal(const char* p, const char* key, char* out, size_t cap) {
    size_t kl = strlen(key);
    while (p && *p) {
        if (strncmp(p, key, kl) == 0) {
            const char* v = p + kl;
            while (*v == ' ' || *v == ':') v++;
            size_t n = 0;
            if (*v == '"') {
                v++;
                while (*v && *v != '"' && n + 1 < cap) out[n++] = *v++;
                out[n] = 0;
                return (*v == '"') ? v + 1 : v;
            }
            while (*v && *v != ',' && *v != '}' && *v != ']' && n + 1 < cap) out[n++] = *v++;
            out[n] = 0;
            return v;
        }
        p++;
    }
    out[0] = 0;
    return nullptr;
}

static int jsonInt(const char* j, const char* key, int def) {
    char b[16];
    const char* r = jsonVal(j, key, b, sizeof(b));
    return (r && b[0]) ? atoi(b) : def;
}

// ---- parse a wifi.scan response into sAps + per-channel stats --------------
static void parseScan(const char* j) {
    sApCount = 0;
    for (int c = 0; c <= 13; c++) { sChCount[c] = 0; sChBest[c] = -100; }
    sBestOverall = -100;

    const char* p = strchr(j, '[');
    if (!p) return;
    p++;
    while (p && *p && sApCount < MAX_APS) {
        const char* ent = strchr(p, '{');
        if (!ent) break;
        char ssid[33] = "", bssid[18] = "", rssi[8] = "", ch[4] = "";
        const char* q = jsonVal(ent, "\"ssid\"", ssid, sizeof(ssid));
        if (!q) break;
        q = jsonVal(q, "\"bssid\"", bssid, sizeof(bssid));
        q = jsonVal(q, "\"rssi\"", rssi, sizeof(rssi));
        q = jsonVal(q, "\"channel\"", ch, sizeof(ch));
        if (!q) break;

        Ap& a = sAps[sApCount];
        strncpy(a.ssid, ssid[0] ? ssid : "(hidden)", sizeof(a.ssid) - 1);
        a.ssid[sizeof(a.ssid) - 1] = 0;
        strncpy(a.bssid, bssid, sizeof(a.bssid) - 1);
        a.bssid[sizeof(a.bssid) - 1] = 0;
        a.rssi = (int8_t)atoi(rssi);
        int c = atoi(ch);
        if (c < 1 || c > 13) c = 1;
        a.ch = (uint8_t)c;
        sChCount[c]++;
        if (a.rssi > sChBest[c]) sChBest[c] = a.rssi;
        if (a.rssi > sBestOverall) sBestOverall = a.rssi;
        sApCount++;

        const char* close = strchr(q, '}');
        if (!close) break;
        p = close + 1;
    }
}

// ===========================================================================
//  drill list (networks on the selected channel)
// ===========================================================================
static void refreshDrill() {
    if (!sList) return;
    lv_obj_clean(sList);

    int shown = 0;
    char b[48];
    snprintf(b, sizeof(b), "CH %d  -  %d networks", sSelCh, sChCount[sSelCh]);
    if (sDrillHdr) setText(sDrillHdr, b);

    for (int i = 0; i < sApCount && shown < MAX_ROWS; i++) {
        const Ap& a = sAps[i];
        if (a.ch != sSelCh) continue;

        lv_obj_t* row = box(sList, CW - 24, 44);
        lv_obj_set_style_radius(row, 10, 0);
        lv_obj_set_style_bg_color(row, cSurf2(), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_50, 0);

        char vendor[20];
        vendorForBssid(a.bssid, vendor, sizeof(vendor));
        lv_obj_t* v = label(row, F.small, cText(), vendor);
        lv_obj_set_pos(v, 12, 5);

        lv_obj_t* nm = caption(row, a.ssid, cText3());
        lv_obj_set_pos(nm, 12, 25);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
        lv_obj_set_width(nm, CW - 24 - 80);

        snprintf(b, sizeof(b), "%d dBm", (int)a.rssi);
        lv_obj_t* d = label(row, F.small, cText2(), b);
        lv_obj_align(d, LV_ALIGN_RIGHT_MID, -12, 0);
        shown++;
    }

    if (shown == 0) {
        lv_obj_t* e = caption(sList, "No networks on this channel", cText3());
        lv_obj_set_pos(e, 12, 12);
    }
}

// ===========================================================================
//  channel scope bars
// ===========================================================================
static void styleBar(int ch) {
    if (!sBar[ch]) return;
    bool sel = (ch == sSelCh);
    bool empty = (sChCount[ch] == 0);
    lv_color_t c = sel ? accent() : (empty ? cStroke() : lv_color_hex(0x3CB2B8));
    lv_obj_set_style_bg_color(sBar[ch], c, 0);
    lv_obj_set_style_bg_opa(sBar[ch], sel ? LV_OPA_COVER : (empty ? LV_OPA_40 : LV_OPA_COVER), 0);
}

static void refreshBars() {
    int maxc = 1;
    for (int c = 1; c <= 13; c++) if (sChCount[c] > maxc) maxc = sChCount[c];
    for (int c = 1; c <= 13; c++) {
        if (!sBar[c]) continue;
        int h = sChCount[c] ? 6 + (sChCount[c] * 70) / maxc : 4;
        lv_obj_set_height(sBar[c], h);
        styleBar(c);
    }
}

static void selectChannel(int ch) {
    if (ch < 1 || ch > 13) return;
    int prev = sSelCh;
    sSelCh = ch;
    styleBar(prev);
    styleBar(ch);
    refreshDrill();
    if (sMonitor) {
        char args[32], resp[96];
        snprintf(args, sizeof(args), "{\"channel\":%d}", ch);
        dispatch("wifi.promiscuous_start", args, resp, sizeof(resp));   // retune sniffer
    }
}

// ===========================================================================
//  live signal waveform
// ===========================================================================
static int rssiToY(int r, int plotH) {
    if (r > -30) r = -30;
    if (r < -90) r = -90;
    // -30 dBm (strong) -> top; -90 dBm (weak) -> bottom
    return 2 + ((-30 - r) * (plotH - 4)) / 60;
}

static void pushRssi(int r) {
    for (int i = 0; i < WAVE_N - 1; i++) sRssiBuf[i] = sRssiBuf[i + 1];
    sRssiBuf[WAVE_N - 1] = (int8_t)r;
}

static void refreshWave() {
    if (!sWaveLine) return;
    const int plotH = 54;
    const int plotW = CW - 24;
    for (int i = 0; i < WAVE_N; i++) {
        sWavePts[i].x = (lv_value_precise_t)((i * plotW) / (WAVE_N - 1));
        sWavePts[i].y = (lv_value_precise_t)rssiToY(sRssiBuf[i], plotH);
    }
    lv_line_set_points(sWaveLine, sWavePts, WAVE_N);

    if (sDbmLbl) {
        char b[12];
        snprintf(b, sizeof(b), "%d", (int)sRssiBuf[WAVE_N - 1]);
        setText(sDbmLbl, b);
    }
}

static int sampleRssi() {
    if (sMonitor) {
        char resp[96];
        dispatch("wifi.promiscuous_status", "{}", resp, sizeof(resp));
        int r = jsonInt(resp, "\"rssi\"", 0);
        if (r <= -1 && r >= -100) return r;      // a real captured-frame RSSI
        return sRssiBuf[WAVE_N - 1];             // no frame yet: hold last
    }
    return sBestOverall;                          // strongest AP from last scan
}

// ===========================================================================
//  actions
// ===========================================================================
static void doScan() {
    bool wasMon = sMonitor;
    char resp[2300];
    if (wasMon) dispatch("wifi.promiscuous_stop", "{}", resp, sizeof(resp));
    dispatch("wifi.scan", "{}", resp, sizeof(resp));
    parseScan(resp);
    refreshBars();
    refreshDrill();
    if (wasMon) {
        char args[32];
        snprintf(args, sizeof(args), "{\"channel\":%d}", sSelCh);
        dispatch("wifi.promiscuous_start", args, resp, sizeof(resp));
    }
}

static void onScan(lv_event_t*) { haptic(HAPTIC_CLICK); doScan(); }

static void setMonBtn() {
    if (!sMonBtn) return;
    setButtonText(sMonBtn, sMonitor ? "Monitor ON" : "Monitor");
}

static void onMonitor(lv_event_t*) {
    haptic(HAPTIC_TICK);
    char args[32], resp[96];
    sMonitor = !sMonitor;
    if (sMonitor) {
        snprintf(args, sizeof(args), "{\"channel\":%d}", sSelCh);
        dispatch("wifi.promiscuous_start", args, resp, sizeof(resp));
    } else {
        dispatch("wifi.promiscuous_stop", "{}", resp, sizeof(resp));
    }
    setMonBtn();
}

static void onMac(lv_event_t*) {
    haptic(HAPTIC_TICK);
    char resp[96];
    dispatch("wifi.mac_randomize", "{}", resp, sizeof(resp));
    char mac[20] = "";
    jsonVal(resp, "\"mac\"", mac, sizeof(mac));
    DisplayEngine::showToast("MAC randomized", mac[0] ? mac : "ok", 1600, ICO_SYNC);
}

// Field-Op: blank stubs — transmit nothing (cosplay / ORCA-gated).
static void onFieldStub(lv_event_t*) { haptic(HAPTIC_TICK); /* intentionally no-op */ }

// ===========================================================================
//  lifecycle
// ===========================================================================
static void onShow() {
    // Keep this light: it runs on the UI task. NEVER scan here — wifi.scan
    // blocks for seconds while it sweeps the band and would hang the page (and
    // trip the watchdog) on every open. The page opens empty; the user taps
    // Scan to populate.
    char resp[96];
    dispatch("wifi.status", "{}", resp, sizeof(resp));
    char c[8] = ""; jsonVal(resp, "\"connected\"", c, sizeof(c));
    sWasConnected = (strncmp(c, "true", 4) == 0);
    sOrca = (SettingsStorage::get().opMode == OPMODE_ORCA);
    if (sFieldRow) setHidden(sFieldRow, !sOrca);
}

static void onHide() {
    char resp[96];
    if (sMonitor) {
        dispatch("wifi.promiscuous_stop", "{}", resp, sizeof(resp));
        sMonitor = false;
        setMonBtn();
    }
    if (sWasConnected) dispatch("wifi.join", "{}", resp, sizeof(resp));   // restore link
}

static void onRefresh(bool) {
    bool orca = (SettingsStorage::get().opMode == OPMODE_ORCA);
    if (orca != sOrca) { sOrca = orca; if (sFieldRow) setHidden(sFieldRow, !sOrca); }
    pushRssi(sampleRssi());
    refreshWave();
}

}  // namespace

// ===========================================================================
//  build
// ===========================================================================
void buildReconWifi(lv_obj_t* scr) {
    lv_obj_t* p = pageRoot(scr);
    title(p, "WIFI RECON");

    for (int i = 0; i < WAVE_N; i++) sRssiBuf[i] = -75;
    sMonitor = false;

    // scrollable content column below the title
    lv_obj_t* col = lv_obj_create(p);
    lv_obj_remove_style_all(col);
    lv_obj_set_size(col, SCR_W, SCR_H - CONTENT_Y);
    lv_obj_set_pos(col, 0, CONTENT_Y);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(col, 10, 0);
    lv_obj_set_style_pad_bottom(col, 40, 0);
    lv_obj_set_scroll_dir(col, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(col, LV_SCROLLBAR_MODE_OFF);

    // ---- actions row -------------------------------------------------------
    lv_obj_t* actions = box(col, CW, 46);
    int bw = (CW - 16) / 3;
    lv_obj_t* scanBtn = secondaryButton(actions, bw, 46, ICO_WIFI, "Scan");
    lv_obj_set_pos(scanBtn, 0, 0);
    lv_obj_add_event_cb(scanBtn, onScan, LV_EVENT_CLICKED, nullptr);

    sMonBtn = secondaryButton(actions, bw, 46, ICO_VISIBILITY, "Monitor");
    lv_obj_set_pos(sMonBtn, bw + 8, 0);
    lv_obj_add_event_cb(sMonBtn, onMonitor, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* macBtn = secondaryButton(actions, bw, 46, ICO_SYNC, "MAC");
    lv_obj_set_pos(macBtn, 2 * (bw + 8), 0);
    lv_obj_add_event_cb(macBtn, onMac, LV_EVENT_CLICKED, nullptr);

    // ---- live signal card --------------------------------------------------
    lv_obj_t* wave = card(col, CW, 92);
    lv_obj_t* wcap = caption(wave, "LIVE SIGNAL", cText3());
    lv_obj_set_pos(wcap, 12, 8);
    sDbmLbl = label(wave, F.numS, accent(), "-75");
    lv_obj_align(sDbmLbl, LV_ALIGN_TOP_RIGHT, -12, 6);
    accReg(sDbmLbl, ACC_TEXT);

    sWaveLine = lv_line_create(wave);
    lv_obj_set_pos(sWaveLine, 12, 30);
    lv_obj_set_size(sWaveLine, CW - 24, 54);
    lv_obj_set_style_line_color(sWaveLine, accent(), 0);
    lv_obj_set_style_line_width(sWaveLine, 2, 0);
    lv_obj_set_style_line_rounded(sWaveLine, true, 0);
    accReg(sWaveLine, ACC_LINE);
    refreshWave();

    // ---- networks / channel scope -----------------------------------------
    lv_obj_t* scope = card(col, CW, 150);
    lv_obj_t* scap = caption(scope, "NETWORKS / CHANNEL", cText3());
    lv_obj_set_pos(scap, 12, 8);
    lv_obj_t* band = caption(scope, "2.4 GHz  ch 1-13", cText2());
    lv_obj_align(band, LV_ALIGN_TOP_RIGHT, -12, 8);

    lv_obj_t* bars = box(scope, CW - 24, 92);
    lv_obj_set_pos(bars, 12, 34);
    lv_obj_set_flex_flow(bars, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bars, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    for (int c = 1; c <= 13; c++) {
        lv_obj_t* b = box(bars, 18, 4);
        lv_obj_set_style_radius(b, 3, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(0x3CB2B8), 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        pressable(b);
        lv_obj_add_event_cb(b, [](lv_event_t* e) {
            selectChannel((int)(intptr_t)lv_event_get_user_data(e));
        }, LV_EVENT_CLICKED, (void*)(intptr_t)c);
        sBar[c] = b;
    }
    lv_obj_t* hint = caption(scope, "tap a channel", cText3());
    lv_obj_align(hint, LV_ALIGN_BOTTOM_LEFT, 12, -6);

    // ---- drill (networks on selected channel) ------------------------------
    lv_obj_t* drill = card(col, CW, 150);
    sDrillHdr = label(drill, F.small, accent(), "CH 6  -  0 networks");
    lv_obj_set_pos(sDrillHdr, 12, 8);
    accReg(sDrillHdr, ACC_TEXT);
    sList = lv_obj_create(drill);
    lv_obj_remove_style_all(sList);
    lv_obj_set_size(sList, CW - 12, 108);
    lv_obj_set_pos(sList, 6, 34);
    lv_obj_set_flex_flow(sList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(sList, 6, 0);
    lv_obj_add_flag(sList, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(sList, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(sList, LV_SCROLLBAR_MODE_OFF);

    // ---- Field-Op (blank stubs, hidden unless ORCA) ------------------------
    sFieldRow = box(col, CW, 46);
    int fw = (CW - 16) / 3;
    const char* fIco[3] = { ICO_LOCAL_FIRE_DEPARTMENT, ICO_PODCASTS, ICO_BOLT };
    const char* fTxt[3] = { "Deauth", "Beacon", "Raw TX" };
    for (int i = 0; i < 3; i++) {
        lv_obj_t* fb = dangerButton(sFieldRow, fw, 46, fIco[i], fTxt[i]);
        lv_obj_set_pos(fb, i * (fw + 8), 0);
        lv_obj_add_event_cb(fb, onFieldStub, LV_EVENT_CLICKED, nullptr);
    }
    sOrca = (SettingsStorage::get().opMode == OPMODE_ORCA);
    setHidden(sFieldRow, !sOrca);

    // ---- register ----------------------------------------------------------
    nav::PageDef d;
    d.root = p;
    d.onShow = onShow;
    d.onHide = onHide;
    d.refresh = onRefresh;
    d.refreshMs = 150;          // ~7 Hz: scrolls the waveform, light on the bus
    d.ttlMs = 0;                // live page: never served from a stale cache
    nav::registerPage(nav::PG_APP_RECON_WIFI, d);
}

}  // namespace pages
