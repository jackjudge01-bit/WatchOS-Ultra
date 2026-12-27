#pragma once

// Monarch field-op tool suite — registers every capability from the
// deduplicated inventory onto the Monarch Command Bus.  Only real
// hardware-backed implementations; no stubs, no fakes.
//
// Called once from DisplayEngine.cpp (or main.cpp) at boot.
void registerMonarchTools();
