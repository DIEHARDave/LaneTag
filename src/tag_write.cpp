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
bool wiping = false;    // wipe the next tag instead of writing a spool
bool force = false;     // overwrite vendor data on an NTAG or ISO 15693 tag
String replaced;        // the vendor format a forced write is replacing
Format format = Format::Auto;
SpoolData spool;
String title;
String message;
String written;         // the format written last
uint32_t startedAt = 0;
uint32_t bannerUntil = 0;
// A new spool of this filament is added once a tag is taken (0: the spool
// exists already).
int filamentId = 0;
int createdSpool = 0;   // added for the tag being written; dropped if that fails
String serverBase, serverKey;

// A spool for a filament pick, added in Spoolman just before the write.
// False, with message set, when Spoolman would not add it.
bool ensureSpool() {
    if (spool.spoolId) return true;
    String error;
    int id = createSpool(serverBase, serverKey, filamentId, spool, error);
    if (!id) {
        message = "Spoolman did not add the spool: " + error;
        return false;
    }
    spool.spoolId = createdSpool = id;
    log_i("tag write: added spool %d of filament %d", id, filamentId);
    return true;
}

// The spool added for a tag that was not written goes again.
void dropNewSpool() {
    if (!createdSpool) return;
    String error;
    if (!deleteSpool(serverBase, serverKey, createdSpool, error))
        log_w("tag write: spool %d could not be removed again: %s", createdSpool, error.c_str());
    createdSpool = 0;
    spool.spoolId = 0;
}

String what() { return spool.spoolId ? "Spool #" + String(spool.spoolId) : "A new spool of " + title; }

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
    if (!ok) dropNewSpool();
    createdSpool = 0;
    if (ok) filamentId = 0;
    state = ok ? State::Done : State::Failed;
    message = text;
    app.feedback.play(ok ? Signal::Success : Signal::Failure);
    if (ok && !wiping && spool.color >= 0) app.feedback.holdColor(spool.color);
    banner(wiping ? (ok ? "Tag wiped" : "Not wiped") : ok ? "Written: #" + String(spool.spoolId) : "Not written", BANNER);
    log_i("tag write: %s", text.c_str());
}

// Refused tags keep the spool waiting, so another tag can be held up.
void refuse(const String &text) {
    dropNewSpool();
    message = text + ". Hold another tag to the reader.";
    app.feedback.play(Signal::Failure);
    log_i("tag write refused: %s", text.c_str());
}

String chipNote() {
    return app.config.reader.chip == ReaderChip::PN5180 ? "" : " (ISO 15693 tags need a PN5180 reader)";
}

// The tag's own data, when it is one LaneTag may overwrite: blank, or
// OpenSpool, OpenPrintTag or a Spoolman reference. With overwrite, vendor
// data on an NTAG or ISO 15693 tag (Elegoo, Anycubic, ...) may go too, and
// replaced says which; MIFARE Classic and Type 4 tags are still refused.
String vendorData(const Tag &tag, bool overwrite = false, String *replacedFormat = nullptr) {
    if (tag.kind == TagKind::MifareClassic)
        return "This is a MIFARE Classic tag (Bambu Lab, Creality and Snapmaker spools use these); LaneTag does not "
               "write them";
    if (tag.kind == TagKind::Type4) return "This is an ISO-DEP (Type 4) tag; LaneTag does not write them";
    if (tag.kind != TagKind::Type2 && tag.kind != TagKind::Type5) return "LaneTag cannot write this kind of tag";
    Filament f = decodeTag(tag);
    if (f.valid() && f.format != "OpenSpool" && f.format != "OpenPrintTag" && f.format != "Spoolman") {
        if (!overwrite)
            return "This tag holds " + f.format + " data; LaneTag only overwrites blank, OpenSpool and OpenPrintTag "
                   "tags. Set Vendor tags to Overwrite to replace it (the " + f.format + " data is lost)";
        if (replacedFormat) *replacedFormat = f.format;
    }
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
    if (!ensureSpool()) {
        app.feedback.play(Signal::Failure);
        return;
    }
    std::string dropped;
    std::string json = openSpoolJson(spool, capacity, &dropped);
    if (json.empty()) {
        refuse(what() + " does not fit this tag's " + String(capacity) +
               " bytes, even without the optional fields; use an NTAG215 or NTAG216");
        return;
    }
    auto area = tlvArea(ndefMimeMessage(OPENSPOOL_MIME, std::vector<uint8_t>(json.begin(), json.end())), capacity);
    // Over vendor data: zeros to the end of what was read, so the vendor's
    // printer finds none of its old data (an Elegoo tag's is at page 16).
    if (replaced.length()) area.resize(std::max(area.size(), std::min(capacity, m.size() - 16)), 0);
    String error = app.reader.writeTag(tag, 4, area);
    if (error.length()) {
        finish(false, "Writing failed: " + error);
        return;
    }
    written = "OpenSpool";
    String text = "Wrote spool #" + String(spool.spoolId) + " (" + title + ") as OpenSpool to tag " + tag.uidHex() +
                  " (" + String(area.size()) + " of " + String(capacity) + " bytes)";
    if (replaced.length()) text += ", over its " + replaced + " data";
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
    if (!ensureSpool()) {
        app.feedback.play(Signal::Failure);
        return;
    }
    std::vector<uint8_t> message;
    std::string dropped;
    bool openPrintTag = format != Format::OpenSpool;
    if (openPrintTag) {
        auto payload = openPrintTagPayload(spool, capacity, ccLen, blockSize);
        if (payload.empty()) {
            refuse(what() + " does not fit this tag's " + String(capacity) + " bytes as OpenPrintTag");
            return;
        }
        message = ndefMimeMessage(OPENPRINTTAG_MIME, payload);
    } else {
        std::string json = openSpoolJson(spool, capacity, &dropped);
        if (json.empty()) {
            refuse(what() + " does not fit this tag's " + String(capacity) + " bytes");
            return;
        }
        message = ndefMimeMessage(OPENSPOOL_MIME, std::vector<uint8_t>(json.begin(), json.end()));
    }
    auto area = tlvArea(message, capacity);
    if (replaced.length()) area.resize(std::max(area.size(), capacity), 0);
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
    if (replaced.length()) text += ", over its " + replaced + " data";
    if (dropped.size()) text += "; no room for: " + String(dropped.c_str());
    finish(true, text);
}

// An empty NDEF message, then zeros, over a TLV area of size bytes.
std::vector<uint8_t> emptyArea(size_t size) {
    std::vector<uint8_t> area(size, 0);
    const uint8_t empty[] = {0x03, 0x00, 0xFE};
    memcpy(area.data(), empty, std::min(size, sizeof(empty)));
    return area;
}

// The tag's data area: an empty NDEF message, then zeros. "" when done or
// there was nothing to wipe (note says which), else why not.
String wipeData(const Tag &tag, String &note) {
    const auto &m = tag.memory;
    std::vector<uint8_t> image;
    int first;
    if (tag.kind == TagKind::Type2) {
        if (m.size() < 16 || m[12] != 0xE1) {
            note = "it holds no NDEF data";
            return "";
        }
        if ((m[15] & 0x0F) != 0 || m[10] || m[11]) return "the tag is read-only or locked";
        // Only as far as the tag was read (its NDEF data, or more): past
        // that is nothing a reader looks at, and some tags claim more
        // memory than they take writes for.
        size_t area = std::min((size_t)m[14] * 8, m.size() > 16 ? m.size() - 16 : 0);
        image = emptyArea(std::max(area, (size_t)4));
        first = 4;
    } else {
        size_t blockSize = tag.blockSize;
        if (m.size() < 8 || (blockSize != 4 && blockSize != 8)) return "its memory could not be read";
        if (m[0] == 0xE1 || m[0] == 0xE2) {
            if ((m[1] & 0x03) != 0) return "the tag is read-only";
            size_t ccLen = m[2] ? 4 : 8;
            size_t memory = std::min(m[2] ? (size_t)m[2] * 8 : (size_t)((m[6] << 8) | m[7]) * 8, m.size());
            if (memory <= ccLen) return "the tag is too small";
            // From the block holding the end of the capability container,
            // which is written back as it is.
            first = ccLen / blockSize;
            image.assign(m.begin() + first * blockSize, m.begin() + ccLen);
            auto area = emptyArea(memory - ccLen);
            image.insert(image.end(), area.begin(), area.end());
        } else {
            bool blank = true;
            for (uint8_t b : m) blank &= b == 0;
            if (blank) {
                note = "it was already blank";
                return "";
            }
            image.assign(m.size(), 0);
            first = 0;
        }
    }
    return app.reader.writeTag(tag, first, image);
}

void wipe(const Tag &tag) {
    // Vendor tags and locked ones keep their data; only Spoolman forgets them.
    String keep = vendorData(tag), note, error;
    bool wiped = false;
    if (!keep.length()) {
        error = wipeData(tag, note);
        if (error.length() && error.indexOf("read-only") < 0 && error.indexOf("locked") < 0) {
            finish(false, "Wiping failed: " + error);
            return;
        }
        if (error.length()) keep = "The tag is read-only or locked";
        wiped = !error.length() && !note.length();
    }
    String text = wiped ? "Wiped tag " + tag.uidHex()
                  : note.length() ? "Nothing to wipe on tag " + tag.uidHex() + ": " + note
                                  : "Tag " + tag.uidHex() + " left as it is (" + keep + ")";
    if (!serverBase.length()) {
        text += "; no Spoolman set up, so nothing was unlinked";
    } else {
        String unlinked, spoolmanError;
        if (!unlinkTag(serverBase, serverKey, tag.uidHex(), unlinked, spoolmanError))
            text += "; unlinking in Spoolman failed: " + spoolmanError;
        else
            text += unlinked.length() ? "; unlinked in Spoolman from " + unlinked : "; Spoolman had no links to it";
    }
    finish(true, text);
}

}  // namespace

Format formatFromName(const String &name) {
    if (name == "openspool") return Format::OpenSpool;
    if (name == "openprinttag") return Format::OpenPrintTag;
    return Format::Auto;
}

String start(int spoolId, int newOfFilament, Format f, bool overwriteVendor) {
    if (spoolId <= 0 && newOfFilament <= 0) return "pick a spool or a filament";
    String base, apiKey;
    if (!app.spoolmanServer(base, apiKey))
        return "no Spoolman set up: add a Spoolman entry on the Printers tab, or Spoolman's address under Settings";
    SpoolData data;
    String name, error;
    bool ok = spoolId > 0 ? fetchSpool(base, apiKey, spoolId, data, name, error)
                          : fetchFilament(base, apiKey, newOfFilament, data, name, error);
    if (!ok) return error;
    spool = data;
    title = name;
    format = f;
    filamentId = spoolId > 0 ? 0 : newOfFilament;
    wiping = false;
    force = overwriteVendor;
    createdSpool = 0;
    serverBase = base;
    serverKey = apiKey;
    state = State::Waiting;
    startedAt = millis();
    message = filamentId ? "Hold a tag to the reader; the spool is added to Spoolman when it is written"
                         : "Hold a tag to the reader";
    // A tag already lying on the reader counts too.
    app.reader.forget();
    app.quietUntil = 0;
    app.feedback.play(Signal::Waiting);
    banner(filamentId ? String("Hold a tag for a new spool") : "Hold a tag to write #" + String(spoolId), 0);
    log_i("tag write: waiting for a tag for %s %d (%s)", filamentId ? "a new spool of filament" : "spool",
          filamentId ? filamentId : spoolId, title.c_str());
    return "";
}

String startWipe() {
    serverBase = serverKey = "";
    // Without Spoolman the tag is still wiped.
    app.spoolmanServer(serverBase, serverKey);
    wiping = true;
    force = false;
    filamentId = createdSpool = 0;
    spool = SpoolData();
    title = "";
    state = State::Waiting;
    startedAt = millis();
    message = "Hold the tag to wipe to the reader";
    app.reader.forget();
    app.quietUntil = 0;
    app.feedback.play(Signal::Waiting);
    banner("Hold a tag to wipe it", 0);
    log_i("tag write: waiting for a tag to wipe");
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
    if (wiping) {
        wipe(tag);
        return;
    }
    replaced = "";
    String refused = vendorData(tag, force, &replaced);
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
    if (wiping) {
        out["mode"] = "wipe";
        out["message"] = message;
        if (state == State::Waiting) out["left"] = (WAIT - (millis() - startedAt)) / 1000;
        return;
    }
    out["mode"] = "write";
    out["spool"] = spool.spoolId;
    if (filamentId) out["filament"] = filamentId;
    out["title"] = title;
    out["format"] = formatName(format);
    out["force"] = force;
    out["message"] = message;
    if (state == State::Done) out["written"] = written;
    if (state == State::Waiting) out["left"] = (WAIT - (millis() - startedAt)) / 1000;
}

}  // namespace tagwrite
