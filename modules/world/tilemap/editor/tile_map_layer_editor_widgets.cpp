/**************************************************************************/
/*  tile_map_layer_editor_widgets.cpp                                     */

#include "tile_map_layer_editor_widgets.h"

#include "tile_map_layer_editor_rules.h"

#include "core/input/shortcut.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/tree.h"

namespace TileMapLayerEditorWidgets {

namespace {
// Cells of the preview grid that fade out at its border.
constexpr int GRID_FADING_CELLS = 5;
} // namespace

Label *make_notice_label(const String &in_text) {
	Label *label = fill_parent(heap_new(Label));
	label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	label->set_text(in_text);
	label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	label->hide();
	return label;
}

Button *make_flat_button(const Ref<Shortcut> &in_shortcut, const String &in_accessibility_name, bool in_toggle) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_toggle_mode(in_toggle);
	button->set_shortcut(in_shortcut);
	button->set_accessibility_name(in_accessibility_name);
	return button;
}

bool read_terrain_ids(const TreeItem *in_item, int &out_terrain_set, int &out_terrain_id) {
	Dictionary metadata = in_item->get_metadata(0);
	if (!metadata.has("terrain_set") || !metadata.has("terrain_id")) {
		return false;
	}
	out_terrain_set = metadata["terrain_set"];
	out_terrain_id = metadata["terrain_id"];
	return true;
}

Color selection_color() {
	const Color grid_color = GET_EDITOR_SETTING("editors/tiles_editor/grid_color");
	return Color::from_hsv(Math::fposmod(grid_color.get_h() + 0.5, 1.0), grid_color.get_s(), grid_color.get_v(), 1.0);
}

Transform2D tile_transform(const Ref<TileSet> &in_tile_set, const Vector2i &in_coords) {
	return Transform2D(0, Vector2i(in_tile_set->get_tile_size()), 0, in_tile_set->map_to_local(in_coords));
}

void draw_preview_grid(Control *in_overlay, const Ref<TileSet> &in_tile_set, const Transform2D &in_xform, const Rect2i &in_grid_rect) {
	if (in_grid_rect.size.x <= 0 || in_grid_rect.size.y <= 0) {
		return;
	}
	const Color grid_color = GET_EDITOR_SETTING("editors/tiles_editor/grid_color");
	const Rect2i faded_rect = in_grid_rect.grow(GRID_FADING_CELLS);
	TileMapLayerEditorRules::for_each_cell(faded_rect, [&](const Vector2i &coords) {
		Color color = grid_color;
		color.a = color.a * TileMapLayerEditorRules::grid_opacity(coords - faded_rect.position, faded_rect.size, GRID_FADING_CELLS);
		in_tile_set->draw_tile_shape(in_overlay, in_xform * tile_transform(in_tile_set, coords), color, false);
	});
}

} // namespace TileMapLayerEditorWidgets
