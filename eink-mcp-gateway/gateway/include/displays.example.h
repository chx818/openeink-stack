#pragma once

// Copy to displays.h and replace the sample MAC. IDs must match the VPS registry.
constexpr DisplayConfig Displays[] = {
    {"stellar-m3", "00:00:00:00:00:00", PanelKind::M3, true},
    // {"stellar-xl3", "00:00:00:00:00:01", PanelKind::Xl3, false},
    // Standalone M3 firmware uses the seventh field (tagClock). Keep localClock false.
    // {"desk-clock", "00:00:00:00:00:02", PanelKind::M3, false, true, true, true},
};
