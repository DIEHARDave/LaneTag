#include "scale.h"

#ifdef HAS_SCALE

#include <NimBLEDevice.h>

#include "app.h"
#include "spoolman.h"

namespace scale {

namespace {

// Renpho ES-SNG01: 55 AA cmd len(u16 BE) payload sum8.
const NimBLEUUID SERVICE((uint16_t)0x1A10);
const NimBLEUUID COMMANDS((uint16_t)0x1A11);
const NimBLEUUID DATA((uint16_t)0x1A12);
// Renpho's Bluetooth company id, in the scale's advertisement.
constexpr uint16_t RENPHO_COMPANY = 0x1A10;
constexpr uint8_t SETTLED_WEIGHT = 0x10;
constexpr uint8_t LIVE_WEIGHT = 0x14;
constexpr uint8_t POWER_OFF = 0x1B;
const uint8_t TARE[] = {0x55, 0xAA, 0x97, 0x00, 0x01, 0x01, 0x98};

// A weight is sent on its own for this long after a scan.
constexpr uint32_t SEND_WINDOW = 2 * 60 * 1000;
// Less than this on the pan is a hand, not a spool.
constexpr int MIN_SPOOL = 50;
// A settled weight this much off the last one sent is sent again (the spool
// was put down again, or swapped for another).
constexpr int MIN_CHANGE = 2;
constexpr uint32_t CONNECT_TIMEOUT = 5000;
constexpr uint32_t RETRY_PAUSE = 1000;

// Disabled: not set up (Bluetooth never started). Waiting: a pause before
// looking again.
enum class State { Disabled, Waiting, Searching, Connecting, Connected };

// Written by NimBLE's task, read by loop().
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
struct Pan {
    bool known = false;
    int32_t grams = 0;
    bool settled = false;
    uint32_t at = 0;
    // Counts live frames: a weight that moved since a send is a new one.
    uint32_t moves = 0;
};
Pan pan;
volatile bool found = false;
volatile bool linkUp = false;       // onConnect, before discovery
volatile bool linkDown = false;     // onDisconnect / onConnectFail
NimBLEAddress foundAddress;
String foundName;

State state = State::Disabled;
NimBLEClient *client = nullptr;
NimBLERemoteCharacteristic *commands = nullptr;
String device;
uint32_t stateAt = 0;
String lastError;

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

Pan snapshot() {
    portENTER_CRITICAL(&mux);
    Pan copy = pan;
    portEXIT_CRITICAL(&mux);
    return copy;
}

void clearPan() {
    portENTER_CRITICAL(&mux);
    pan.known = false;
    pan.settled = false;
    portEXIT_CRITICAL(&mux);
}

bool nameMatches(const std::string &name) {
    String want = app.config.scale.name, have = name.c_str();
    want.toLowerCase();
    have.toLowerCase();
    return want.length() && have.startsWith(want);
}

class ScanCallbacks : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice *dev) override {
        if (found) return;
        std::string name = dev->getName();
        std::string maker = dev->getManufacturerData();
        bool renpho = maker.size() >= 2 && (uint8_t)maker[0] == (RENPHO_COMPANY & 0xFF) &&
                      (uint8_t)maker[1] == (RENPHO_COMPANY >> 8);
        // Named as set, or an unnamed Renpho scale while the default is set.
        if (!nameMatches(name) && !(renpho && name.empty() && app.config.scale.name == "ES-SNG01")) return;
        foundAddress = dev->getAddress();
        foundName = name.empty() ? "Renpho scale" : name.c_str();
        found = true;
        NimBLEDevice::getScan()->stop();
    }
    void onScanEnd(const NimBLEScanResults &, int) override {}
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
    int32_t grams;
    bool settled;
    if (decodeWeight(data, length, grams, settled)) {
        portENTER_CRITICAL(&mux);
        if (!settled) pan.moves++;
        pan.known = true;
        pan.grams = grams;
        pan.settled = settled;
        pan.at = millis();
        portEXIT_CRITICAL(&mux);
    } else if (length >= 3 && data[2] == POWER_OFF) {
        clearPan();
    }
}

void setState(State next) {
    state = next;
    stateAt = millis();
}

void startSearch() {
    found = false;
    linkUp = linkDown = false;
    commands = nullptr;
    device = "";
    clearPan();
    NimBLEScan *scan = NimBLEDevice::getScan();
    // 0: until stopped (the scale is found, or switched on later).
    scan->start(0, false, true);
    setState(State::Searching);
}

// After the link is up: find the scale's data and listen to it.
bool subscribe() {
    NimBLERemoteService *service = client->getService(SERVICE);
    if (!service) {
        lastError = foundName + " has no 1A10 service; LaneTag reads Renpho ES-SNG01 scales";
        return false;
    }
    NimBLERemoteCharacteristic *data = service->getCharacteristic(DATA);
    if (!data || !data->canNotify() || !data->subscribe(true, onData)) {
        lastError = "could not listen to the scale's weight";
        return false;
    }
    commands = service->getCharacteristic(COMMANDS);
    return true;
}

// The Spoolman server weights go to: the active Spoolman entry, else the
// one scans are reported to, else any Spoolman entry.
bool spoolmanServer(String &base, String &apiKey) {
    const PrinterConfig *active = app.config.activePrinter();
    if (active && active->model == Model::Spoolman) {
        base = active->baseUrl();
        apiKey = active->apiKey;
        return true;
    }
    base = spoolmanBase(app.config.spoolmanReport);
    apiKey = "";
    if (base.length()) return true;
    for (const PrinterConfig &p : app.config.printers) {
        if (p.model != Model::Spoolman) continue;
        base = p.baseUrl();
        apiKey = p.apiKey;
        return true;
    }
    return false;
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

String sendGrams(int grams, uint32_t moves) {
    sent.scan = app.last.id;
    sent.grams = grams;
    sent.moves = moves;
    sent.ok = false;
    String base, apiKey, error;
    if (!spoolmanServer(base, apiKey)) {
        error = "No Spoolman to send the weight to: set Settings > Spoolman tag scanning, or add a Spoolman entry";
    } else {
        int spool = lastSpool(base, apiKey, error);
        if (spool) {
            Measured m = measureSpool(base, apiKey, spool, grams);
            if (m.ok) {
                sent.ok = true;
                sent.message = "Weighed " + String(grams) + " g: " + String((int)lroundf(m.remaining)) + " g left of " +
                               m.title + " (#" + String(spool) + ")";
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
    if (!app.config.scale.autoSend || state != State::Connected) return;
    const ScanRecord &last = app.last;
    if (!last.id || last.tag.incomplete || millis() - last.at > SEND_WINDOW) return;
    Pan now = snapshot();
    if (!now.known || !now.settled || now.grams < MIN_SPOOL) return;
    if (sent.scan == last.id && abs(sent.grams - now.grams) < MIN_CHANGE) return;
    // A spool still on the pan from the last send is not the newly scanned one.
    if (sent.scan && sent.scan != last.id && sent.moves == now.moves) return;
    sendGrams(now.grams, now.moves);
}

}  // namespace

bool decodeWeight(const uint8_t *data, size_t length, int32_t &grams, bool &settled) {
    if (length != 10 || data[0] != 0x55 || data[1] != 0xAA) return false;
    if (data[2] != SETTLED_WEIGHT && data[2] != LIVE_WEIGHT) return false;
    if (data[3] != 0x00 || data[4] != 0x04) return false;
    uint8_t sum = 0;
    for (size_t i = 0; i < length - 1; i++) sum += data[i];
    if (sum != data[length - 1]) return false;
    grams = (int32_t)((uint32_t)data[5] << 24 | (uint32_t)data[6] << 16 | (uint32_t)data[7] << 8 | data[8]);
    settled = data[2] == SETTLED_WEIGHT;
    return true;
}

void begin() {
    if (!app.config.scale.enabled) return;
    NimBLEDevice::init("");
    NimBLEScan *scan = NimBLEDevice::getScan();
    scan->setScanCallbacks(&scanCallbacks, false);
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
    if (linkDown) {
        linkDown = false;
        if (state == State::Connected || state == State::Connecting) {
            log_i("scale: %s gone", device.c_str());
            setState(State::Waiting);
        }
    }
    switch (state) {
    case State::Disabled:
        return;
    case State::Waiting:
        if (millis() - stateAt > RETRY_PAUSE) startSearch();
        return;
    case State::Searching:
        if (found) {
            device = foundName;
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
    case State::Connected:
        autoSend();
        return;
    }
}

String send() {
    if (state != State::Connected) return "the scale is not connected";
    if (!app.last.id) return "scan a spool's tag first";
    Pan now = snapshot();
    if (!now.known) return "no weight from the scale yet";
    if (!now.settled) return "the weight has not settled yet";
    if (now.grams <= 0) return "nothing on the scale";
    return sendGrams(now.grams, now.moves);
}

String tare() {
    if (state != State::Connected) return "the scale is not connected";
    if (!commands || !commands->writeValue(TARE, sizeof(TARE), true)) return "the scale did not take the tare";
    return "";
}

void toJson(JsonObject out) {
    out["enabled"] = app.config.scale.enabled;
    if (!app.config.scale.enabled) return;
    out["state"] = state == State::Connected    ? "connected"
                   : state == State::Connecting ? "connecting"
                                                : "searching";
    out["name"] = app.config.scale.name;
    if (device.length()) out["device"] = device;
    if (lastError.length()) out["error"] = lastError;
    Pan now = snapshot();
    if (state == State::Connected && now.known) {
        out["grams"] = now.grams;
        out["settled"] = now.settled;
    }
    if (sent.scan) {
        JsonObject s = out["sent"].to<JsonObject>();
        s["scan"] = sent.scan;
        s["grams"] = sent.grams;
        s["ok"] = sent.ok;
        s["message"] = sent.message;
    }
}

}  // namespace scale

#endif
