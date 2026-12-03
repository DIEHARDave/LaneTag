#include "spool_picker.h"

#ifdef HAS_TFT

#include <ArduinoJson.h>

#include <esp_heap_caps.h>

#include <algorithm>

#include "app.h"
#include "spoolman.h"

namespace {

int32_t parseColor(const String &hex) { return hex.length() == 6 ? (int32_t)strtol(hex.c_str(), nullptr, 16) : -1; }

// A spool or filament straight from Spoolman's list.
PickItem itemOf(JsonVariantConst o, bool spool) {
    JsonVariantConst filament = spool ? o["filament"] : o;
    PickItem item;
    item.id = o["id"] | 0;
    item.color = parseColor(spoolmanFilamentColor(filament));
    item.title = spoolmanFilamentTitle(filament, String(spool ? "spool " : "filament ") + String(item.id));
    item.material = filament["material"] | "";
    item.vendor = filament["vendor"]["name"] | "";
    if (spool && !o["remaining_weight"].isNull()) item.remaining = (int)(o["remaining_weight"] | 0.0f);
    return item;
}

void filamentFields(JsonObject f) {
    for (const char *key : {"name", "material", "color_hex", "multi_color_hexes"}) f[key] = true;
    f["vendor"]["name"] = true;
}

// Room for count items in one piece (the list) and their text, with some
// to spare for Wi-Fi and the screen. A failed allocation would restart the
// board, so this is checked first.
bool fits(size_t count) {
    size_t list = count * sizeof(PickItem), text = count * 48;
    return heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) > list + 4096 &&
           heap_caps_get_free_size(MALLOC_CAP_8BIT) > list + text + 16384;
}

}  // namespace

String SpoolPicker::load(bool filaments) {
    clear();
    filaments_ = filaments;
    String base, apiKey, error;
    if (!app.spoolmanServer(base, apiKey)) return "No Spoolman set up (web page: Printers or Settings)";
    // Spoolman's reply is read one spool at a time, straight into the list,
    // which is sized once from X-Total-Count: the whole reply (or a growing
    // list) would not fit next to Wi-Fi and the screen.
    String tooMany;
    auto room = [&](int total, std::vector<PickItem> *into, const char *what) {
        if (total <= 0) total = 64;     // no count from Spoolman: the first 64
        if (!fits(total)) {
            tooMany = "Not enough memory for " + String(total) + " " + what + "; use the web page";
            return false;
        }
        if (into) into->reserve(total);
        return true;
    };
    JsonDocument spoolFilter;
    spoolFilter["id"] = true;
    spoolFilter["remaining_weight"] = true;
    filamentFields(spoolFilter["filament"].to<JsonObject>());
    spoolFilter["filament"]["id"] = true;
    const String spoolPath = "/spool?allow_archived=false&sort=id:desc";
    if (!filaments) {
        bool ok = eachItem(
            base, apiKey, spoolPath, spoolFilter, [&](int total) { return room(total, &items_, "spools"); },
            [&](JsonVariantConst o) {
                if (items_.size() < items_.capacity()) items_.push_back(itemOf(o, true));
            },
            error);
        if (!ok) return tooMany.length() ? tooMany : error;
    } else {
        // Which filaments have a spool: only their IDs.
        std::vector<int> used;
        JsonDocument idFilter;
        idFilter["filament"]["id"] = true;
        bool ok = eachItem(
            base, apiKey, spoolPath, idFilter,
            [&](int total) {
                used.reserve(total > 0 ? total : 256);
                return true;
            },
            [&](JsonVariantConst o) {
                if (used.size() < used.capacity()) used.push_back(o["filament"]["id"] | 0);
            },
            error);
        if (!ok) return error;
        JsonDocument filamentFilter;
        filamentFilter["id"] = true;
        filamentFields(filamentFilter.to<JsonObject>());
        filamentFilter["id"] = true;
        ok = eachItem(
            base, apiKey, "/filament?sort=id:desc", filamentFilter,
            [&](int total) { return room(total, &items_, "filaments"); },
            [&](JsonVariantConst o) {
                if (items_.size() >= items_.capacity()) return;
                PickItem item = itemOf(o, false);
                item.unused = std::find(used.begin(), used.end(), item.id) == used.end();
                items_.push_back(item);
            },
            error);
        if (!ok) return tooMany.length() ? tooMany : error;
        // The ones nothing is tagged for yet first.
        std::stable_sort(items_.begin(), items_.end(),
                         [](const PickItem &a, const PickItem &b) { return a.unused && !b.unused; });
    }
    loaded_ = true;
    filter();
    return "";
}

void SpoolPicker::clear() {
    // Swapped out, so the memory really goes back.
    std::vector<PickItem>().swap(items_);
    std::vector<int>().swap(shown_);
    material_ = brand_ = "";
    loaded_ = false;
}

String SpoolPicker::next(const String &current, bool brand) const {
    std::vector<String> values;
    for (const PickItem &item : items_) {
        if (brand && material_.length() && !item.material.equalsIgnoreCase(material_)) continue;
        const String &v = brand ? item.vendor : item.material;
        if (!v.length()) continue;
        bool seen = false;
        for (const String &have : values) seen |= have.equalsIgnoreCase(v);
        if (!seen) values.push_back(v);
    }
    std::sort(values.begin(), values.end(),
              [](const String &a, const String &b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
    if (!current.length()) return values.empty() ? "" : values[0];
    for (size_t i = 0; i < values.size(); i++)
        if (values[i].equalsIgnoreCase(current)) return i + 1 < values.size() ? values[i + 1] : "";
    return "";
}

namespace {

// text without phrase where it stands as whole words (any case).
String without(const String &text, const String &phrase) {
    if (!phrase.length()) return text;
    String lower = text, find = phrase;
    lower.toLowerCase();
    find.toLowerCase();
    int at = 0;
    while ((at = lower.indexOf(find, at)) >= 0) {
        int end = at + find.length();
        bool startsWord = at == 0 || lower[at - 1] == ' ';
        bool endsWord = end == (int)lower.length() || lower[end] == ' ';
        if (startsWord && endsWord) {
            // The phrase and one space next to it.
            int from = at, to = end;
            if (to < (int)lower.length()) to++;
            else if (from > 0) from--;
            String cut = text.substring(0, from) + text.substring(to);
            return without(cut, phrase);
        }
        at = end;
    }
    return text;
}

}  // namespace

String SpoolPicker::shortTitle(const PickItem &item) const {
    String title = item.title;
    if (brand_.length()) title = without(title, brand_);
    if (material_.length()) title = without(title, material_);
    title.trim();
    return title.length() ? title : item.title;
}

void SpoolPicker::nextMaterial() {
    material_ = next(material_, false);
    brand_ = "";
    filter();
}

void SpoolPicker::nextBrand() {
    brand_ = next(brand_, true);
    filter();
}

void SpoolPicker::filter() {
    shown_.clear();
    shown_.reserve(items_.size());
    for (size_t i = 0; i < items_.size(); i++) {
        const PickItem &item = items_[i];
        if (material_.length() && !item.material.equalsIgnoreCase(material_)) continue;
        if (brand_.length() && !item.vendor.equalsIgnoreCase(brand_)) continue;
        shown_.push_back(i);
    }
}

#endif
