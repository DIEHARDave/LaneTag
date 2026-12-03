// A Bluetooth kitchen scale next to the reader: the board connects to it,
// reads the weight on the pan, and sends a scanned spool's weight to
// Spoolman, which takes the empty spool's weight off and keeps what is
// left (PUT /spool/{id}/measure).
//
// Scales read: Renpho's smart nutrition scale ES-SNG01 ("55 AA" frames on
// service 1A10, notify 1A12, commands on 1A11; whole grams whatever the
// display shows). Firmware built with HAS_SCALE only (NimBLE).
#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

namespace scale {

#ifdef HAS_SCALE
// Start Bluetooth and look for the scale, when it is enabled in the settings.
void begin();
// Connect, reconnect, and send weights on their own (Config::scale.autoSend).
void loop();
// Send the weight on the pan for the last scan now. "" or an error.
String send();
// Zero the scale (its Tare button). "" or an error.
String tare();
// For /api/status.
void toJson(JsonObject out);
// One frame decoded: grams (signed), and whether it is the settled weight;
// false when the frame carries no weight. Internal for tests.
bool decodeWeight(const uint8_t *data, size_t length, int32_t &grams, bool &settled);
#endif

}  // namespace scale
