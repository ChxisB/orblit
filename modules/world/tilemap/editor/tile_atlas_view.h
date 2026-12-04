/**************************************************************************/
/*  tile_atlas_view.h                                                     */

#pragma once

#include "../tile_set.h"

#include "editor/widgets/editor_zoom_widget.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/center_container.h"
#include "scene/ui/label.h"
#include "scene/ui/margin_container.h"

class ViewPanner;

class TileAtlasView : public Control {
	ORBLIT_CLASS(TileAtlasView, Control);

private:
	Ref<TileSet> tile_set;
	Ref<TileSetAtlasSource> tile_set_atlas_source;
	int source_id = TileSet::INVALID_SOURCE;

	float previous_zoom = 1.0;
	EditorZoomWidget *zoom_widget = nullptr;
	Button *button_center_view = nullptr;
	CenterContainer *center_container = nullptr;
	Vector2 panning;
	void _update_zoom_and_panning(bool in_zoom_on_mouse_pos = false, const Vector2 &in_mouse_pos = Vector2());
	void _zoom_widget_changed();
	void _center_view();
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	Ref<ViewPanner> panner;
	void _pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event);
	void _zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event);

	HashMap<Vector2, HashMap<int, Rect2i>> alternative_tiles_rect_cache;
	void _update_alternative_tiles_rect_cache();

	MarginContainer *margin_container = nullptr;
	int margin_container_paddings[4] = { 0, 0, 0, 0 };
	HBoxContainer *hbox = nullptr;
	Label *missing_source_label = nullptr;

	// Background
	Control *background_left = nullptr;
	void _draw_background_left();
	Control *background_right = nullptr;
	void _draw_background_right();

	// Left side.
	Control *base_tiles_root_control = nullptr;
	void _base_tiles_root_control_gui_input(const Ref<InputEvent> &in_event);

	Control *base_tiles_drawing_root = nullptr;

	Control *base_tiles_draw = nullptr;
	HashMap<Ref<Material>, RID> material_tiles_draw;
	HashMap<Ref<Material>, RID> material_alternatives_draw;
	void _draw_base_tiles();
	RID _get_canvas_item_to_draw(const TileData *in_for_data, const CanvasItem *in_base_item, HashMap<Ref<Material>, RID> &in_material_map);
	void _clear_material_canvas_items();

	Control *base_tiles_texture_grid = nullptr;
	void _draw_base_tiles_texture_grid();

	Control *base_tiles_shape_grid = nullptr;
	void _draw_base_tiles_shape_grid();

	Size2i _compute_base_tiles_control_size();

	// Right side.
	Control *alternative_tiles_root_control = nullptr;
	void _alternative_tiles_root_control_gui_input(const Ref<InputEvent> &in_event);

	Control *alternative_tiles_drawing_root = nullptr;

	Control *alternatives_draw = nullptr;
	void _draw_alternatives();

	Size2i _compute_alternative_tiles_control_size();

	struct ThemeCache {
		Ref<Texture2D> center_view_icon;
		Ref<Texture2D> checkerboard;
	} theme_cache;

protected:
	virtual void _update_theme_item_cache() override;

	void _notification(int in_what);
	static void register_members();

public:
	// Global.
	void set_atlas_source(TileSet *in_tile_set, TileSetAtlasSource *in_tile_set_atlas_source, int in_source_id);

	float get_zoom() const;
	void set_transform(float in_zoom, Vector2i in_panning);

	void set_padding(Side in_side, int in_padding_arg);

	// Left side.
	void set_texture_grid_visible(bool in_visible) { base_tiles_texture_grid->set_visible(in_visible); }
	void set_tile_shape_grid_visible(bool in_visible) { base_tiles_shape_grid->set_visible(in_visible); }

	Vector2i get_atlas_tile_coords_at_pos(const Vector2 in_pos_arg, bool in_clamp = false) const;

	void add_control_over_atlas_tiles(Control *in_control, bool scaled = true) {
		if (scaled) {
			base_tiles_drawing_root->add_child(in_control);
		} else {
			base_tiles_root_control->add_child(in_control);
		}
		in_control->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
		in_control->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	}

	// Right side.
	Vector3i get_alternative_tile_at_pos(const Vector2 in_pos_arg) const;
	Rect2i get_alternative_tile_rect(const Vector2i in_coords, int in_alternative_tile);

	void add_control_over_alternative_tiles(Control *in_control, bool scaled = true) {
		if (scaled) {
			alternative_tiles_drawing_root->add_child(in_control);
		} else {
			alternative_tiles_root_control->add_child(in_control);
		}
		in_control->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
		in_control->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	}

	// Redraw everything.
	void queue_redraw();

	TileAtlasView();
	~TileAtlasView();
};
