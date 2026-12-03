#include "spool_picker.h"

#ifdef HAS_TFT

#include <ArduinoJson.h>

#include <algorithm>
#include <set>

#include "app.h"
#include "spoolman.h"

namespace {

int32_t parseColor(const String &hex) { return hex.length() == 6 ? (int32_t)strtol(hex.c_str(), nullptr, 16) : -1; }

PickItem itemOf(JsonVariantConst o) {
    PickItem item;
    item.id = o["id"] | 0;
    item.color = parseColor(o["color"] | "");
    item.title = o["title"] | "";
    item.material = o["material"] | "";
    item.vendor = o["vendor"] | "";
    item.location = o["location"] | "";
    item.remaining = o["remaining"] | -1;
    return item;
}

}  // namespace

String SpoolPicker::load(bool filaments) {
    clear();
    filaments_ = filaments;
    String base, apiKey, error;
    if (!app.spoolmanServer(base, apiKey)) return "No Spoolman set up (web page: Printers or Settings)";
    JsonDocument spools;
    if (!listSpools(base, apiKey, spools, error)) return error;
    if (!filaments) {
        for (JsonVariantConst o : spools.as<JsonArrayConst>()) items_.push_back(itemOf(o));
    } else {
        std::set<int> used;
        for (JsonVariantConst o : spools.as<JsonArrayConst>()) used.insert(o["filament"] | 0);
        spools.clear();
        JsonDocument list;
        if (!listFilaments(base, apiKey, list, error)) return error;
        for (JsonVariantConst o : list.as<JsonArrayConst>()) {
            PickItem item = itemOf(o);
            item.unused = !used.count(item.id);
            items_.push_back(item);
        }
        // The ones nothing is tagged for yet first.
        std::stable_sort(items_.begin(), items_.end(),
                         [](const PickItem &a, const PickItem &b) { return a.unused && !b.unused; });
    }
    loaded_ = true;
    filter();
    return "";
}

void SpoolPicker::clear() {
    items_.clear();
    shown_.clear();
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
    for (size_t i = 0; i < items_.size(); i++) {
        const PickItem &item = items_[i];
        if (material_.length() && !item.material.equalsIgnoreCase(material_)) continue;
        if (brand_.length() && !item.vendor.equalsIgnoreCase(brand_)) continue;
        shown_.push_back(i);
    }
}

#endif
