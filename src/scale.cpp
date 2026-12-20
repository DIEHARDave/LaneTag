#include "scale.h"

#ifdef HAS_SCALE

#include <NimBLEDevice.h>
#include <WiFi.h>

#include <algorithm>

#include "app.h"
#include "hx711.h"
#include "scale_frames.h"
#include "spoolman.h"

namespace scale {

namespace {

// Renpho ES-SNG01: commands (tare) on 1A11 of service 1A10.
const NimBLEUUID RENPHO_SERVICE((uint16_t)0x1A10);
const NimBLEUUID RENPHO_COMMANDS((uint16_t)0x1A11);
const uint8_t RENPHO_TARE[] = {0x55, 0xAA, 0x97, 0x00, 0x01, 0x01, 0x98};
constexpr uint8_t RENPHO_POWER_OFF = 0x1B;
// Renpho's Bluetooth company id, in its scales' advertisements.
constexpr uint16_t RENPHO_COMPANY = 0x1A10;
// TI's firmware update service (Renpho): never touched.
const NimBLEUUID TI_OAD("f000ffc0-0451-4000-b000-000000000000");

// A weight is sent on its own for this long after a scan.
constexpr uint32_t SEND_WINDOW = 2 * 60 * 1000;
// Less than this on the pan is a hand, not a spool.
constexpr int MIN_SPOOL = 50;
// A settled weight this much off the last one sent is sent again (the spool
// was put down again, or swapped for another).
constexpr int MIN_CHANGE = 2;
constexpr uint32_t CONNECT_TIMEOUT = 5000;
constexpr uint32_t RETRY_PAUSE = 1000;
// A search scan runs this long, then starts again (fresh signal strengths).
constexpr uint32_t SCAN_TIME = 30000;

// AiLink zero: the scale goes quiet when nothing changes. Quiet after a frame
// it did not call settled is an empty pan (it never calls an empty pan
// settled), so that value is the mask; a resting drift of up to DRIFT grams
// moves it. A link that dropped within FOLLOW_UP of the last frame may have
// lost the frame that followed, so that rest does not count.
constexpr uint32_t RESTING = 4000;
constexpr uint32_t FOLLOW_UP = 1500;
constexpr int DRIFT = 60;

// Scales seen while searching, for the page to pick from.
constexpr size_t NEARBY = 6;
constexpr uint32_t NEARBY_AGE = 60000;
enum Why : uint8_t {
    WhyNone = 0,
    WhyWeighing,        // advertises a weighing service (181D, 181B, FFB0)
    WhyAiLink,          // the AiLink module's services
    WhyRenpho,          // Renpho's company id
    WhyName,            // its name looks like a scale's
    WhySerial,          // a serial-bridge service cheap scales use (maybe)
};
const char *whyText(uint8_t why) {
    switch (why) {
    case WhyWeighing: return "advertises a weighing service";
    case WhyAiLink: return "looks like an AiLink scale";
    case WhyRenpho: return "a Renpho device";
    case WhyName: return "its name looks like a scale";
    case WhySerial: return "maybe: a serial service cheap scales use";
    default: return "";
    }
}

enum class State { Disabled, Waiting, Searching, Connecting, Connected };

// Written by NimBLE's task, read by loop() and the web page.
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
struct Pan {
    bool known = false;
    ScaleFrame frame;
    uint32_t at = 0;
    // Counts frames that were not settled: a weight that moved since a send
    // is a new one.
    uint32_t moves = 0;
};
Pan pan;
struct Seen {
    char name[32];
    char address[18];
    int8_t rssi;
    uint8_t why;
    uint32_t at;
};
Seen nearby[NEARBY];
volatile bool found = false;
volatile bool linkUp = false;       // onConnect, before discovery
volatile bool linkDown = false;     // onDisconnect / onConnectFail
NimBLEAddress foundAddress;
char foundName[32];
// What the settings ask for, lower case: a name's start, or an address.
char wanted[48];

State state = State::Disabled;
NimBLEClient *client = nullptr;
NimBLERemoteCharacteristic *renphoCommands = nullptr;
String device, address;
uint32_t stateAt = 0;
String lastError;
ScaleFamily family = ScaleFamily::None;
// AiLink: the time of the frame held when the link dropped too soon after
// it (0: none). That frame may not be what the scale shows.
uint32_t cutOffFrame = 0;
bool isCutOff(const Pan &p) { return cutOffFrame && p.at == cutOffFrame; }

struct Sent {
    uint32_t scan = 0;
    int grams = 0;
    uint32_t moves = 0;
    bool ok = false;
    String message;
};
Sent sent;
// The spool of the last scan, once looked up.
uint32_t spoolScan = 0;
int spoolId = 0;
// For Undo weight: the spool's used grams before the scan's first weight.
struct Before {
    uint32_t scan = 0;   // 0: nothing to undo
    int spool = 0;
    float used = 0;
};
Before before;

// HX711 load cell: the last second of raw readings (10 a second).
Hx711 hx;
constexpr int HX_WINDOW = 10;
// The weight shown: the mean of the last few readings.
constexpr int HX_AVERAGE = 5;
// A weight is settled when the last second spreads over no more grams than
// this.
constexpr float HX_STEADY = 3;
// Calibrating needs at least this many raw counts between the empty pan and
// the known weight.
constexpr float HX_MIN_SPAN = 500;
int32_t hxRaw[HX_WINDOW];
int hxCount = 0, hxNext = 0;
bool hxSettled = false;

bool wired() { return app.config.scale.source == ScaleSource::Hx711; }

// The mean of the last n raw readings.
float hxMean(int n) {
    double sum = 0;
    for (int i = 0; i < n; i++) sum += hxRaw[(hxNext - 1 - i + HX_WINDOW) % HX_WINDOW];
    return sum / n;
}

void hxLoop() {
    int32_t raw;
    if (!hx.poll(raw)) return;
    hxRaw[hxNext] = raw;
    hxNext = (hxNext + 1) % HX_WINDOW;
    if (hxCount < HX_WINDOW) hxCount++;
    const ScaleConfig &cfg = app.config.scale;
    if (cfg.hxFactor == 0 || hxCount < HX_AVERAGE) return;
    float lo = 1e12, hi = -1e12;
    for (int i = 0; i < hxCount; i++) {
        float g = (hxRaw[i] - cfg.hxOffset) / cfg.hxFactor;
        lo = min(lo, g);
        hi = max(hi, g);
    }
    bool settled = hxCount == HX_WINDOW && hi - lo <= HX_STEADY;
    int32_t weight = lroundf((hxMean(HX_AVERAGE) - cfg.hxOffset) / cfg.hxFactor);
    portENTER_CRITICAL(&mux);
    // Moving counts once per lift or set-down, not per noisy reading.
    if (hxSettled && !settled) pan.moves++;
    pan.known = true;
    pan.frame.family = ScaleFamily::Hx711;
    pan.frame.value = weight;
    pan.frame.settled = settled;
    pan.frame.masked = false;
    pan.at = millis();
    portEXIT_CRITICAL(&mux);
    hxSettled = settled;
}

Pan snapshot() {
    portENTER_CRITICAL(&mux);
    Pan copy = pan;
    portEXIT_CRITICAL(&mux);
    return copy;
}

void clearPan() {
    portENTER_CRITICAL(&mux);
    pan.known = false;
    portEXIT_CRITICAL(&mux);
}

// The grams on the pan, if the scale's zero is known.
bool grams(const Pan &p, int32_t &out) {
    if (!p.known) return false;
    if (!p.frame.masked) {
        out = p.frame.value;
        return true;
    }
    if (app.config.scale.zero < 0 || app.config.scale.zeroDevice != address) return false;
    out = p.frame.value ^ app.config.scale.zero;
    return true;
}

void lower(char *text) {
    for (; *text; text++) *text = tolower((unsigned char)*text);
}

uint8_t rank(const NimBLEAdvertisedDevice *dev, const std::string &name, bool renpho) {
    int aiLink = 0;
    bool serial = false, weighing = false;
    for (int i = 0; i < dev->getServiceUUIDCount(); i++) {
        NimBLEUUID u = dev->getServiceUUID(i);
        for (uint16_t w : {0x181D, 0x181B, 0xFFB0})
            if (u == NimBLEUUID(w)) weighing = true;
        for (uint16_t a : {0xFFE0, 0xFEE0, 0xF0A0})
            if (u == NimBLEUUID(a)) aiLink++;
        for (uint16_t s : {0xFFE0, 0xFFF0, 0xFEE0, 0xAE00})
            if (u == NimBLEUUID(s)) serial = true;
    }
    if (weighing) return WhyWeighing;
    if (aiLink >= 2) return WhyAiLink;
    if (renpho) return WhyRenpho;
    char low[32];
    strlcpy(low, name.c_str(), sizeof(low));
    lower(low);
    for (const char *word : {"scale", "weight", "waage", "balance", "ailink", "etekcity", "chipsea", "renpho",
                             "eufy", "kitchen", "es-sng", "esn"})
        if (strstr(low, word)) return WhyName;
    return serial ? WhySerial : WhyNone;
}

void remember(const NimBLEAdvertisedDevice *dev, const std::string &name, uint8_t why) {
    std::string addr = dev->getAddress().toString();
    uint32_t now = millis();
    portENTER_CRITICAL(&mux);
    Seen *slot = nullptr;
    for (Seen &s : nearby)
        if (!strcmp(s.address, addr.c_str())) slot = &s;
    if (!slot) {
        // A free entry, else the oldest.
        slot = &nearby[0];
        for (Seen &s : nearby)
            if (!s.address[0] || s.at < slot->at) slot = &s;
    }
    strlcpy(slot->name, name.c_str(), sizeof(slot->name));
    strlcpy(slot->address, addr.c_str(), sizeof(slot->address));
    slot->rssi = dev->getRSSI();
    slot->why = why;
    slot->at = now;
    portEXIT_CRITICAL(&mux);
}

class ScanCallbacks : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice *dev) override {
        std::string name = dev->getName();
        std::string maker = dev->getManufacturerData();
        bool renpho = maker.size() >= 2 && (uint8_t)maker[0] == (RENPHO_COMPANY & 0xFF) &&
                      (uint8_t)maker[1] == (RENPHO_COMPANY >> 8);
        uint8_t why = rank(dev, name, renpho);
        if (why) remember(dev, name, why);
        if (found) return;
        char low[32], addr[18];
        strlcpy(low, name.c_str(), sizeof(low));
        lower(low);
        strlcpy(addr, dev->getAddress().toString().c_str(), sizeof(addr));
        lower(addr);
        bool match = wanted[0] && ((low[0] && !strncmp(low, wanted, strlen(wanted))) || !strcmp(addr, wanted));
        // An unnamed Renpho scale while the default is set.
        if (!match && !(renpho && !low[0] && !strcmp(wanted, "es-sng01"))) return;
        foundAddress = dev->getAddress();
        strlcpy(foundName, name.empty() ? addr : name.c_str(), sizeof(foundName));
        found = true;
        NimBLEDevice::getScan()->stop();
    }
} scanCallbacks;

class ClientCallbacks : public NimBLEClientCallbacks {
    void onConnect(NimBLEClient *) override { linkUp = true; }
    void onConnectFail(NimBLEClient *, int reason) override {
        log_w("scale: connect failed (%d)", reason);
        linkDown = true;
    }
    void onDisconnect(NimBLEClient *, int reason) override {
        log_i("scale: disconnected (%d)", reason);
        linkDown = true;
    }
} clientCallbacks;

void onData(NimBLERemoteCharacteristic *, uint8_t *data, size_t length, bool) {
    ScaleFrame frame;
    if (decodeScaleFrame(data, length, frame)) {
        portENTER_CRITICAL(&mux);
        if (!frame.settled) pan.moves++;
        pan.known = true;
        pan.frame = frame;
        pan.at = millis();
        portEXIT_CRITICAL(&mux);
    } else if (length >= 3 && data[0] == 0x55 && data[2] == RENPHO_POWER_OFF) {
        clearPan();
    }
}

// A scale matched before its name came in (Renpho scales put the name in
// the scan response) is known only by its address: ask the scale for its
// name (Generic Access, Device Name), else use the name set in Settings.
void nameFromScale() {
    if (!device.equalsIgnoreCase(address)) return;
    std::string name = client->getValue(NimBLEUUID((uint16_t)0x1800), NimBLEUUID((uint16_t)0x2A00));
    while (!name.empty() && (name.back() == '\0' || isspace((unsigned char)name.back()))) name.pop_back();
    if (!name.empty()) device = name.c_str();
    else if (!app.config.scale.name.equalsIgnoreCase(address)) device = app.config.scale.name;
}

void setState(State next) {
    state = next;
    stateAt = millis();
}

void startSearch() {
    found = false;
    linkUp = false;
    linkDown = false;
    renphoCommands = nullptr;
    NimBLEDevice::getScan()->start(SCAN_TIME, false, true);
    setState(State::Searching);
}

// After the link is up: listen to everything the scale notifies (each
// family uses its own characteristic) and find Renpho's command input.
bool subscribe() {
    int listening = 0;
    const std::vector<NimBLERemoteService *> &services = client->getServices(true);
    for (NimBLERemoteService *service : services) {
        if (service->getUUID() == TI_OAD) continue;
        const std::vector<NimBLERemoteCharacteristic *> &chars = service->getCharacteristics(true);
        for (NimBLERemoteCharacteristic *c : chars) {
            if (!c->canNotify() && !c->canIndicate()) continue;
            if (c->subscribe(c->canNotify(), onData)) listening++;
        }
        if (service->getUUID() == RENPHO_SERVICE) renphoCommands = service->getCharacteristic(RENPHO_COMMANDS);
    }
    if (!listening) lastError = device + " sends nothing to listen to; it is not a scale LaneTag reads";
    return listening > 0;
}

// AiLink: learn the zero from the pan resting.
void learnZero() {
    Pan now = snapshot();
    if (!now.known || !now.frame.masked || now.frame.settled || isCutOff(now)) return;
    if (millis() - now.at < RESTING) return;
    ScaleConfig &cfg = app.config.scale;
    int mask = now.frame.value;
    bool known = cfg.zero >= 0 && cfg.zeroDevice == address;
    if (known) {
        int drift = mask ^ cfg.zero;
        if (drift <= 0 || drift > DRIFT) return;
    }
    cfg.zero = mask;
    cfg.zeroDevice = address;
    saveConfig(app.config);
    log_i("scale: zero of %s learned", device.c_str());
}

// The last scan's spool: what the printer, the tag or Spoolman's tag
// scanning said, else Spoolman's tag links for its UID.
int lastSpool(const String &base, const String &apiKey, String &error) {
    const ScanRecord &last = app.last;
    if (spoolScan == last.id && spoolId) return spoolId;
    int id = last.printerSpool ? last.printerSpool : last.filament.spoolId ? last.filament.spoolId : last.reportedSpool;
    if (!id && !spoolForUid(base, apiKey, last.tag.uidHex(), id, error)) return 0;
    if (!id) error = "Spoolman has no spool for this tag; link the tag to its spool in Spoolman first";
    spoolScan = last.id;
    spoolId = id;
    return id;
}

String sendGrams(int weight, uint32_t moves) {
    sent.scan = app.last.id;
    sent.grams = weight;
    sent.moves = moves;
    sent.ok = false;
    String base, apiKey, error;
    if (!app.spoolmanServer(base, apiKey)) {
        error = "No Spoolman to send the weight to: set Settings > Spoolman tag scanning, or add a Spoolman entry";
    } else {
        int spool = lastSpool(base, apiKey, error);
        if (spool && before.scan != app.last.id) {
            // Keep what the spool had before this scan's first weight.
            float used;
            if (spoolUsed(base, apiKey, spool, used, error)) {
                before.scan = app.last.id;
                before.spool = spool;
                before.used = used;
            } else {
                spool = 0;
            }
        }
        if (spool) {
            Measured m = measureSpool(base, apiKey, spool, weight);
            if (m.ok) {
                sent.ok = true;
                sent.message = "Weighed " + String(weight) + " g: " + String((int)lroundf(m.remaining)) +
                               " g left of " + m.title + " (#" + String(spool) + ")";
            } else {
                error = m.error;
            }
        }
    }
    if (!sent.ok) sent.message = "Weight not sent: " + error;
    log_i("scale: %s", sent.message.c_str());
    app.last.ok = sent.ok;
    app.last.status = sent.message;
    app.feedback.play(sent.ok ? Signal::Success : Signal::Failure);
    app.display.refresh();
    return sent.ok ? "" : error;
}

void autoSend() {
    if (!app.config.scale.autoSend || app.pageOnly) return;
    const ScanRecord &last = app.last;
    if (!last.id || last.tag.incomplete || millis() - last.at > SEND_WINDOW) return;
    Pan now = snapshot();
    int32_t weight;
    if (!now.frame.settled || !grams(now, weight) || weight < MIN_SPOOL) return;
    if (sent.scan == last.id && abs(sent.grams - weight) < MIN_CHANGE) return;
    // A spool still on the pan from the last send is not the newly scanned one.
    if (sent.scan && sent.scan != last.id && sent.moves == now.moves) return;
    sendGrams(weight, now.moves);
}

}  // namespace

void begin() {
    if (!app.config.scale.enabled) return;
    if (wired()) {
        device = "HX711";
        family = ScaleFamily::Hx711;
        if (hx.begin(app.config.scale.hxDout, app.config.scale.hxSck)) setState(State::Connected);
        else lastError = "the HX711 pins are not set";
        return;
    }
    strlcpy(wanted, app.config.scale.name.c_str(), sizeof(wanted));
    lower(wanted);
    // Bluetooth next to Wi-Fi needs Wi-Fi modem sleep, or ESP-IDF's
    // coexistence start aborts (coex_core_enable).
    WiFi.setSleep(true);
    NimBLEDevice::init("");
    NimBLEScan *scan = NimBLEDevice::getScan();
    scan->setScanCallbacks(&scanCallbacks, true);
    scan->setActiveScan(true);
    // A light duty cycle: Wi-Fi shares the radio.
    scan->setInterval(160);
    scan->setWindow(40);
    scan->setMaxResults(0);
    client = NimBLEDevice::createClient();
    client->setClientCallbacks(&clientCallbacks, false);
    client->setConnectTimeout(CONNECT_TIMEOUT);
    startSearch();
    log_i("scale: looking for %s", app.config.scale.name.c_str());
}

void loop() {
    if (state == State::Disabled) return;
    if (wired()) {
        hxLoop();
        if (hx.alive()) autoSend();
        return;
    }
    if (linkDown) {
        linkDown = false;
        if (state == State::Connected || state == State::Connecting) {
            Pan now = snapshot();
            cutOffFrame = now.known && millis() - now.at < FOLLOW_UP ? now.at : 0;
            log_i("scale: %s gone", device.c_str());
            setState(State::Waiting);
        }
    }
    if (family == ScaleFamily::AiLink) learnZero();
    switch (state) {
    case State::Disabled:
        return;
    case State::Waiting:
        if (millis() - stateAt > RETRY_PAUSE) startSearch();
        return;
    case State::Searching:
        if (found) {
            String next = foundAddress.toString().c_str();
            // Another scale: nothing of the last one's pan is true for it.
            if (next != address) {
                clearPan();
                family = ScaleFamily::None;
            }
            device = foundName;
            address = next;
            lastError = "";
            log_i("scale: found %s, connecting", device.c_str());
            if (client->connect(foundAddress, true, true)) {
                setState(State::Connecting);
            } else {
                lastError = "could not connect to " + device;
                setState(State::Waiting);
            }
        } else if (!NimBLEDevice::getScan()->isScanning()) {
            startSearch();
        }
        return;
    case State::Connecting:
        if (linkUp) {
            linkUp = false;
            if (subscribe()) {
                nameFromScale();
                setState(State::Connected);
                log_i("scale: %s connected", device.c_str());
            } else {
                log_w("scale: %s", lastError.c_str());
                client->disconnect();
                setState(State::Waiting);
            }
        } else if (millis() - stateAt > CONNECT_TIMEOUT + 2000) {
            client->cancelConnect();
            lastError = "no answer from " + device;
            setState(State::Waiting);
        }
        return;
    case State::Connected: {
        Pan now = snapshot();
        if (now.known) family = now.frame.family;
        autoSend();
        return;
    }
    }
}

String send() {
    if (app.pageOnly) return "test scans (This page only): weights are not sent; pick a printer first";
    if (!app.last.id) return "scan a spool's tag first";
    Pan now = snapshot();
    int32_t weight;
    if (!now.known) return "no weight from the scale yet";
    if (!grams(now, weight)) return "the scale's zero is not known yet: empty the pan and press Pan is empty";
    if (!now.frame.settled) return "the weight has not settled yet";
    if (weight <= 0) return "nothing on the scale";
    return sendGrams(weight, now.moves);
}

String undo() {
    if (!app.last.id || before.scan != app.last.id) return "no weight from this scan to undo";
    String base, apiKey;
    if (!app.spoolmanServer(base, apiKey)) return "no Spoolman to undo the weight in";
    Measured m = setSpoolUsed(base, apiKey, before.spool, before.used);
    if (!m.ok) return m.error;
    before.scan = 0;
    // The weight still on the pan counts as sent for this scan, so it is not
    // sent again on its own; a new weight (the spool lifted) is.
    sent.ok = true;
    sent.message = "Weight undone: " + String((int)lroundf(m.remaining)) + " g left of " + m.title + " (#" +
                   String(before.spool) + ") again";
    log_i("scale: %s", sent.message.c_str());
    app.last.ok = true;
    app.last.status = sent.message;
    app.display.refresh();
    return "";
}

String tare() {
    if (wired()) {
        if (!hx.alive()) return "no answer from the HX711; check its wiring";
        if (hxCount < HX_WINDOW) return "wait a second for the readings";
        app.config.scale.hxOffset = lroundf(hxMean(HX_WINDOW));
        saveConfig(app.config);
        hxCount = 0;    // readings start again from the new zero
        clearPan();
        return "";
    }
    if (state != State::Connected) return "the scale is not connected";
    if (family == ScaleFamily::AiLink) {
        // The scale cannot be told; LaneTag takes what it shows as zero.
        Pan now = snapshot();
        if (!now.known || now.frame.settled || isCutOff(now) || millis() - now.at < FOLLOW_UP)
            return "wait until the empty pan has rested for a moment";
        app.config.scale.zero = now.frame.value;
        app.config.scale.zeroDevice = address;
        saveConfig(app.config);
        return "";
    }
    if (!renphoCommands) return "use the scale's own Tare button";
    if (!renphoCommands->writeValue(RENPHO_TARE, sizeof(RENPHO_TARE), true)) return "the scale did not take the tare";
    return "";
}

String calibrate(float grams) {
    if (!wired()) return "only a wired load cell is calibrated here";
    if (!hx.alive()) return "no answer from the HX711; check its wiring";
    if (grams <= 0) return "give the known weight in grams";
    if (hxCount < HX_WINDOW) return "wait a second for the readings";
    float span = hxMean(HX_WINDOW) - app.config.scale.hxOffset;
    if (fabsf(span) < HX_MIN_SPAN) return "the load cell barely moved: tare with the pan empty, then put the known weight on";
    app.config.scale.hxFactor = span / grams;
    saveConfig(app.config);
    hxCount = 0;
    return "";
}

void toJson(JsonObject out) {
    out["enabled"] = app.config.scale.enabled;
    if (!app.config.scale.enabled) return;
    if (wired()) {
        const ScaleConfig &cfg = app.config.scale;
        out["source"] = "hx711";
        out["state"] = state != State::Connected ? "off" : hx.alive() ? "connected" : "no_answer";
        out["device"] = "HX711";
        out["family"] = "HX711";
        out["pins"] = "DOUT " + String(cfg.hxDout) + ", SCK " + String(cfg.hxSck);
        if (lastError.length()) out["error"] = lastError;
        out["can_tare"] = hx.alive();
        out["calibrated"] = cfg.hxFactor != 0;
        Pan now = snapshot();
        if (hx.alive() && now.known && cfg.hxFactor != 0) {
            out["grams"] = now.frame.value;
            out["settled"] = now.frame.settled;
        }
        if (sent.scan) {
            JsonObject s = out["sent"].to<JsonObject>();
            s["scan"] = sent.scan;
            s["grams"] = sent.grams;
            s["ok"] = sent.ok;
            s["message"] = sent.message;
        }
        out["can_undo"] = app.last.id && before.scan == app.last.id;
        return;
    }
    out["source"] = "bluetooth";
    out["state"] = state == State::Connected    ? "connected"
                   : state == State::Connecting ? "connecting"
                                                : "searching";
    out["name"] = app.config.scale.name;
    if (device.length()) out["device"] = device;
    if (address.length()) out["address"] = address;
    if (family != ScaleFamily::None) out["family"] = scaleFamilyName(family);
    if (lastError.length()) out["error"] = lastError;
    // Tare: Renpho's command, or (AiLink) the empty pan taken as zero.
    out["can_tare"] = state == State::Connected && (renphoCommands || family == ScaleFamily::AiLink);
    Pan now = snapshot();
    int32_t weight;
    if (state == State::Connected && now.known) {
        if (grams(now, weight)) {
            out["grams"] = weight;
            out["settled"] = now.frame.settled;
        } else {
            out["needs_zero"] = true;
        }
    }
    if (sent.scan) {
        JsonObject s = out["sent"].to<JsonObject>();
        s["scan"] = sent.scan;
        s["grams"] = sent.grams;
        s["ok"] = sent.ok;
        s["message"] = sent.message;
    }
    out["can_undo"] = app.last.id && before.scan == app.last.id;
    if (state == State::Connected) return;
    Seen copy[NEARBY];
    portENTER_CRITICAL(&mux);
    memcpy(copy, nearby, sizeof(copy));
    portEXIT_CRITICAL(&mux);
    // Likely scales first, then the strongest signal.
    std::sort(copy, copy + NEARBY, [](const Seen &a, const Seen &b) {
        bool likelyA = a.why && a.why != WhySerial, likelyB = b.why && b.why != WhySerial;
        return likelyA != likelyB ? likelyA : a.rssi > b.rssi;
    });
    JsonArray list = out["nearby"].to<JsonArray>();
    uint32_t nowMs = millis();
    for (const Seen &s : copy) {
        if (!s.address[0] || nowMs - s.at > NEARBY_AGE) continue;
        JsonObject o = list.add<JsonObject>();
        o["name"] = s.name;
        o["address"] = s.address;
        o["rssi"] = s.rssi;
        o["why"] = whyText(s.why);
    }
}

}  // namespace scale

#endif
