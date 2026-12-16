// Writing a Spoolman spool to a tag: the web page picks a spool, the next tag
// held to the reader gets it as OpenSpool (NTAG, or any NFC Forum Type 2 /
// ISO 15693 tag) or OpenPrintTag (ISO 15693, e.g. ICODE SLIX2; PN5180 only).
// Only blank tags and tags that already hold OpenSpool, OpenPrintTag or a
// Spoolman reference are written: vendor tags (MIFARE Classic, Type 4,
// other formats) and locked tags are refused. overwriteVendor lets vendor
// data on an NTAG or ISO 15693 tag (Elegoo, Anycubic, ...) be replaced; the
// rest of the tag is cleared with it.
#pragma once

#include <ArduinoJson.h>

#include "tag.h"

namespace tagwrite {

enum class Format : uint8_t { Auto, OpenSpool, OpenPrintTag };

// Fetch the spool (or, with spoolId 0, the filament a new spool is added
// for once a tag is taken) from Spoolman and wait for a tag. "" or why not.
String start(int spoolId, int newOfFilament, Format format, bool overwriteVendor = false);
// Wait for a tag to wipe: an empty NDEF message and zeros in its data
// area (blank, OpenSpool, OpenPrintTag and Spoolman tags only), then
// unlinked everywhere in Spoolman (vendor and locked tags: only that).
String startWipe();
void cancel();
// A spool waits for a tag.
bool waiting();
// The tag read while waiting.
void onTag(const Tag &tag);
// Gives up waiting after a while.
void loop();
// State for /api/status: {state: waiting|done|failed, mode: write|wipe,
// spool (0: not added
// yet), filament (a new spool's), title, format, force,
// message, left (s)}; nothing before the first write.
void toJson(JsonObject out);

Format formatFromName(const String &name);

}  // namespace tagwrite
