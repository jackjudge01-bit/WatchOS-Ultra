#pragma once
#include "Config.h"

// ST25R3916 NFC reader via the RFAL stack (NFC-RFAL-fork library).
// The chip is on the SPI bus (shared with LoRa and SD), CS pin defined
// in LilyGoLib. Init happens in LilyGoLib::initNFC() when USING_ST25R3916
// is defined. This manager wraps the RFAL discovery + NDEF read flow.
class NfcManager {
public:
    static bool init();
    static void loop(unsigned long now);   // background task — runs the RFAL worker

    static bool isOnline();                 // RFAL initialized successfully
    static bool isBusy();                   // discovery in progress

    // Start a single discovery cycle (non-blocking). The result is available
    // via getLastResult() after loop() processes the state machine.
    static void requestScan();

    // Result of the last completed scan
    struct TagInfo {
        bool        valid;
        char        uid[32];      // hex string
        uint8_t     uidLen;        // bytes
        char        type[12];      // "NFC-A", "NFC-B", "NFC-F", "NFC-V", "AP2P"
        char        techName[20];  // human-readable: "MIFARE Classic", "ISO 14443-4B", etc.
        bool        hasNdef;
        uint32_t    ndefLen;
        char        ndefHex[512];  // first 256 bytes of NDEF message as hex
    };

    static bool getLastResult(TagInfo* out);

private:
    static bool sOnline;
    static bool sScanRequested;
    static bool sScanRunning;
    static bool sResultReady;
    static TagInfo sLastTag;
};
