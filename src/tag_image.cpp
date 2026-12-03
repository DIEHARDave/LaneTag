#include "tag_image.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

const char *const OPENPRINTTAG_MIME = "application/vnd.openprinttag";
const char *const OPENSPOOL_MIME = "application/json";

namespace {

// --- JSON -------------------------------------------------------------------

std::string jsonString(const std::string &text) {
    std::string out = "\"";
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += (char)c;
        } else if (c < 0x20) {
            char esc[8];
            snprintf(esc, sizeof(esc), "\\u%04x", c);
            out += esc;
        } else {
            out += (char)c;
        }
    }
    return out + "\"";
}

std::string number(double value) {
    char text[24];
    snprintf(text, sizeof(text), "%.2f", value);
    std::string s = text;
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s;
}

std::string upper(std::string text) {
    for (auto &c : text) c = (char)toupper((unsigned char)c);
    return text;
}

// --- CBOR -------------------------------------------------------------------

class Cbor {
public:
    std::vector<uint8_t> out;

    void head(uint8_t major, uint64_t value) {
        major <<= 5;
        if (value < 24) {
            out.push_back(major | (uint8_t)value);
        } else if (value <= 0xFF) {
            out.push_back(major | 24);
            out.push_back((uint8_t)value);
        } else if (value <= 0xFFFF) {
            out.push_back(major | 25);
            push(value, 2);
        } else if (value <= 0xFFFFFFFFULL) {
            out.push_back(major | 26);
            push(value, 4);
        } else {
            out.push_back(major | 27);
            push(value, 8);
        }
    }
    void uint(uint64_t value) { head(0, value); }
    void bytes(const uint8_t *data, size_t len) {
        head(2, len);
        out.insert(out.end(), data, data + len);
    }
    void text(const std::string &s) {
        head(3, s.size());
        out.insert(out.end(), s.begin(), s.end());
    }
    void map(size_t pairs) { head(5, pairs); }
    void float32(float value) {
        out.push_back(0xFA);
        uint32_t bits;
        memcpy(&bits, &value, 4);
        push(bits, 4);
    }

private:
    void push(uint64_t value, int bytes) {
        for (int i = bytes - 1; i >= 0; i--) out.push_back((uint8_t)(value >> (8 * i)));
    }
};

// OpenPrintTag's material_type list (the index is the enum value).
const char *const MATERIAL_TYPES[] = {
    "PLA", "PETG", "TPU", "ABS", "ASA", "PC", "PCTG", "PP", "PA6", "PA11",
    "PA12", "PA66", "CPE", "TPE", "HIPS", "PHA", "PET", "PEI", "PBT", "PVB",
    "PVA", "PEKK", "PEEK", "BVOH", "TPC", "PPS", "PPSU", "PVC", "PEBA",
    "PVDF", "PPA", "PCL", "PES", "PMMA", "POM", "PPE", "PS", "PSU", "TPI",
    "SBS", "OBC", "EVA", "PA612",
};
constexpr int MATERIAL_TYPE_COUNT = sizeof(MATERIAL_TYPES) / sizeof(MATERIAL_TYPES[0]);

int materialType(const std::string &material) {
    for (int i = 0; i < MATERIAL_TYPE_COUNT; i++)
        if (material == MATERIAL_TYPES[i]) return i;
    return -1;
}

// At most max bytes of UTF-8 text, not cutting a character in two.
std::string clip(const std::string &text, size_t max) {
    if (text.size() <= max) return text;
    size_t end = max;
    while (end > 0 && ((unsigned char)text[end] & 0xC0) == 0x80) end--;
    return text.substr(0, end);
}

// Main section keys.
constexpr int KEY_MATERIAL_CLASS = 8;
constexpr int KEY_MATERIAL_TYPE = 9;
constexpr int KEY_MATERIAL_NAME = 10;
constexpr int KEY_BRAND = 11;
constexpr int KEY_NOMINAL_WEIGHT = 16;
constexpr int KEY_EMPTY_WEIGHT = 18;
constexpr int KEY_COLOR = 19;
constexpr int KEY_DENSITY = 29;
constexpr int KEY_DIAMETER = 30;
constexpr int KEY_NOZZLE_MIN = 34;
constexpr int KEY_NOZZLE_MAX = 35;
constexpr int KEY_BED_MIN = 37;
constexpr int KEY_BED_MAX = 38;
constexpr int KEY_MATERIAL_ABBREVIATION = 52;
// Aux section keys.
constexpr int AUX_CONSUMED = 0;
constexpr int AUX_RANGE_USER = 2;
// The general purpose range, where the Spoolman spool ID goes.
constexpr int AUX_SPOOL_ID = 65400;
constexpr size_t AUX_SIZE = 32;     // the spec's recommendation (at least 16)

std::vector<uint8_t> mainSection(const SpoolData &spool) {
    std::string material = upper(spool.material);
    int type = materialType(material);
    std::string abbreviation;
    if (type < 0) {
        // "PLA+", "PETG-CF": the base material as the type, the whole name
        // as the abbreviation.
        size_t end = 0;
        while (end < material.size() && isalnum((unsigned char)material[end])) end++;
        type = materialType(material.substr(0, end));
        if (!material.empty()) abbreviation = clip(material, 7);
    }
    struct Field { int key; int kind; int64_t i; float f; std::string s; std::vector<uint8_t> b; };
    std::vector<Field> fields;
    auto addInt = [&](int key, int64_t value) { fields.push_back({key, 0, value, 0, "", {}}); };
    auto addFloat = [&](int key, float value) { fields.push_back({key, 1, 0, value, "", {}}); };
    auto addText = [&](int key, const std::string &value) { fields.push_back({key, 2, 0, 0, value, {}}); };
    addInt(KEY_MATERIAL_CLASS, 0);      // FFF
    if (type >= 0) addInt(KEY_MATERIAL_TYPE, type);
    if (!abbreviation.empty()) addText(KEY_MATERIAL_ABBREVIATION, abbreviation);
    if (!spool.name.empty()) addText(KEY_MATERIAL_NAME, clip(spool.name, 63));
    if (!spool.brand.empty()) addText(KEY_BRAND, clip(spool.brand, 31));
    if (spool.weight > 0) addInt(KEY_NOMINAL_WEIGHT, spool.weight);
    if (spool.spoolWeight > 0) addInt(KEY_EMPTY_WEIGHT, spool.spoolWeight);
    if (spool.color >= 0) {
        Field f{KEY_COLOR, 3, 0, 0, "", {(uint8_t)(spool.color >> 16), (uint8_t)(spool.color >> 8), (uint8_t)spool.color}};
        if (spool.alpha >= 0 && spool.alpha < 255) f.b.push_back((uint8_t)spool.alpha);
        fields.push_back(f);
    }
    if (spool.density > 0) addFloat(KEY_DENSITY, spool.density);
    if (spool.diameter > 0) addFloat(KEY_DIAMETER, spool.diameter);
    if (spool.nozzleTemp > 0) {
        addInt(KEY_NOZZLE_MIN, spool.nozzleTemp);
        addInt(KEY_NOZZLE_MAX, spool.nozzleTemp);
    }
    if (spool.bedTemp > 0) {
        addInt(KEY_BED_MIN, spool.bedTemp);
        addInt(KEY_BED_MAX, spool.bedTemp);
    }
    Cbor c;
    c.map(fields.size());
    for (auto &f : fields) {
        c.uint(f.key);
        if (f.kind == 0) c.uint((uint64_t)f.i);
        else if (f.kind == 1) c.float32(f.f);
        else if (f.kind == 2) c.text(f.s);
        else c.bytes(f.b.data(), f.b.size());
    }
    return c.out;
}

std::vector<uint8_t> auxSection(const SpoolData &spool) {
    Cbor c;
    size_t pairs = (spool.usedWeight > 0 ? 1 : 0) + (spool.spoolId > 0 ? 2 : 0);
    c.map(pairs);
    if (spool.usedWeight > 0) {
        c.uint(AUX_CONSUMED);
        c.uint(spool.usedWeight);
    }
    if (spool.spoolId > 0) {
        c.uint(AUX_RANGE_USER);
        c.text("spoolman");
        c.uint(AUX_SPOOL_ID);
        c.uint(spool.spoolId);
    }
    return c.out;
}

// Bytes of an NDEF record header for a MIME type and payload length.
size_t recordHeader(const std::string &type, size_t payloadLen) {
    return 2 + (payloadLen < 256 ? 1 : 4) + type.size();
}

}  // namespace

namespace {

// OpenSpool's JSON with temperatures as strings (as OpenSpool's own apps
// write them) or, to save 4 bytes, as numbers.
std::string openSpoolFitting(const SpoolData &spool, size_t capacity, bool numericTemps, std::string &skipped) {
    struct Field { const char *key; std::string value; bool optional; };
    auto temp = [&](int t) { return numericTemps ? std::to_string(t) : jsonString(std::to_string(t)); };
    std::string material = upper(spool.material.empty() ? std::string("PLA") : spool.material);
    char hex[8] = "FFFFFF";
    if (spool.color >= 0) snprintf(hex, sizeof(hex), "%06X", (unsigned)(spool.color & 0xFFFFFF));
    std::vector<Field> fields = {
        {"protocol", jsonString("openspool"), false},
        {"version", jsonString("1.0"), false},
        {"type", jsonString(material), false},
        {"color_hex", jsonString(hex), false},
        {"brand", jsonString(spool.brand.empty() ? std::string("Generic") : spool.brand), false},
    };
    if (spool.nozzleTemp > 0) {
        fields.push_back({"min_temp", temp(spool.nozzleTemp), false});
        fields.push_back({"max_temp", temp(spool.nozzleTemp), false});
    }
    // Optional ones, the most useful first; dropped from the end. The spool
    // ID goes last: NTAG213s (144 bytes) often have no room for it next to
    // the required fields.
    if (spool.spoolId > 0) fields.push_back({"spool_id", std::to_string(spool.spoolId), true});
    if (spool.bedTemp > 0) {
        fields.push_back({"bed_max_temp", temp(spool.bedTemp), true});
        fields.push_back({"bed_min_temp", temp(spool.bedTemp), true});
    }
    if (spool.alpha >= 0 && spool.alpha < 255) {
        char a[4];
        snprintf(a, sizeof(a), "%02X", spool.alpha);
        fields.push_back({"alpha", jsonString(a), true});
    }
    if (spool.diameter > 0) fields.push_back({"diameter", number(spool.diameter), true});
    if (spool.weight > 0) fields.push_back({"weight", std::to_string(spool.weight), true});

    skipped = "";
    while (true) {
        std::string json = "{";
        for (size_t i = 0; i < fields.size(); i++) {
            if (i) json += ",";
            json += "\"" + std::string(fields[i].key) + "\":" + fields[i].value;
        }
        json += "}";
        size_t message = recordHeader(OPENSPOOL_MIME, json.size()) + json.size();
        if (!capacity || tlvSize(message) <= capacity) return json;
        if (fields.empty() || !fields.back().optional) return "";
        skipped = std::string(fields.back().key) + (skipped.empty() ? "" : ", ") + skipped;
        fields.pop_back();
    }
}

}  // namespace

std::string openSpoolJson(const SpoolData &spool, size_t capacity, std::string *dropped) {
    std::string skipped;
    std::string json = openSpoolFitting(spool, capacity, false, skipped);
    // Numbers keep more fields (the spool ID above all) on a small tag.
    if (json.empty() || skipped.find("spool_id") != std::string::npos) {
        std::string numericSkipped;
        std::string numeric = openSpoolFitting(spool, capacity, true, numericSkipped);
        if (!numeric.empty() && (json.empty() || numericSkipped.size() < skipped.size())) {
            json = numeric;
            skipped = numericSkipped;
        }
    }
    if (dropped) *dropped = skipped;
    return json;
}

std::vector<uint8_t> ndefMimeMessage(const std::string &type, const std::vector<uint8_t> &payload) {
    std::vector<uint8_t> out;
    bool shortRecord = payload.size() < 256;
    // MB, ME, SR when short, TNF 2 (media type).
    out.push_back(0xC0 | (shortRecord ? 0x10 : 0x00) | 0x02);
    out.push_back((uint8_t)type.size());
    if (shortRecord) {
        out.push_back((uint8_t)payload.size());
    } else {
        for (int i = 3; i >= 0; i--) out.push_back((uint8_t)(payload.size() >> (8 * i)));
    }
    out.insert(out.end(), type.begin(), type.end());
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

size_t tlvSize(size_t messageLen) { return (messageLen < 0xFF ? 2 : 4) + messageLen; }

std::vector<uint8_t> tlvArea(const std::vector<uint8_t> &message, size_t capacity) {
    std::vector<uint8_t> out;
    out.push_back(0x03);
    if (message.size() < 0xFF) {
        out.push_back((uint8_t)message.size());
    } else {
        out.push_back(0xFF);
        out.push_back((uint8_t)(message.size() >> 8));
        out.push_back((uint8_t)message.size());
    }
    out.insert(out.end(), message.begin(), message.end());
    if (out.size() < capacity) out.push_back(0xFE);
    return out;
}

std::vector<uint8_t> openPrintTagPayload(const SpoolData &spool, size_t capacity, size_t areaStart,
                                         size_t blockSize) {
    const std::string type = OPENPRINTTAG_MIME;
    // The largest payload whose message still fits.
    size_t payloadLen = 0;
    for (size_t len = capacity; len > 0; len--) {
        if (tlvSize(recordHeader(type, len) + len) <= capacity) {
            payloadLen = len;
            break;
        }
    }
    std::vector<uint8_t> main = mainSection(spool), aux = auxSection(spool);
    size_t auxSize = aux.size() > AUX_SIZE ? aux.size() : AUX_SIZE;
    if (payloadLen < auxSize) return {};
    size_t message = recordHeader(type, payloadLen) + payloadLen;
    size_t payloadStart = areaStart + (message < 0xFF ? 2 : 4) + recordHeader(type, payloadLen);
    // The aux region at the end, on a block boundary of the tag.
    size_t auxAt = payloadLen - auxSize;
    if (blockSize > 1) auxAt -= (payloadStart + auxAt) % blockSize;
    Cbor meta;
    meta.map(1);
    meta.uint(2);       // aux_region_offset; main follows meta
    meta.uint(auxAt);
    if (meta.out.size() + main.size() > auxAt) return {};
    std::vector<uint8_t> payload(payloadLen, 0);
    memcpy(payload.data(), meta.out.data(), meta.out.size());
    memcpy(payload.data() + meta.out.size(), main.data(), main.size());
    memcpy(payload.data() + auxAt, aux.data(), aux.size());
    return payload;
}

std::vector<uint8_t> type5Cc(size_t memorySize) {
    // Magic, version 1.0 with read/write access, size in 8 byte units,
    // READ MULTIPLE BLOCKS supported.
    return {0xE1, 0x40, (uint8_t)(memorySize / 8), 0x01};
}
