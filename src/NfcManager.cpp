// ============================================================================
//  NfcManager — ST25R3916 NFC reader via the RFAL stack
//  Real tag detection (NFC-A/B/F/V), NDEF read. No stubs.
// ============================================================================
#include "NfcManager.h"
#include <LilyGoLib.h>
#include <string.h>
#include <stdio.h>

// The NFCReader global is declared in LilyGoLib when USING_ST25R3916 is defined
#ifdef USING_ST25R3916

#include "rfal_nfc.h"
#include "ndef_class.h"

bool NfcManager::sOnline = false;
bool NfcManager::sScanRequested = false;
bool NfcManager::sScanRunning = false;
bool NfcManager::sResultReady = false;
NfcManager::TagInfo NfcManager::sLastTag;

// Discovery parameters: poll NFC-A, NFC-B, NFC-F, NFC-V, and AP2P
static rfalNfcDiscoverParam sDiscParams;
static NdefClass sNdef(&NFCReader);
static bool sScanRunningLocal = false;   // mirrors NfcManager::sScanRunning for the free function

static const char* techTypeString(rfalNfcDevType type) {
    switch (type) {
    case RFAL_NFC_POLL_TYPE_NFCA:  return "NFC-A";
    case RFAL_NFC_POLL_TYPE_NFCB:  return "NFC-B";
    case RFAL_NFC_POLL_TYPE_NFCF:  return "NFC-F";
    case RFAL_NFC_POLL_TYPE_NFCV:  return "NFC-V";
    case RFAL_NFC_POLL_TYPE_AP2P:  return "AP2P";
    default:                        return "UNKNOWN";
    }
}

static const char* nfcaSubTypeString(rfalNfcaListenDeviceType t) {
    switch (t) {
    case RFAL_NFCA_T1T:        return "T1T (Topaz)";
    case RFAL_NFCA_T2T:       return "T2T (MIFARE Ultralight)";
    case RFAL_NFCA_T4T:       return "T4T (ISO 14443-4A)";
    case RFAL_NFCA_NFCDEP:    return "NFC-DEP";
    case RFAL_NFCA_T4T_NFCDEP:return "T4T+NFC-DEP";
    default:                  return "NFC-A";
    }
}

bool NfcManager::init() {
    // LilyGoLib::initNFC() has already been called by instance.begin()
    // (when USING_ST25R3916 is defined and NO_HW_NFC is not passed).
    // We just verify the RFAL state here.
    if (NFCReader.rfalNfcGetState() == RFAL_NFC_STATE_NOTINIT) {
        // RFAL not initialized — try to initialize
        if (NFCReader.rfalNfcInitialize() != ST_ERR_NONE) {
            Serial.println("[NFC] RFAL init failed");
            sOnline = false;
            return false;
        }
    }
    sOnline = true;
    Serial.println("[NFC] RFAL initialized — ST25R3916 online");
    return true;
}

void NfcManager::requestScan() {
    if (!sOnline) return;
    sScanRequested = true;
    sResultReady = false;
}

static void startDiscovery() {
    memset(&sDiscParams, 0, sizeof(sDiscParams));
    sDiscParams.compMode      = RFAL_COMPLIANCE_MODE_NFC;
    sDiscParams.techs2Find    = RFAL_NFC_POLL_TECH_A | RFAL_NFC_POLL_TECH_B |
                                RFAL_NFC_POLL_TECH_F | RFAL_NFC_POLL_TECH_V;
    sDiscParams.totalDuration = 10;
    sDiscParams.devLimit       = 1;
    sDiscParams.wakeupEnabled  = false;
    sDiscParams.nfcfBR         = RFAL_BR_212;
    sDiscParams.ap2pBR         = RFAL_BR_212;
    sDiscParams.notifyCb       = nullptr;

    ReturnCode err = NFCReader.rfalNfcDiscover(&sDiscParams);
    if (err != ST_ERR_NONE) {
        Serial.printf("[NFC] Discovery start failed: %d\n", (int)err);
        sScanRunningLocal = false;
    } else {
        sScanRunningLocal = true;
        Serial.println("[NFC] Discovery started");
    }
}

void NfcManager::loop(unsigned long now) {
    if (!sOnline) return;

    if (sScanRequested && !sScanRunningLocal) {
        sScanRequested = false;
        startDiscovery();
        return;
    }

    if (!sScanRunningLocal) return;

    // Run the RFAL state machine
    NFCReader.rfalNfcWorker();

    rfalNfcState state = NFCReader.rfalNfcGetState();

    // Still discovering
    if (rfalNfcIsInDiscovery(state)) return;

    // Check if a device was activated
    if (state == RFAL_NFC_STATE_ACTIVATED || state == RFAL_NFC_STATE_DATAEXCHANGE) {
        rfalNfcDevice* dev = nullptr;
        if (NFCReader.rfalNfcGetActiveDevice(&dev) == ST_ERR_NONE && dev) {
            memset(&sLastTag, 0, sizeof(sLastTag));
            sLastTag.valid = true;

            // UID
            sLastTag.uidLen = dev->nfcidLen;
            if (dev->nfcid && dev->nfcidLen > 0) {
                for (uint8_t i = 0; i < dev->nfcidLen && i < 10; i++) {
                    snprintf(sLastTag.uid + i * 2, sizeof(sLastTag.uid) - i * 2,
                             "%02X", dev->nfcid[i]);
                }
            }

            // Type
            strncpy(sLastTag.type, techTypeString(dev->type), sizeof(sLastTag.type) - 1);

            // Tech subtype for NFC-A
            if (dev->type == RFAL_NFC_POLL_TYPE_NFCA) {
                strncpy(sLastTag.techName,
                        nfcaSubTypeString(dev->dev.nfca.type),
                        sizeof(sLastTag.techName) - 1);
            } else {
                strncpy(sLastTag.techName, sLastTag.type, sizeof(sLastTag.techName) - 1);
            }

            // Try NDEF detection
            ReturnCode ndefErr = sNdef.ndefPollerContextInitialization(dev);
            if (ndefErr == ST_ERR_NONE) {
                ndefInfo info;
                memset(&info, 0, sizeof(info));
                ndefErr = sNdef.ndefPollerNdefDetect(&info);
                if (ndefErr == ST_ERR_NONE) {
                    sLastTag.hasNdef = true;
                    sLastTag.ndefLen = info.messageLen;

                    // Read first 256 bytes of NDEF message
                    if (info.messageLen > 0 && info.messageLen <= 0xFFFF) {
                        uint8_t ndefBuf[256];
                        uint32_t rcvdLen = 0;
                        ndefErr = sNdef.ndefPollerReadRawMessage(ndefBuf, sizeof(ndefBuf), &rcvdLen);
                        if (ndefErr == ST_ERR_NONE && rcvdLen > 0) {
                            uint32_t hexLen = (rcvdLen < 256 ? rcvdLen : 256);
                            for (uint32_t i = 0; i < hexLen; i++) {
                                snprintf(sLastTag.ndefHex + i * 2,
                                         sizeof(sLastTag.ndefHex) - i * 2,
                                         "%02X", ndefBuf[i]);
                            }
                        }
                    }
                }
            }

            Serial.printf("[NFC] Tag found: %s UID=%s NDEF=%s len=%u\n",
                          sLastTag.type, sLastTag.uid,
                          sLastTag.hasNdef ? "yes" : "no",
                          sLastTag.ndefLen);
        }

        NFCReader.rfalNfcDeactivate(false);
        sScanRunningLocal = false;
        sResultReady = true;
        return;
    }

    // Discovery ended without finding anything (IDLE or timeout)
    if (state == RFAL_NFC_STATE_IDLE || state == RFAL_NFC_STATE_NOTINIT) {
        sScanRunningLocal = false;
        if (!sResultReady) {
            // No tag found
            memset(&sLastTag, 0, sizeof(sLastTag));
            sLastTag.valid = false;
            sResultReady = true;
        }
    }
}

bool NfcManager::isOnline() { return sOnline; }
bool NfcManager::isBusy()   { return sScanRunningLocal; }

bool NfcManager::getLastResult(TagInfo* out) {
    if (!out || !sResultReady) return false;
    *out = sLastTag;
    return true;
}

#else // !USING_ST25R3916

bool NfcManager::sOnline = false;
bool NfcManager::sScanRequested = false;
bool NfcManager::sScanRunning = false;
bool NfcManager::sResultReady = false;
NfcManager::TagInfo NfcManager::sLastTag;

bool NfcManager::init() {
    Serial.println("[NFC] ST25R3916 not compiled in (USING_ST25R3916 not defined)");
    return false;
}
void NfcManager::loop(unsigned long) {}
void NfcManager::requestScan() {}
bool NfcManager::isOnline() { return false; }
bool NfcManager::isBusy() { return false; }
bool NfcManager::getLastResult(TagInfo* out) {
    if (out) memset(out, 0, sizeof(TagInfo));
    return false;
}

#endif
