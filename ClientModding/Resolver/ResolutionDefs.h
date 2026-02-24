#pragma once
#include "AddressId.h"
#include <cstdint>

// ============================================================================
// Resolution strategy definitions.
// Each struct describes how to resolve an address without byte patterns.
// ============================================================================

// Etape 2: Singleton via VMT xref in .data section
struct VmtSingletonEntry {
	AddressId id;
	const char* name;
	const char* className;   // ClassSearcher key
	uint8_t indirection;     // 1 = G->instance, 2 = G->ptr->instance
};

// Etape 3: Function via IAT xref (e.g. ws2_32!send)
struct IATXrefEntry {
	AddressId id;
	const char* name;
	const char* dllName;     // e.g. "ws2_32.dll"
	const char* funcName;    // e.g. "send"
	uint8_t xrefIndex;       // which xref to pick (0 = first)
	bool findFuncStart;      // true = walk back to function prologue
};

// Etape 4: Hook via VMT method + offset
struct VmtMethodOffsetEntry {
	AddressId id;
	const char* name;
	const char* className;   // ClassSearcher key
	uint16_t vmtIndex;       // method index in VMT (0-based)
	int32_t offset;          // offset from method start to hook point
};

// Immediate patch pattern: scan + validate immediate value at offset
// Used by constructor layout patches that need to find AND modify code.
struct ImmediatePatchEntry {
	AddressId id;
	const char* name;
	const char* bytes;
	const char* mask;
	uint32_t immediateOffset; // offset within matched bytes to the immediate value
	uint32_t oldValue;        // expected original value at immediateOffset
};
