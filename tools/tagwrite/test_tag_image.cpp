// Checks src/tag_image.cpp on a PC: builds OpenSpool and OpenPrintTag tag
// images and decodes them again with src/openprinttag.cpp.
//
//   g++ -std=c++17 -I src tools/tagwrite/test_tag_image.cpp src/tag_image.cpp src/openprinttag.cpp -o test_tag_image
//   ./test_tag_image [dump-dir]
//
// With a dump directory it also writes the tag images there (ntag213.bin,
// ntag215.bin, slix2-openspool.bin, slix2-openprinttag.bin), for
// tools/tagwrite/decode_dumps.py to read with LaneTag for Klipper's decoders.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "openprinttag.h"
#include "tag_image.h"

static int failures = 0;

#define CHECK(cond, ...)                         \
    do {                                         \
        if (!(cond)) {                           \
            failures++;                          \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                 \
            printf("\n");                        \
        }                                        \
    } while (0)

static SpoolData sample() {
    SpoolData s;
    s.spoolId = 50;
    s.material = "PLA";
    s.brand = "SUNLU";
    s.name = "Grass Green";
    s.color = 0x2E8B57;
    s.diameter = 1.75f;
    s.density = 1.24f;
    s.weight = 1000;
    s.usedWeight = 235;
    s.spoolWeight = 221;
    s.nozzleTemp = 210;
    s.bedTemp = 60;
    return s;
}

// A Type 2 image: pages 0-3 (UID, lock, CC) then the TLV area.
static std::vector<uint8_t> type2Image(size_t dataSize, const std::vector<uint8_t> &area) {
    std::vector<uint8_t> image(16 + dataSize, 0);
    image[12] = 0xE1;
    image[13] = 0x10;
    image[14] = (uint8_t)(dataSize / 8);
    memcpy(image.data() + 16, area.data(), area.size());
    return image;
}

static std::vector<uint8_t> type5Image(size_t memory, const std::vector<uint8_t> &area) {
    std::vector<uint8_t> image(memory, 0);
    auto cc = type5Cc(memory);
    memcpy(image.data(), cc.data(), 4);
    memcpy(image.data() + 4, area.data(), area.size());
    return image;
}

static void dump(const char *dir, const char *name, const std::vector<uint8_t> &data) {
    if (!dir) return;
    std::string path = std::string(dir) + "/" + name;
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) {
        printf("cannot write %s\n", path.c_str());
        failures++;
        return;
    }
    fwrite(data.data(), 1, data.size(), f);
    fclose(f);
}

static std::vector<uint8_t> bytesOf(const std::string &s) { return std::vector<uint8_t>(s.begin(), s.end()); }

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : nullptr;
    SpoolData s = sample();

    // NTAG213: 144 bytes of user memory; the optional fields have to go,
    // the spool ID too.
    std::string dropped;
    std::string json = openSpoolJson(s, 144, &dropped);
    CHECK(!json.empty(), "NTAG213 OpenSpool does not fit");
    auto message = ndefMimeMessage(OPENSPOOL_MIME, bytesOf(json));
    auto area = tlvArea(message, 144);
    CHECK(area.size() <= 144, "NTAG213 area %zu > 144", area.size());
    CHECK(dropped.find("spool_id") != std::string::npos, "spool_id kept on an NTAG213: %s", json.c_str());
    // Too tight for string temperatures: numbers.
    CHECK(json.find("\"min_temp\":210") != std::string::npos, "min_temp missing: %s", json.c_str());
    // A short brand leaves room for it.
    SpoolData shortBrand = s;
    shortBrand.brand = "HS";
    shortBrand.nozzleTemp = 0;
    json = openSpoolJson(shortBrand, 144, &dropped);
    CHECK(json.find("\"spool_id\":50") != std::string::npos, "spool_id missing: %s", json.c_str());
    json = openSpoolJson(s, 144, &dropped);
    printf("NTAG213 (%zu of 144 bytes, left out: %s): %s\n", area.size(), dropped.empty() ? "nothing" : dropped.c_str(),
           json.c_str());
    dump(dir, "ntag213.bin", type2Image(144, area));

    // NTAG215: everything fits.
    json = openSpoolJson(s, 504, &dropped);
    CHECK(dropped.empty(), "NTAG215 dropped %s", dropped.c_str());
    CHECK(json.find("\"weight\":1000") != std::string::npos, "weight missing: %s", json.c_str());
    CHECK(json.find("\"diameter\":1.75") != std::string::npos, "diameter missing: %s", json.c_str());
    area = tlvArea(ndefMimeMessage(OPENSPOOL_MIME, bytesOf(json)), 496);
    printf("NTAG215 (%zu bytes): %s\n", area.size(), json.c_str());
    dump(dir, "ntag215.bin", type2Image(496, area));

    // Too small for even the required fields.
    CHECK(openSpoolJson(s, 100).empty(), "100 bytes should not fit");

    // Escaping.
    SpoolData q = s;
    q.brand = "Say \"Hi\"\\";
    json = openSpoolJson(q, 0);
    CHECK(json.find("\"brand\":\"Say \\\"Hi\\\"\\\\\"") != std::string::npos, "escaping: %s", json.c_str());

    // OpenSpool on a SLIX2.
    json = openSpoolJson(s, 316);
    area = tlvArea(ndefMimeMessage(OPENSPOOL_MIME, bytesOf(json)), 316);
    dump(dir, "slix2-openspool.bin", type5Image(320, area));

    // OpenPrintTag on a SLIX2 (320 bytes; TLV area after the 4 byte CC).
    auto payload = openPrintTagPayload(s, 316, 4, 4);
    CHECK(!payload.empty(), "OpenPrintTag does not fit a SLIX2");
    message = ndefMimeMessage(OPENPRINTTAG_MIME, payload);
    area = tlvArea(message, 316);
    CHECK(area.size() <= 316, "SLIX2 area %zu > 316", area.size());
    CHECK(area.size() >= 315, "SLIX2 area %zu does not fill the tag", area.size());
    printf("OpenPrintTag payload %zu bytes, area %zu of 316\n", payload.size(), area.size());
    OpenPrintTag opt;
    CHECK(parseOpenPrintTag(payload.data(), payload.size(), opt), "OpenPrintTag does not parse");
    CHECK(opt.material == "PLA", "material %s", opt.material.c_str());
    CHECK(opt.brand == "SUNLU", "brand %s", opt.brand.c_str());
    CHECK(opt.name == "Grass Green", "name %s", opt.name.c_str());
    CHECK(opt.color == 0x2E8B57, "color %06X", opt.color);
    CHECK(opt.weight == 765, "weight left %d", opt.weight);
    CHECK(opt.nozzleMin == 210 && opt.nozzleMax == 210, "nozzle %d-%d", opt.nozzleMin, opt.nozzleMax);
    CHECK(opt.bedTemp == 60, "bed %d", opt.bedTemp);
    CHECK(opt.spoolId == 50, "spool id %d", opt.spoolId);
    CHECK(opt.diameter > 1.749f && opt.diameter < 1.751f, "diameter %f", opt.diameter);
    // The aux region starts on a 4 byte block of the tag: payload offset in
    // the tag = CC 4 + TLV header 4 + record header.
    size_t payloadAt = 4 + 4 + (message.size() - payload.size());
    size_t auxAt = payload[2] == 0x18 ? payload[3] : payload[2] == 0x19 ? (payload[3] << 8 | payload[4]) : payload[2];
    CHECK((payloadAt + auxAt) % 4 == 0, "aux at tag offset %zu", payloadAt + auxAt);
    CHECK(payload.size() - auxAt >= 16, "aux region %zu bytes", payload.size() - auxAt);
    dump(dir, "slix2-openprinttag.bin", type5Image(320, area));

    // A material outside the list: the base as the type, the name as the
    // abbreviation.
    SpoolData plus = s;
    plus.material = "PETG-CF";
    payload = openPrintTagPayload(plus, 316, 4, 4);
    CHECK(parseOpenPrintTag(payload.data(), payload.size(), opt), "PETG-CF does not parse");
    CHECK(opt.material == "PETG-CF", "abbreviation %s", opt.material.c_str());

    // Too small.
    CHECK(openPrintTagPayload(s, 60, 4, 4).empty(), "60 bytes should not fit");

    printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
