// Checks src/scale_frames.cpp on a PC against real frames.
//
//   g++ -std=c++17 -I src tools/scale/test_scale_frames.cpp src/scale_frames.cpp -o test_scale && ./test_scale
//
// Frames: Renpho ES-SNG01 from ha-renpho-food-scale's captures; Etekcity,
// CA and AiLink from SpoolKid's captures (issues #25, #21, #22 and the
// owner's TBRFP FS2H), with the grams the scales' displays showed.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "scale_frames.h"

static int failures = 0;

static std::vector<uint8_t> bytes(const char *hex) {
    std::vector<uint8_t> out;
    for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
        char pair[3] = {hex[i], hex[i + 1], 0};
        out.push_back((uint8_t)strtoul(pair, nullptr, 16));
    }
    return out;
}

static void expectWeight(const char *hex, ScaleFamily family, int32_t value, bool settled, int mask = 0) {
    std::vector<uint8_t> b = bytes(hex);
    ScaleFrame f;
    bool ok = decodeScaleFrame(b.data(), b.size(), f);
    int32_t grams = f.masked ? (f.value ^ mask) : f.value;
    if (!ok || f.family != family || grams != value || f.settled != settled) {
        printf("FAIL %s: ok=%d family=%s grams=%d settled=%d\n", hex, ok, scaleFamilyName(f.family), (int)grams,
               f.settled);
        failures++;
    }
}

static void expectNothing(const char *hex) {
    std::vector<uint8_t> b = bytes(hex);
    ScaleFrame f;
    if (decodeScaleFrame(b.data(), b.size(), f)) {
        printf("FAIL %s: read as %s %d\n", hex, scaleFamilyName(f.family), (int)f.value);
        failures++;
    }
}

int main() {
    // Renpho: settled 10, live 14, signed int32 grams.
    expectWeight("55AA100004000000AABD", ScaleFamily::Renpho, 170, true);
    expectWeight("55AA1000040000004457", ScaleFamily::Renpho, 68, true);
    expectWeight("55AA140004000000AAC1", ScaleFamily::Renpho, 170, false);
    expectWeight("55AA1000040000000013", ScaleFamily::Renpho, 0, true);
    expectWeight("55AA100004FFFFFFBBCB", ScaleFamily::Renpho, -69, true);
    expectNothing("55AA100004000000AABE");      // checksum
    expectNothing("55AA1300010215");            // unit changed
    expectNothing("55AA1700010118");            // tare pressed
    expectNothing("55AA1C00040003010023");      // info on connect
    expectNothing("55AA100004000000AA");        // truncated

    // Etekcity: tenths of a gram, rounded.
    expectWeight("FEEFC0A2D00500410A000121", ScaleFamily::Etekcity, 1665, true);
    expectWeight("FEEFC0A2D005004100000117", ScaleFamily::Etekcity, 1664, true);
    expectWeight("FEEFC0A2D0050040F600000B", ScaleFamily::Etekcity, 1663, false);
    expectWeight("FEEFC0A2D005000BEA0000CA", ScaleFamily::Etekcity, 305, false);
    expectNothing("FEEFC0A2D00500410A000120");  // checksum
    expectNothing("FEEFC0A2D2012D00");          // another command
    expectNothing("FEEFC0A2D00500410A00");      // truncated

    // CA, 11 bytes: grams LE, xor, motion 00 settled.
    expectWeight("CA00002C000000000400E2", ScaleFamily::Ca, 44, true);
    expectWeight("CA0000810000000004004F", ScaleFamily::Ca, 129, true);
    expectWeight("CA0000B00000000004007E", ScaleFamily::Ca, 176, true);
    expectWeight("CA00000C020000000400C0", ScaleFamily::Ca, 524, true);
    expectWeight("CA00008F00000000040140", ScaleFamily::Ca, 143, false);
    expectWeight("CA000067040000000501AD", ScaleFamily::Ca, 1127, false);   // other display unit, same grams
    expectNothing("CA0001420000000004018C");    // flag set
    expectNothing("CA00002C000000000400E3");    // xor
    expectNothing("CA00002C0000000004");        // truncated
    // CA, 16 bytes (AccuWeight CK780BLE): grams BE, settled.
    expectWeight("CA000001016500000000000000000000", ScaleFamily::Ca, 357, true);
    expectWeight("CA00000101E000000000000000000000", ScaleFamily::Ca, 480, true);
    expectWeight("CA000001007C00000000000000000000", ScaleFamily::Ca, 124, true);
    expectNothing("CA000002016500000000000000000000");  // not the grams marker
    expectNothing("CA000001016500000000000000000001");  // tail not empty

    // AiLink: masked with the owner's scale mask 0x83B7 (its empty pan).
    const int mask = 0x83B7;
    expectWeight("A7006C09EB560383B76DEA42028E7A", ScaleFamily::AiLink, 0, false, mask);
    expectWeight("A7006C09EB640387546DEA42013C7A", ScaleFamily::AiLink, 1251, true, mask);
    expectWeight("A7006C09EB6C038AF86DEA4201EB7A", ScaleFamily::AiLink, 2383, true, mask);
    expectWeight("A7006C09EB740389896DEA4201837A", ScaleFamily::AiLink, 2622, true, mask);
    expectWeight("A7006C09EB510383B56DEA4202877A", ScaleFamily::AiLink, 2, false, mask);
    expectNothing("A7006C09EB640387556DEA42013C7A");    // checksum
    expectNothing("A7006C02E842987A");                  // not a weight frame
    expectNothing("A7006C09EB64");                      // truncated

    printf(failures ? "%d FAILED\n" : "all frames OK\n", failures);
    return failures ? 1 : 0;
}
