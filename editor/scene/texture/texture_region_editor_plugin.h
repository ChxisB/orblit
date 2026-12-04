/**************************************************************************/
/*  texture_region_editor_plugin.h                                        */

#pragma once

#include "editor/inspector/editor_inspector.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/ui/dialogs.h"

class AtlasTexture;
class NinePatchRect;
class OptionButton;
class PanelContainer;
class Sprite2D;
class Sprite3D;
class StyleBoxTexture;
class ViewPanner;

class TextureRegionEditor : public AcceptDialog {
	ORBLIT_CLASS(TextureRegionEditor, AcceptDialog);

	enum SnapMode {
		SNAP_NONE,
		SNAP_PIXEL,
		SNAP_GRID,
		SNAP_AUTOSLICE
	};

	friend class TextureRegionEditorPlugin;
	friend class TextureRegionEditorOverlay;
	OptionButton *snap_mode_button = nullptr;
	Button *zoom_in = nullptr;
	Button *zoom_reset = nullptr;
	Button *zoom_out = nullptr;
	HBoxContainer *hb_grid = nullptr; //For showing/hiding the grid controls when changing the SnapMode
	SpinBox *sb_step_y = nullptr;
	SpinBox *sb_step_x = nullptr;
	SpinBox *sb_off_y = nullptr;
	SpinBox *sb_off_x = nullptr;
	SpinBox *sb_sep_y = nullptr;
	SpinBox *sb_sep_x = nullptr;

	PanelContainer *texture_preview = nullptr;
	Panel *texture_overlay = nullptr;

	VScrollBar *vscroll = nullptr;
	HScrollBar *hscroll = nullptr;

	Vector2 draw_ofs;
	float draw_zoom = 1.0;
	float min_draw_zoom = 1.0;
	float max_draw_zoom = 1.0;
	bool updating_scroll = false;

	SnapMode snap_mode = SNAP_NONE;
	Vector2 snap_offset;
	Vector2 snap_step;
	Vector2 snap_separation;

	Sprite2D *node_sprite_2d = nullptr;
	Sprite3D *node_sprite_3d = nullptr;
	NinePatchRect *node_ninepatch = nullptr;
	Ref<StyleBoxTexture> res_stylebox;
	Ref<AtlasTexture> res_atlas_texture;

	Rect2 rect;
	Rect2 rect_prev;
	float prev_margin = 0.0f;
	int edited_margin = -1;
	HashMap<RID, List<Rect2>> cache_map;
	List<Rect2> autoslice_cache;
	bool autoslice_is_dirty = true;

	bool drag = false;
	bool creating = false;
	bool moving = false;
	Vector2 drag_from;
	int drag_index = -1;
	bool request_center = false;

	Ref<ViewPanner> panner;
	void _pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event);
	void _zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event);
	void _scroll_changed(float);
	Transform2D _get_offset_transform() const;

	void _set_snap_mode(int in_mode);
	void _set_snap_off_x(float in_val);
	void _set_snap_off_y(float in_val);
	void _set_snap_step_x(float in_val);
	void _set_snap_step_y(float in_val);
	void _set_snap_sep_x(float in_val);
	void _set_snap_sep_y(float in_val);

	void _zoom_on_position(float in_zoom, Point2 in_position = Point2());
	void _zoom_in();
	void _zoom_reset();
	void _zoom_out();

	void _apply_rect(const Rect2 &in_rect_arg);
	void _update_rect();
	void _update_autoslice();

	Ref<Texture2D> _get_edited_object_texture() const;
	Rect2 _get_edited_object_region() const;
	void _texture_changed();
	void _node_removed(Entity *in_node_arg);

	void _edit_region();
	void _clear_edited_object();

	void _draw_margin_line(Vector2 in_from, Vector2 in_to);

	void _set_grid_parameters_clamping(bool in_enabled);

	int _get_overlapping_selection_handle(const Point2 &in_mouse_pos);
	int _get_overlapping_margin_line(const Point2 &in_mouse_pos, float *out_margin = nullptr);

	void _commit_drag();

protected:
	void _notification(int in_what);
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	static void register_members();

	void _texture_preview_draw();
	void _texture_overlay_draw();
	void _texture_overlay_input(const Ref<InputEvent> &in_input);

	virtual void _input_from_window(const Ref<InputEvent> &in_event) override;

	Vector2 snap_point(Vector2 in_target) const;

public:
	void edit(Object *in_obj);

	TextureRegionEditor();
};

class TextureRegionEditorOverlay : public Panel {
	TextureRegionEditor *editor = nullptr;

public:
	void set_editor(TextureRegionEditor *in_editor_arg) { editor = in_editor_arg; }

	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg) const override;
};

class EditorInspectorPluginTextureRegion : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginTextureRegion, EditorInspectorPlugin);

	TextureRegionEditor *texture_region_editor = nullptr;

	void _region_edit(Object *in_object);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) override;

	EditorInspectorPluginTextureRegion();
};

class TextureRegionEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(TextureRegionEditorPlugin, EditorPlugin);

public:
	virtual String get_plugin_name() const override { return "TextureRegion"; }

	TextureRegionEditorPlugin();
};
