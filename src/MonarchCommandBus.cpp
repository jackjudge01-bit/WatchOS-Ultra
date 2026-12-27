#include "MonarchCommandBus.h"
#include "SettingsStorage.h"
#include "DisplayEngine.h"
#include "ui/Icons.h"
#include <string.h>
#include <stdio.h>

namespace MonarchCommandBus {
namespace {
struct Tool { char name[40]; Access access; Handler handler; };
static Tool tools[80];
static uint8_t toolCount = 0;

static const char* skipSpace(const char* p) {
    while (p && *p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    return p;
}

static const char* valueStart(const char* objectJson, const char* key) {
    if (!objectJson || !key) return nullptr;
    char quoted[48];
    if (snprintf(quoted, sizeof(quoted), "\"%s\"", key) >= (int)sizeof(quoted)) return nullptr;
    const char* p = strstr(objectJson, quoted);
    if (!p) return nullptr;
    p = skipSpace(p + strlen(quoted));
    if (*p++ != ':') return nullptr;
    return skipSpace(p);
}

static bool copyJsonString(const char*& p, char* out, size_t cap) {
    if (!p || !out || cap == 0 || *p != '"') return false;
    ++p;
    size_t n = 0;
    while (*p && *p != '"') {
        char c = *p++;
        if (c == '\\') {
            c = *p++;
            if (!c) return false;
            if (c == 'n') c = '\n'; else if (c == 'r') c = '\r'; else if (c == 't') c = '\t';
            else if (c == '"' || c == '\\' || c == '/') { }
            else return false;
        }
        if (n + 1 >= cap) return false;
        out[n++] = c;
    }
    if (*p != '"') return false;
    out[n] = '\0';
    return true;
}

static bool extractTool(const char* request, char* name, size_t cap) {
    const char* p = valueStart(request, "tool");
    return copyJsonString(p, name, cap);
}

static const char* extractArgs(const char* request) {
    const char* p = valueStart(request, "args");
    return p && *p == '{' ? p : "{}";
}

static bool jsonEscapeInto(const char* in, char* out, size_t cap) {
    size_t n = 0;
    for (const unsigned char* p = (const unsigned char*)(in ? in : ""); *p; ++p) {
        const char* esc = nullptr;
        if (*p == '"') esc = "\\\"";
        else if (*p == '\\') esc = "\\\\";
        else if (*p == '\n') esc = "\\n";
        else if (*p == '\r') esc = "\\r";
        if (esc) {
            size_t m = strlen(esc);
            if (n + m >= cap) return false;
            memcpy(out + n, esc, m); n += m;
        } else {
            if (*p < 0x20 || n + 1 >= cap) return false;
            out[n++] = (char)*p;
        }
    }
    out[n] = '\0';
    return true;
}

static bool statusTool(const char*, char* out, size_t cap) {
    const SystemSettings& s = SettingsStorage::get();
    int n = snprintf(out, cap,
        "{\"mode\":\"%s\",\"field_op_unlocked\":%s,\"xai_configured\":%s}",
        s.opMode == OPMODE_ORCA ? "orca" : "manual",
        s.fieldOpUnlocked ? "true" : "false",
        SettingsStorage::hasXaiKey() ? "true" : "false");
    return n > 0 && (size_t)n < cap;
}

static bool modeTool(const char* args, char* out, size_t cap) {
    char mode[16];
    if (!getString(args, "mode", mode, sizeof(mode))) return false;
    SystemSettings& s = SettingsStorage::get();
    if (!strcmp(mode, "manual")) s.opMode = OPMODE_MANUAL;
    else if (!strcmp(mode, "orca")) s.opMode = OPMODE_ORCA;
    else return false;
    SettingsStorage::save();
    int n = snprintf(out, cap, "{\"mode\":\"%s\"}", mode);
    return n > 0 && (size_t)n < cap;
}

static bool notifyTool(const char* args, char* out, size_t cap) {
    char title[41] = "MONARCH", message[161] = "Command received";
    getString(args, "title", title, sizeof(title));
    getString(args, "message", message, sizeof(message));
    char et[96], em[320];
    if (!jsonEscapeInto(title, et, sizeof(et)) || !jsonEscapeInto(message, em, sizeof(em))) return false;
    int n = snprintf(out, cap, "{\"title\":\"%s\",\"message\":\"%s\"}", et, em);
    if (n <= 0 || (size_t)n >= cap) return false;
    DisplayEngine::showNotification(title, message, 6000, ICO_SMARTPHONE);
    return true;
}

static void registerBuiltins() {
    static bool done = false;
    if (done) return;
    done = true;
    registerTool("system.status", Access::PG, statusTool);
    registerTool("system.mode", Access::PG, modeTool);
    registerTool("notify", Access::PG, notifyTool);
}
}

bool getString(const char* objectJson, const char* key, char* out, size_t outCapacity) {
    const char* p = valueStart(objectJson, key);
    return copyJsonString(p, out, outCapacity);
}

bool registerTool(const char* name, Access access, Handler handler) {
    if (!name || !*name || !handler || strlen(name) >= sizeof(tools[0].name)) return false;
    for (uint8_t i = 0; i < toolCount; ++i) if (!strcmp(tools[i].name, name)) return false;
    if (toolCount >= sizeof(tools) / sizeof(tools[0])) return false;
    Tool& t = tools[toolCount++];
    strlcpy(t.name, name, sizeof(t.name));
    t.access = access;
    t.handler = handler;
    return true;
}

bool dispatchJson(const char* requestJson, char* responseJson, size_t responseCapacity) {
    if (!responseJson || responseCapacity == 0) return false;
    registerBuiltins();
    char name[40], result[768];
    if (!extractTool(requestJson, name, sizeof(name))) {
        snprintf(responseJson, responseCapacity, "{\"ok\":false,\"error\":\"bad_request\"}");
        return false;
    }
    for (uint8_t i = 0; i < toolCount; ++i) {
        Tool& t = tools[i];
        if (strcmp(t.name, name)) continue;
        if (t.access == Access::FieldOp && !SettingsStorage::get().fieldOpUnlocked) {
            snprintf(responseJson, responseCapacity, "{\"ok\":false,\"error\":\"field_op_locked\"}");
            return false;
        }
        bool ok = t.handler(extractArgs(requestJson), result, sizeof(result));
        if (!ok) {
            snprintf(responseJson, responseCapacity, "{\"ok\":false,\"error\":\"invalid_arguments\"}");
            return false;
        }
        int n = snprintf(responseJson, responseCapacity, "{\"ok\":true,\"tool\":\"%s\",\"result\":%s}", t.name, result);
        return n > 0 && (size_t)n < responseCapacity;
    }
    snprintf(responseJson, responseCapacity, "{\"ok\":false,\"error\":\"unknown_tool\"}");
    return false;
}
}
