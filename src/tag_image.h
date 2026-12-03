// Tag contents for writing a Spoolman spool to a tag: an OpenSpool or
// OpenPrintTag NDEF message, laid out for an NFC Forum Type 2 tag (NTAG) or
// an ISO 15693 Type 5 tag (ICODE SLIX2). Plain C++, so it can be tested off
// the device.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// A spool as Spoolman describes it.
struct SpoolData {
    int spoolId = 0;
    std::string material;       // Spoolman's filament material: "PLA", "PETG-CF", "PLA+"
    std::string brand;          // vendor name
    std::string name;           // filament name: "Grass Green"
    int32_t color = -1;         // 0xRRGGBB, or -1
    int alpha = -1;             // 0-255 when Spoolman's color has one
    float diameter = 0;         // mm
    float density = 0;          // g/cm3
    int weight = 0;             // g of filament on a full spool
    int usedWeight = 0;         // g used so far
    int spoolWeight = 0;        // g of the empty spool
    int nozzleTemp = 0;         // C
    int bedTemp = 0;            // C
};

// OpenSpool's JSON. Optional fields are left out, least useful first,
// until the NDEF message fits capacity bytes of TLV area (0: no limit);
// dropped names the ones left out. Empty when even the required fields and
// the spool ID do not fit.
std::string openSpoolJson(const SpoolData &spool, size_t capacity, std::string *dropped = nullptr);

// One NDEF message holding one MIME record.
std::vector<uint8_t> ndefMimeMessage(const std::string &type, const std::vector<uint8_t> &payload);
// Bytes of TLV area a message takes: NDEF TLV header and the message (the
// terminator TLV after it is left out when the message fills the area).
size_t tlvSize(size_t messageLen);
// The NDEF TLV, the message and, when there is room, a terminator TLV.
std::vector<uint8_t> tlvArea(const std::vector<uint8_t> &message, size_t capacity);

// OpenPrintTag: the record's payload (meta, main and aux sections), sized so
// the whole TLV area is used, as the spec recommends. areaStart is the
// absolute tag offset of the TLV area (after the capability container), so
// the aux region lands on a block boundary. Empty when it does not fit.
std::vector<uint8_t> openPrintTagPayload(const SpoolData &spool, size_t capacity, size_t areaStart,
                                         size_t blockSize);
extern const char *const OPENPRINTTAG_MIME;
extern const char *const OPENSPOOL_MIME;

// The 4 byte capability container of an ISO 15693 tag of memorySize bytes
// (at most 2040), as OpenPrintTag's reference writes it.
std::vector<uint8_t> type5Cc(size_t memorySize);
