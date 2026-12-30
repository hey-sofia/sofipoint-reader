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

TEST(BookExit, AShortPressReturnsFromALinkAndAHoldFromAJump) {
  EXPECT_TRUE(returnsToSavedPage(BackPress::Short, /*fromLink=*/true));
  EXPECT_FALSE(returnsToSavedPage(BackPress::Long, /*fromLink=*/true));
  EXPECT_FALSE(returnsToSavedPage(BackPress::Short, /*fromLink=*/false));
  EXPECT_TRUE(returnsToSavedPage(BackPress::Long, /*fromLink=*/false));
}

TEST(BookExit, TheBackGestureReturnsFromBoth) {
  for (const bool fromLink : {false, true}) {
    EXPECT_TRUE(returnsToSavedPage(BackPress::Gesture, fromLink));
    EXPECT_FALSE(returnsToSavedPage(BackPress::None, fromLink));
  }
}
