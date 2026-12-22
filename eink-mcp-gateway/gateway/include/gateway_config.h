#pragma once
#include <stddef.h>
#include <stdint.h>

// Copy secrets.example.h to secrets.h and fill the three operator values.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#define EINK_WIFI_SSID ""
#define EINK_WIFI_PASSWORD ""
#define EINK_GATEWAY_TOKEN ""
#endif

#if defined(EINK_HOME_PROFILE) && __has_include("home_site_config.h")
#include "home_site_config.h"
#elif defined(EINK_HOME_PROFILE)
#include "home_site_config.example.h"
#elif __has_include("site_config.h")
#include "site_config.h"
#else
#include "site_config.example.h"
#endif

constexpr char ApiHost[] = EINK_API_HOST;
constexpr char ApiOrigin[] = EINK_API_ORIGIN;
constexpr char GatewayId[] = EINK_GATEWAY_ID;
enum class PanelKind : uint8_t { M3, Xl3 };
struct DisplayConfig {
    const char *id;
    const char *address;
    PanelKind kind;
    bool localClock;
    bool enabled = true;
    bool preferFlash = true;
    bool tagClock = false;
    bool localOnly = false;  // Ignore VPS frame delivery.
    bool remoteManaged = false;  // Register for telemetry and explicit field subscriptions.
    const char *storageId = nullptr;  // Original namespace of persisted per-tag settings.
    const char *storageName() const { return storageId && *storageId ? storageId : id; }
};

#if defined(EINK_ACCEPTANCE_DISPLAYS) && __has_include("acceptance_displays.h")
#include "acceptance_displays.h"
constexpr char PreferencesNamespace[] = "eink-home";
#elif defined(EINK_HOME_PROFILE) && __has_include("home_displays.h")
#include "home_displays.h"
constexpr char PreferencesNamespace[] = "eink-home";
#elif defined(EINK_HOME_PROFILE)
#include "home_displays.example.h"
constexpr char PreferencesNamespace[] = "eink-home";
#elif __has_include("displays.h")
#include "displays.h"
constexpr char PreferencesNamespace[] = "eink-gateway";
#else
#include "displays.example.h"
constexpr char PreferencesNamespace[] = "eink-gateway";
#endif

constexpr size_t DisplayCount = sizeof(Displays) / sizeof(Displays[0]);
static_assert(DisplayCount >= 1 && DisplayCount <= 16, "Configure 1-16 displays per gateway");
constexpr bool validClockConfiguration() {
    unsigned clocks = 0;
    for (const auto &display : Displays) {
        if (display.tagClock && (display.localClock || display.kind != PanelKind::M3)) return false;
        if (display.localClock && (display.kind != PanelKind::M3 || ++clocks > 1)) return false;
    }
    return true;
}
static_assert(validClockConfiguration(), "Enable the minute clock on at most one M3 per gateway");
constexpr char SiteTimezone[] = EINK_SITE_TIMEZONE;
constexpr bool FreezeAtNight = false;
// Recorded BUSY time is separate from the scan/connection and DATA transfer.
constexpr unsigned PartialLeadSeconds = 27;
constexpr unsigned FullLeadSeconds = 45;
constexpr unsigned MaxPartials = 59;
