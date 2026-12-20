// Shared state of the device: settings, the reader and the last scan.
#pragma once

#include "config.h"
#include "display.h"
#include "feedback.h"
#include "printers.h"
#include "reader.h"

struct ScanRecord {
    uint32_t id = 0;            // counts scans; 0: none yet
    uint32_t at = 0;            // millis() of the read
    Tag tag;
    Filament filament;          // decoded here
    int printer = -1;           // printer it went to
    bool waiting = false;       // a slot still has to be picked
    bool ok = false;
    String status;              // what happened, for the page
    String printerTitle;        // LaneTag for Klipper: the printer's name for the spool
    int printerSpool = 0;       // LaneTag for Klipper: the Spoolman spool the printer found
    int reportedSpool = 0;      // the spool Spoolman's tag scanning matched (spoolman_report)
};

struct App {
    Config config;
    TagReader reader;
    Feedback feedback;
    Display display;
    ScanRecord last;
    // "This page only" (test scans): scans are decoded and shown, and sent
    // nowhere: no printer, no Spoolman report, no weight. Not saved; a restart
    // turns it off.
    bool pageOnly = false;
    bool apMode = false;
    String apName;
    String wifiError;           // why the home network could not be joined
    uint32_t quietUntil = 0;    // millis() until which the reader is not polled
    // millis() of the last scan, button press, touch or page action (for
    // the sleep timer).
    uint32_t usedAt = 0;
    // A voice command's prompt or result over the screen's bottom row
    // (until voiceUntil; 0: until replaced).
    bool voiceShown = false;
    String voiceText;
    uint32_t voiceUntil = 0;

    String readerName() const;
    // The Spoolman server for weights and tag writing: the active Spoolman
    // entry, else the one scans are reported to, else any Spoolman entry.
    bool spoolmanServer(String &base, String &apiKey) const;
    // A new tag was read: decode it and send it to the active printer.
    void handleTag(const Tag &tag);
    // Put the last scan into a slot of printer index.
    PrinterReply assignLast(int printer, int slot);
    // LaneTag for Klipper: send the last scan to printer index again (new prompt).
    PrinterReply resendLast(int printer);

private:
    void record(const PrinterReply &reply);
};

extern App app;

// Set the Wi-Fi transmit power from the settings (after any WiFi.mode()).
void applyWifiPower();

void webBegin();
void webLoop();
