#include <gtest/gtest.h>

#include "BookExit.h"

TEST(BookExit, ShortBackReturnsToTheOriginAndLongBackOpensTheFolder) {
  for (const auto origin : {BookOrigin::Home, BookOrigin::Library}) {
    EXPECT_EQ(bookExitFor(false, false, origin), BookExit::Origin);
    EXPECT_EQ(bookExitFor(true, false, origin), BookExit::FileBrowser);
  }
}

TEST(BookExit, TheSettingSwapsShortAndLong) {
  for (const auto origin : {BookOrigin::Home, BookOrigin::Library}) {
    EXPECT_EQ(bookExitFor(false, true, origin), BookExit::FileBrowser);
    EXPECT_EQ(bookExitFor(true, true, origin), BookExit::Origin);
  }
}

TEST(BookExit, ABookOpenedFromItsFolderKeepsAWayHome) {
  for (const bool swapped : {false, true}) {
    EXPECT_EQ(bookExitFor(false, swapped, BookOrigin::FileBrowser), BookExit::FileBrowser);
    EXPECT_EQ(bookExitFor(true, swapped, BookOrigin::FileBrowser), BookExit::Home);
  }
}
