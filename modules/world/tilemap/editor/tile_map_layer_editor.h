/**************************************************************************/
/*  tile_map_layer_editor.h                                               */

#pragma once

#include "tile_atlas_view.h"
#include "tile_map_layer_editor_rules.h"

#include "core/math/random_pcg.h"
#include "core/os/thread.h"
#include "editor/docks/editor_dock.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_box.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/item_list.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/separator.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_bar.h"
#include "scene/ui/tree.h"

class TileMapLayer;
class TileMapLayerEditor;
class TileSetSourceItemList;
class GridContainer;

class SwitchSeparator : public MarginContainer {
	ORBLIT_CLASS(SwitchSeparator, MarginContainer);

	HSeparator *h_separator = nullptr;
	VSeparator *v_separator = nullptr;

public:
	void set_vertical(bool in_vertical);

	SwitchSeparator();
};

class TileMapLayerSubEditorPlugin : public Object {
	ORBLIT_SOFTCLASS(TileMapLayerSubEditorPlugin, Object);

protected:
	ObjectID edited_tile_map_layer_id;
	TileMapLayer *_get_edited_layer() const;

	// The layer being edited with its tile set. It is false when either one is missing.
	struct EditedTiles {
		TileMapLayer *layer = nullptr;
		Ref<TileSet> tile_set;
		explicit operator bool() const { return layer && !tile_set.is_null(); }
	};
	EditedTiles _get_edited_tiles() const;

	// Maps a point of the canvas viewport into the local space of the layer.
	Vector2 _to_layer_space(const TileMapLayer *in_layer, const Vector2 &in_viewport_pos) const;

	static void _add_to_output_if_tile_changed(HashMap<Vector2i, TileMapCell> &in_output, const TileMapLayer *in_layer, Vector2i in_coords, const TileMapCell &in_cell);

public:
	struct TabData {
		Vector<Control *> toolbar;
		Control *wide_toolbar;
		Control *panel = nullptr;
	};

	virtual Vector<TabData> get_tabs() const {
		return Vector<TabData>();
	}

	virtual bool forward_canvas_gui_input(const Ref<InputEvent> &in_event) { return false; }
	virtual void forward_canvas_draw_over_viewport(Control *in_overlay) {}
	virtual void tile_set_changed() {}
	virtual void edit(ObjectID in_tile_map_layer_id) {}
	virtual void draw_tile_coords_over_viewport(Control *in_overlay, const TileMapLayer *in_edited_layer, Ref<TileSet> in_tile_set, bool in_show_rectangle_size, const Vector2i &in_rectangle_origin);
	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) {}
};

class TileMapLayerEditorTilesPlugin : public TileMapLayerSubEditorPlugin {
	ORBLIT_CLASS(TileMapLayerEditorTilesPlugin, TileMapLayerSubEditorPlugin);

public:
	enum TileTransformType {
		TRANSFORM_ROTATE_LEFT,
		TRANSFORM_ROTATE_RIGHT,
		TRANSFORM_FLIP_H,
		TRANSFORM_FLIP_V,
	};

private:
	///// Toolbar /////
	HBoxContainer *wide_toolbar = nullptr;

	BoxContainer *tilemap_tiles_tools_buttons = nullptr;
	Ref<ButtonGroup> tool_buttons_group;
	Button *select_tool_button = nullptr;
	Button *paint_tool_button = nullptr;
	Button *line_tool_button = nullptr;
	Button *rect_tool_button = nullptr;
	Button *bucket_tool_button = nullptr;

	BoxContainer *tools_settings = nullptr;

	SwitchSeparator *tools_settings_vsep = nullptr;
	Button *picker_button = nullptr;
	Button *erase_button = nullptr;

	BoxContainer *transform_toolbar = nullptr;
	Button *transform_button_rotate_left = nullptr;
	Button *transform_button_rotate_right = nullptr;
	Button *transform_button_flip_h = nullptr;
	Button *transform_button_flip_v = nullptr;
	SwitchSeparator *transform_separator = nullptr;

	CheckBox *bucket_contiguous_checkbox = nullptr;
	Button *random_tile_toggle = nullptr;

	BoxContainer *scatter_controls_container = nullptr;
	float scattering = 0.0;
	Label *scatter_label = nullptr;
	SpinBox *scatter_spinbox = nullptr;
	void _on_random_tile_checkbox_toggled(bool in_pressed);
	void _on_scattering_spinbox_changed(double in_value);

	Button *_add_tool_button(const Ref<Shortcut> &in_shortcut, const String &in_name);
	Button *_add_setting_toggle(const Ref<Shortcut> &in_shortcut, const String &in_tooltip, const String &in_name);
	Button *_add_transform_button(const Ref<Shortcut> &in_shortcut, TileTransformType in_type, const String &in_name);
	void _build_tool_buttons();
	void _build_tool_settings();
	void _build_scatter_controls();
	void _build_tiles_panel();
	void _build_source_sort_button();
	void _build_sources_list();
	void _build_atlas_controls();
	void _build_scene_list();
	void _build_patterns_panel();

	void _update_toolbar();
	void _update_transform_buttons();
	void _set_transform_buttons_state(const Vector<Button *> &in_enabled_buttons, const Vector<Button *> &in_disabled_buttons, const String &in_why_disabled);
	void _update_translation();

	///// Tilemap editing. /////
	bool has_mouse = false;
	void _mouse_exited_viewport();

	enum DragType {
		DRAG_TYPE_NONE = 0,
		DRAG_TYPE_SELECT,
		DRAG_TYPE_MOVE,
		DRAG_TYPE_PAINT,
		DRAG_TYPE_LINE,
		DRAG_TYPE_RECT,
		DRAG_TYPE_BUCKET,
		DRAG_TYPE_PICK,
		DRAG_TYPE_CLIPBOARD_PASTE,
	};
	DragType drag_type = DRAG_TYPE_NONE;
	bool drag_erasing = false;
	Vector2 drag_start_mouse_pos;
	Vector2 drag_last_mouse_pos;
	HashMap<Vector2i, TileMapCell> drag_modified;

	// The cells a stroke paints. The pattern is the erase pattern while erasing.
	struct Brush {
		EditedTiles edited;
		Ref<TileMapPattern> pattern;
	};

	TileMapCell _pick_random_tile(Ref<TileMapPattern> in_pattern);
	HashMap<Vector2i, TileMapCell> _draw_random_line(const Brush &in_brush, const Vector2 &in_from_mouse_pos, const Vector2 &in_to_mouse_pos);
	HashMap<Vector2i, TileMapCell> _draw_pattern_line(const Brush &in_brush, const Vector2 &in_start_drag_mouse_pos, const Vector2 &in_from_mouse_pos, const Vector2 &in_to_mouse_pos);
	TileMapCell _bucket_cell_at(const Brush &in_brush, const Vector2i &in_coords, const Vector2i &in_origin, bool in_erase);
	HashMap<Vector2i, TileMapCell> _draw_line(Vector2 in_start_drag_mouse_pos, Vector2 in_from_mouse_pos, Vector2 in_to_mouse_pos, bool in_erase);
	HashMap<Vector2i, TileMapCell> _draw_rect(Vector2i in_start_cell, Vector2i in_end_cell, bool in_erase);
	HashMap<Vector2i, TileMapCell> _draw_bucket_fill(Vector2i in_coords, bool in_contiguous, bool in_erase);
	void _stop_dragging();

	// What the overlay shows for a stroke that is about to be painted.
	struct StrokePreview {
		HashMap<Vector2i, TileMapCell> cells;
		bool expand_grid = false;
		bool is_rect = false;
	};
	void _draw_selection_outline(Control *in_overlay, const Ref<TileSet> &in_tile_set, const Transform2D &in_xform);
	void _draw_pick_area(Control *in_overlay, const EditedTiles &in_edited, const Transform2D &in_xform, const Vector2 &in_mouse_pos);
	void _draw_select_area(Control *in_overlay, const EditedTiles &in_edited, const Transform2D &in_xform, const Vector2 &in_mouse_pos);
	HashMap<Vector2i, TileMapCell> _preview_selection_move(const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos);
	HashMap<Vector2i, TileMapCell> _preview_paste(const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos);
	StrokePreview _preview_stroke(const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos);
	void _draw_preview_tile(Control *in_overlay, const EditedTiles &in_edited, const Transform2D &in_xform, const KeyValue<Vector2i, TileMapCell> &in_cell);

	bool _handle_edit_shortcut(TileMapLayer *in_layer, const Ref<InputEvent> &in_event);
	void _copy_selection_to_clipboard(TileMapLayer *in_layer);
	void _delete_selected_tiles(TileMapLayer *in_layer);
	bool _press_viewport_shortcut_button(const Ref<InputEvent> &in_event);
	bool _on_canvas_mouse_motion(const EditedTiles &in_edited, const Ref<InputEventMouseMotion> &in_event);
	bool _on_canvas_mouse_button(const EditedTiles &in_edited, const Ref<InputEventMouseButton> &in_event);
	void _start_drag_from_press(const EditedTiles &in_edited, const Ref<InputEventMouseButton> &in_event, const Vector2 &in_mouse_pos);
	void _start_select_drag(const EditedTiles &in_edited, const Ref<InputEventMouseButton> &in_event, const Vector2 &in_mouse_pos);
	void _start_stroke(const EditedTiles &in_edited, const Vector2 &in_mouse_pos);
	void _begin_drag(DragType in_type, const Vector2 &in_mouse_pos);
	void _fill_bucket_along_line(const EditedTiles &in_edited, const Vector2 &in_mouse_pos);
	TileMapLayerEditorRules::Tool _pressed_tool() const;
	void _commit_select_drag(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos);
	void _commit_move_drag(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos);
	void _drop_selection_on_patterns(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set);
	void _commit_selection_move(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos);
	void _commit_pick_drag(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos);
	void _select_source_in_list(int in_source_id);
	void _commit_paste_drag(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos);

	void _apply_transform(TileTransformType in_type_arg);
	int _get_transformed_alternative(int in_alternative_id, TileTransformType in_transform);

	///// Selection system. /////
	RBSet<Vector2i> tile_map_selection;
	Ref<TileMapPattern> tile_map_clipboard;
	Ref<TileMapPattern> selection_pattern;
	Ref<TileMapPattern> erase_pattern;
	void _set_tile_map_selection(const TypedArray<Vector2i> &in_selection);
	TypedArray<Vector2i> _get_tile_map_selection() const;

	RBSet<TileMapCell> tile_set_selection;

	RandomPCG pattern_rng;
	uint64_t rng_base_state = 0;

	// The atlas of the source that is selected in the list, or nothing when there is none.
	struct ActiveAtlas {
		int source_id = TileSet::INVALID_SOURCE;
		TileSetAtlasSource *atlas = nullptr;
		explicit operator bool() const { return atlas != nullptr; }
	};
	ActiveAtlas _get_active_atlas() const;
	void _draw_atlas_selection(const ActiveAtlas &in_active);
	void _draw_atlas_drag_rect(const TileSetAtlasSource *in_atlas);
	void _press_atlas_tile(const ActiveAtlas &in_active, bool in_extend);
	void _release_atlas_drag(const ActiveAtlas &in_active, bool in_extend);
	void _toggle_tile_set_selection(const TileMapCell &in_cell, bool in_extend);
	void _append_source_to_selection_pattern(const Ref<TileSet> &in_tile_set, int in_source_id, const List<const TileMapCell *> &in_cells, int &io_vertical_offset);
	void _add_pattern_to_tile_set(const Ref<TileSet> &in_tile_set, const Ref<TileMapPattern> &in_pattern);
	void _add_scene_tile_item(TileSetScenesCollectionSource *in_source, int in_source_id, int in_index);
	void _show_only_source_view(Control *in_view);
	void _restore_source_selection(int in_old_source);
	void _clear_selection_state();

	void _update_selection_pattern_from_tilemap_selection();
	void _update_selection_pattern_from_tileset_tiles_selection();
	void _update_selection_pattern_from_tileset_pattern_selection();
	void _update_tileset_selection_from_selection_pattern();
	void _update_fix_selected_and_hovered();
	void _fix_invalid_tiles_in_tile_map_selection();

	void patterns_item_list_empty_clicked(const Vector2 &in_pos_arg, MouseButton in_mouse_button_index);

	///// Bottom panel common ////
	BoxContainer *split_container_left_side = nullptr;

	void _tab_changed();

	///// Bottom panel tiles ////
	VBoxContainer *tiles_bottom_panel = nullptr;
	Label *missing_source_label = nullptr;
	Label *invalid_source_label = nullptr;

	TileSetSourceItemList *sources_list = nullptr;
	MenuButton *source_sort_button = nullptr;

	Ref<Texture2D> missing_atlas_texture_icon;
	void _update_tile_set_sources_list();

	void _update_source_display();

	// Atlas sources.
	TileMapCell hovered_tile;
	TileAtlasView *tile_atlas_view = nullptr;
	SplitContainer *atlas_sources_split_container = nullptr;

	bool tile_set_dragging_selection = false;
	Vector2i tile_set_drag_start_mouse_pos;

	Control *tile_atlas_control = nullptr;
	void _tile_atlas_control_mouse_exited();
	void _tile_atlas_control_gui_input(const Ref<InputEvent> &in_event);
	void _tile_atlas_control_draw();

	Control *alternative_tiles_control = nullptr;
	void _tile_alternatives_control_draw();
	void _tile_alternatives_control_mouse_exited();
	void _tile_alternatives_control_gui_input(const Ref<InputEvent> &in_event);

	void _update_atlas_view();
	void _set_source_sort(int in_sort);

	// Scenes collection sources.
	ItemList *scene_tiles_list = nullptr;

	void _update_scenes_collection_view();
	void _scene_thumbnail_done(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_index);
	void _scenes_list_multi_selected(int in_index, bool in_selected);
	void _scenes_list_lmb_empty_clicked(const Vector2 &in_pos_arg, MouseButton in_mouse_button_index);

	///// Bottom panel patterns ////
	MarginContainer *patterns_mc = nullptr;
	ItemList *patterns_item_list = nullptr;
	Label *patterns_help_label = nullptr;
	void _patterns_item_list_gui_input(const Ref<InputEvent> &in_event);
	void _pattern_preview_done(Ref<TileMapPattern> in_pattern, Ref<Texture2D> in_texture);
	bool select_last_pattern = false;
	void _update_patterns_list();

	// General
	void _update_theme();
	List<BaseButton *> viewport_shortcut_buttons;

	// Update callback
	virtual void tile_set_changed() override;

protected:
	static void register_members();

public:
	virtual Vector<TabData> get_tabs() const override;
	virtual bool forward_canvas_gui_input(const Ref<InputEvent> &in_event) override;
	virtual void forward_canvas_draw_over_viewport(Control *in_overlay) override;
	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) override;

	virtual void edit(ObjectID in_tile_map_layer_id) override;

	TileMapLayerEditorTilesPlugin();
};

class TileMapLayerEditorTerrainsPlugin : public TileMapLayerSubEditorPlugin {
	ORBLIT_CLASS(TileMapLayerEditorTerrainsPlugin, TileMapLayerSubEditorPlugin);

private:
	// Toolbar.
	HBoxContainer *wide_toolbar = nullptr;

	BoxContainer *tilemap_tiles_tools_buttons = nullptr;
	Ref<ButtonGroup> tool_buttons_group;
	Button *paint_tool_button = nullptr;
	Button *line_tool_button = nullptr;
	Button *rect_tool_button = nullptr;
	Button *bucket_tool_button = nullptr;

	BoxContainer *tools_settings = nullptr;

	SwitchSeparator *tools_settings_vsep = nullptr;
	Button *picker_button = nullptr;
	Button *erase_button = nullptr;

	CheckBox *bucket_contiguous_checkbox = nullptr;
	void _update_toolbar();

	// Main vbox.
	BoxContainer *main_box_container = nullptr;
	SplitContainer *tilemap_tab_terrains = nullptr;

	// TileMap editing.
	bool has_mouse = false;
	void _mouse_exited_viewport();

	enum DragType {
		DRAG_TYPE_NONE = 0,
		DRAG_TYPE_PAINT,
		DRAG_TYPE_LINE,
		DRAG_TYPE_RECT,
		DRAG_TYPE_BUCKET,
		DRAG_TYPE_PICK,
	};
	DragType drag_type = DRAG_TYPE_NONE;
	bool drag_erasing = false;
	Vector2 drag_start_mouse_pos;
	Vector2 drag_last_mouse_pos;
	HashMap<Vector2i, TileMapCell> drag_modified;

	// Painting
	HashMap<Vector2i, TileMapCell> _draw_terrain_path_or_connect(const Vector<Vector2i> &in_to_paint, int in_terrain_set, int in_terrain, bool in_connect) const;
	HashMap<Vector2i, TileMapCell> _draw_terrain_pattern(const Vector<Vector2i> &in_to_paint, int in_terrain_set, TileSet::TerrainsPattern in_terrains_pattern) const;
	HashMap<Vector2i, TileMapCell> _cells_from_terrain_fill(const EditedTiles &in_edited, const Vector<Vector2i> &in_painted, int in_terrain_set, const HashMap<Vector2i, TileSet::TerrainsPattern> &in_fill) const;
	HashMap<Vector2i, TileMapCell> _draw_terrain_cells(const Ref<TileSet> &in_tile_set, const Vector<Vector2i> &in_cells, bool in_erase, bool in_path_connects) const;
	void _pick_terrain_at(const TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos);
	TreeItem *_find_terrain_item(const TileSet::TerrainsPattern &in_pattern, int &out_terrain_set);
	void _select_pattern_in_list(const Ref<TileSet> &in_tile_set, const TileSet::TerrainsPattern &in_pattern, int in_terrain_set);
	HashMap<Vector2i, TileMapCell> _draw_line(Vector2i in_start_cell, Vector2i in_end_cell, bool in_erase);
	HashMap<Vector2i, TileMapCell> _draw_rect(Vector2i in_start_cell, Vector2i in_end_cell, bool in_erase);
	RBSet<Vector2i> _get_cells_for_bucket_fill(Vector2i in_coords, bool in_contiguous);
	HashMap<Vector2i, TileMapCell> _draw_bucket_fill(Vector2i in_coords, bool in_contiguous, bool in_erase);
	void _stop_dragging();

	bool _press_viewport_shortcut_button(const Ref<InputEvent> &in_event);
	bool _on_canvas_mouse_motion(const EditedTiles &in_edited, const Ref<InputEventMouseMotion> &in_event);
	bool _on_canvas_mouse_button(const EditedTiles &in_edited, const Ref<InputEventMouseButton> &in_event);
	bool _start_drag_from_press(const EditedTiles &in_edited, const Ref<InputEventMouseButton> &in_event, const Vector2 &in_mouse_pos);
	bool _has_paintable_selection() const;
	void _begin_drag(DragType in_type, const Vector2 &in_mouse_pos);
	TileMapLayerEditorRules::Tool _pressed_tool() const;

	// What the overlay shows for the cells that are about to be painted.
	struct CellPreview {
		RBSet<Vector2i> cells;
		bool expand_grid = false;
		bool is_rect = false;
	};
	CellPreview _preview_cells(const EditedTiles &in_edited, const Vector2 &in_mouse_pos);
	void _draw_preview_shapes(Control *in_overlay, const Ref<TileSet> &in_tile_set, const Transform2D &in_xform, const RBSet<Vector2i> &in_cells);

	enum SelectedType {
		SELECTED_TYPE_CONNECT = 0,
		SELECTED_TYPE_PATH,
		SELECTED_TYPE_PATTERN,
	};
	SelectedType selected_type = SELECTED_TYPE_CONNECT;
	int selected_terrain_set = -1;
	int selected_terrain = -1;
	TileSet::TerrainsPattern selected_terrains_pattern;
	void _update_selection();

	// Terrain selection restoration
	HashMap<ObjectID, Vector2i> last_selected_terrain_by_layer;
	void _prune_last_selected_terrain_cache();
	void _restore_terrain_selection();

	// Bottom panel.
	Tree *terrains_tree = nullptr;
	ItemList *terrains_tile_list = nullptr;

	// Cache.
	LocalVector<LocalVector<RBSet<TileSet::TerrainsPattern>>> per_terrain_terrains_patterns;
	List<BaseButton *> viewport_shortcut_buttons;

	Button *_add_tool_button(const Ref<Shortcut> &in_shortcut, const String &in_name);
	Button *_add_setting_toggle(const Ref<Shortcut> &in_shortcut, const String &in_name);
	void _build_terrain_panel();
	void _build_toolbar();
	void _add_mode_item(const Ref<Texture2D> &in_icon, const String &in_tooltip, SelectedType in_type);
	void _add_pattern_items(const Ref<TileSet> &in_tile_set, int in_terrain_set, int in_terrain_id);

	// Update functions.
	void _update_terrains_cache();
	void _update_terrains_tree();
	void _update_tiles_list();
	void _update_theme();
	void _update_translation();

	// Update callback
	virtual void tile_set_changed() override;

public:
	virtual Vector<TabData> get_tabs() const override;
	virtual bool forward_canvas_gui_input(const Ref<InputEvent> &in_event) override;
	virtual void forward_canvas_draw_over_viewport(Control *in_overlay) override;
	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) override;

	virtual void edit(ObjectID in_tile_map_layer_id) override;

	TileMapLayerEditorTerrainsPlugin();
};

class TileMapLayerEditor : public EditorDock {
	ORBLIT_CLASS(TileMapLayerEditor, EditorDock);

private:
	// What the overlay needs to know about the edited layer to draw over it.
	struct OverlayView {
		const TileMapLayer *layer = nullptr;
		Ref<TileSet> tile_set;
		Transform2D xform;
		float fade = 0.0f;
	};

	bool tile_map_layer_changed_needs_update = false;

	ObjectID edited_tile_map_layer_id;
	bool is_multi_node_edit = false;
	Vector<TileMapLayer *> tile_map_layers_in_scene_cache;
	bool layers_in_scene_list_cache_needs_update = false;
	TileMapLayer *_get_edited_layer() const;
	void _find_tile_map_layers_in_scene(Entity *in_current, const Entity *in_owner, Vector<TileMapLayer *> &out_list) const;
	void _update_tile_map_layers_in_scene_list_cache();
	void _node_change(Entity *in_node_arg);
	void _watch_stage(bool in_watch);
	void _watch_layer(TileMapLayer *in_layer, bool in_watch);

	Control *custom_overlay = nullptr;
	void _create_overlay(Control *in_parent);
	void _draw_overlay();
	void _draw_invalid_tiles(const OverlayView &in_view);
	void _draw_missing_tile_marker(const OverlayView &in_view, const Vector2i &in_coords, const Color &in_color);
	[[nodiscard]] Rect2i _get_grid_rect(const OverlayView &in_view) const;
	void _draw_grid(const OverlayView &in_view);

	// Vector to keep plugins.
	Vector<TileMapLayerSubEditorPlugin *> tile_map_editor_plugins;

	// Toolbar.
	GridContainer *main_box_container = nullptr;
	VBoxContainer *tile_map_wide_toolbar = nullptr;
	FlowContainer *tile_map_toolbar = nullptr;
	Control *padding_control = nullptr;
	SwitchSeparator *layer_selector_separator = nullptr;

	BoxContainer *layer_selection_hbox = nullptr;
	Button *select_previous_layer = nullptr;
	void _select_previous_layer_pressed();
	Button *select_next_layer = nullptr;
	void _select_next_layer_pressed();
	Button *select_all_layers = nullptr;
	void _select_all_layers_pressed();
	void _update_layers_selector();

	Button *toggle_highlight_selected_layer_button = nullptr;
	void _clear_all_layers_highlighting();
	void _update_all_layers_highlighting();
	void _highlight_selected_layer_button_toggled(bool in_pressed);
	void _update_layer_selector_layout(bool in_is_vertical);

	Button *toggle_grid_button = nullptr;
	void _on_grid_toggled(bool in_pressed);
	void _sync_toggle_buttons();

	enum {
		ADVANCED_MENU_REPLACE_WITH_PROXIES,
	};
	MenuButton *advanced_menu_button = nullptr;
	void _advanced_menu_button_id_pressed(int in_id_arg);

	// Bottom panel.
	Label *cant_edit_label = nullptr;
	TabBar *tabs_bar = nullptr;
	PanelContainer *tabs_panel = nullptr;
	LocalVector<TileMapLayerSubEditorPlugin::TabData> tabs_data;
	LocalVector<TileMapLayerSubEditorPlugin *> tabs_plugins;
	[[nodiscard]] const char *_get_cant_edit_reason() const;
	void _update_bottom_panel();
	void _show_toolbars_of_tab(int in_tab);
	void _show_panel_of_current_tab();

	// TileMap.
	Ref<Texture2D> missing_tile_texture;
	Ref<Texture2D> warning_pattern_texture;

	// CallBack.
	void _tile_map_layer_changed();
	void _tab_changed(int in_tab_changed);
	void _on_visibility_changed();
	void _update_theme_icons();
	void _refresh_after_layer_change();
	void _release_left_button();

	// Updates.
	void _layers_select_next_or_previous(bool in_next);

	// Building the dock.
	void _configure_dock();
	void _build_tab_bar();
	void _build_toolbars();
	void _build_layer_selector();
	void _build_view_controls();
	void _build_edit_area();
	void _orient_toolbars(bool in_is_vertical);
	void _place_tabs_panel(bool in_is_vertical);

protected:
	void _notification(int in_what);
	virtual void update_layout(DockLayout in_layout, int in_slot) override;

public:
	bool forward_canvas_gui_input(const Ref<InputEvent> &in_event);
	void forward_canvas_draw_over_viewport(Control *in_overlay);

	void edit(Object *in_tile_map_layer);

	TileMapLayerEditor();
	~TileMapLayerEditor();

	// Static functions.
	static Vector<Vector2i> get_line(const TileMapLayer *in_tile_map_layer, Vector2i in_from_cell, Vector2i in_to_cell);
};

DECLARE_VARIANT_ENUM(TileMapLayerEditorTilesPlugin::TileTransformType);
