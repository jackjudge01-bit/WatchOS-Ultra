#pragma once

#include <stddef.h>
#include <stdint.h>

// Shared command surface for the watch UI, Companion portal, USB/BLE control,
// and ORCA. Tools register once and dispatch always applies the PG/X gate.
namespace MonarchCommandBus {
enum class Access : uint8_t { PG = 0, FieldOp = 1 };
using Handler = bool (*)(const char* argsJson, char* resultJson, size_t resultCapacity);

bool registerTool(const char* name, Access access, Handler handler);
bool dispatchJson(const char* requestJson, char* responseJson, size_t responseCapacity);

// Read a string member from a JSON object. Returns false if missing or too long.
bool getString(const char* objectJson, const char* key, char* out, size_t outCapacity);
}
