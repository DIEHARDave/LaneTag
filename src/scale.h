// A Bluetooth kitchen scale next to the reader: the board connects to it,
// reads the weight on the pan, and sends a scanned spool's weight to
// Spoolman, which takes the empty spool's weight off and keeps what is
// left (PUT /spool/{id}/measure).
//
// The scale is a Bluetooth kitchen scale or a load cell wired through an
// HX711 (Settings > Scale).
//
// Bluetooth scales read: the families SpoolKid reads (Renpho ES-SNG01, Etekcity
// nutrition scales, "CA" scales such as Futula and AccuWeight, AiLink/Elink
// scales); see scale_frames.h. Every notifying characteristic is listened
// to, and each frame goes to whichever decoder knows it. Firmware built with
// HAS_SCALE only (NimBLE): every build but the C5 and 4 MB-layout C6 ones.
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
// Put the last scan's spool back to what Spoolman had before this scan's
// weights were sent (the wrong spool was on the pan). "" or an error.
String undo();
// Zero the scale: Renpho's tare command, or for AiLink scales (which cannot
// be told) the resting empty pan taken as zero. "" or an error.
String tare();
// HX711: the load on the pan weighs this many grams (after a tare with the
// pan empty). "" or an error.
String calibrate(float grams);
// For /api/status.
void toJson(JsonObject out);
#endif

}  // namespace scale
