#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

class Epub;

struct EpubSearchResult {
  int spineIndex = 0;
  uint32_t visibleTextOffset = 0;
  uint16_t chapterTitleIndex = 0;
  std::string preContext;
  std::string match;
  std::string postContext;
};

struct EpubSearchOutput {
  std::vector<EpubSearchResult> results;
  std::vector<std::string> chapterTitles;
  bool truncated = false;   // more matches may exist than are listed
  bool readFailed = false;  // part of the book could not be searched
  bool cancelled = false;
};

class EpubSearch {
 public:
  static constexpr size_t DEFAULT_MAX_RESULTS = 100;
  // Polled during the search; return true to stop it.
  using CancelCheck = bool (*)(void* ctx);

  static bool searchHtml(std::string_view html, std::string_view query, int spineIndex,
                         std::vector<EpubSearchResult>& results, size_t maxResults = DEFAULT_MAX_RESULTS);
  static bool search(const Epub& epub, const std::string& query, EpubSearchOutput& output, int startSpineIndex = 0,
                     uint32_t startVisibleTextOffset = 0, size_t maxResults = DEFAULT_MAX_RESULTS,
                     CancelCheck shouldCancel = nullptr, void* cancelCtx = nullptr);
};
