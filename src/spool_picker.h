// The spools (or filaments, for a new spool) a touch screen offers for
// writing to a tag, with a material and a brand filter that taps step
// through. The web page has its own list; this one is for the screen.
#pragma once

#include <Arduino.h>
#include <vector>

struct PickItem {
    int id = 0;             // spool, or filament in the filament list
    int32_t color = -1;     // 0xRRGGBB, or -1
    String title;
    String material;
    String vendor;
    int remaining = -1;     // g; -1: unknown
    bool unused = false;    // filament list: no active spool of it yet
};

class SpoolPicker {
public:
    // Fetch the list from Spoolman. "" or what went wrong.
    String load(bool filaments);
    void clear();
    bool loaded() const { return loaded_; }
    bool filaments() const { return filaments_; }

    // All, then each material (or brand, among the chosen material) in turn.
    void nextMaterial();
    void nextBrand();
    const String &material() const { return material_; }     // "": all
    const String &brand() const { return brand_; }

    // The items that pass the filters.
    int count() const { return shown_.size(); }
    const PickItem &item(int index) const { return items_[shown_[index]]; }
    // An item's title without the chosen material and brand, which every
    // row shown has: what is left (the color, mostly) fits the screen.
    String shortTitle(const PickItem &item) const;

private:
    void filter();
    // The next distinct value of field after current ("" after the last).
    String next(const String &current, bool brand) const;

    std::vector<PickItem> items_;
    std::vector<int> shown_;
    String material_, brand_;
    bool filaments_ = false;
    bool loaded_ = false;
};
