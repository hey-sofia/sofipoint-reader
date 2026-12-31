#include <gtest/gtest.h>

#include <vector>

#include "HomeMenu.h"

namespace {
using Item = HomeMenuItem;

std::vector<Item> items(const HomeMenu& menu) { return {menu.items.begin(), menu.items.begin() + menu.count}; }
}  // namespace

TEST(HomeMenu, ReadingComesFirstAndHousekeepingLast) {
  EXPECT_EQ(items(HomeMenu(Item::NONE, false)),
            (std::vector<Item>{Item::LIBRARY, Item::READING_STATS, Item::FILES, Item::SETTINGS_MENU}));
  EXPECT_EQ(items(HomeMenu(Item::PLUGINS, true)), (std::vector<Item>{Item::LIBRARY, Item::READING_STATS, Item::ZENDO,
                                                                     Item::PLUGINS, Item::FILES, Item::SETTINGS_MENU}));
}

TEST(HomeMenu, EveryItemIsFoundWhereItIsShown) {
  for (const Item slot : {Item::NONE, Item::PLUGINS, Item::OPDS_BROWSER}) {
    for (const bool zendo : {false, true}) {
      const HomeMenu menu(slot, zendo);
      for (int i = 0; i < menu.count; ++i) EXPECT_EQ(menu.indexOf(menu.at(i)), i);
    }
  }
}

TEST(HomeMenu, OpdsReturnsToFilesWithoutItsSlot) {
  const HomeMenu menu(Item::PLUGINS, false);
  EXPECT_EQ(menu.at(menu.indexOf(Item::OPDS_BROWSER)), Item::FILES);
}

TEST(HomeMenu, MissingItemsAndIndexesAreSafe) {
  const HomeMenu menu(Item::NONE, false);
  EXPECT_EQ(menu.indexOf(Item::PLUGINS), 0);
  EXPECT_EQ(menu.indexOf(Item::ZENDO), 0);
  EXPECT_EQ(menu.at(-1), Item::NONE);
  EXPECT_EQ(menu.at(menu.count), Item::NONE);
}
