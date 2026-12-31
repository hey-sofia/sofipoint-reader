#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

enum class HomeMenuItem : uint8_t { NONE, LIBRARY, READING_STATS, ZENDO, PLUGINS, OPDS_BROWSER, FILES, SETTINGS_MENU };

// The Home menu below the books, in order.
struct HomeMenu {
  std::array<HomeMenuItem, 6> items{};
  uint8_t count = 0;

  // slot is PLUGINS, OPDS_BROWSER or NONE.
  constexpr HomeMenu(const HomeMenuItem slot, const bool zendo) {
    add(HomeMenuItem::LIBRARY);
    add(HomeMenuItem::READING_STATS);
    if (zendo) add(HomeMenuItem::ZENDO);
    if (slot != HomeMenuItem::NONE) add(slot);
    add(HomeMenuItem::FILES);
    add(HomeMenuItem::SETTINGS_MENU);
  }

  constexpr HomeMenuItem at(const int index) const {
    return index >= 0 && index < count ? items[index] : HomeMenuItem::NONE;
  }

  // The first entry when the item is not in the menu.
  int indexOf(const HomeMenuItem item) const {
    const auto end = items.begin() + count;
    const auto it = std::find(items.begin(), end, item);
    if (it != end) return static_cast<int>(it - items.begin());
    // Files also opens the OPDS browser, so it returns there without its slot.
    return item == HomeMenuItem::OPDS_BROWSER ? indexOf(HomeMenuItem::FILES) : 0;
  }

 private:
  constexpr void add(const HomeMenuItem item) { items[count++] = item; }
};
