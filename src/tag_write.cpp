#include "tag_write.h"

#include "app.h"
#include "decoders.h"
#include "spoolman.h"
#include "tag_image.h"

namespace tagwrite {

namespace {

// How long a picked spool waits for a tag.
constexpr uint32_t WAIT = 60 * 1000;
// How long the result stays over the screen's bottom row.
constexpr uint32_t BANNER = 6000;
// Biggest ISO 15693 memory with a 4 byte capability container.
constexpr size_t MAX_CC4_MEMORY = 2040;

enum class State : uint8_t { None, Waiting, Done, Failed };

State state = State::None;
Format format = Format::Auto;
SpoolData spool;
String title;
String message;
String written;         // the format written last
uint32_t startedAt = 0;
uint32_t bannerUntil = 0;

const char *formatName(Format f) {
    switch (f) {
    case Format::OpenSpool: return "openspool";
    case Format::OpenPrintTag: return "openprinttag";
    default: return "auto";
    }
}

const char *stateName(State s) {
    switch (s) {
    case State::Waiting: return "waiting";
    case State::Done: return "done";
    case State::Failed: return "failed";
    default: return "";
    }
}

// The screen's bottom row (the voice command banner).
void banner(const String &text, uint32_t forMs) {
    app.voiceShown = true;
    app.voiceText = text;
    bannerUntil = forMs ? millis() + forMs : 0;
}

void clearBanner() {
    bannerUntil = 0;
    app.voiceShown = false;
    app.voiceText = "";
}

void finish(bool ok, const String &text) {
    state = ok ? State::Done : State::Failed;
    message = text;
    app.feedback.play(ok ? Signal::Success : Signal::Failure);
    if (ok && spool.color >= 0) app.feedback.holdColor(spool.color);
    banner(ok ? "Written: #" + String(spool.spoolId) : "Not written", BANNER);
    log_i("tag write: %s", text.c_str());
}

// Refused tags keep the spool waiting, so another tag can be held up.
void refuse(const String &text) {
    message = text + ". Hold another tag to the reader.";
    app.feedback.play(Signal::Failure);
    log_i("tag write refused: %s", text.c_str());
}

String chipNote() {
    return app.config.reader.chip == ReaderChip::PN5180 ? "" : " (ISO 15693 tags need a PN5180 reader)";
}

// The tag's own data, when it is one LaneTag may overwrite: blank, or
// OpenSpool, OpenPrintTag or a Spoolman reference.
String vendorData(const Tag &tag) {
    if (tag.kind == TagKind::MifareClassic)
        return "This is a MIFARE Classic tag (Bambu Lab, Creality and Snapmaker spools use these); LaneTag does not "
               "write them";
    if (tag.kind == TagKind::Type4) return "This is an ISO-DEP (Type 4) tag; LaneTag does not write them";
    if (tag.kind != TagKind::Type2 && tag.kind != TagKind::Type5) return "LaneTag cannot write this kind of tag";
    Filament f = decodeTag(tag);
    if (f.valid() && f.format != "OpenSpool" && f.format != "OpenPrintTag" && f.format != "Spoolman")
        return "This tag holds " + f.format + " data; LaneTag only overwrites blank, OpenSpool and OpenPrintTag tags";
    return "";
}

String hexByte(uint8_t b) {
    char text[4];
    snprintf(text, sizeof(text), "%02X", b);
    return text;
}

// Type 2 (NTAG): the NDEF message goes into the data area after the
// capability container (page 3), from page 4.
void writeType2(const Tag &tag) {
    const auto &m = tag.memory;
    if (m.size() < 16 || m[12] != 0xE1) {
        refuse("This tag is not NDEF formatted (its capability container, page 3, is " + hexByte(m.size() > 12 ? m[12] : 0) +
               "...); format it with a phone app such as NFC Tools first");
        return;
    }
    if ((m[15] & 0x0F) != 0) {
        refuse("This tag is read-only (capability container access byte " + hexByte(m[15]) + ")");
        return;
    }
    if (m[10] || m[11]) {
        refuse("This tag has lock bits set (lock bytes " + hexByte(m[10]) + " " + hexByte(m[11]) + ")");
        return;
    }
    size_t capacity = m[14] * 8;
    if (format == Format::OpenPrintTag) {
        refuse("OpenPrintTag is for ISO 15693 tags (ICODE SLIX2), this is an NTAG; use OpenSpool for it" + chipNote());
        return;
    }
    std::string dropped;
    std::string json = openSpoolJson(spool, capacity, &dropped);
    if (json.empty()) {
        refuse("Spool #" + String(spool.spoolId) + " does not fit this tag's " + String(capacity) +
               " bytes, even without the optional fields; use an NTAG215 or NTAG216");
        return;
    }
    auto area = tlvArea(ndefMimeMessage(OPENSPOOL_MIME, std::vector<uint8_t>(json.begin(), json.end())), capacity);
    String error = app.reader.writeTag(tag, 4, area);
    if (error.length()) {
        finish(false, "Writing failed: " + error);
        return;
    }
    written = "OpenSpool";
    String text = "Wrote spool #" + String(spool.spoolId) + " (" + title + ") as OpenSpool to tag " + tag.uidHex() +
                  " (" + String(area.size()) + " of " + String(capacity) + " bytes)";
    if (dropped.size()) text += "; no room for: " + String(dropped.c_str());
    if (dropped.find("spool_id") != std::string::npos)
        text += ". Without the spool ID, printers find the spool by brand, material and color, or by the tag's UID "
                "linked in Spoolman";
    finish(true, text);
}

// Type 5 (ISO 15693): capability container in block 0 (written when the tag
// has none), then the NDEF message.
void writeType5(const Tag &tag) {
    const auto &m = tag.memory;
    size_t blockSize = tag.blockSize;
    if (m.size() < 8 || (blockSize != 4 && blockSize != 8)) {
        refuse("This ISO 15693 tag's memory could not be read (" + String(m.size()) + " bytes, block size " +
               String(blockSize) + ")");
        return;
    }
    std::vector<uint8_t> image;
    size_t ccLen, memory;
    if (m[0] == 0xE1 || m[0] == 0xE2) {
        if ((m[1] & 0x03) != 0) {
            refuse("This tag is read-only (capability container " + hexByte(m[0]) + " " + hexByte(m[1]) + ")");
            return;
        }
        ccLen = m[2] ? 4 : 8;
        memory = m[2] ? m[2] * 8 : ((m[6] << 8) | m[7]) * 8;
        memory = std::min(memory, m.size());
        image.assign(m.begin(), m.begin() + ccLen);
    } else {
        // Blank: a capability container of our own (OpenPrintTag's).
        memory = std::min(m.size(), MAX_CC4_MEMORY);
        ccLen = 4;
        image = type5Cc(memory);
    }
    if (memory <= ccLen + 16) {
        refuse("This tag is too small (" + String(memory) + " bytes)");
        return;
    }
    size_t capacity = memory - ccLen;
    std::vector<uint8_t> message;
    std::string dropped;
    bool openPrintTag = format != Format::OpenSpool;
    if (openPrintTag) {
        auto payload = openPrintTagPayload(spool, capacity, ccLen, blockSize);
        if (payload.empty()) {
            refuse("Spool #" + String(spool.spoolId) + " does not fit this tag's " + String(capacity) + " bytes as OpenPrintTag");
            return;
        }
        message = ndefMimeMessage(OPENPRINTTAG_MIME, payload);
    } else {
        std::string json = openSpoolJson(spool, capacity, &dropped);
        if (json.empty()) {
            refuse("Spool #" + String(spool.spoolId) + " does not fit this tag's " + String(capacity) + " bytes");
            return;
        }
        message = ndefMimeMessage(OPENSPOOL_MIME, std::vector<uint8_t>(json.begin(), json.end()));
    }
    auto area = tlvArea(message, capacity);
    // A capability container already there stays as it is (its block may be
    // locked); otherwise it is written with the message.
    int first = 0;
    if (m[0] == 0xE1 || m[0] == 0xE2) {
        if (ccLen % blockSize == 0) {
            first = ccLen / blockSize;
            image.clear();
        }
    }
    image.insert(image.end(), area.begin(), area.end());
    String error = app.reader.writeTag(tag, first, image);
    if (error.length()) {
        finish(false, "Writing failed: " + error);
        return;
    }
    written = openPrintTag ? "OpenPrintTag" : "OpenSpool";
    String text = "Wrote spool #" + String(spool.spoolId) + " (" + title + ") as " + written + " to tag " + tag.uidHex() +
                  " (" + String(memory) + " byte tag)";
    if (dropped.size()) text += "; no room for: " + String(dropped.c_str());
    finish(true, text);
}

}  // namespace

Format formatFromName(const String &name) {
    if (name == "openspool") return Format::OpenSpool;
    if (name == "openprinttag") return Format::OpenPrintTag;
    return Format::Auto;
}

String start(int spoolId, Format f) {
    if (spoolId <= 0) return "pick a spool";
    String base, apiKey;
    if (!app.spoolmanServer(base, apiKey))
        return "no Spoolman set up: add a Spoolman entry on the Printers tab, or Spoolman's address under Settings";
    SpoolData data;
    String name, error;
    if (!fetchSpool(base, apiKey, spoolId, data, name, error)) return error;
    spool = data;
    title = name;
    format = f;
    state = State::Waiting;
    startedAt = millis();
    message = "Hold a tag to the reader";
    // A tag already lying on the reader counts too.
    app.reader.forget();
    app.quietUntil = 0;
    app.feedback.play(Signal::Waiting);
    banner("Hold a tag to write #" + String(spoolId), 0);
    log_i("tag write: waiting for a tag for spool %d (%s)", spoolId, title.c_str());
    return "";
}

void cancel() {
    if (state != State::Waiting) return;
    state = State::None;
    message = "";
    clearBanner();
}

bool waiting() { return state == State::Waiting; }

void onTag(const Tag &tag) {
    app.usedAt = millis();
    app.feedback.play(Signal::Read);
    if (tag.incomplete) {
        message = "The tag left the reader too soon; hold it still";
        app.feedback.play(Signal::Failure);
        return;
    }
    String refused = vendorData(tag);
    if (refused.length()) {
        refuse(refused);
        return;
    }
    if (tag.kind == TagKind::Type2)
        writeType2(tag);
    else
        writeType5(tag);
}

void loop() {
    if (state == State::Waiting && millis() - startedAt > WAIT) {
        state = State::Failed;
        message = "No tag was held to the reader";
        clearBanner();
    }
    if (bannerUntil && (int32_t)(millis() - bannerUntil) >= 0) clearBanner();
}

void toJson(JsonObject out) {
    if (state == State::None) return;
    out["state"] = stateName(state);
    out["spool"] = spool.spoolId;
    out["title"] = title;
    out["format"] = formatName(format);
    out["message"] = message;
    if (state == State::Done) out["written"] = written;
    if (state == State::Waiting) out["left"] = (WAIT - (millis() - startedAt)) / 1000;
}

}  // namespace tagwrite
