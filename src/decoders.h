// Tag decoders: a read Tag to Filament data. Ported from LaneTag for Klipper's
// decoders (GPL-3.0, adapted there from OpenRFID).
//
// The device decodes for the stock-firmware and "Zmod basic" methods and
// for its own web page. With the LaneTag for Klipper method the printer plugin gets
// the raw read and decodes it itself, with every format it knows.
#pragma once

#include <ArduinoJson.h>

#include "tag.h"

Filament decodeTag(const Tag &tag);

// Material normalising, as LaneTag for Klipper's materials.normalize: base material
// in upper case ("PETG-CF"), the other words added to modifiers.
void normalizeMaterial(const String &text, String &material, String &modifiers);

int32_t parseColor(String text);

void filamentToJson(const Filament &filament, JsonObject out);
