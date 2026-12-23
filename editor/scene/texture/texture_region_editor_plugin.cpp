/**************************************************************************/
/*  texture_region_editor_plugin.cpp                                      */

#include "texture_region_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/planar/sprite_planar.h"
#include "scene/resources/atlas_texture.h"
#include "scene/resources/style_box_texture.h"
#include "scene/spatial/sprite_spatial.h"
#include "scene/stage/stage.h"
#include "scene/ui/nine_patch_rect.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/separator.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/view_panner.h"

// Where the grid and snap mode are remembered for each project.
static const char *SETTINGS_SECTION = "texture_region_editor";

void TextureRegionEditor::_load_snap_settings() {
	const EditorSettings *settings = EditorSettings::get_singleton();
	grid.offset = settings->get_project_metadata(SETTINGS_SECTION, "snap_offset", Vector2());
	// A power of two makes the most useful default grid.
	grid.step = settings->get_project_metadata(SETTINGS_SECTION, "snap_step", Vector2(8, 8));
	grid.separation = settings->get_project_metadata(SETTINGS_SECTION, "snap_separation", Vector2());
	snap_mode = (SnapMode)(int)settings->get_project_metadata(SETTINGS_SECTION, "snap_mode", SNAP_NONE);
}

void TextureRegionEditor::_save_snap_settings() const {
	EditorSettings *settings = EditorSettings::get_singleton();
	settings->set_project_metadata(SETTINGS_SECTION, "snap_offset", grid.offset);
	settings->set_project_metadata(SETTINGS_SECTION, "snap_step", grid.step);
	settings->set_project_metadata(SETTINGS_SECTION, "snap_separation", grid.separation);
	settings->set_project_metadata(SETTINGS_SECTION, "snap_mode", snap_mode);
}

Vector2 &TextureRegionEditor::_get_snap_field(int p_row) {
	if (p_row == ROW_OFFSET) {
		return grid.offset;
	}
	return p_row == ROW_STEP ? grid.step : grid.separation;
}

void TextureRegionEditor::_set_snap_value(float p_value, int p_row, int p_axis) {
	_get_snap_field(p_row)[p_axis] = p_value;
	overlay->queue_redraw();
}

void TextureRegionEditor::_show_snap_values() {
	for (int row = 0; row < ROW_MAX; row++) {
		for (int axis = 0; axis < 2; axis++) {
			snap_boxes[row][axis]->set_value(_get_snap_field(row)[axis]);
		}
	}
}

// Unclamped boxes accept a saved value that does not fit the current texture.
void TextureRegionEditor::_set_snap_clamping(bool p_enabled) {
	for (int row = 0; row < ROW_MAX; row++) {
		for (SpinBox *box : snap_boxes[row]) {
			if (row == ROW_OFFSET) {
				box->set_allow_lesser(!p_enabled);
			}
			box->set_allow_greater(!p_enabled);
		}
	}
}

void TextureRegionEditor::_fit_snap_boxes(const Size2 &p_size) {
	// Changing limits while clamping could pass through a minimum above the maximum.
	_set_snap_clamping(false);
	for (int axis = 0; axis < 2; axis++) {
		snap_boxes[ROW_OFFSET][axis]->set_min(-p_size[axis]);
		snap_boxes[ROW_OFFSET][axis]->set_max(p_size[axis]);
		snap_boxes[ROW_STEP][axis]->set_max(p_size[axis]);
		snap_boxes[ROW_SEPARATION][axis]->set_max(p_size[axis]);
	}
	_set_snap_clamping(true);
	_show_snap_values();
}

void TextureRegionEditor::_set_snap_mode(int p_mode) {
	snap_mode = (SnapMode)p_mode;
	grid_toolbar->set_visible(snap_mode == SNAP_GRID);
	_slice_if_needed();
	overlay->queue_redraw();
}

void TextureRegionEditor::_set_region(const Rect2 &p_region) {
	target.set_region(p_region);
}

void TextureRegionEditor::_update_rect() {
	region = target.get_region();
}

void TextureRegionEditor::_update_islands() {
	islands_dirty = false;
	islands.clear();

	const Ref<Texture2D> texture = target.get_texture();
	if (texture.is_null()) {
		return;
	}
	TextureRegionGeometry::find_islands(
			Size2i(texture->get_width(), texture->get_height()),
			[&texture](int p_x, int p_y) { return texture->is_pixel_opaque(p_x, p_y); },
			islands);
	island_cache[texture->get_rid()] = islands;
}

// Slicing reads every pixel, so it waits until the islands are on screen.
void TextureRegionEditor::_slice_if_needed() {
	if (snap_mode == SNAP_AUTOSLICE && is_visible() && islands_dirty) {
		_update_islands();
	}
}

void TextureRegionEditor::_load_islands(const Ref<Texture2D> &p_texture) {
	const RID rid = p_texture->get_rid();
	if (island_cache.has(rid)) {
		islands = island_cache[rid];
		islands_dirty = false;
	} else if (is_visible() && snap_mode == SNAP_AUTOSLICE) {
		_update_islands();
	} else {
		islands_dirty = true;
	}
}

void TextureRegionEditor::_edit_region() {
	const Ref<Texture2D> texture = target.get_texture();
	if (texture.is_null()) {
		_set_snap_clamping(false);
		_zoom_step(0);
		for (ScrollBar *bar : scroll_bars) {
			bar->hide();
		}
		_queue_redraws();
		return;
	}

	preview->set_texture_filter(target.get_texture_filter(EditorNode::get_singleton()->get_scene_root()));
	preview->set_texture_repeat(CanvasItem::TEXTURE_REPEAT_DISABLED);
	_load_islands(texture);
	_fit_snap_boxes(texture->get_size());
	_update_rect();
	_queue_redraws();
}

void TextureRegionEditor::_texture_changed() {
	if (is_visible()) {
		_edit_region();
	}
}

void TextureRegionEditor::_release_target() {
	target.release(member_callable(this, &TextureRegionEditor::_texture_changed), member_callable(this, &TextureRegionEditor::_edit_region));
}

void TextureRegionEditor::_node_removed(Entity *p_node) {
	if (target.holds(p_node)) {
		_release_target();
		hide();
	}
}

void TextureRegionEditor::edit(Object *p_object) {
	_release_target();
	if (p_object) {
		target.watch(p_object, member_callable(this, &TextureRegionEditor::_texture_changed), member_callable(this, &TextureRegionEditor::_edit_region));
		_edit_region();
	}
	_queue_redraws();
	popup_centered_ratio(0.5);
	center_requested = true;
}

void TextureRegionEditor::_apply_panning_settings() {
	const ViewPanner::ControlScheme scheme = (ViewPanner::ControlScheme)GET_EDITOR_SETTING("editors/panning/sub_editors_panning_scheme").operator int();
	panner->setup(scheme, ED_GET_SHORTCUT("canvas_item_editor/pan_view"), bool(GET_EDITOR_SETTING("editors/panning/simple_panning")));
	panner->setup_warped_panning(this, GET_EDITOR_SETTING("editors/panning/warped_mouse_panning"));
}

void TextureRegionEditor::_apply_theme() {
	preview->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("TextureRegionPreviewBG"), EditorStringName(EditorStyles)));
	overlay->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("TextureRegionPreviewFG"), EditorStringName(EditorStyles)));

	const char *const icons[3] = { "ZoomLess", "ZoomReset", "ZoomMore" };
	for (int i = 0; i < 3; i++) {
		zoom_buttons[i]->set_button_icon(get_editor_theme_icon(StringName(icons[i])));
	}
}

void TextureRegionEditor::_notification(int p_what) {
	switch (p_what) {
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("editors/panning")) {
				_apply_panning_settings();
			}
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			get_stage()->connect("entity_removed", member_callable(this, &TextureRegionEditor::_node_removed));
			grid_toolbar->set_visible(snap_mode == SNAP_GRID);
			_slice_if_needed();
			_apply_panning_settings();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			get_stage()->disconnect("entity_removed", member_callable(this, &TextureRegionEditor::_node_removed));
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_slice_if_needed();
			if (!is_visible()) {
				_save_snap_settings();
			}
		} break;

		case NOTIFICATION_WM_WINDOW_FOCUS_OUT: {
			if (dragging) {
				_commit_drag();
			}
		} break;

		case NOTIFICATION_WM_WINDOW_FOCUS_IN: {
			// Textures may have been edited outside while the user was away.
			island_cache.clear();
			_edit_region();
		} break;
	}
}

void TextureRegionEditor::shortcut_input(const Ref<InputEvent> &p_event) {
	const Ref<InputEventKey> key = p_event;
	if (key.is_null() || !key->is_pressed()) {
		return;
	}

	bool handled = false;
	if (ED_IS_SHORTCUT("ui_undo", p_event)) {
		EditorNode::get_singleton()->undo();
		handled = true;
	}
	if (ED_IS_SHORTCUT("ui_redo", p_event)) {
		EditorNode::get_singleton()->redo();
		handled = true;
	}
	if (handled) {
		set_input_as_handled();
	}
}

void TextureRegionEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_rect"), &TextureRegionEditor::_update_rect);
}

void TextureRegionEditor::_build_snap_mode_menu(HBoxContainer *p_toolbar) {
	OptionButton *menu = heap_new(OptionButton);
	p_toolbar->add_child(menu);
	menu->set_accessibility_name(TTRC("Snap Mode:"));
	menu->add_item(TTR("None"), SNAP_NONE);
	menu->add_item(TTR("Pixel Snap"), SNAP_PIXEL);
	menu->add_item(TTR("Grid Snap"), SNAP_GRID);
	menu->add_item(TTR("Auto Slice"), SNAP_AUTOSLICE);
	menu->select(snap_mode);
	menu->connect(SCENE_NAME(item_selected), member_callable(this, &TextureRegionEditor::_set_snap_mode));
}

void TextureRegionEditor::_add_snap_row(int p_row, const String &p_title, const char *p_name_x, const char *p_name_y) {
	grid_toolbar->add_child(heap_new(VSeparator));
	grid_toolbar->add_child(heap_new(Label(p_title)));

	const char *const names[2] = { p_name_x, p_name_y };
	for (int axis = 0; axis < 2; axis++) {
		SpinBox *box = heap_new(SpinBox);
		// Only the offset may be negative.
		if (p_row != ROW_OFFSET) {
			box->set_min(0);
		}
		box->set_step(1);
		box->set_format("%s px");
		box->connect(SCENE_NAME(value_changed), member_callable(this, &TextureRegionEditor::_set_snap_value).bind(p_row, axis));
		box->set_accessibility_name(names[axis]);
		grid_toolbar->add_child(box);
		snap_boxes[p_row][axis] = box;
	}
}

void TextureRegionEditor::_build_toolbar(VBoxContainer *p_parent) {
	HBoxContainer *toolbar = heap_new(HBoxContainer);
	p_parent->add_child(toolbar);
	toolbar->add_child(heap_new(Label(TTR("Snap Mode:"))));
	_build_snap_mode_menu(toolbar);

	grid_toolbar = heap_new(HBoxContainer);
	toolbar->add_child(grid_toolbar);
	_add_snap_row(ROW_OFFSET, TTR("Offset:"), TTRC("Offset X"), TTRC("Offset Y"));
	_add_snap_row(ROW_STEP, TTR("Step:"), TTRC("Step X"), TTRC("Step Y"));
	_add_snap_row(ROW_SEPARATION, TTR("Separation:"), TTRC("Separation X"), TTRC("Separation Y"));
	grid_toolbar->hide();

	_set_snap_clamping(false);
	_show_snap_values();
}

void TextureRegionEditor::_add_zoom_buttons() {
	HBoxContainer *row = heap_new(HBoxContainer);
	overlay->add_child(row);
	row->set_begin(Point2(5, 5));

	const String tooltips[3] = { TTR("Zoom Out"), TTR("Zoom Reset"), TTR("Zoom In") };
	for (int i = 0; i < 3; i++) {
		Button *button = heap_new(Button);
		button->set_flat(true);
		button->set_tooltip_text(tooltips[i]);
		button->connect(SCENE_NAME(pressed), member_callable(this, &TextureRegionEditor::_zoom_step).bind(i - 1));
		row->add_child(button);
		zoom_buttons[i] = button;
	}
}

void TextureRegionEditor::_add_scroll_bar(ScrollBar *p_bar, Control::LayoutPreset p_edge) {
	p_bar->set_anchors_and_offsets_preset(p_edge);
	p_bar->set_step(0.001);
	p_bar->connect(SCENE_NAME(value_changed), member_callable(this, &TextureRegionEditor::_scroll_changed));
	overlay->add_child(p_bar);
}

void TextureRegionEditor::_build_view(VBoxContainer *p_parent) {
	preview = heap_new(PanelContainer);
	p_parent->add_child(preview);
	preview->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	preview->set_clip_contents(true);
	preview->connect(SCENE_NAME(draw), member_callable(this, &TextureRegionEditor::_draw_preview));

	TextureRegionEditorOverlay *canvas = heap_new(TextureRegionEditorOverlay);
	canvas->set_editor(this);
	overlay = canvas;
	preview->add_child(overlay);
	overlay->set_focus_mode(Control::FOCUS_CLICK);
	overlay->connect(SCENE_NAME(draw), member_callable(this, &TextureRegionEditor::_draw_overlay));
	overlay->connect(SCENE_NAME(gui_input), member_callable(this, &TextureRegionEditor::_on_overlay_input));
	overlay->connect(SCENE_NAME(focus_exited), member_callable(panner.ptr(), &ViewPanner::release_pan_key));
	_add_zoom_buttons();

	scroll_bars[Vector2::AXIS_Y] = heap_new(VScrollBar);
	scroll_bars[Vector2::AXIS_X] = heap_new(HScrollBar);
	_add_scroll_bar(scroll_bars[Vector2::AXIS_Y], Control::PRESET_RIGHT_WIDE);
	_add_scroll_bar(scroll_bars[Vector2::AXIS_X], Control::PRESET_BOTTOM_WIDE);
}

TextureRegionEditor::TextureRegionEditor() {
	set_title(TTR("Region Editor"));
	set_flag(FLAG_MAXIMIZE_DISABLED, false);
	set_shortcut_input_enabled(true);
	set_ok_button_text(TTR("Close"));
	// Escape also cancels a drag, so closing is decided in _input_from_window.
	set_close_on_escape(false);
	_load_snap_settings();

	panner.instantiate();
	panner->set_callbacks(member_callable(this, &TextureRegionEditor::_pan), member_callable(this, &TextureRegionEditor::_zoom_gesture));

	// Follows the editor scale, but never starts below 100%: pixel art looks bad there.
	zoom = MAX(1.0f, EDSCALE);
	max_zoom = 128.0f * MAX(1.0f, EDSCALE);
	min_zoom = 0.01f * MAX(1.0f, EDSCALE);

	VBoxContainer *rows = heap_new(VBoxContainer);
	add_child(rows);
	_build_toolbar(rows);
	_build_view(rows);
}

Control::CursorShape TextureRegionEditorOverlay::get_cursor_shape(const Point2 &p_position) const {
	const int handle = editor->dragged_handle != -1 ? editor->dragged_handle : editor->_find_handle(p_position);
	if (handle >= 0) {
		// Opposite handles share a shape.
		static constexpr CursorShape SHAPES[4] = { CURSOR_FDIAGSIZE, CURSOR_VSIZE, CURSOR_BDIAGSIZE, CURSOR_HSIZE };
		return SHAPES[handle % 4];
	}

	const int margin = editor->dragged_margin != -1 ? editor->dragged_margin : editor->_find_margin(p_position);
	if (editor->target.is_ninepatch() && margin >= 0) {
		return TextureRegionGeometry::margin_axis(margin) == Vector2::AXIS_Y ? CURSOR_VSIZE : CURSOR_HSIZE;
	}

	const Point2 point = editor->_get_view_transform().affine_inverse().xform(p_position);
	if (editor->region.has_point(point) && editor->snap_mode != TextureRegionEditor::SNAP_AUTOSLICE) {
		return CURSOR_DRAG;
	}
	return CURSOR_ARROW;
}

bool EditorInspectorPluginTextureRegion::can_handle(Object *p_object) {
	return Object::cast_to<Sprite2D>(p_object) || Object::cast_to<Sprite3D>(p_object) || Object::cast_to<NinePatchRect>(p_object) || Object::cast_to<StyleBoxTexture>(p_object) || Object::cast_to<AtlasTexture>(p_object);
}

void EditorInspectorPluginTextureRegion::_region_edit(Object *p_object) {
	texture_region_editor->edit(p_object);
}

bool EditorInspectorPluginTextureRegion::parse_property(Object *p_object, const Variant::Type p_type, const String &p_path, const PropertyHint p_hint, const String &p_hint_text, const BitField<PropertyUsageFlags> p_usage, const bool p_wide) {
	if (p_type != Variant::RECT2 && p_type != Variant::RECT2I) {
		return false;
	}
	// An atlas names its region differently from everything else.
	const bool is_atlas = Object::cast_to<AtlasTexture>(p_object) != nullptr;
	const bool has_region = (!is_atlas && can_handle(p_object) && p_path == "region_rect") || (is_atlas && p_path == "region");
	if (has_region) {
		EditorInspectorActionButton *button = heap_new(EditorInspectorActionButton(TTRC("Edit Region"), CACHED_NAME("RegionEdit")));
		button->connect(SCENE_NAME(pressed), member_callable(this, &EditorInspectorPluginTextureRegion::_region_edit).bind(p_object));
		add_property_editor(p_path, button, true);
	}
	// The default property editor stays next to the button.
	return false;
}

EditorInspectorPluginTextureRegion::EditorInspectorPluginTextureRegion() {
	texture_region_editor = heap_new(TextureRegionEditor);
	EditorNode::get_singleton()->get_gui_base()->add_child(texture_region_editor);
}

TextureRegionEditorPlugin::TextureRegionEditorPlugin() {
	Ref<EditorInspectorPluginTextureRegion> inspector_plugin;
	inspector_plugin.instantiate();
	add_inspector_plugin(inspector_plugin);
}
