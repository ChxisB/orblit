/**************************************************************************/
/*  editor_metrics.h                                                      */

#pragma once

// The corner radii of the editor theme, before the editor scale. A box inside a
// rounded box takes the outer radius less the padding between them, so the two
// curves share a center.
namespace EditorMetrics {

// Past half the height a radius only rounds the ends, so a capsule needs no pair.
constexpr int PILL_RADIUS = 999;

// The header's menus and buttons are rounded boxes, so the bar stays quiet above the docks.
constexpr int HEADER_RADIUS = 10;

constexpr int ISLAND_RADIUS = 20;
constexpr int ISLAND_PAD = 8;
constexpr int CARD_RADIUS = ISLAND_RADIUS - ISLAND_PAD;
constexpr int CARD_PAD = 4;
constexpr int ROW_RADIUS = CARD_RADIUS - CARD_PAD;

constexpr int POPUP_RADIUS = 16;
constexpr int POPUP_PAD = 8;
constexpr int ITEM_RADIUS = POPUP_RADIUS - POPUP_PAD;

constexpr int DIALOG_RADIUS = 20;

} // namespace EditorMetrics
