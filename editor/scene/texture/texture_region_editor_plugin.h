/**************************************************************************/
/*  texture_region_editor_plugin.h                                        */

#pragma once

#include "core/containers/hash_map.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/scene/texture/texture_region_geometry.h"
#include "editor/scene/texture/texture_region_target.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/panel.h"

class HBoxContainer;
class PanelContainer;
class ScrollBar;
class SpinBox;
class VBoxContainer;
class ViewPanner;

// Lets the user drag a region, its grid and its nine patch margins over a texture.
class TextureRegionEditor : public AcceptDialog {
	ORBLIT_CLASS(TextureRegionEditor, AcceptDialog);

	friend class TextureRegionEditorOverlay;

	enum SnapMode {
		SNAP_NONE,
		SNAP_PIXEL,
		SNAP_GRID,
		SNAP_AUTOSLICE
	};

	// The grid toolbar holds a pair of boxes for each of these.
	enum SnapRow {
		ROW_OFFSET,
		ROW_STEP,
		ROW_SEPARATION,
		ROW_MAX
	};

	TextureRegionTarget target;

	PanelContainer *preview = nullptr;
	Control *overlay = nullptr;
	HBoxContainer *grid_toolbar = nullptr;
	SpinBox *snap_boxes[ROW_MAX][2] = {};
	Button *zoom_buttons[3] = {};
	// Indexed by Vector2 axis.
	ScrollBar *scroll_bars[2] = {};
	Ref<ViewPanner> panner;

	SnapMode snap_mode = SNAP_NONE;
	TextureRegionGeometry::SnapGrid grid;

	Vector2 view_offset;
	float zoom = 1.0;
	float min_zoom = 1.0;
	float max_zoom = 1.0;
	bool updating_scroll = false;
	bool center_requested = false;

	Rect2 region;
	Rect2 region_before;
	float margin_before = 0.0f;
	int dragged_margin = -1;
	int dragged_handle = -1;
	Vector2 drag_origin;
	bool dragging = false;
	bool creating = false;
	bool moving = false;

	HashMap<RID, List<Rect2>> island_cache;
	List<Rect2> islands;
	bool islands_dirty = true;

	void _build_toolbar(VBoxContainer *p_parent);
	void _build_snap_mode_menu(HBoxContainer *p_toolbar);
	void _add_snap_row(int p_row, const String &p_title, const char *p_name_x, const char *p_name_y);
	void _build_view(VBoxContainer *p_parent);
	void _add_zoom_buttons();
	void _add_scroll_bar(ScrollBar *p_bar, Control::LayoutPreset p_edge);

	Vector2 &_get_snap_field(int p_row);
	void _set_snap_value(float p_value, int p_row, int p_axis);
	void _show_snap_values();
	void _set_snap_clamping(bool p_enabled);
	void _fit_snap_boxes(const Size2 &p_size);
	void _set_snap_mode(int p_mode);
	void _load_snap_settings();
	void _save_snap_settings() const;
	[[nodiscard]] Point2 _snap(const Point2 &p_point) const;

	[[nodiscard]] Transform2D _get_view_transform() const;
	void _draw_preview();
	void _draw_overlay();
	void _draw_grid(const Transform2D &p_view);
	void _draw_islands(const Transform2D &p_view);
	// Returns the area the scroll bars must cover.
	Rect2 _draw_region_frame(const Transform2D &p_view, const Size2 &p_texture_size);
	void _draw_margins(const Transform2D &p_view);
	void _draw_dashed_line(const Point2 &p_from, const Point2 &p_to);
	void _update_scrollbars(Rect2 p_area);
	void _queue_redraws();

	[[nodiscard]] int _find_handle(const Point2 &p_position) const;
	[[nodiscard]] int _find_margin(const Point2 &p_position) const;
	[[nodiscard]] bool _asks_to_cancel(const Ref<InputEvent> &p_event) const;
	void _on_overlay_input(const Ref<InputEvent> &p_event);
	void _press(const Point2 &p_position);
	void _press_margin(const Point2 &p_position);
	void _press_inside(const Point2 &p_point);
	void _pick_island(const Point2 &p_point);
	void _drag(const Ref<InputEventMouseMotion> &p_motion);
	void _drag_margin(const Point2 &p_position);
	void _drag_move(const Point2 &p_position);
	void _drag_corner(const Point2 &p_position);
	void _commit_drag();
	void _commit_action(EditorUndoRedoManager *p_undo_redo);
	void _cancel_drag();
	void _handle_gesture(const Ref<InputEvent> &p_event);

	void _scroll_by(const Vector2 &p_delta);
	void _scroll_changed(float p_value);
	void _pan(Vector2 p_scroll, Ref<InputEvent> p_event);
	void _zoom_gesture(float p_factor, Vector2 p_origin, Ref<InputEvent> p_event);
	void _zoom_on_position(float p_zoom, const Point2 &p_anchor);
	// Zooms out for -1, back to 100% for 0 and in for 1.
	void _zoom_step(int p_direction);
	void _apply_panning_settings();
	void _apply_theme();

	void _set_region(const Rect2 &p_region);
	void _update_rect();
	void _update_islands();
	void _slice_if_needed();
	void _load_islands(const Ref<Texture2D> &p_texture);
	void _edit_region();
	void _texture_changed();
	void _release_target();
	void _node_removed(Entity *p_node);

protected:
	void _notification(int p_what);
	static void register_members();
	void shortcut_input(const Ref<InputEvent> &p_event) override;
	void _input_from_window(const Ref<InputEvent> &p_event) override;

public:
	void edit(Object *p_object);

	TextureRegionEditor();
};

// Draws over the preview and picks the cursor for whatever is under the mouse.
class TextureRegionEditorOverlay : public Panel {
	TextureRegionEditor *editor = nullptr;

public:
	void set_editor(TextureRegionEditor *p_editor) { editor = p_editor; }
	CursorShape get_cursor_shape(const Point2 &p_position) const override;
};

class EditorInspectorPluginTextureRegion : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginTextureRegion, EditorInspectorPlugin);

	TextureRegionEditor *texture_region_editor = nullptr;

	void _region_edit(Object *p_object);

public:
	bool can_handle(Object *p_object) override;
	bool parse_property(Object *p_object, const Variant::Type p_type, const String &p_path, const PropertyHint p_hint, const String &p_hint_text, const BitField<PropertyUsageFlags> p_usage, const bool p_wide) override;

	EditorInspectorPluginTextureRegion();
};

class TextureRegionEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(TextureRegionEditorPlugin, EditorPlugin);

public:
	String get_plugin_name() const override { return "TextureRegion"; }

	TextureRegionEditorPlugin();
};
