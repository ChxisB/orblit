/**************************************************************************/
/*  tile_map_layer_editor_widgets.h                                       */

#pragma once

#include "../tile_set.h"

#include "scene/ui/button.h"
#include "scene/ui/label.h"

class Shortcut;
class TreeItem;

// Controls and overlay drawing that the tile and terrain editors build the same way.
namespace TileMapLayerEditorWidgets {

template <class T>
T *fill_parent(T *in_control) {
	in_control->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_control->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	return in_control;
}

// A label that fills the panel and shows a message in its middle once it is shown.
Label *make_notice_label(const String &in_text);

// A flat button for a viewport tool. A toggle button also joins the group when it has one.
Button *make_flat_button(const Ref<Shortcut> &in_shortcut, const String &in_accessibility_name, bool in_toggle);

// Terrain set and terrain id stored in a tree item. It is false for the headings of the terrain sets.
bool read_terrain_ids(const TreeItem *in_item, int &out_terrain_set, int &out_terrain_id);

// The color of selection outlines. It sits opposite the grid color on the color wheel.
Color selection_color();

// The transform that places a unit tile shape over the cell, before the viewport transform.
Transform2D tile_transform(const Ref<TileSet> &in_tile_set, const Vector2i &in_coords);

// Draws the faded grid around a preview. The rectangle is in cells.
void draw_preview_grid(Control *in_overlay, const Ref<TileSet> &in_tile_set, const Transform2D &in_xform, const Rect2i &in_grid_rect);

} // namespace TileMapLayerEditorWidgets
