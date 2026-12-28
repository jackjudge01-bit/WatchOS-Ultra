// ============================================================================
//  Monarch Recon → WiFi  (v1.1: tight + crash-safe + per-channel scope)
//
//  Deliberately modelled on DeauthPage, which renders reliably on this unit:
//  fixed layout, ONE bounded LVGL-scrollable list, no live-redraw, no lv_line,
//  no full-page flex-wrap grid, no full-page scroll container. Those were what
//  crashed the S3 in the first cut. The sexy waveform is still REMOVED (will be
//  layered back last, only after this scope is verified on-device).
//
//  v1.1 adds: a 13-bar per-channel scope (ch 1–13). Small + fixed (one row,
//  no wrap), ~15 LVGL objects, each bar a passive box — safe. Tap a channel to
//  filter the network list to that channel (drill). Bars show relative RSSI.
//
//  Passive recon only. No transmit. Entering drops the STA link; leaving restores.
// ============================================================================
#include "ui/Pages.h"
#include "ui/UiKit.h"
#include "ui/Navigator.h"
#include "MonarchCommandBus.h"
#include "SettingsStorage.h"
#include "DisplayEngine.h"

using namespace ui;

namespace pages {

// per-channel scope state (visible to buildReconWifi below)
static int  sFilterCh = 0;                 // 0 = all channels, else 1..13
static int  sChCount[14] = {0};            // index 1..13
static lv_obj_t* sChBars[14] = {nullptr};  // index 1..13

namespace {

constexpr int MAX_APS = 12;          // matches the proven DeauthPage ceiling

struct Ap { char ssid[33]; char bssid[18]; int8_t rssi; uint8_t ch; };
Ap  sAps[MAX_APS];
int sApCount = 0;
uint8_t sBestCh = 1;                 // channel of the strongest network (for Monitor)
bool sMonitor = false;
bool sWasConnected = false;

lv_obj_t* sCountLbl = nullptr;
lv_obj_t* sList     = nullptr;
lv_obj_t* sMonBtn   = nullptr;

// ---- OUI → vendor (small built-in table; unknown => raw OUI, never guessed) --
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
    char oui[7] = {0}; int n = 0;
    for (const char* c = bssid; *c && n < 6; c++) {
        if (*c == ':') continue;
        char u = *c; if (u >= 'a' && u <= 'z') u -= 32;
        oui[n++] = u;
    }
    oui[n] = 0;
    for (const Oui& o : OUIS)
        if (strncmp(o.p, oui, 6) == 0) { snprintf(out, cap, "%s", o.v); return; }
    snprintf(out, cap, "%c%c:%c%c:%c%c", oui[0], oui[1], oui[2], oui[3], oui[4], oui[5]);
}

// ---- command bus helpers ---------------------------------------------------
static void dispatch(const char* tool, const char* args, char* out, size_t cap) {
    char req[160];
    snprintf(req, sizeof(req), "{\"tool\":\"%s\",\"args\":%s}", tool, args);
    out[0] = 0;
    MonarchCommandBus::dispatchJson(req, out, cap);
}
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
                out[n] = 0; return (*v == '"') ? v + 1 : v;
            }
            while (*v && *v != ',' && *v != '}' && *v != ']' && n + 1 < cap) out[n++] = *v++;
            out[n] = 0; return v;
        }
        p++;
    }
    out[0] = 0; return nullptr;
}

// ---- parse wifi.scan into sAps --------------------------------------------
static void parseScan(const char* j) {
    sApCount = 0; sBestCh = 1; int8_t best = -127;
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
        strncpy(a.ssid, ssid[0] ? ssid : "(hidden)", sizeof(a.ssid) - 1); a.ssid[sizeof(a.ssid)-1]=0;
        strncpy(a.bssid, bssid, sizeof(a.bssid) - 1); a.bssid[sizeof(a.bssid)-1]=0;
        a.rssi = (int8_t)atoi(rssi);
        int c = atoi(ch); if (c < 1 || c > 13) c = 1; a.ch = (uint8_t)c;
        if (a.rssi > best) { best = a.rssi; sBestCh = a.ch; }
        sApCount++;
        const char* close = strchr(q, '}');
        if (!close) break;
        p = close + 1;
    }
    // per-channel tallies (for the scope bars)
    for (int i = 1; i <= 13; i++) sChCount[i] = 0;
    for (int i = 0; i < sApCount; i++) sChCount[sAps[i].ch]++;
}

static void updateScopeBars() {
    // max networks on any channel across 1..13
    int mx = 1;
    for (int i = 1; i <= 13; i++) if (sChCount[i] > mx) mx = sChCount[i];
    for (int ch = 1; ch <= 13; ch++) {
        lv_obj_t* bar = sChBars[ch];
        if (!bar) continue;
        int h = 2 + (int)((long)sChCount[ch] * 26 / mx);   // 2..28px
        lv_obj_set_height(bar, h);
        bool sel = (sFilterCh == ch);
        setBgColorIf(bar, sel ? cWarn() : (sChCount[ch] ? cInfo() : cStroke()));
        setBgOpaIf(bar, sel ? LV_OPA_COVER : (sChCount[ch] ? LV_OPA_70 : LV_OPA_40));
    }
}

static void refreshList() {
    if (!sList) return;
    lv_obj_clean(sList);
    char b[48];
    if (sFilterCh) snprintf(b, sizeof(b), "CH %d · %d networks", sFilterCh, sChCount[sFilterCh]);
    else snprintf(b, sizeof(b), "%d networks", sApCount);
    if (sCountLbl) setText(sCountLbl, b);
    int shown = 0;
    for (int i = 0; i < sApCount; i++) {
        const Ap& a = sAps[i];
        if (sFilterCh && a.ch != sFilterCh) continue;
        lv_obj_t* row = box(sList, CW - 24, 46);
        lv_obj_set_style_radius(row, 10, 0);
        lv_obj_set_style_bg_color(row, cSurf2(), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_50, 0);
        char vend[20]; vendorForBssid(a.bssid, vend, sizeof(vend));
        lv_obj_t* v = label(row, F.small, cText(), vend);
        lv_obj_set_pos(v, 12, 5);
        lv_obj_t* nm = caption(row, a.ssid, cText3());
        lv_obj_set_pos(nm, 12, 26);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
        lv_obj_set_width(nm, CW - 24 - 96);
        snprintf(b, sizeof(b), "CH %u  %d dBm", a.ch, (int)a.rssi);
        lv_obj_t* d = label(row, F.small, cText2(), b);
        lv_obj_align(d, LV_ALIGN_RIGHT_MID, -12, 0);
        shown++;
        if (shown >= 8) break;   // bound the drilled list height
    }
    updateScopeBars();
}

// ---- actions ---------------------------------------------------------------
static void onScan(lv_event_t*) {
    haptic(HAPTIC_CLICK);
    bool wasMon = sMonitor;
    char resp[2300];
    if (wasMon) dispatch("wifi.promiscuous_stop", "{}", resp, sizeof(resp));
    dispatch("wifi.scan", "{}", resp, sizeof(resp));
    parseScan(resp);
    refreshList();
    if (wasMon) {
        char args[32]; snprintf(args, sizeof(args), "{\"channel\":%u}", sBestCh);
        dispatch("wifi.promiscuous_start", args, resp, sizeof(resp));
    }
}

static void setMonBtn() { if (sMonBtn) setButtonText(sMonBtn, sMonitor ? "Monitor ON" : "Monitor"); }

static void onMonitor(lv_event_t*) {
    haptic(HAPTIC_TICK);
    char args[32], resp[96];
    sMonitor = !sMonitor;
    if (sMonitor) {
        snprintf(args, sizeof(args), "{\"channel\":%u}", sBestCh);
        dispatch("wifi.promiscuous_start", args, resp, sizeof(resp));
        DisplayEngine::showToast("Monitor on", "Sniffing busiest channel", 1500, ICO_VISIBILITY);
    } else {
        dispatch("wifi.promiscuous_stop", "{}", resp, sizeof(resp));
    }
    setMonBtn();
}

static void onMac(lv_event_t*) {
    haptic(HAPTIC_TICK);
    char resp[96]; dispatch("wifi.mac_randomize", "{}", resp, sizeof(resp));
    char mac[20] = ""; jsonVal(resp, "\"mac\"", mac, sizeof(mac));
    DisplayEngine::showToast("MAC randomized", mac[0] ? mac : "ok", 1500, ICO_SYNC);
}

// ---- lifecycle -------------------------------------------------------------
static void onShow() {
    char resp[96];
    dispatch("wifi.status", "{}", resp, sizeof(resp));
    char c[8] = ""; jsonVal(resp, "\"connected\"", c, sizeof(c));
    sWasConnected = (strncmp(c, "true", 4) == 0);
}
static void onHide() {
    char resp[96];
    if (sMonitor) { dispatch("wifi.promiscuous_stop", "{}", resp, sizeof(resp)); sMonitor = false; setMonBtn(); }
    if (sWasConnected) dispatch("wifi.join", "{}", resp, sizeof(resp));
}

}  // namespace

void buildReconWifi(lv_obj_t* scr) {
    lv_obj_t* p = pageRoot(scr);
    title(p, "WIFI RECON");

    sCountLbl = caption(p, "Tap Scan", cText2());
    lv_obj_set_pos(sCountLbl, M, CONTENT_Y);

    // ---- per-channel scope strip (13 bars, one row, no wrap) -------------
    // Clears the title row; sits just under it. Each bar: width for 13 cols.
    int barW = (CW - 20) / 13;                 // ~26px
    int stripY = CONTENT_Y + 40;
    lv_obj_t* strip = box(p, CW, 40);
    lv_obj_set_pos(strip, M, stripY);
    lv_obj_remove_flag(strip, LV_OBJ_FLAG_SCROLLABLE);
    for (int ch = 1; ch <= 13; ch++) {
        lv_obj_t* bar = box(strip, barW - 3, 6);
        if (ch == 1) lv_obj_set_pos(bar, 0, 34 - 6);
        else lv_obj_set_pos(bar, (ch - 1) * barW, 34 - 6);
        lv_obj_set_style_radius(bar, 2, 0);
        lv_obj_set_style_bg_color(bar, cStroke(), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_40, 0);
        pressable(bar);
        lv_obj_add_event_cb(bar, [](lv_event_t* e) {
            int ch = (int)(intptr_t)lv_event_get_user_data(e);
            haptic(HAPTIC_TICK);
            sFilterCh = (sFilterCh == ch) ? 0 : ch;   // toggle drill / back to all
            refreshList();
        }, LV_EVENT_CLICKED, (void*)(intptr_t)ch);
        sChBars[ch] = bar;
    }
    // channel numbers under the bars
    for (int ch = 1; ch <= 13; ch++) {
        char b[4]; snprintf(b, sizeof(b), "%d", ch);
        lv_obj_t* cn = label(strip, F.cap, cText3(), b);
        lv_obj_set_pos(cn, (ch - 1) * barW + 2, 0);
    }

    // one bounded, LVGL-scrollable list card (exactly DeauthPage's shape)
    int listH = SCR_H - CONTENT_Y - 220;
    lv_obj_t* listCard = card(p, CW, listH);
    lv_obj_set_pos(listCard, M, stripY + 42);
    sList = box(listCard, CW - 16, LV_SIZE_CONTENT);
    lv_obj_set_pos(sList, 8, 8);
    lv_obj_set_flex_flow(sList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(sList, 8, 0);
    lv_obj_set_scroll_dir(listCard, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(listCard, LV_SCROLLBAR_MODE_OFF);

    int by = stripY + 42 + listH + 12;
    int bw = (CW - 16) / 3;
    lv_obj_t* scanBtn = secondaryButton(p, bw, 56, ICO_WIFI, "Scan");
    lv_obj_set_pos(scanBtn, M, by);
    lv_obj_add_event_cb(scanBtn, onScan, LV_EVENT_CLICKED, nullptr);

    sMonBtn = secondaryButton(p, bw, 56, ICO_VISIBILITY, "Monitor");
    lv_obj_set_pos(sMonBtn, M + bw + 8, by);
    lv_obj_add_event_cb(sMonBtn, onMonitor, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* macBtn = secondaryButton(p, bw, 56, ICO_SYNC, "MAC");
    lv_obj_set_pos(macBtn, M + 2 * (bw + 8), by);
    lv_obj_add_event_cb(macBtn, onMac, LV_EVENT_CLICKED, nullptr);

    nav::PageDef d;
    d.root = p;
    d.onShow = onShow;
    d.onHide = onHide;
    d.refresh = nullptr;        // no periodic work: nothing to crash on
    d.refreshMs = 1000;
    d.ttlMs = 15000;
    nav::registerPage(nav::PG_APP_RECON_WIFI, d);
}

}  // namespace pages
