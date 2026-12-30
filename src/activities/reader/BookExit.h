#pragma once

#include <cstdint>

// Where the open book was opened from. Stored as a number in state.json: append only.
enum class BookOrigin : uint8_t { Home, Library, FileBrowser };

// Gesture is the touch swipe back, which never leaves a book.
enum class BackPress : uint8_t { None, Short, Long, Gesture };

// Whether Back returns to a page saved before following a link or jumping, instead of leaving the
// book. After a jump only a hold does, so that a short press leaves with the new place kept.
constexpr bool returnsToSavedPage(const BackPress press, const bool fromLink) {
  return press == BackPress::Gesture || press == (fromLink ? BackPress::Short : BackPress::Long);
}

enum class BookExit : uint8_t { Origin, FileBrowser, Home };

// Where Back goes from a book. One press length returns to where the book was opened, the other
// opens its folder; shortToFileBrowser swaps them. A book opened from its folder would get the
// folder twice, so there a short press returns to the folder and a long one goes Home.
constexpr BookExit bookExitFor(const bool longPress, const bool shortToFileBrowser, const BookOrigin origin) {
  if (origin == BookOrigin::FileBrowser) return longPress ? BookExit::Home : BookExit::FileBrowser;
  return longPress != shortToFileBrowser ? BookExit::FileBrowser : BookExit::Origin;
}
