// Monarch top-level launcher — field-instrument home page.
// Matches the approved reference design (see mockup): MONARCH wordmark header
// with an orange FIELD OPS chip, and a grid of teal mark-tiles. Category tiles
// (Recon, Data Bank, Orca) drill into a submenu; leaf tiles open their app.
#include "ui/Pages.h"
#include "ui/UiKit.h"
#include "ui/Navigator.h"
#include "DisplayEngine.h"
#include "SettingsStorage.h"

using namespace ui;

namespace pages {

// Monarch mark: teal tile + black glyph (handover §5). We draw the teal square
// and overlay the spec-light glyph; the real insignia is applied at boot.
static const uint32_t MARK_TEAL   = 0x3CB2B8;   // teal tile
static const uint32_t MARK_INK    = 0x241F21;   // black glyph ("M")

// The Monarch accent (burnt orange) is reserved for gated / Field-Op (the X
// class). Nothing at the top level is X, so the only accent here is the header
// chip and the title underline — both drawn with the shared, user-settable
// accent() instead of a hardcoded literal, so every page stays in step.

enum Kind : uint8_t { K_APP, K_CAT };

struct MenuEntry {
    const char* name;
    const char* icon;
    Kind kind;
    nav::PageId page;
    const MenuEntry* children;      // for categories
    int childCount;
};

// --- submenu for Data Bank (media + future data apps) ---
static const MenuEntry SUB_DATABANK[] = {
    {"Media",   ICO_PLAY_ARROW,   K_APP, nav::PG_APP_MEDIA,  nullptr, 0},
    {"Files",   ICO_LAYERS,       K_APP, nav::PG_APP_CONNECT, nullptr, 0},
};
// --- submenu for Recon (passive WiFi recon drill-in) ---
static const MenuEntry SUB_RECON[] = {
    {"WiFi",    ICO_WIFI,         K_APP, nav::PG_APP_RECON_WIFI, nullptr, 0},
    {"Deauth",  ICO_LOCAL_FIRE_DEPARTMENT, K_APP, nav::PG_APP_DEAUTH, nullptr, 0},
};

static const MenuEntry APPS[] = {
    {"Faces",     ICO_WATCH,              K_APP, nav::PG_APP_FACES,     nullptr, 0},
    {"Calendar",  ICO_CALENDAR_MONTH,     K_APP, nav::PG_AGENDA,       nullptr, 0},
    {"Stopwatch", ICO_TIMER,              K_APP, nav::PG_APP_STOPWATCH,nullptr, 0},
    {"Position",  ICO_MY_LOCATION,        K_APP, nav::PG_POSITION,     nullptr, 0},
    {"LoRa",      ICO_PODCASTS,           K_APP, nav::PG_LORA,         nullptr, 0},
    {"Notifs",    ICO_NOTIFICATIONS,      K_APP, nav::PG_NOTIFS,       nullptr, 0},
    {"Data Bank", ICO_LAYERS,             K_CAT, nav::PG_COUNT,        SUB_DATABANK, 2},
    {"Settings",  ICO_SETTINGS,           K_APP, nav::PG_APP_SETTINGS, nullptr, 0},
    {"Power",     ICO_POWER_SETTINGS_NEW, K_APP, nav::PG_APP_POWER,    nullptr, 0},
    {"Tools",     ICO_BOLT,               K_APP, nav::PG_APP_TOOLS,    nullptr, 0},
    {"Recon",     ICO_RADAR,              K_CAT, nav::PG_COUNT,        SUB_RECON,  2},
    {"Orca",      ICO_LOCK,               K_CAT, nav::PG_COUNT,        nullptr, 0},
};
static const int N_MENU = sizeof(APPS) / sizeof(APPS[0]);

// --- simple drill-in stack (one level; enough for the reference) ---
static lv_obj_t* sRootHead = nullptr;
static lv_obj_t* sRootView = nullptr;
static lv_obj_t* sRootGrid = nullptr;   // tall content child the navigator scrolls
static const MenuEntry* sCurrent = APPS;
static int sCurrentCount = N_MENU;
static bool sDrilled = false;

static void buildGrid(lv_obj_t* parent, const MenuEntry* entries, int count);

static void showHeader(const char* titleTxt, bool withBack, const char* chip) {
    if (!sRootHead) return;
    lv_obj_clean(sRootHead);

    // wordmark
    lv_obj_t* t = label(sRootHead, F.title, cText(), titleTxt);
    lv_obj_set_style_text_letter_space(t, 3, 0);
    lv_obj_set_pos(t, M_HEAD, 22);

    // orange field-ops chip (top right)
    if (chip) {
        lv_obj_t* pill = ui::pill(sRootHead, chip, accent());
        lv_obj_align(pill, LV_ALIGN_TOP_RIGHT, -M_HEAD + 24, 8);
    }

    // back chevron when drilled in
    if (withBack) {
        lv_obj_t* back = iconButton(sRootHead, 40, ICO_ARROW_BACK, cSurf2(), cText());
        lv_obj_set_pos(back, M_HEAD, 22);
        pressable(back);
        lv_obj_add_event_cb(back, [](lv_event_t*) {
            haptic(HAPTIC_TICK);
            sDrilled = false;
            sCurrent = APPS;
            sCurrentCount = N_MENU;
            buildGrid(sRootGrid, sCurrent, sCurrentCount);
            showHeader("MENU", false, "FIELD OPS");
            nav::markDirty(nav::PG_LAUNCHER);
        }, LV_EVENT_CLICKED, NULL);
    }
}

static void buildGrid(lv_obj_t* parent, const MenuEntry* entries, int count) {
    if (!parent) return;
    lv_obj_clean(parent);

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(parent, 16, 0);
    lv_obj_set_style_pad_hor(parent, 10, 0);
    lv_obj_set_style_pad_top(parent, 6, 0);
    lv_obj_set_style_pad_bottom(parent, 64, 0);

    // Explicit content height: the composited scroller derives its scroll range
    // from lv_obj_get_height(scrollContent), and LV_SIZE_CONTENT under-reports on
    // a flex-wrap grid before layout settles — which stranded every tile past the
    // first screen (Recon/Orca). 3 columns; 120 px cells; 16 px row gap.
    int rows = (count + 2) / 3;
    lv_obj_set_height(parent, 6 + rows * 120 + (rows > 1 ? (rows - 1) * 16 : 0) + 64);

    for (int i = 0; i < count; i++) {
        const MenuEntry& a = entries[i];
        lv_obj_t* cell = box(parent, 120, 120);
        pressable(cell);

        // teal mark tile (square) with pale-blue glyph
        lv_obj_t* disc = box(cell, 84, 84);
        lv_obj_remove_flag(disc, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(disc, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_style_radius(disc, 18, 0);            // slight rounding
        lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(disc, lv_color_hex(MARK_TEAL), 0);
        lv_obj_t* ic = label(disc, F.icoL, lv_color_hex(MARK_INK), a.icon);
        lv_obj_center(ic);

        lv_obj_t* nm = label(cell, F.small, cText(), a.name);
        lv_obj_set_width(nm, 120);
        lv_obj_set_style_text_align(nm, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_DOT);
        lv_obj_align(nm, LV_ALIGN_BOTTOM_MID, 0, 0);

        lv_obj_add_event_cb(cell, [](lv_event_t* e) {
            int idx = (int)(intptr_t)lv_event_get_user_data(e);
            if (idx < 0 || idx >= sCurrentCount) return;
            const MenuEntry& a = sCurrent[idx];
            haptic(HAPTIC_TICK);
            if (a.kind == K_CAT && a.childCount > 0) {
                sDrilled = true;
                sCurrent = a.children;
                sCurrentCount = a.childCount;
                buildGrid(sRootGrid, sCurrent, sCurrentCount);
                showHeader(a.name, true, "FIELD OPS");
                nav::markDirty(nav::PG_LAUNCHER);
                return;
            }
            if (a.kind == K_APP && a.page != nav::PG_COUNT) {
                if (nav::isCarousel(a.page) || a.page == nav::PG_NOTIFS) {
                    nav::go(a.page);
                } else {
                    nav::openApp(a.page);
                }
            }
        }, LV_EVENT_CLICKED, (void*)(intptr_t)i);
    }
}

void buildLauncher(lv_obj_t* scr) {
    lv_obj_t* p = pageRoot(scr);

    // header area (over the composited scroller, not scrolled)
    sRootHead = box(p, SCR_W, CONTENT_Y);
    lv_obj_set_pos(sRootHead, 0, 0);
    lv_obj_remove_flag(sRootHead, LV_OBJ_FLAG_SCROLLABLE);

    // fixed viewport below the header; the tall grid is moved by the navigator.
    sRootView = box(p, SCR_W, SCR_H - CONTENT_Y);
    lv_obj_set_pos(sRootView, 0, CONTENT_Y);
    lv_obj_remove_flag(sRootView, LV_OBJ_FLAG_SCROLLABLE);

    // Tall content child the navigator moves (y = -offset); height grows with
    // the grid so maxOff = contentHeight - viewportHeight > 0 and it scrolls.
    sRootGrid = box(sRootView, SCR_W, LV_SIZE_CONTENT);
    lv_obj_set_pos(sRootGrid, 0, 0);
    lv_obj_remove_flag(sRootGrid, LV_OBJ_FLAG_SCROLLABLE);

    sCurrent = APPS;
    sCurrentCount = N_MENU;
    sDrilled = false;

    buildGrid(sRootGrid, sCurrent, sCurrentCount);
    showHeader("MENU", false, "FIELD OPS");
    // replicate the title() underline (orange accent) under the wordmark
    lv_obj_t* u = box(sRootHead, 28, 4);
    lv_obj_set_style_radius(u, 2, 0);
    lv_obj_set_style_bg_opa(u, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(u, accent(), 0);
    accReg(u, ACC_BG);
    lv_obj_set_pos(u, M_HEAD, 66);

    nav::PageDef d;
    d.root = p;
    d.refreshMs = 0xFFFF;
    d.ttlMs = 0;
    d.scrollView = sRootView;
    d.scrollContent = sRootGrid;   // tall grid moves inside the fixed viewport
    nav::registerPage(nav::PG_LAUNCHER, d);
}

}  // namespace pages
