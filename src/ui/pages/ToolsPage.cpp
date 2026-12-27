// ============================================================================
//  Monarch field-op tool suite UI page
//  Exposes every MonarchCommandBus tool through on-screen buttons.
//  Tapping a button dispatches the tool and shows the JSON result below.
// ============================================================================
#include "ui/Pages.h"
#include "ui/UiKit.h"
#include "ui/Navigator.h"
#include "MonarchCommandBus.h"
#include "SettingsStorage.h"

using namespace ui;

namespace pages {

// ---- layout constants ------------------------------------------------------
static constexpr int BTN_W = CW;
static constexpr int BTN_H = 56;
static constexpr int GAP   = 8;
static constexpr int RESULT_H = 200;

// ---- state ----------------------------------------------------------------
static lv_obj_t* sResult;
static lv_obj_t* sResultScroll;
static char sResultText[1024];
static bool sFieldOpUnlocked = false;

// ---- dispatch helper ------------------------------------------------------
static void dispatch(const char* toolName, const char* argsJson) {
    char request[256];
    snprintf(request, sizeof(request), "{\"tool\":\"%s\",\"args\":%s}",
             toolName, argsJson);

    char response[768];
    response[0] = 0;
    MonarchCommandBus::dispatchJson(request, response, sizeof(response));

    if (response[0] == 0) {
        snprintf(sResultText, sizeof(sResultText), "No response");
    } else {
        strncpy(sResultText, response, sizeof(sResultText) - 1);
        sResultText[sizeof(sResultText) - 1] = 0;
    }

    if (sResult) {
        lv_label_set_text(sResult, sResultText);
        lv_obj_scroll_to_y(sResultScroll, 0, LV_ANIM_OFF);
    }
    haptic(HAPTIC_TICK);
}

// ---- tool entries ----------------------------------------------------------
struct ToolEntry {
    const char* name;
    const char* tool;
    const char* args;
    const char* icon;
    bool fieldOp;
};

static const ToolEntry TOOLS[] = {
    // WiFi
    {"WiFi Scan",         "wifi.scan",           "{}", ICO_WIFI,       false},
    {"WiFi Results",      "wifi.results",        "{}", ICO_WIFI,       false},
    {"WiFi Status",       "wifi.status",         "{}", ICO_WIFI,       false},
    {"WiFi Join",         "wifi.join",            "{}", ICO_WIFI,       false},
    {"MAC Randomize",     "wifi.mac_randomize",  "{}", ICO_WIFI,       false},
    {"Promisc Start",     "wifi.promiscuous_start","{\"channel\":1}", ICO_WIFI, false},
    {"Promisc Stop",      "wifi.promiscuous_stop","{}", ICO_WIFI,      false},
    {"Promisc Status",    "wifi.promiscuous_status","{}", ICO_WIFI,   false},
    {"NTP Sync",          "wifi.ntp_sync",       "{}", ICO_WIFI,       false},
    {"AP Start",          "wifi.ap_start",       "{}", ICO_WIFI,       false},
    {"AP Stop",           "wifi.ap_stop",        "{}", ICO_WIFI,       false},
    {"AP Status",         "wifi.ap_status",      "{}", ICO_WIFI,       false},
    // WiFi field-op
    {"WiFi Deauth",       "wifi.deauth",         "{\"channel\":1,\"count\":8}", ICO_LOCAL_FIRE_DEPARTMENT, true},
    {"Beacon Spam",       "wifi.beacon_spam",    "{\"channel\":1,\"count\":10}", ICO_PODCASTS, true},
    {"Raw TX",            "wifi.raw_tx",         "{\"frame\":\"c0\"}", ICO_BOLT, true},
    // LAN
    {"Host Discovery",    "lan.host_discovery",  "{}", ICO_SATELLITE_ALT, false},
    {"Port Scan",         "lan.port_scan",       "{\"target\":\"192.168.1.1\"}", ICO_RADAR, false},
    {"DNS Lookup",        "lan.dns_lookup",      "{\"host\":\"google.com\"}", ICO_EXPLORE, false},
    {"HTTP Recon",        "lan.http_recon",       "{\"url\":\"https://example.com\"}", ICO_EXPLORE, false},
    {"Netcat",            "lan.netcat",           "{\"target\":\"192.168.1.1\",\"port\":80}", ICO_CLOUD, false},
    // BLE
    {"BLE Scan",          "ble.scan",            "{\"duration\":5}", ICO_SMARTPHONE, false},
    {"BLE Status",        "ble.status",          "{}", ICO_SMARTPHONE, false},
    {"BLE Advertise",     "ble.advertise",       "{\"name\":\"MONARCH\"}", ICO_PODCASTS, false},
    {"BLE Adv Stop",      "ble.advertise_stop",  "{}", ICO_SMARTPHONE, false},
    {"BLE GATT Explore",  "ble.gatt_explore",    "{\"mac\":\"AA:BB:CC:DD:EE:FF\"}", ICO_SMARTPHONE, false},
    // BLE field-op
    {"BLE Spam",          "ble.spam",            "{\"count\":20}", ICO_LOCAL_FIRE_DEPARTMENT, true},
    {"Media Key",         "ble.media_key",       "{\"key\":\"PLAY\"}", ICO_VOLUME_UP, true},
    // LoRa
    {"LoRa Status",       "lora.status",         "{}", ICO_PODCASTS, false},
    {"LoRa Inbox",        "lora.inbox",          "{}", ICO_PODCASTS, false},
    {"LoRa Peers",        "lora.peers",          "{}", ICO_PODCASTS, false},
    {"LoRa Spectrum",    "lora.spectrum",       "{}", ICO_RADAR, false},
    {"LoRa Send",         "lora.send",           "{\"message\":\"MONARCH PING\"}", ICO_PODCASTS, false},
    {"LoRa SOS",          "lora.sos",            "{}", ICO_LOCAL_FIRE_DEPARTMENT, false},
    // LoRa field-op
    {"CW Blast",          "lora.cw_blast",       "{\"freq\":869.525,\"duration\":3}", ICO_BOLT, true},
    {"LoRa TX Raw",       "lora.tx_raw",         "{\"data\":\"4d4f4e\"}", ICO_PODCASTS, true},
    // GPS
    {"GPS Status",        "gps.status",          "{}", ICO_GPS_FIXED, false},
    {"GPS Position",      "gps.position",        "{}", ICO_MY_LOCATION, false},
    {"GPS Sats",          "gps.sats",            "{}", ICO_SATELLITE_ALT, false},
    {"GPS Request Fix",   "gps.request_fix",     "{}", ICO_LOCATION_SEARCHING, false},
    // NFC
    {"NFC Scan",          "nfc.scan",            "{}", ICO_SENSORS, false},
    // Audio
    {"Audio Play",        "audio.play",          "{\"effect\":\"chime\"}", ICO_VOLUME_UP, false},
    {"Audio Tone",        "audio.tone",          "{\"freq\":440,\"duration\":500}", ICO_VOLUME_UP, false},
    // USB
    {"USB Mode",          "usb.mode",            "{}", ICO_KEYBOARD, false},
    {"USB MSC",           "usb.msc",             "{}", ICO_KEYBOARD, false},
    // System
    {"System Info",       "system.info",         "{}", ICO_MEMORY, false},
    {"Field-Op Status",   "field_op.status",     "{}", ICO_LOCK, false},
    // Field-Op gate
    {"Field-Op Unlock",   "field_op.unlock",     "{\"code\":\"\"}", ICO_LOCK, false},
    {"Field-Op Lock",     "field_op.lock",       "{}", ICO_LOCK, false},
};
static const int N_TOOLS = sizeof(TOOLS) / sizeof(TOOLS[0]);

// ---- button handler -------------------------------------------------------
static void onTool(lv_event_t* e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= N_TOOLS) return;
    const ToolEntry& t = TOOLS[idx];

    if (t.fieldOp && !sFieldOpUnlocked) {
        sFieldOpUnlocked = SettingsStorage::get().fieldOpUnlocked;
        if (!sFieldOpUnlocked) {
            if (sResult) lv_label_set_text(sResult,
                "{\"ok\":false,\"error\":\"field_op_locked\","
                "\"hint\":\"Unlock field-op mode first\"}");
            haptic(HAPTIC_ALERT_SHORT);
            return;
        }
    }

    dispatch(t.tool, t.args);
}

// ---- category grouping -----------------------------------------------------
// Section title for a tool, keyed on its command prefix. Returns a stable
// literal pointer so callers can detect a section change by pointer identity.
static const char* toolSection(const char* tool) {
    if (!strncmp(tool, "wifi.", 5))     return "WIFI";
    if (!strncmp(tool, "lan.", 4))      return "LAN / NETWORK";
    if (!strncmp(tool, "ble.", 4))      return "BLUETOOTH LE";
    if (!strncmp(tool, "lora.", 5))     return "LORA / SUB-GHZ";
    if (!strncmp(tool, "gps.", 4))      return "GPS";
    if (!strncmp(tool, "nfc.", 4))      return "NFC";
    if (!strncmp(tool, "audio.", 6))    return "AUDIO";
    if (!strncmp(tool, "usb.", 4))      return "USB";
    if (!strncmp(tool, "field_op.", 9)) return "FIELD-OP GATE";
    if (!strncmp(tool, "system.", 7))   return "SYSTEM";
    return "OTHER";
}

// ---- build the page -------------------------------------------------------
void buildTools(lv_obj_t* scr) {
    lv_obj_t* p = pageRoot(scr);
    title(p, "TOOLS");

    // Scrollable viewport
    lv_obj_t* view = box(p, SCR_W, SCR_H - CONTENT_Y - RESULT_H - GAP);
    lv_obj_set_pos(view, 0, CONTENT_Y);
    lv_obj_remove_flag(view, LV_OBJ_FLAG_SCROLLABLE);

    // Scrollable grid of tool buttons
    lv_obj_t* grid = box(view, SCR_W, LV_SIZE_CONTENT);
    lv_obj_set_pos(grid, 0, 0);
    lv_obj_remove_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(grid, GAP, 0);
    lv_obj_set_style_pad_hor(grid, M, 0);
    lv_obj_set_style_pad_top(grid, 4, 0);
    lv_obj_set_style_pad_bottom(grid, 8, 0);

    const char* lastSection = nullptr;
    for (int i = 0; i < N_TOOLS; i++) {
        const ToolEntry& t = TOOLS[i];

        // Full-width section header whenever the category changes. lv_pct(100)
        // forces its own row in the ROW_WRAP flow so the buttons group beneath.
        const char* section = toolSection(t.tool);
        if (section != lastSection) {
            lv_obj_t* hdr = sectionHeader(grid, -1, section);
            lv_obj_set_width(hdr, lv_pct(100));
            lv_obj_set_style_text_color(hdr, cText2(), 0);
            lv_obj_set_style_text_letter_space(hdr, 2, 0);
            lv_obj_set_style_margin_top(hdr, lastSection ? 14 : 0, 0);
            lv_obj_set_style_margin_bottom(hdr, 2, 0);
            lastSection = section;
        }

        lv_obj_t* btn = secondaryButton(grid, BTN_W / 2 - GAP, BTN_H, t.icon, t.name);
        pressable(btn);

        // Field-op (aggressive / X-class) tools: accent border so the gated
        // set is visible at a glance. Follows the user accent via accReg.
        if (t.fieldOp) {
            lv_obj_set_style_border_width(btn, 2, 0);
            lv_obj_set_style_border_color(btn, accent(), 0);
            accReg(btn, ACC_BORDER);
        }

        lv_obj_add_event_cb(btn, onTool, LV_EVENT_CLICKED, (void*)(intptr_t)i);
    }

    // Result panel at the bottom
    int resultY = CONTENT_Y + (SCR_H - CONTENT_Y - RESULT_H - GAP);
    lv_obj_t* resultCard = card(p, BTN_W, RESULT_H);
    lv_obj_set_pos(resultCard, M, resultY);

    lv_obj_t* resultTitle = caption(resultCard, "RESULT", cText3());
    lv_obj_set_style_text_letter_space(resultTitle, 2, 0);
    lv_obj_align(resultTitle, LV_ALIGN_TOP_LEFT, 12, 6);

    sResultScroll = box(resultCard, BTN_W - 24, RESULT_H - 32);
    lv_obj_set_pos(sResultScroll, 12, 22);
    lv_obj_add_flag(sResultScroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(sResultScroll, LV_OPA_TRANSP, 0);

    sResult = label(sResultScroll, F.small, cText(), "Tap a tool to run it.");
    lv_obj_set_width(sResult, BTN_W - 24);
    lv_obj_set_style_text_align(sResult, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_color(sResult, cText(), 0);

    // Register the page
    nav::PageDef d;
    d.root = p;
    d.refreshMs = 5000;
    d.ttlMs = 0;
    d.scrollView = view;
    d.scrollContent = grid;
    d.refresh = [](bool force) {
        sFieldOpUnlocked = SettingsStorage::get().fieldOpUnlocked;
    };
    nav::registerPage(nav::PG_APP_TOOLS, d);
}

}  // namespace pages
