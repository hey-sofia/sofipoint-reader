#include "EpubReaderMenuActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <HalFrontlight.h>
#include <I18n.h>

#include <algorithm>
#include <iterator>

#include "CrossPointSettings.h"
#include "KOReaderCredentialStore.h"
#include "MappedInputManager.h"
#include "ReaderUtils.h"
#include "SettingLabels.h"
#include "components/UITheme.h"
#include "util/PluginEvents.h"
#include "util/SlideSwitch.h"

namespace fui = freeink::ui;

EpubReaderMenuActivity::EpubReaderMenuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                               const std::string& title, const int currentPage, const int totalPages,
                                               const int bookProgressPercent, const uint8_t currentOrientation,
                                               const bool hasFootnotes, const bool hasBookmarks,
                                               const bool hasClippings, MenuAction& selectedAction)
    : UiListActivity("EpubReaderMenu", renderer, mappedInput),
      selectedAction(selectedAction),
      title(title),
      pendingOrientation(currentOrientation),
      currentPage(currentPage),
      totalPages(totalPages),
      bookProgressPercent(bookProgressPercent) {
  buildMenuItems(menuItems, hasFootnotes, hasBookmarks, hasClippings);
  rows.reserve(MAX_MENU_ITEMS);
}

void EpubReaderMenuActivity::onEnter() {
  RenderLock lock;
  UiListActivity::onEnter();
  showGroup(Group::Main, selectedAction);
}

void EpubReaderMenuActivity::onExit() {
  if (nav.selected >= 0 && nav.selected < static_cast<int>(rows.size())) {
    selectedAction = rows[nav.selected].action;
  }
  UiListActivity::onExit();
}

// The order of the rows in each group. An action that is missing here goes at the end of Tools.
const EpubReaderMenuActivity::Placement EpubReaderMenuActivity::LAYOUT[] = {
    {MenuAction::SELECT_CHAPTER, Group::Main},   {MenuAction::SEARCH_IN_BOOK, Group::Main},
    {MenuAction::FOOTNOTES, Group::Main},        {MenuAction::DICTIONARY, Group::Main},
    {MenuAction::GO_TO_PERCENT, Group::Main},    {MenuAction::TOGGLE_BOOKMARK, Group::Notes},
    {MenuAction::BOOKMARKS, Group::Notes},       {MenuAction::SAVE_CLIPPING, Group::Notes},
    {MenuAction::VIEW_CLIPPINGS, Group::Notes},  {MenuAction::TEXT_SETTINGS, Group::Display},
    {MenuAction::ROTATE_SCREEN, Group::Display}, {MenuAction::NIGHT_MODE, Group::Display},
    {MenuAction::FRONTLIGHT, Group::Display},    {MenuAction::AUTO_PAGE_TURN, Group::Tools},
    {MenuAction::MARK_FINISHED, Group::Tools},   {MenuAction::SYNC, Group::Tools},
    {MenuAction::BLUETOOTH, Group::Tools},       {MenuAction::SCREENSHOT, Group::Tools},
    {MenuAction::DISPLAY_QR, Group::Tools},      {MenuAction::DELETE_CACHE, Group::Tools},
    {MenuAction::GO_HOME, Group::Main},
};

EpubReaderMenuActivity::Group EpubReaderMenuActivity::groupOf(const MenuAction action) {
  for (const auto& placement : LAYOUT) {
    if (placement.action == action) return placement.group;
  }
  return Group::Tools;
}

StrId EpubReaderMenuActivity::groupLabel(const Group group) {
  switch (group) {
    case Group::Notes:
      return StrId::STR_MENU_NOTES;
    case Group::Display:
      return StrId::STR_CAT_DISPLAY;
    default:
      return StrId::STR_TOOL_MORE;
  }
}

void EpubReaderMenuActivity::addRow(const Row& row, const StrId label) {
  if (rows.size() >= MAX_MENU_ITEMS) return;
  fui::ListItem item;
  item.label = I18N.get(label);
  item.actionValue = static_cast<int16_t>(rows.size());
  if (row.opens != Group::Main) item.value = ">";
  menuRowItems[rows.size()] = item;
  rows.push_back(row);
}

void EpubReaderMenuActivity::showGroup(const Group newGroup, const MenuAction selected) {
  static_assert(std::size(LAYOUT) == MAX_MENU_ITEMS, "every action needs a place in the menu");
  group = newGroup;
  rows.clear();
  for (const auto& placement : LAYOUT) {
    const auto item = std::find_if(menuItems.begin(), menuItems.end(),
                                   [&](const MenuItem& candidate) { return candidate.action == placement.action; });
    if (item == menuItems.end()) continue;
    if (placement.group == group) {
      addRow({placement.action, Group::Main}, item->labelId);
    } else if (group == Group::Main && (rows.empty() || rows.back().opens != placement.group)) {
      addRow({placement.action, placement.group}, groupLabel(placement.group));
    }
  }
  if (group == Group::Tools) {
    for (const auto& item : menuItems) {
      const bool placed = std::any_of(std::begin(LAYOUT), std::end(LAYOUT),
                                      [&](const Placement& placement) { return placement.action == item.action; });
      if (!placed) addRow({item.action, Group::Main}, item.labelId);
    }
  }
  int index = 0;
  for (size_t i = 0; i < rows.size(); ++i) {
    const bool opensItsGroup = rows[i].opens != Group::Main && rows[i].opens == groupOf(selected);
    if (rows[i].action == selected || opensItsGroup) index = static_cast<int>(i);
  }
  nav.reset(index);
}

void EpubReaderMenuActivity::buildMenuItems(std::vector<MenuItem>& items, const bool hasFootnotes,
                                            const bool hasBookmarks, const bool hasClippings) {
  items.clear();
  items.reserve(MAX_MENU_ITEMS);
  items.push_back({MenuAction::SELECT_CHAPTER, StrId::STR_SELECT_CHAPTER});
  items.push_back({MenuAction::SEARCH_IN_BOOK, StrId::STR_SEARCH_IN_BOOK});
  if (hasFootnotes) {
    items.push_back({MenuAction::FOOTNOTES, StrId::STR_FOOTNOTES});
  }
  if (hasBookmarks) {
    items.push_back({MenuAction::BOOKMARKS, StrId::STR_BOOKMARKS});
  }
  items.push_back({MenuAction::TOGGLE_BOOKMARK, StrId::STR_TOGGLE_BOOKMARK});
  items.push_back({MenuAction::SAVE_CLIPPING, StrId::STR_SAVE_CLIPPING});
  if (hasClippings) {
    items.push_back({MenuAction::VIEW_CLIPPINGS, StrId::STR_VIEW_CLIPPINGS});
  }
  if (!slideSwitchOwns(CrossPointSettings::SLIDE_SWITCH_NIGHT_MODE)) {
    items.push_back({MenuAction::NIGHT_MODE, StrId::STR_NIGHT_MODE});
  }
  if (Frontlight.present() && !slideSwitchOwnsLight()) {
    items.push_back({MenuAction::FRONTLIGHT, StrId::STR_FRONTLIGHT});
  }
  if (bleturner::status().compiledIn && SETTINGS.ble.peerAddr[0] != '\0') {
    items.push_back({MenuAction::BLUETOOTH, StrId::STR_BT_PAGE_TURNER});
  }
  if (SETTINGS.dictionaryName[0] != '\0') {
    items.push_back({MenuAction::DICTIONARY, StrId::STR_LOOKUP});
  }
  items.push_back({MenuAction::ROTATE_SCREEN, StrId::STR_ORIENTATION});
  items.push_back({MenuAction::AUTO_PAGE_TURN, StrId::STR_AUTO_TURN_PAGES_PER_MIN});
  items.push_back({MenuAction::GO_TO_PERCENT, StrId::STR_GO_TO_PERCENT});
  items.push_back({MenuAction::MARK_FINISHED, StrId::STR_MARK_FINISHED});
  items.push_back({MenuAction::SCREENSHOT, StrId::STR_SCREENSHOT_BUTTON});
  items.push_back({MenuAction::DISPLAY_QR, StrId::STR_DISPLAY_QR});
  items.push_back({MenuAction::GO_HOME, StrId::STR_GO_HOME_BUTTON});
  bool canSync = KOREADER_STORE.hasCredentials();
  for (size_t event = 0; !canSync && event < static_cast<size_t>(pluginevents::Event::COUNT); ++event) {
    canSync = pluginevents::anySubscriber(static_cast<pluginevents::Event>(event));
  }
  if (canSync) {
    items.push_back({MenuAction::SYNC, StrId::STR_SYNC_PROGRESS});
  }
  items.push_back({MenuAction::DELETE_CACHE, StrId::STR_DELETE_CACHE});
  items.push_back({MenuAction::TEXT_SETTINGS, StrId::STR_TEXT_SETTINGS});
}

void EpubReaderMenuActivity::toggleBluetooth() {
  SETTINGS.ble.enabled = SETTINGS.ble.enabled ? 0 : 1;
  if (!SETTINGS.ble.enabled) bleturner::switchOff();
  SETTINGS.saveToFile();
  // Enabling waits for the main-loop lifecycle's reader heap gates, then says in the status bar
  // whether a remote linked.
  if (SETTINGS.ble.enabled) bleturner::requestConnect();
}

void EpubReaderMenuActivity::closeCancelled() {
  ActivityResult result;
  result.isCancelled = true;
  result.data = MenuResult{-1, pendingOrientation, selectedPageTurnOption};
  setResult(std::move(result));
  finish();
}

bool EpubReaderMenuActivity::handleHomeGesture() {
  closeCancelled();
  return true;
}

void EpubReaderMenuActivity::activateIndex(const int index) {
  if (optionPopup.isActive() || index < 0 || index >= static_cast<int>(rows.size())) return;
  // The activated row leaves this screen (popup or finish); a lingering flash
  // would gray an unrelated element on the next render.
  app.clearTapFlash();
  nav.selected = index;

  const auto selectedAction = rows[index].action;
  if (rows[index].opens != Group::Main) {
    {
      RenderLock lock;
      showGroup(rows[index].opens, selectedAction);
    }
    requestUpdate();
    return;
  }

  if (selectedAction == MenuAction::ROTATE_SCREEN) {
    optionPopup.show(StrId::STR_ORIENTATION, ORIENTATION_IDS, static_cast<int>(std::size(ORIENTATION_IDS)),
                     pendingOrientation, [this](int idx) {
                       pendingOrientation = idx;
                       // Rotate the menu immediately. Only the renderer turns;
                       // SETTINGS.orientation stays unchanged so the reader's
                       // result handler still detects the change and reflows.
                       ReaderUtils::applyOrientation(renderer, pendingOrientation);
                       app.setDevice(uiTarget.deviceContext());  // hit rects follow the new frame
                       requestUpdate(true);
                     });
    requestUpdate();
    return;
  }

  if (selectedAction == MenuAction::AUTO_PAGE_TURN) {
    optionPopup.show(I18N.get(StrId::STR_AUTO_TURN_PAGES_PER_MIN), pageTurnLabels.data(),
                     static_cast<int>(pageTurnLabels.size()), selectedPageTurnOption, [this](int idx) {
                       selectedPageTurnOption = idx;
                       requestUpdate();
                     });
    requestUpdate();
    return;
  }

  if (selectedAction == MenuAction::NIGHT_MODE) {
    SETTINGS.screenInverted = SETTINGS.screenInverted == 0 ? 1 : 0;
    SETTINGS.saveToFile();
    requestUpdate();
    return;
  }

  if (selectedAction == MenuAction::BLUETOOTH) {
    toggleBluetooth();
    requestUpdate();
    return;
  }

  if (selectedAction == MenuAction::FRONTLIGHT) {
    const bool lightOn = !Frontlight.isOn();
    Frontlight.setOn(lightOn);
    SETTINGS.frontlightOn = lightOn ? 1 : 0;
    SETTINGS.saveToFile();
    requestUpdate();
    return;
  }

  setResult(MenuResult{static_cast<int>(selectedAction), pendingOrientation, selectedPageTurnOption});
  finish();
}

bool EpubReaderMenuActivity::handleCustomInput() {
  return optionPopup.handleInput(mappedInput, [this] { requestUpdate(); });
}

bool EpubReaderMenuActivity::handleButtons() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (group != Group::Main) {
      {
        RenderLock lock;
        showGroup(Group::Main, rows[nav.selected].action);
      }
      requestUpdate();
      return true;
    }
    closeCancelled();
    return true;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateIndex(nav.selected);
    return true;
  }

  return false;
}

void EpubReaderMenuActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  // The sub-header band touches the header, so remove the gap below it.
  auto margin = safeAreaContentMargin(renderer);
  margin.top = static_cast<int16_t>(margin.top - metrics.verticalSpacing);
  screen.setContentMarginFromScreen(margin);

  // Progress summary where the old sub-header band sat.
  std::string progressLine;
  if (totalPages > 0) {
    progressLine = std::string(tr(STR_CHAPTER_PREFIX)) + std::to_string(currentPage) + "/" +
                   std::to_string(totalPages) + std::string(tr(STR_PAGES_SEPARATOR));
  }
  progressLine += std::string(tr(STR_BOOK_PREFIX)) + std::to_string(bookProgressPercent) + "%";
  const fui::Rect band = screen.takeTop(static_cast<int16_t>(metrics.tabBarHeight));
  const int16_t pad = screen.theme().headerSidePadding;
  screen.target().text(band.inset(fui::Insets{0, pad, 0, pad}), progressLine.c_str(), screen.theme().smallText);
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  // showGroup() set the labels; only rows with live values need refreshing here.
  for (size_t i = 0; i < rows.size(); i++) {
    if (rows[i].opens != Group::Main) continue;
    const auto action = rows[i].action;
    if (action == MenuAction::ROTATE_SCREEN) {
      menuRowItems[i].value = I18N.get(ORIENTATION_IDS[pendingOrientation]);
    } else if (action == MenuAction::AUTO_PAGE_TURN) {
      menuRowItems[i].value = pageTurnLabels[selectedPageTurnOption];
    } else if (action == MenuAction::NIGHT_MODE) {
      GUI.setCheckboxRow(menuRowItems[i], SETTINGS.screenInverted);
    } else if (action == MenuAction::BLUETOOTH) {
      GUI.setCheckboxRow(menuRowItems[i], SETTINGS.ble.enabled);
    } else if (action == MenuAction::FRONTLIGHT) {
      GUI.setCheckboxRow(menuRowItems[i], Frontlight.isOn());
    }
  }

  fui::ListProps props = makeListProps();
  props.items = menuRowItems;
  props.count = static_cast<uint16_t>(rows.size());
  props.action = ACTION_ROW;
  props.valueInset = 8;  // air between the value and the row edge
  // Label at the value's font size: both sides of the row read as one unit.
  // maxLines=2 also marks the style caller-owned (see textStyleUnset).
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}

void EpubReaderMenuActivity::drawChrome() {
  // Header via GUI.drawHeader (already FreeInkUI-themed) for the battery
  // indicator; the rest of the screen renders through the app.
  GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false),
                 group == Group::Main ? title.c_str() : I18N.get(groupLabel(group)));
}

void EpubReaderMenuActivity::render(RenderLock&& lock) {
  if (optionPopup.processRender(renderer, mappedInput)) return;

  UiListActivity::render(std::move(lock));
}
