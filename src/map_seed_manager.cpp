#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <D2RLPlugin/api.h>
#include "embedded_arrows.h"
#include "embedded_modal_bg.h"
#include "seed_storage.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

static constexpr D2RL::PluginInfo kPluginInfo {
	.infoSize    = D2RL::PluginInfoSize,
	.abiVersion  = D2RL_PLUGIN_ABI_VERSION,
	.id          = "map-seed-manager",
	.name        = "Map Seed Manager",
	.version     = "3.0.1",
	.author      = "Juni",
	.description = "Global offline map seed bookmarks with custom titles and past 10 recent seeds.",
	.flags       = D2RL::PluginFlags::Client,
	.reserved    = { 0, 0, 0, 0 },
};

static constexpr const char* kBarLocalId    = "SeedBar";
static constexpr const char* kBarFullName   = "map-seed-manager/SeedBar";
static constexpr const char* kModalLocalId  = "SeedModal";
static constexpr const char* kModalFullName = "map-seed-manager/SeedModal";
static constexpr const char* kEventTarget   = "MapSeedMgr";

static constexpr int    kRowsPerPage   = 5;
static constexpr size_t kMaxTitleChars = 32;

// Native left-sidebar Map Seed section aligned pixel-for-pixel with OPTIONS / EXIT DIABLO II
static constexpr char kSeedBarLayoutJson[] = R"json({
  "type": "Panel",
  "name": "map-seed-manager/SeedBar",
  "fields": {
    "priority": 8200,
    "anchor": { "x": 0.0, "y": 0.0 },
    "rect": { "x": 167, "y": 1388, "width": 468, "height": 180 }
  },
  "children": [
    {
      "type": "RectangleWidget",
      "name": "TopDivider",
      "fields": {
        "rect": { "x": 12, "y": 0, "width": 444, "height": 2 },
        "color": [0.46, 0.37, 0.21, 0.72]
      }
    },
    {
      "type": "TextBoxWidget",
      "name": "SeedReadout",
      "fields": {
        "rect": { "x": 0, "y": 10, "width": 468, "height": 36 },
        "text": "MAP SEED",
        "fontType": "16pt",
        "style": {
          "alignment": { "h": "center", "v": "center" },
          "fontColor": "$FontColorGoldYellow",
          "pointSize": "$SmallFontSize",
          "dropShadow": "$DefaultDropShadow"
        }
      }
    },
    {
      "type": "ButtonWidget",
      "name": "ManageBtn",
      "fields": {
        "rect": { "x": 0, "y": 54, "scale": 1.285 },
        "filename": "FrontEnd\\HD\\Final\\FrontEnd_ButtonSmall",
        "pressedFrame": 1,
        "disabledFrame": 2,
        "hoveredFrame": 3,
        "textString": "Map Seeds",
        "text/style": "$StyleFEButtonText",
        "pointSize": 25,
        "textColor": "$LightButtonTextColor",
        "sound": "cursor_select"
      }
    }
  ]
})json";

// Spacious tall native-style D2R Modal (1200x610 + 10px RGBA drop shadow, scaled 1.515x -> 1818 x 924)
// Inner dark stone area: x = 45 .. 1773, y = 47 .. 877.
static constexpr char kSeedModalLayoutJson[] = R"json({
  "type": "Panel",
  "name": "map-seed-manager/SeedModal",
  "fields": {
    "anchor": { "x": 0.5, "y": 0.5 },
    "priority": 8600
  },
  "children": [
    {
      "type": "ClickCatcherWidget",
      "name": "ModalClickCatcher",
      "fields": {
        "rect": { "x": -1600, "y": -900, "width": 3200, "height": 1800 }
      }
    },
    {
      "type": "ImageWidget",
      "name": "Frame",
      "fields": {
        "rect": { "x": -924, "y": -477, "scale": 1.515 },
        "filename": "d2rloader/map-seed-manager/modal-tall-bg"
      }
    },
    {
      "type": "Widget",
      "name": "Content",
      "fields": {
        "rect": { "x": -909, "y": -462, "width": 1818, "height": 924 }
      },
      "children": [
        {
          "type": "ButtonWidget",
          "name": "ModalCharPrevBtn",
          "fields": {
            "rect": { "x": 110, "y": 72, "scale": 0.68 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1,
            "disabledFrame": 2,
            "hoveredFrame": 3,
            "textString": "< PREV CHAR",
            "pointSize": 36,
            "textColor": "$FontColorWhite"
          }
        },
        {
          "type": "TextBoxWidget",
          "name": "ModalTitle",
          "fields": {
            "rect": { "x": 480, "y": 77, "width": 858, "height": 58 },
            "text": "MAP SEED MANAGER",
            "fontType": "16pt",
            "style": {
              "alignment": { "h": "center", "v": "center" },
              "fontColor": "$FontColorGoldYellow",
              "pointSize": "$XLargeFontSize",
              "dropShadow": "$DefaultDropShadow"
            }
          }
        },
        {
          "type": "ButtonWidget",
          "name": "ModalCharNextBtn",
          "fields": {
            "rect": { "x": 1352, "y": 72, "scale": 0.68 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1,
            "disabledFrame": 2,
            "hoveredFrame": 3,
            "textString": "NEXT CHAR >",
            "pointSize": 36,
            "textColor": "$FontColorWhite"
          }
        },
        {
          "type": "TextBoxWidget",
          "name": "CurrentInfo",
          "fields": {
            "rect": { "x": 110, "y": 152, "width": 1598, "height": 42 },
            "text": "Current Seed: --",
            "fontType": "16pt",
            "style": {
              "alignment": { "h": "center", "v": "center" },
              "fontColor": "$FontColorGoldYellow",
              "pointSize": "$SmallFontSize",
              "dropShadow": "$DefaultDropShadow"
            }
          }
        },
        {
          "type": "RectangleWidget",
          "name": "InputBg",
          "fields": {
            "rect": { "x": 110, "y": 210, "width": 1218, "height": 68 },
            "color": [0.05, 0.05, 0.05, 0.94]
          }
        },
        {
          "type": "RectangleWidget",
          "name": "InputBorderTop",
          "fields": {
            "rect": { "x": 110, "y": 210, "width": 1218, "height": 3 },
            "color": [0.56, 0.45, 0.25, 0.92]
          }
        },
        {
          "type": "RectangleWidget",
          "name": "InputBorderBottom",
          "fields": {
            "rect": { "x": 110, "y": 275, "width": 1218, "height": 3 },
            "color": [0.56, 0.45, 0.25, 0.92]
          }
        },
        {
          "type": "RectangleWidget",
          "name": "InputBorderLeft",
          "fields": {
            "rect": { "x": 110, "y": 210, "width": 3, "height": 68 },
            "color": [0.56, 0.45, 0.25, 0.92]
          }
        },
        {
          "type": "RectangleWidget",
          "name": "InputBorderRight",
          "fields": {
            "rect": { "x": 1325, "y": 210, "width": 3, "height": 68 },
            "color": [0.56, 0.45, 0.25, 0.92]
          }
        },
        {
          "type": "TextBoxWidget",
          "name": "TitleDisplay",
          "fields": {
            "rect": { "x": 128, "y": 217, "width": 1182, "height": 54 },
            "text": "Type a title (e.g. LK 2-Campfire)...",
            "fontType": "16pt",
            "style": {
              "alignment": { "h": "left", "v": "center" },
              "fontColor": "$FontColorWhite",
              "pointSize": "$MediumFontSize",
              "dropShadow": "$DefaultDropShadow"
            }
          }
        },
        {
          "type": "ButtonWidget",
          "name": "SaveFavBtn",
          "fields": {
            "rect": { "x": 1352, "y": 212, "scale": 0.68 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1,
            "disabledFrame": 2,
            "hoveredFrame": 3,
            "textString": "SAVE SEED",
            "pointSize": 38,
            "textColor": "$FontColorGoldYellow"
          }
        },
        {
          "type": "TextBoxWidget",
          "name": "Row0Label",
          "fields": {
            "rect": { "x": 114, "y": 312, "width": 774, "height": 54 },
            "text": "",
            "fontType": "16pt",
            "style": { "alignment": { "h": "left", "v": "center" }, "fontColor": "$FontColorWhite", "pointSize": "$SmallFontSize", "dropShadow": "$DefaultDropShadow" }
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row0Use",
          "fields": {
            "rect": { "x": 904, "y": 314, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "USE", "pointSize": 42, "textColor": "$FontColorGoldYellow"
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row0Edit",
          "fields": {
            "rect": { "x": 1173, "y": 314, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "EDIT", "pointSize": 42, "textColor": "$FontColorWhite"
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row0Del",
          "fields": {
            "rect": { "x": 1442, "y": 314, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "DEL", "pointSize": 42, "textColor": "$FontColorWhite"
          }
        },
        {
          "type": "TextBoxWidget",
          "name": "Row1Label",
          "fields": {
            "rect": { "x": 114, "y": 394, "width": 774, "height": 54 },
            "text": "",
            "fontType": "16pt",
            "style": { "alignment": { "h": "left", "v": "center" }, "fontColor": "$FontColorWhite", "pointSize": "$SmallFontSize", "dropShadow": "$DefaultDropShadow" }
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row1Use",
          "fields": {
            "rect": { "x": 904, "y": 396, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "USE", "pointSize": 42, "textColor": "$FontColorGoldYellow"
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row1Edit",
          "fields": {
            "rect": { "x": 1173, "y": 396, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "EDIT", "pointSize": 42, "textColor": "$FontColorWhite"
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row1Del",
          "fields": {
            "rect": { "x": 1442, "y": 396, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "DEL", "pointSize": 42, "textColor": "$FontColorWhite"
          }
        },
        {
          "type": "TextBoxWidget",
          "name": "Row2Label",
          "fields": {
            "rect": { "x": 114, "y": 476, "width": 774, "height": 54 },
            "text": "",
            "fontType": "16pt",
            "style": { "alignment": { "h": "left", "v": "center" }, "fontColor": "$FontColorWhite", "pointSize": "$SmallFontSize", "dropShadow": "$DefaultDropShadow" }
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row2Use",
          "fields": {
            "rect": { "x": 904, "y": 478, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "USE", "pointSize": 42, "textColor": "$FontColorGoldYellow"
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row2Edit",
          "fields": {
            "rect": { "x": 1173, "y": 478, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "EDIT", "pointSize": 42, "textColor": "$FontColorWhite"
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row2Del",
          "fields": {
            "rect": { "x": 1442, "y": 478, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "DEL", "pointSize": 42, "textColor": "$FontColorWhite"
          }
        },
        {
          "type": "TextBoxWidget",
          "name": "Row3Label",
          "fields": {
            "rect": { "x": 114, "y": 558, "width": 774, "height": 54 },
            "text": "",
            "fontType": "16pt",
            "style": { "alignment": { "h": "left", "v": "center" }, "fontColor": "$FontColorWhite", "pointSize": "$SmallFontSize", "dropShadow": "$DefaultDropShadow" }
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row3Use",
          "fields": {
            "rect": { "x": 904, "y": 560, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "USE", "pointSize": 42, "textColor": "$FontColorGoldYellow"
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row3Edit",
          "fields": {
            "rect": { "x": 1173, "y": 560, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "EDIT", "pointSize": 42, "textColor": "$FontColorWhite"
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row3Del",
          "fields": {
            "rect": { "x": 1442, "y": 560, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "DEL", "pointSize": 42, "textColor": "$FontColorWhite"
          }
        },
        {
          "type": "TextBoxWidget",
          "name": "Row4Label",
          "fields": {
            "rect": { "x": 114, "y": 640, "width": 774, "height": 54 },
            "text": "",
            "fontType": "16pt",
            "style": { "alignment": { "h": "left", "v": "center" }, "fontColor": "$FontColorWhite", "pointSize": "$SmallFontSize", "dropShadow": "$DefaultDropShadow" }
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row4Use",
          "fields": {
            "rect": { "x": 904, "y": 642, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "USE", "pointSize": 42, "textColor": "$FontColorGoldYellow"
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row4Edit",
          "fields": {
            "rect": { "x": 1173, "y": 642, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "EDIT", "pointSize": 42, "textColor": "$FontColorWhite"
          }
        },
        {
          "type": "ButtonWidget",
          "name": "Row4Del",
          "fields": {
            "rect": { "x": 1442, "y": 642, "scale": 0.50 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1, "disabledFrame": 2, "hoveredFrame": 3,
            "textString": "DEL", "pointSize": 42, "textColor": "$FontColorWhite"
          }
        },
        {
          "type": "ButtonWidget",
          "name": "TabToggleBtn",
          "fields": {
            "rect": { "x": 110, "y": 784, "scale": 0.68 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1,
            "disabledFrame": 2,
            "hoveredFrame": 3,
            "textString": "FAVS / RECENT",
            "pointSize": 36,
            "textColor": "$FontColorGoldYellow"
          }
        },
        {
          "type": "ButtonWidget",
          "name": "PagePrevBtn",
          "fields": {
            "rect": { "x": 735, "y": 790, "width": 56, "height": 56 },
            "filename": "d2rloader/map-seed-manager/arrow-prev",
            "normalFrame": 0,
            "hoveredFrame": 1,
            "pressedFrame": 2,
            "disabledFrame": 3
          }
        },
        {
          "type": "TextBoxWidget",
          "name": "PageLabel",
          "fields": {
            "rect": { "x": 791, "y": 796, "width": 236, "height": 44 },
            "text": "Fav 1 / 1",
            "fontType": "16pt",
            "style": {
              "alignment": { "h": "center", "v": "center" },
              "fontColor": "$FontColorGoldYellow",
              "pointSize": "$SmallFontSize",
              "dropShadow": "$DefaultDropShadow"
            }
          }
        },
        {
          "type": "ButtonWidget",
          "name": "PageNextBtn",
          "fields": {
            "rect": { "x": 1027, "y": 790, "width": 56, "height": 56 },
            "filename": "d2rloader/map-seed-manager/arrow-next",
            "normalFrame": 0,
            "hoveredFrame": 1,
            "pressedFrame": 2,
            "disabledFrame": 3
          }
        },
        {
          "type": "ButtonWidget",
          "name": "CloseBtn",
          "fields": {
            "rect": { "x": 1352, "y": 784, "scale": 0.68 },
            "filename": "Panel\\Modals\\ModalButton",
            "pressedFrame": 1,
            "disabledFrame": 2,
            "hoveredFrame": 3,
            "textString": "CLOSE",
            "pointSize": 38,
            "onClickMessage": "PanelManager:ClosePanel:map-seed-manager/SeedModal",
            "textColor": "$FontColorWhite"
          }
        }
      ]
    }
  ]
})json";

const D2RL::ResourceService*    g_resources = nullptr;
const D2RL::PanelService*       g_panels    = nullptr;
const D2RL::WidgetService*      g_widgets   = nullptr;
const D2RL::LifecycleService*   g_lifecycle = nullptr;
const D2RL::SharedEventService* g_shared    = nullptr;
const D2RL::ThreadService*      g_threads   = nullptr;
const D2RL::OverlayService*     g_overlay   = nullptr;
const D2RL::InputService*       g_input     = nullptr;

D2RL::Panels::RegistrationHandle g_barHandle   = D2RL::Panels::InvalidHandle;
D2RL::Panels::RegistrationHandle g_modalHandle = D2RL::Panels::InvalidHandle;

D2RL::Widgets::WidgetHandle g_charSelectPanel = D2RL::Widgets::InvalidHandle;
D2RL::Widgets::WidgetHandle g_barWidget       = D2RL::Widgets::InvalidHandle;
D2RL::Widgets::WidgetHandle g_modalWidget     = D2RL::Widgets::InvalidHandle;

static constexpr char kDefaultConfigToml[] =
	"# Map Seed Manager settings\n"
	"# Restart D2R after editing this file.\n"
	"\n"
	"[map-seed-manager]\n"
	"# Automatically close the Map Seed Manager modal after clicking USE.\n"
	"auto_close_on_use = false\n"
	"\n"
	"# When clicking USE on a seed from a different difficulty (e.g. Hell -> NM),\n"
	"# also switch the character save's active difficulty so D2R keeps the seed.\n"
	"sync_difficulty = true\n"
	"\n"
	"# Number of recent seeds to keep in history (1 to 50).\n"
	"max_recent = 10\n";

bool   g_cfgAutoCloseOnUse = false;
bool   g_cfgSyncDifficulty = true;
size_t g_cfgMaxRecent      = SeedMgr::kMaxRecentSeeds;

std::atomic<bool> g_inGame { false };
std::atomic<bool> g_stopping { false };
std::atomic<bool> g_uiSyncPending { false };
std::atomic<bool> g_modalOpenAtomic { false };
std::atomic<bool> g_titleDirty { false };
std::atomic<bool> g_resetHandles { false };
uint64_t          g_lastSyncFrame = 0;

bool g_modalOpened   = false;
bool g_barNeedsSync  = false;
bool g_modalNeedsSync = false;

ULONGLONG   g_lastUiMsgTick = 0;
std::string g_lastUiMsgCmd;

static void LoadPluginConfig(const D2RL::PluginContext* ctx) noexcept {
	(void)ctx->EnsureConfig(kDefaultConfigToml);
	char buf[4096] {};
	if (!ctx->ReadConfig(buf, sizeof(buf))) {
		return;
	}
	char* next = nullptr;
	for (char* line = strtok_s(buf, "\r\n", &next); line != nullptr; line = strtok_s(nullptr, "\r\n", &next)) {
		while (*line == ' ' || *line == '\t') ++line;
		if (*line == '\0' || *line == '#' || *line == '[') continue;
		char* eq = std::strchr(line, '=');
		if (eq == nullptr) continue;
		*eq = '\0';
		char* keyEnd = eq;
		while (keyEnd > line && (keyEnd[-1] == ' ' || keyEnd[-1] == '\t')) *--keyEnd = '\0';
		const char* val = eq + 1;
		while (*val == ' ' || *val == '\t') ++val;
		if (std::strcmp(line, "auto_close_on_use") == 0) {
			g_cfgAutoCloseOnUse = (std::strncmp(val, "true", 4) == 0);
		} else if (std::strcmp(line, "sync_difficulty") == 0) {
			g_cfgSyncDifficulty = (std::strncmp(val, "true", 4) == 0);
		} else if (std::strcmp(line, "max_recent") == 0) {
			long n = std::strtol(val, nullptr, 10);
			if (n < 1) n = 1;
			if (n > 50) n = 50;
			g_cfgMaxRecent = static_cast<size_t>(n);
		}
	}
	D2RL::LogInfoF(ctx, "Map Seed Manager config: auto_close_on_use=%s, sync_difficulty=%s, max_recent=%zu.",
		g_cfgAutoCloseOnUse ? "true" : "false",
		g_cfgSyncDifficulty ? "true" : "false",
		g_cfgMaxRecent);
}

static void ClearCachedWidgetHandles() noexcept {
	g_charSelectPanel = D2RL::Widgets::InvalidHandle;
	g_barWidget       = D2RL::Widgets::InvalidHandle;
	g_modalWidget     = D2RL::Widgets::InvalidHandle;
}

std::mutex  g_titleMutex;
std::string g_titleDraft;
uint32_t    g_editingSeed = 0; // 0 = active character's seed; non-zero = renaming/favoriting a specific seed

SeedMgr::SeedLibrary                g_lib;
std::vector<SeedMgr::CharacterInfo> g_chars;
int                                 g_charIndex  = 0;
bool                                g_showRecent = false;
int                                 g_page       = 0;

static SeedMgr::CharacterInfo* CurrentChar() noexcept {
	if (g_chars.empty()) return nullptr;
	if (g_charIndex < 0 || g_charIndex >= static_cast<int>(g_chars.size())) {
		g_charIndex = 0;
	}
	return &g_chars[static_cast<size_t>(g_charIndex)];
}

static void RefreshCharacters(bool preserveSelection) {
	std::string prevName;
	if (preserveSelection && CurrentChar() != nullptr) {
		prevName = CurrentChar()->name;
	}
	g_chars = SeedMgr::ScanOfflineCharacters();
	g_charIndex = 0;
	if (!prevName.empty()) {
		for (size_t i = 0; i < g_chars.size(); ++i) {
			if (g_chars[i].name == prevName) {
				g_charIndex = static_cast<int>(i);
				break;
			}
		}
	}
}

static void BindClick(const D2RL::PluginContext* ctx, D2RL::Widgets::WidgetHandle parent, const char* name, const char* cmd) noexcept {
	D2RL::Widgets::WidgetHandle h = D2RL::Widgets::InvalidHandle;
	if (g_widgets->findWidget(ctx, parent, name, &h) == D2RL::Widgets::Result::Success && h != D2RL::Widgets::InvalidHandle) {
		g_widgets->setWidgetEventMessage(ctx, h, D2RL::Widgets::EventKind::Click, kEventTarget, cmd);
	}
}

static void BindBarEvents(const D2RL::PluginContext* ctx) noexcept {
	if (g_barWidget == D2RL::Widgets::InvalidHandle) return;
	BindClick(ctx, g_barWidget, "ManageBtn", "OpenModal");
}

static void BindModalEvents(const D2RL::PluginContext* ctx) noexcept {
	if (g_modalWidget == D2RL::Widgets::InvalidHandle) return;
	BindClick(ctx, g_modalWidget, "ModalCharPrevBtn", "CharPrev");
	BindClick(ctx, g_modalWidget, "ModalCharNextBtn", "CharNext");
	BindClick(ctx, g_modalWidget, "SaveFavBtn", "SaveFav");
	BindClick(ctx, g_modalWidget, "TabToggleBtn", "TabToggle");
	BindClick(ctx, g_modalWidget, "PagePrevBtn", "PagePrev");
	BindClick(ctx, g_modalWidget, "PageNextBtn", "PageNext");
	for (int r = 0; r < kRowsPerPage; ++r) {
		char wUse[16], cUse[16], wEdit[16], cEdit[16], wDel[16], cDel[16];
		std::snprintf(wUse, sizeof(wUse), "Row%dUse", r);
		std::snprintf(cUse, sizeof(cUse), "Use%d", r);
		std::snprintf(wEdit, sizeof(wEdit), "Row%dEdit", r);
		std::snprintf(cEdit, sizeof(cEdit), "Edit%d", r);
		std::snprintf(wDel, sizeof(wDel), "Row%dDel", r);
		std::snprintf(cDel, sizeof(cDel), "Del%d", r);
		BindClick(ctx, g_modalWidget, wUse, cUse);
		BindClick(ctx, g_modalWidget, wEdit, cEdit);
		BindClick(ctx, g_modalWidget, wDel, cDel);
	}
}

static void SetLabel(const D2RL::PluginContext* ctx, D2RL::Widgets::WidgetHandle parent, const char* name, const std::string& text) noexcept {
	D2RL::Widgets::WidgetHandle h = D2RL::Widgets::InvalidHandle;
	if (g_widgets->findWidget(ctx, parent, name, &h) == D2RL::Widgets::Result::Success && h != D2RL::Widgets::InvalidHandle) {
		g_widgets->setText(ctx, h, text.c_str());
	}
}

static void SetVisible(const D2RL::PluginContext* ctx, D2RL::Widgets::WidgetHandle parent, const char* name, bool visible) noexcept {
	D2RL::Widgets::WidgetHandle h = D2RL::Widgets::InvalidHandle;
	if (g_widgets->findWidget(ctx, parent, name, &h) == D2RL::Widgets::Result::Success && h != D2RL::Widgets::InvalidHandle) {
		g_widgets->setWidgetVisible(ctx, h, visible);
	}
}

static std::string TruncateText(const std::string& s, size_t maxLen) {
	if (s.size() <= maxLen) return s;
	return s.substr(0, maxLen - 3) + "...";
}

static void UpdateTitleDisplay(const D2RL::PluginContext* ctx) noexcept {
	if (!g_modalOpened || g_modalWidget == D2RL::Widgets::InvalidHandle) return;
	std::string draft;
	{
		std::lock_guard<std::mutex> lock(g_titleMutex);
		draft = g_titleDraft;
	}
	std::string editingDiff;
	if (g_editingSeed != 0) {
		if (const auto* fav = g_lib.FindFavorite(g_editingSeed); fav != nullptr && !fav->difficulty.empty()) {
			editingDiff = fav->difficulty;
		}
	}
	if (draft.empty()) {
		if (g_editingSeed != 0) {
			std::string hint = "Rename " + SeedMgr::FormatSeedHex(g_editingSeed);
			if (!editingDiff.empty()) hint += " [" + editingDiff + "]";
			hint += " -> click SAVE SEED";
			SetLabel(ctx, g_modalWidget, "TitleDisplay", hint);
		} else if (const auto* ch = CurrentChar(); ch != nullptr) {
			const auto* fav = g_lib.FindFavorite(ch->seed);
			if (fav != nullptr) {
				SetLabel(ctx, g_modalWidget, "TitleDisplay",
					"Saved (" + TruncateText(fav->title, 18) + ") - Type title to rename...");
			} else {
				SetLabel(ctx, g_modalWidget, "TitleDisplay",
					"Not Saved - Type title to save " + SeedMgr::FormatSeedHex(ch->seed) + " [" + ch->difficulty + "]...");
			}
		} else {
			SetLabel(ctx, g_modalWidget, "TitleDisplay", "Type a title to save current seed...");
		}
	} else {
		SetLabel(ctx, g_modalWidget, "TitleDisplay", draft + "|");
	}
}

static void UpdateSeedBarUi(const D2RL::PluginContext* ctx) noexcept {
	bool freshlyBound = false;
	if (g_barWidget == D2RL::Widgets::InvalidHandle) {
		g_widgets->findPanel(ctx, kBarFullName, &g_barWidget);
		freshlyBound = (g_barWidget != D2RL::Widgets::InvalidHandle);
	}
	if (g_barWidget == D2RL::Widgets::InvalidHandle) {
		g_barNeedsSync = true;
		return;
	}
	if (freshlyBound) {
		BindBarEvents(ctx);
	}
	g_barNeedsSync = false;

	const auto* ch = CurrentChar();
	if (ch == nullptr) {
		SetLabel(ctx, g_barWidget, "SeedReadout", "No offline saves");
		return;
	}

	const auto* fav = g_lib.FindFavorite(ch->seed);
	const std::string& diff = (fav != nullptr && !fav->difficulty.empty()) ? fav->difficulty : ch->difficulty;
	std::string readout = ch->name + " [" + diff + "]: ";
	readout += (fav != nullptr) ? TruncateText(fav->title, 18) : SeedMgr::FormatSeedHex(ch->seed);
	SetLabel(ctx, g_barWidget, "SeedReadout", readout);
}

static void UpdateSeedModalUi(const D2RL::PluginContext* ctx) noexcept {
	if (!g_modalOpened) return;
	bool freshlyBound = false;
	if (g_modalWidget == D2RL::Widgets::InvalidHandle) {
		g_widgets->findPanel(ctx, kModalFullName, &g_modalWidget);
		freshlyBound = (g_modalWidget != D2RL::Widgets::InvalidHandle);
	}
	if (g_modalWidget == D2RL::Widgets::InvalidHandle) {
		g_modalNeedsSync = true;
		return;
	}
	if (freshlyBound) {
		BindModalEvents(ctx);
	}
	g_modalNeedsSync = false;

	const auto* ch = CurrentChar();
	if (g_editingSeed != 0) {
		const auto* fav = g_lib.FindFavorite(g_editingSeed);
		std::string info = "Editing: " + (fav ? TruncateText(fav->title, 22) : SeedMgr::FormatSeedHex(g_editingSeed));
		if (fav && !fav->difficulty.empty()) info += " [" + fav->difficulty + "]";
		info += "  -  Click SAVE SEED";
		SetLabel(ctx, g_modalWidget, "CurrentInfo", info);
	} else if (ch != nullptr) {
		const auto* fav = g_lib.FindFavorite(ch->seed);
		std::string info = "Current Seed: " + ch->name + " [" + ch->difficulty + "]  |  ";
		if (fav != nullptr) {
			info += TruncateText(fav->title, 20) + " (" + SeedMgr::FormatSeedHex(ch->seed) + ")";
		} else {
			info += SeedMgr::FormatSeedHex(ch->seed);
		}
		SetLabel(ctx, g_modalWidget, "CurrentInfo", info);
	} else {
		SetLabel(ctx, g_modalWidget, "CurrentInfo", "No offline characters found");
	}

	UpdateTitleDisplay(ctx);

	const int totalItems = g_showRecent ? static_cast<int>(g_lib.recent.size()) : static_cast<int>(g_lib.favorites.size());
	const int totalPages = (totalItems <= 0) ? 1 : ((totalItems + kRowsPerPage - 1) / kRowsPerPage);
	if (g_page >= totalPages) g_page = totalPages - 1;
	if (g_page < 0) g_page = 0;

	char pageBuf[64] {};
	std::snprintf(pageBuf, sizeof(pageBuf), "%s %d / %d", g_showRecent ? "Recent" : "Page", g_page + 1, totalPages);
	SetLabel(ctx, g_modalWidget, "PageLabel", pageBuf);

	// Enable/disable stash-style page arrows (gold with blue gem when active, grey when at boundary)
	D2RL::Widgets::WidgetHandle prevH = D2RL::Widgets::InvalidHandle;
	if (g_widgets->findWidget(ctx, g_modalWidget, "PagePrevBtn", &prevH) == D2RL::Widgets::Result::Success && prevH != D2RL::Widgets::InvalidHandle) {
		g_widgets->setWidgetEnabled(ctx, prevH, g_page > 0);
	}
	D2RL::Widgets::WidgetHandle nextH = D2RL::Widgets::InvalidHandle;
	if (g_widgets->findWidget(ctx, g_modalWidget, "PageNextBtn", &nextH) == D2RL::Widgets::Result::Success && nextH != D2RL::Widgets::InvalidHandle) {
		g_widgets->setWidgetEnabled(ctx, nextH, (g_page + 1) < totalPages);
	}

	for (int r = 0; r < kRowsPerPage; ++r) {
		char lblName[16] {}, useName[16] {}, editName[16] {}, delName[16] {};
		std::snprintf(lblName, sizeof(lblName), "Row%dLabel", r);
		std::snprintf(useName, sizeof(useName), "Row%dUse", r);
		std::snprintf(editName, sizeof(editName), "Row%dEdit", r);
		std::snprintf(delName, sizeof(delName), "Row%dDel", r);

		const int idx = g_page * kRowsPerPage + r;
		if (idx >= totalItems) {
			if (r == 0 && totalItems == 0) {
				SetLabel(ctx, g_modalWidget, lblName, g_showRecent ? "No recent seeds yet." : "No favorites yet. Type a title above and click SAVE SEED.");
				SetVisible(ctx, g_modalWidget, lblName, true);
			} else {
				SetVisible(ctx, g_modalWidget, lblName, false);
			}
			SetVisible(ctx, g_modalWidget, useName, false);
			SetVisible(ctx, g_modalWidget, editName, false);
			SetVisible(ctx, g_modalWidget, delName, false);
			continue;
		}

		std::string rowText;
		if (!g_showRecent) {
			const auto& f = g_lib.favorites[static_cast<size_t>(idx)];
			const bool isActive = (ch != nullptr && ch->seed == f.seed);
			rowText = (isActive ? "> " : "  ") + TruncateText(f.title, 22);
			if (!f.difficulty.empty()) rowText += " [" + f.difficulty + "]";
			rowText += "  (" + SeedMgr::FormatSeedHex(f.seed) + ")";
		} else {
			const auto& rec = g_lib.recent[static_cast<size_t>(idx)];
			const auto* fav = g_lib.FindFavorite(rec.seed);
			const bool isActive = (ch != nullptr && ch->seed == rec.seed);
			rowText = (isActive ? "> " : "  ") + SeedMgr::FormatSeedHex(rec.seed);
			if (!rec.difficulty.empty()) rowText += " [" + rec.difficulty + "]";
			if (!rec.lastChar.empty()) rowText += " (" + rec.lastChar + ")";
			if (fav != nullptr) rowText += " - " + TruncateText(fav->title, 14);
		}

		SetLabel(ctx, g_modalWidget, lblName, rowText);
		SetVisible(ctx, g_modalWidget, lblName, true);
		SetVisible(ctx, g_modalWidget, useName, true);
		SetVisible(ctx, g_modalWidget, editName, true);
		SetVisible(ctx, g_modalWidget, delName, !g_showRecent);
	}
}

static void PerformSaveFavorite(const D2RL::PluginContext* ctx) noexcept {
	uint32_t targetSeed = g_editingSeed;
	std::string targetDiff;
	if (targetSeed == 0) {
		if (const auto* ch = CurrentChar(); ch != nullptr) {
			targetSeed = ch->seed;
			targetDiff = ch->difficulty;
		}
	} else {
		if (const auto* fav = g_lib.FindFavorite(targetSeed); fav != nullptr && !fav->difficulty.empty()) {
			targetDiff = fav->difficulty;
		} else {
			for (const auto& rec : g_lib.recent) {
				if (rec.seed == targetSeed && !rec.difficulty.empty()) {
					targetDiff = rec.difficulty;
					break;
				}
			}
			if (targetDiff.empty() && CurrentChar() != nullptr) {
				targetDiff = CurrentChar()->difficulty;
			}
		}
	}
	if (targetSeed == 0) return;

	std::string title;
	{
		std::lock_guard<std::mutex> lock(g_titleMutex);
		title = g_titleDraft;
		g_titleDraft.clear();
	}

	g_lib.UpsertFavorite(targetSeed, title, targetDiff);
	g_editingSeed = 0;
	g_showRecent = false;
	g_page = 0;
	UpdateSeedBarUi(ctx);
	UpdateSeedModalUi(ctx);
}

static void ApplySeedToCurrentCharacter(const D2RL::PluginContext* ctx, uint32_t targetSeed, const char* label, const std::string& targetDifficulty = {}) noexcept {
	auto* ch = CurrentChar();
	if (ch == nullptr || targetSeed == 0) return;

	const bool seedChanged = (ch->seed != targetSeed);
	const std::string prevDiff = ch->difficulty;
	std::string actualDiff = ch->difficulty;
	bool diffChanged = false;
	const std::string effectiveTargetDiff = g_cfgSyncDifficulty ? targetDifficulty : std::string {};
	if (SeedMgr::WriteD2sSeed(ch->d2sPath, targetSeed, effectiveTargetDiff, &actualDiff, &diffChanged)) {
		ch->seed = targetSeed;
		ch->difficulty = actualDiff;
		if (seedChanged || diffChanged) {
			SeedMgr::ClearCharacterMapCache(ch->name);
		}
		g_lib.RecordRecent(targetSeed, ch->name, ch->difficulty);
		g_editingSeed = 0;
		if (diffChanged) {
			D2RL::LogInfoF(ctx, "Map Seed Manager: applied %s (%s) to %s [%s -> %s].",
				SeedMgr::FormatSeedHex(targetSeed).c_str(),
				label != nullptr ? label : "seed",
				ch->name.c_str(),
				prevDiff.c_str(),
				actualDiff.c_str());
		} else {
			D2RL::LogInfoF(ctx, "Map Seed Manager: applied %s (%s) to %s [%s].",
				SeedMgr::FormatSeedHex(targetSeed).c_str(),
				label != nullptr ? label : "seed",
				ch->name.c_str(),
				actualDiff.c_str());
		}
		UpdateSeedBarUi(ctx);
		if (g_cfgAutoCloseOnUse && g_modalOpened) {
			g_panels->closePanel(ctx, g_modalHandle);
			g_modalOpened = false;
			g_modalNeedsSync = false;
			g_modalOpenAtomic.store(false, std::memory_order_release);
		} else {
			UpdateSeedModalUi(ctx);
		}
	} else {
		D2RL::LogErrorF(ctx, "Map Seed Manager: failed to write seed to %s.d2s.", ch->name.c_str());
	}
}

static char TranslateVirtualKeyToChar(uint32_t vk) noexcept {
	const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
	const bool caps  = (GetKeyState(VK_CAPITAL) & 0x0001) != 0;

	if (vk >= 'A' && vk <= 'Z') {
		const bool upper = shift ^ caps;
		return static_cast<char>(upper ? vk : (vk - 'A' + 'a'));
	}
	if (vk >= '0' && vk <= '9') {
		if (!shift) return static_cast<char>(vk);
		static constexpr char kShiftDigits[] = ")!@#$%^&*(";
		return kShiftDigits[vk - '0'];
	}
	if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
		return static_cast<char>('0' + (vk - VK_NUMPAD0));
	}
	switch (vk) {
		case VK_SPACE:      return ' ';
		case VK_OEM_MINUS:  return shift ? '_' : '-';
		case VK_OEM_PLUS:   return shift ? '+' : '=';
		case VK_OEM_PERIOD: return '.';
		case VK_OEM_COMMA:  return ',';
		case VK_OEM_2:      return '/';
		case VK_OEM_7:      return '\'';
		case VK_OEM_1:      return shift ? ':' : ';';
		case VK_SUBTRACT:   return '-';
		case VK_ADD:        return '+';
		default:            return 0;
	}
}

static auto __cdecl OnKeyEvent(const D2RL::PluginContext*, const D2RL::Input::KeyEvent* event, void*) noexcept -> D2RL::Input::KeyEventResult {
	if (event == nullptr || !g_modalOpenAtomic.load(std::memory_order_acquire)) {
		return D2RL::Input::KeyEventResult::Continue;
	}

	const uint32_t vk = event->virtualKey;
	if (vk == VK_ESCAPE) {
		return D2RL::Input::KeyEventResult::Continue;
	}
	if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
	    vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
	    vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU || vk == VK_CAPITAL) {
		return D2RL::Input::KeyEventResult::Continue;
	}

	if (event->kind == D2RL::Input::KeyEventKind::Down) {
		if (vk == VK_RETURN) {
			return D2RL::Input::KeyEventResult::Block;
		}
		if (vk == VK_BACK) {
			std::lock_guard<std::mutex> lock(g_titleMutex);
			if (!g_titleDraft.empty()) {
				g_titleDraft.pop_back();
				g_titleDirty.store(true, std::memory_order_release);
			}
			return D2RL::Input::KeyEventResult::Block;
		}
		const char ch = TranslateVirtualKeyToChar(vk);
		if (ch != 0) {
			std::lock_guard<std::mutex> lock(g_titleMutex);
			if (g_titleDraft.size() < kMaxTitleChars) {
				g_titleDraft.push_back(ch);
				g_titleDirty.store(true, std::memory_order_release);
			}
			return D2RL::Input::KeyEventResult::Block;
		}
	}

	return D2RL::Input::KeyEventResult::Block;
}

static void SyncMainMenuOnUiThread(const D2RL::PluginContext* ctx, void*) noexcept {
	g_uiSyncPending.store(false, std::memory_order_release);
	if (ctx == nullptr || g_stopping.load(std::memory_order_acquire)) return;

	if (g_resetHandles.exchange(false, std::memory_order_acq_rel)) {
		ClearCachedWidgetHandles();
	}

	if (g_modalOpened) {
		D2RL::Panels::PanelInfo info {};
		info.structSize = D2RL::Panels::PanelInfoSize;
		if (g_panels->getPanelInfo(ctx, g_modalHandle, &info) == D2RL::Panels::Result::Success &&
		    info.presentationState != D2RL::Panels::PresentationState::Open) {
			g_modalOpened = false;
			g_modalNeedsSync = false;
			g_modalOpenAtomic.store(false, std::memory_order_release);
			g_modalWidget = D2RL::Widgets::InvalidHandle;
			g_editingSeed = 0;
		}
	}

	if (g_modalOpened && g_modalNeedsSync) {
		UpdateSeedModalUi(ctx);
	}
	if (g_modalOpened && g_titleDirty.exchange(false, std::memory_order_acq_rel)) {
		UpdateTitleDisplay(ctx);
	}

	bool showBar = false;
	if (!g_inGame.load(std::memory_order_acquire)) {
		if (g_charSelectPanel == D2RL::Widgets::InvalidHandle) {
			g_widgets->findPanel(ctx, "CharacterSelectPanel", &g_charSelectPanel);
		}
		if (g_charSelectPanel != D2RL::Widgets::InvalidHandle &&
		    D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceGetWidgetStateFieldEnd)) {
			D2RL::Widgets::State st {};
			if (g_widgets->getWidgetState(ctx, g_charSelectPanel, &st) == D2RL::Widgets::Result::Success) {
				showBar = st.visible;
			} else {
				g_charSelectPanel = D2RL::Widgets::InvalidHandle;
			}
		}
	}

	D2RL::Panels::PanelInfo barInfo {};
	barInfo.structSize = D2RL::Panels::PanelInfoSize;
	const bool haveBarInfo =
		g_panels->getPanelInfo(ctx, g_barHandle, &barInfo) == D2RL::Panels::Result::Success;
	const bool barIsOpen =
		haveBarInfo && barInfo.presentationState == D2RL::Panels::PresentationState::Open;

	if (showBar && !barIsOpen) {
		RefreshCharacters(true);
		if (haveBarInfo && barInfo.presentationState == D2RL::Panels::PresentationState::Unknown) {
			g_panels->closePanel(ctx, g_barHandle);
		}
		g_barWidget = D2RL::Widgets::InvalidHandle;
		if (g_panels->openPanel(ctx, g_barHandle) == D2RL::Panels::Result::Success) {
			g_barNeedsSync = true;
			UpdateSeedBarUi(ctx);
		}
	} else if (showBar && barIsOpen && g_barNeedsSync) {
		UpdateSeedBarUi(ctx);
	} else if (!showBar && (barIsOpen || !haveBarInfo || barInfo.presentationState != D2RL::Panels::PresentationState::Closed)) {
		g_panels->closePanel(ctx, g_barHandle);
		g_barWidget = D2RL::Widgets::InvalidHandle;
		g_barNeedsSync = false;
		if (g_modalOpened) {
			g_panels->closePanel(ctx, g_modalHandle);
			g_modalOpened = false;
			g_modalNeedsSync = false;
			g_modalOpenAtomic.store(false, std::memory_order_release);
			g_modalWidget = D2RL::Widgets::InvalidHandle;
			g_editingSeed = 0;
		}
	}
}

static void __cdecl OnOverlayFrame(const D2RL::PluginContext* ctx, const D2RL::Overlay::Frame* frame, void*) noexcept {
	if (ctx == nullptr || frame == nullptr || g_stopping.load(std::memory_order_acquire)) return;
	const uint64_t f = frame->frameNumber;
	const bool urgent = g_titleDirty.load(std::memory_order_acquire) || g_resetHandles.load(std::memory_order_acquire);
	if ((urgent || f >= g_lastSyncFrame + 5) && g_threads != nullptr) {
		bool expected = false;
		if (g_uiSyncPending.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
			g_lastSyncFrame = f;
			if (g_threads->runOnUiThread(ctx, SyncMainMenuOnUiThread, nullptr) != D2RL::Threads::Result::Success) {
				g_uiSyncPending.store(false, std::memory_order_release);
			}
		}
	}
}

static void __cdecl OnGameplayEvent(const D2RL::PluginContext* ctx, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	if (ctx == nullptr || !D2RL::Lifecycle::HasGameplayEventField(event, D2RL::Lifecycle::GameplayEventRequiredSize)) return;

	switch (event->kind) {
		case D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady:
			g_inGame.store(true, std::memory_order_release);
			g_resetHandles.store(true, std::memory_order_release);
			RefreshCharacters(false);
			if (const auto* ch = CurrentChar(); ch != nullptr) {
				g_lib.RecordRecent(ch->seed, ch->name, ch->difficulty);
			}
			if (g_threads != nullptr) {
				g_threads->runOnUiThread(ctx, SyncMainMenuOnUiThread, nullptr);
			}
			break;

		case D2RL::Lifecycle::GameplayEventKind::GameLeft:
			g_inGame.store(false, std::memory_order_release);
			g_resetHandles.store(true, std::memory_order_release);
			RefreshCharacters(false);
			if (const auto* ch = CurrentChar(); ch != nullptr) {
				g_lib.RecordRecent(ch->seed, ch->name, ch->difficulty);
			}
			if (g_threads != nullptr) {
				g_threads->runOnUiThread(ctx, SyncMainMenuOnUiThread, nullptr);
			}
			break;

		default:
			break;
	}
}

static auto __cdecl OnUiMessage(const D2RL::PluginContext* ctx, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept -> D2RL::SharedEvents::UiMessageAction {
	if (ctx == nullptr || event == nullptr || event->target == nullptr || event->command == nullptr) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}
	if (std::strcmp(event->target, kEventTarget) != 0) {
		return D2RL::SharedEvents::UiMessageAction::Continue;
	}

	const char* cmd = event->command;
	// Debounce D2R's ~1ms duplicate UI messages so buttons never double-step.
	const ULONGLONG nowTick = GetTickCount64();
	if (g_lastUiMsgCmd == cmd && (nowTick - g_lastUiMsgTick) < 30) {
		return D2RL::SharedEvents::UiMessageAction::Consume;
	}
	g_lastUiMsgTick = nowTick;
	g_lastUiMsgCmd  = cmd;
	if (std::strcmp(cmd, "CharPrev") == 0) {
		if (!g_chars.empty()) {
			g_charIndex = (g_charIndex - 1 + static_cast<int>(g_chars.size())) % static_cast<int>(g_chars.size());
			g_editingSeed = 0;
			UpdateSeedBarUi(ctx);
			UpdateSeedModalUi(ctx);
		}
	} else if (std::strcmp(cmd, "CharNext") == 0) {
		if (!g_chars.empty()) {
			g_charIndex = (g_charIndex + 1) % static_cast<int>(g_chars.size());
			g_editingSeed = 0;
			UpdateSeedBarUi(ctx);
			UpdateSeedModalUi(ctx);
		}
	} else if (std::strcmp(cmd, "Reroll") == 0) {
		const uint32_t fresh = SeedMgr::GenerateRandomSeed();
		ApplySeedToCurrentCharacter(ctx, fresh, "reroll");
	} else if (std::strcmp(cmd, "OpenModal") == 0) {
		RefreshCharacters(true);
		g_editingSeed = 0;
		{
			std::lock_guard<std::mutex> lock(g_titleMutex);
			g_titleDraft.clear();
		}
		g_modalWidget = D2RL::Widgets::InvalidHandle;
		if (g_panels->openPanel(ctx, g_modalHandle) == D2RL::Panels::Result::Success) {
			g_modalOpened = true;
			g_modalNeedsSync = true;
			g_modalOpenAtomic.store(true, std::memory_order_release);
			UpdateSeedModalUi(ctx);
		}
	} else if (std::strcmp(cmd, "SaveFav") == 0) {
		PerformSaveFavorite(ctx);
	} else if (std::strcmp(cmd, "TabToggle") == 0) {
		g_showRecent = !g_showRecent;
		g_page = 0;
		g_editingSeed = 0;
		UpdateSeedModalUi(ctx);
	} else if (std::strcmp(cmd, "PagePrev") == 0) {
		if (g_page > 0) --g_page;
		UpdateSeedModalUi(ctx);
	} else if (std::strcmp(cmd, "PageNext") == 0) {
		++g_page;
		UpdateSeedModalUi(ctx);
	} else if (std::strncmp(cmd, "Use", 3) == 0 && cmd[3] >= '0' && cmd[3] < ('0' + kRowsPerPage)) {
		const int idx = g_page * kRowsPerPage + (cmd[3] - '0');
		if (!g_showRecent && idx < static_cast<int>(g_lib.favorites.size())) {
			const auto& f = g_lib.favorites[static_cast<size_t>(idx)];
			ApplySeedToCurrentCharacter(ctx, f.seed, f.title.c_str(), f.difficulty);
		} else if (g_showRecent && idx < static_cast<int>(g_lib.recent.size())) {
			const auto& r = g_lib.recent[static_cast<size_t>(idx)];
			const auto* fav = g_lib.FindFavorite(r.seed);
			const std::string& diff = (fav != nullptr && !fav->difficulty.empty()) ? fav->difficulty : r.difficulty;
			ApplySeedToCurrentCharacter(ctx, r.seed, "recent", diff);
		}
	} else if (std::strncmp(cmd, "Edit", 4) == 0 && cmd[4] >= '0' && cmd[4] < ('0' + kRowsPerPage)) {
		const int idx = g_page * kRowsPerPage + (cmd[4] - '0');
		if (!g_showRecent && idx < static_cast<int>(g_lib.favorites.size())) {
			const auto& f = g_lib.favorites[static_cast<size_t>(idx)];
			g_editingSeed = f.seed;
			{
				std::lock_guard<std::mutex> lock(g_titleMutex);
				g_titleDraft = f.title;
			}
			UpdateSeedModalUi(ctx);
		} else if (g_showRecent && idx < static_cast<int>(g_lib.recent.size())) {
			const uint32_t s = g_lib.recent[static_cast<size_t>(idx)].seed;
			const auto* fav = g_lib.FindFavorite(s);
			g_editingSeed = s;
			{
				std::lock_guard<std::mutex> lock(g_titleMutex);
				g_titleDraft = fav ? fav->title : "";
			}
			UpdateSeedModalUi(ctx);
		}
	} else if (std::strncmp(cmd, "Del", 3) == 0 && cmd[3] >= '0' && cmd[3] < ('0' + kRowsPerPage)) {
		const int idx = g_page * kRowsPerPage + (cmd[3] - '0');
		if (!g_showRecent && idx < static_cast<int>(g_lib.favorites.size())) {
			const uint32_t removed = g_lib.favorites[static_cast<size_t>(idx)].seed;
			if (g_editingSeed == removed) g_editingSeed = 0;
			g_lib.RemoveFavorite(removed);
			UpdateSeedBarUi(ctx);
			UpdateSeedModalUi(ctx);
		}
	}

	return D2RL::SharedEvents::UiMessageAction::Consume;
}

static bool RegisterStaticResource(const D2RL::PluginContext* ctx, const char* path, const void* bytes, uint64_t byteCount) noexcept {
	const D2RL::Resources::ResourceRegistration reg {
		.structSize = D2RL::Resources::ResourceRegistrationSize,
		.flags      = 0,
		.path       = path,
		.bytes      = bytes,
		.byteCount  = byteCount,
	};
	D2RL::Resources::RegistrationHandle h = D2RL::Resources::InvalidHandle;
	return g_resources->registerResource(ctx, &reg, &h) == D2RL::Resources::Result::Success;
}

} // namespace

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* {
	return &kPluginInfo;
}

D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept -> bool {
	if (context == nullptr) return false;

	if (context->QueryService(&g_resources) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasResourceServiceField(g_resources, D2RL::ResourceServiceRequiredSize) ||
	    context->QueryService(&g_panels) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasPanelServiceField(g_panels, D2RL::PanelServiceRequiredSize) ||
	    context->QueryService(&g_widgets) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceRequiredSize) ||
	    context->QueryService(&g_lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(g_lifecycle, D2RL::LifecycleServiceRequiredSize) ||
	    context->QueryService(&g_shared) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSharedEventServiceField(g_shared, D2RL::SharedEventServiceRequiredSize) ||
	    context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) ||
	    context->QueryService(&g_overlay) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasOverlayServiceField(g_overlay, D2RL::OverlayServiceRequiredSize) ||
	    context->QueryService(&g_input) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInputServiceField(g_input, D2RL::InputServiceRegisterKeyListenerFieldEnd)) {
		D2RL::LogError(context, "Map Seed Manager: required D2RLoader services unavailable.");
		return false;
	}

	LoadPluginConfig(context);
	g_lib.maxRecent = g_cfgMaxRecent;
	g_lib.Load();
	RefreshCharacters(false);
	for (const auto& c : g_chars) {
		if (g_lib.recent.size() < g_lib.maxRecent) {
			bool exists = false;
			for (const auto& r : g_lib.recent) {
				if (r.seed == c.seed) { exists = true; break; }
			}
			if (!exists) {
				g_lib.recent.push_back({ c.seed, c.name, c.difficulty });
			}
		}
	}
	g_lib.Save();

	if (!RegisterStaticResource(context, "data/hd/global/ui/d2rloader/map-seed-manager/modal-tall-bg.sprite", ModalBgSprites::kModalBgHi, sizeof(ModalBgSprites::kModalBgHi)) ||
	    !RegisterStaticResource(context, "data/hd/global/ui/d2rloader/map-seed-manager/modal-tall-bg.lowend.sprite", ModalBgSprites::kModalBgLo, sizeof(ModalBgSprites::kModalBgLo)) ||
	    !RegisterStaticResource(context, "data/hd/global/ui/d2rloader/map-seed-manager/arrow-prev.sprite", kArrowPrevSprite, sizeof(kArrowPrevSprite)) ||
	    !RegisterStaticResource(context, "data/hd/global/ui/d2rloader/map-seed-manager/arrow-prev.lowend.sprite", kArrowPrevLowendSprite, sizeof(kArrowPrevLowendSprite)) ||
	    !RegisterStaticResource(context, "data/hd/global/ui/d2rloader/map-seed-manager/arrow-next.sprite", kArrowNextSprite, sizeof(kArrowNextSprite)) ||
	    !RegisterStaticResource(context, "data/hd/global/ui/d2rloader/map-seed-manager/arrow-next.lowend.sprite", kArrowNextLowendSprite, sizeof(kArrowNextLowendSprite)) ||
	    !RegisterStaticResource(context, "data/global/ui/layouts/map-seed-manager/SeedBarhd.json", kSeedBarLayoutJson, sizeof(kSeedBarLayoutJson) - 1) ||
	    !RegisterStaticResource(context, "data/global/ui/layouts/map-seed-manager/SeedModalhd.json", kSeedModalLayoutJson, sizeof(kSeedModalLayoutJson) - 1)) {
		D2RL::LogError(context, "Map Seed Manager: failed to register UI layouts.");
		return false;
	}

	const D2RL::Panels::PanelRegistration barReg {
		.structSize = D2RL::Panels::PanelRegistrationSize,
		.flags      = D2RL::Panels::PanelFlags::None,
		.localId    = kBarLocalId,
	};
	const D2RL::Panels::PanelRegistration modalReg {
		.structSize = D2RL::Panels::PanelRegistrationSize,
		.flags      = D2RL::Panels::PanelFlags::CloseOnEscape | D2RL::Panels::PanelFlags::TextEntry,
		.localId    = kModalLocalId,
	};
	if (g_panels->registerPanel(context, &barReg, &g_barHandle) != D2RL::Panels::Result::Success ||
	    g_panels->registerPanel(context, &modalReg, &g_modalHandle) != D2RL::Panels::Result::Success) {
		D2RL::LogError(context, "Map Seed Manager: failed to register panels.");
		return false;
	}

	const D2RL::SharedEvents::UiMessageListener uiListener {
		.structSize = D2RL::SharedEvents::UiMessageListenerSize,
		.flags      = 0,
		.priority   = 100,
		.reserved   = 0,
		.callback   = OnUiMessage,
		.userData   = nullptr,
	};
	D2RL::SharedEvents::ListenerHandle uiH = D2RL::SharedEvents::InvalidHandle;
	if (g_shared->registerUiMessageListener(context, &uiListener, &uiH) != D2RL::SharedEvents::Result::Success) {
		D2RL::LogError(context, "Map Seed Manager: failed to register UI message listener.");
		return false;
	}

	const D2RL::Input::KeyListenerRegistration keyReg {
		.structSize = D2RL::Input::KeyListenerRegistrationSize,
		.flags      = 0,
		.callback   = OnKeyEvent,
		.userData   = nullptr,
	};
	D2RL::Input::KeyListenerHandle keyH = D2RL::Input::InvalidKeyListenerHandle;
	if (g_input->registerKeyListener(context, &keyReg, &keyH) != D2RL::Input::Result::Success) {
		D2RL::LogError(context, "Map Seed Manager: failed to register key listener.");
		return false;
	}

	for (auto kind : { D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady, D2RL::Lifecycle::GameplayEventKind::GameLeft }) {
		const D2RL::Lifecycle::GameplayEventListener listener {
			.structSize = D2RL::Lifecycle::GameplayEventListenerSize,
			.flags      = 0,
			.kind       = kind,
			.reserved   = 0,
			.callback   = OnGameplayEvent,
			.userData   = nullptr,
		};
		D2RL::Lifecycle::ListenerHandle h = D2RL::Lifecycle::InvalidHandle;
		if (g_lifecycle->registerGameplayEventListener(context, &listener, &h) != D2RL::Lifecycle::Result::Success) {
			D2RL::LogError(context, "Map Seed Manager: failed to register gameplay lifecycle listener.");
			return false;
		}
	}

	const D2RL::Overlay::CallbackRegistration overlayReg {
		.structSize = D2RL::Overlay::CallbackRegistrationSize,
		.flags      = 0,
		.phase      = D2RL::Overlay::Phase::AfterGameUi,
		.priority   = 0,
		.callback   = OnOverlayFrame,
		.userData   = nullptr,
	};
	D2RL::Overlay::CallbackHandle overlayH = D2RL::Overlay::InvalidCallbackHandle;
	if (g_overlay->registerFrameCallback(context, &overlayReg, &overlayH) != D2RL::Overlay::Result::Success) {
		D2RL::LogError(context, "Map Seed Manager: failed to register overlay frame callback.");
		return false;
	}

	g_stopping.store(false, std::memory_order_release);
	D2RL::LogInfoF(context, "Map Seed Manager %s loaded (%zu offline characters, %zu favorites, %zu recent).",
		kPluginInfo.version, g_chars.size(), g_lib.favorites.size(), g_lib.recent.size());
	return true;
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {
	g_stopping.store(true, std::memory_order_release);
	g_inGame.store(false, std::memory_order_release);
	g_modalOpenAtomic.store(false, std::memory_order_release);
}
