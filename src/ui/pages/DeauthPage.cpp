// ============================================================================
//  Monarch Field-Op app: targeted deauth + blackout (item 28)
//  Scan the 2.4 GHz airspace, pick a target AP, kick it off its channel, or
//  blackout every AP in range. Gated behind Field-Op (X) mode.
// ============================================================================
#include "ui/Pages.h"
#include "ui/UiKit.h"
#include "ui/Navigator.h"
#include "MonarchCommandBus.h"
#include "SettingsStorage.h"
#include "DisplayEngine.h"

using namespace ui;

namespace pages {

// Rescan button + full-width blackout at the bottom; a scrollable list of
// discovered APs in the middle. Tapping an AP row deauths it, or you can
// blackout the lot.

namespace {

constexpr int MAX_APS = 12;

struct ApEntry {
    char ssid[33];
    char bssid[18];
    int8_t rssi;
    uint8_t channel;
};

// ---- shared state ---------------------------------------------------------
ApEntry sAps[MAX_APS];
int sApCount = 0;
bool sFieldOp = false;

lv_obj_t* sList = nullptr;
lv_obj_t* sCountLbl = nullptr;
lv_obj_t* sScanBtn = nullptr;
lv_obj_t* sBlackoutBtn = nullptr;
lv_obj_t* sLockPanel = nullptr;
lv_obj_t* sSuitePanel = nullptr;

// ---- tiny JSON field extractor --------------------------------------------
// Read the value after a key (e.g. "ssid":) within the response. Values are
// simple: either "string" or a bare number. Returns the byte after the value.
static const char* jsonStr(const char* p, const char* key, char* out, size_t cap) {
    size_t kl = strlen(key);
    while (p && *p) {
        if (strncmp(p, key, kl) == 0) {
            const char* v = p + kl;
            while (*v == ' ' || *v == ':') v++;
            if (*v == '"') {
                v++;
                size_t n = 0;
                while (*v && *v != '"' && n + 1 < cap) { out[n++] = *v; v++; }
                out[n] = 0;
                return v + 1;   // past closing quote
            }
            // bare number
            size_t n = 0;
            while (*v && *v != ',' && *v != '}' && n + 1 < cap) { out[n++] = *v; v++; }
            out[n] = 0;
            return v;
        }
        p++;
    }
    out[0] = 0;
    return nullptr;
}

static void dispatch(const char* tool, const char* args, char* out, size_t cap) {
    char request[256];
    snprintf(request, sizeof(request), "{\"tool\":\"%s\",\"args\":%s}", tool, args);
    out[0] = 0;
    MonarchCommandBus::dispatchJson(request, out, cap);
}

// ---- parse a wifi.scan response into sAps ----------------------------------
static void parseScan(const char* j) {
    sApCount = 0;
    // Fast-forward to the networks array.
    const char* p = strchr(j, '[');
    if (!p) return;
    p++;   // past '['
    while (p && *p && sApCount < MAX_APS) {
        const char* ent = strchr(p, '{');
        if (!ent) break;
        // Each entry is {"ssid":...,"bssid":...,"rssi":...,"channel":...}
        char ssid[33] = "", bssid[18] = "", rssi[8] = "", ch[4] = "";
        const char* q = jsonStr(ent, "\"ssid\"", ssid, sizeof(ssid));
        if (!q) break;
        q = jsonStr(q, "\"bssid\"", bssid, sizeof(bssid));
        q = jsonStr(q, "\"rssi\"", rssi, sizeof(rssi));
        q = jsonStr(q, "\"channel\"", ch, sizeof(ch));
        if (!q) break;

        ApEntry& a = sAps[sApCount];
        strncpy(a.ssid, ssid[0] ? ssid : "(hidden)", sizeof(a.ssid) - 1);
        a.ssid[sizeof(a.ssid) - 1] = 0;
        strncpy(a.bssid, bssid, sizeof(a.bssid) - 1);
        a.bssid[sizeof(a.bssid) - 1] = 0;
        a.rssi = (int8_t)atoi(rssi);
        a.channel = (uint8_t)atoi(ch);
        if (a.channel < 1 || a.channel > 13) a.channel = 1;
        sApCount++;

        // advance to the next entry: find the next '{' after this entry's '}'
        const char* close = strchr(q, '}');
        if (!close) break;
        p = close + 1;
    }
}

static void refreshList() {
    if (!sList) return;
    lv_obj_clean(sList);

    char b[40];
    snprintf(b, sizeof(b), "APs: %d", sApCount);
    setText(sCountLbl, b);

    for (int i = 0; i < sApCount; i++) {
        const ApEntry& a = sAps[i];
        lv_obj_t* row = box(sList, CW - 24, 52);
        lv_obj_set_pos(row, 0, 0);
        lv_obj_set_style_radius(row, 10, 0);
        lv_obj_set_style_bg_color(row, cSurf2(), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_60, 0);
        pressable(row);

        lv_obj_t* nm = label(row, F.small, cText(), a.ssid);
        lv_obj_set_pos(nm, 12, 6);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
        lv_obj_set_width(nm, CW - 110);

        snprintf(b, sizeof(b), "CH %u  %d dBm", a.channel, (int)a.rssi);
        lv_obj_t* sub = caption(row, b, cText2());
        lv_obj_set_pos(sub, 12, 30);

        lv_obj_t* ic = label(row, F.icoS, cWarn(), ICO_BOLT);
        lv_obj_align(ic, LV_ALIGN_RIGHT_MID, -12, 0);

        lv_obj_add_event_cb(row, [](lv_event_t* e) {
            int idx = (int)(intptr_t)lv_event_get_user_data(e);
            if (idx < 0 || idx >= sApCount) return;
            haptic(HAPTIC_TICK);
            char args[64];
            snprintf(args, sizeof(args),
                     "{\"bssid\":\"%s\",\"channel\":%u,\"count\":16}",
                     sAps[idx].bssid, sAps[idx].channel);
            char resp[128];
            dispatch("wifi.deauth", args, resp, sizeof(resp));
            DisplayEngine::showToast("Deauth", sAps[idx].ssid, 1800, ICO_BOLT);
        }, LV_EVENT_CLICKED, (void*)(intptr_t)i);
    }
}

static void onScan(lv_event_t*) {
    haptic(HAPTIC_CLICK);
    char resp[2048];
    dispatch("wifi.scan", "{}", resp, sizeof(resp));
    parseScan(resp);
    refreshList();
}

static void onBlackoutConfirm(bool ok, void*) {
    if (!ok) return;
    haptic(HAPTIC_ALERT_LONG);
    char resp[128];
    dispatch("wifi.blackout", "{\"count\":8}", resp, sizeof(resp));
    DisplayEngine::showToast("Blackout", "Deauth all in range", 2200, ICO_LOCAL_FIRE_DEPARTMENT);
    // refresh the audience after a blackout so a fresh scan reflects reality
    dispatch("wifi.scan", "{}", resp, sizeof(resp));
    parseScan(resp);
    refreshList();
}

static void onBlackout(lv_event_t*) {
    haptic(HAPTIC_TICK);
    confirmDialog("Blackout?",
                  sApCount > 0 ? "Deauth every AP in range and rescan." : "No APs found yet. Scan first.",
                  "Blackout", "Cancel", onBlackoutConfirm, nullptr, true);
}

}  // namespace

void buildDeauth(lv_obj_t* scr) {
    lv_obj_t* p = pageRoot(scr);
    title(p, "DEAUTH / BLACKOUT");
    nav::PageDef d;

    sFieldOp = SettingsStorage::get().fieldOpUnlocked;

    // ---- Field-Op lock panel (shown when locked) --------------------------
    sLockPanel = box(p, SCR_W, SCR_H);
    lv_obj_set_pos(sLockPanel, 0, 0);
    lv_obj_remove_flag(sLockPanel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* lockIc = label(sLockPanel, F.icoXL, cWarn(), ICO_LOCK);
    lv_obj_align(lockIc, LV_ALIGN_TOP_MID, 0, 150);
    lv_obj_t* lockT = label(sLockPanel, F.body, cText(), "FIELD-OP LOCKED");
    lv_obj_align(lockT, LV_ALIGN_TOP_MID, 0, 240);
    lv_obj_t* lockH = label(sLockPanel, F.small, cText2(),
                            "Unlock X tools from the Control panel\nor Unlock Field-Op in Tools first.");
    lv_obj_align(lockH, LV_ALIGN_TOP_MID, 0, 272);
    lv_obj_set_style_text_align(lockH, LV_TEXT_ALIGN_CENTER, 0);

    // ---- Suite panel (shown when unlocked) --------------------------------
    sSuitePanel = box(p, SCR_W, SCR_H);
    lv_obj_set_pos(sSuitePanel, 0, 0);
    lv_obj_remove_flag(sSuitePanel, LV_OBJ_FLAG_SCROLLABLE);

    sCountLbl = caption(sSuitePanel, "APs: 0", cText2());
    lv_obj_set_pos(sCountLbl, M, CONTENT_Y);

    // AP list — vertical scroll within the page (LVGL scroll, simple list)
    lv_obj_t* listCard = card(sSuitePanel, CW, SCR_H - CONTENT_Y - 150);
    lv_obj_set_pos(listCard, M, CONTENT_Y + 28);
    sList = box(listCard, CW - 16, LV_SIZE_CONTENT);
    lv_obj_set_pos(sList, 8, 8);
    lv_obj_remove_flag(sList, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(sList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(sList, 8, 0);
    // make the card scrollable by LVGL for many APs
    lv_obj_set_scroll_dir(listCard, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(listCard, LV_SCROLLBAR_MODE_OFF);

    int by = CONTENT_Y + 28 + (SCR_H - CONTENT_Y - 150) + 12;
    sScanBtn = secondaryButton(sSuitePanel, (CW - 14) / 2, 56, ICO_REFRESH, "Scan");
    lv_obj_set_pos(sScanBtn, M, by);
    lv_obj_add_event_cb(sScanBtn, onScan, LV_EVENT_CLICKED, nullptr);

    sBlackoutBtn = dangerButton(sSuitePanel, (CW - 14) / 2, 56, ICO_LOCAL_FIRE_DEPARTMENT, "Blackout");
    lv_obj_set_pos(sBlackoutBtn, M + (CW - 14) / 2 + 14, by);
    lv_obj_add_event_cb(sBlackoutBtn, onBlackout, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* hint = caption(sSuitePanel, "TAP AN AP TO DEAUTH IT", cText3());
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -24);

    // show the right panel
    setHidden(sLockPanel, sFieldOp);
    setHidden(sSuitePanel, !sFieldOp);

    d.root = p;
    d.refresh = [](bool) {
        bool fu = SettingsStorage::get().fieldOpUnlocked;
        if (fu != sFieldOp) {
            sFieldOp = fu;
            if (sLockPanel) setHidden(sLockPanel, sFieldOp);
            if (sSuitePanel) setHidden(sSuitePanel, !sFieldOp);
        }
    };
    d.refreshMs = 1000;
    d.ttlMs = 15000;
    nav::registerPage(nav::PG_APP_DEAUTH, d);
}

}  // namespace pages
