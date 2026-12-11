/**************************************************************************/
/*  tile_set_atlas_source_editor.h                                        */

#pragma once

#include "../tile_set.h"
#include "tile_atlas_rules.h"
#include "tile_atlas_view.h"
#include "tile_data_editors.h"

#include "scene/ui/split_container.h"

class EditorUndoRedoManager;
class Popup;
class TilePropertySnapshot;
class Tree;
class TreeItem;

class TileSetAtlasSourceEditor : public HSplitContainer {
	ORBLIT_CLASS(TileSetAtlasSourceEditor, HSplitContainer);

public:
	// One selected tile. Alternative 0 is the base tile itself.
	struct TileSelection {
		Vector2i tile = TileSetSource::INVALID_ATLAS_COORDS;
		int alternative = TileSetSource::INVALID_TILE_ALTERNATIVE;

		bool operator<(const TileSelection &in_other) const {
			return tile == in_other.tile ? alternative < in_other.alternative : tile < in_other.tile;
		}
	};

	// The atlas source as the inspector sees it: the properties of the source plus its ID.
	class TileSetAtlasSourceProxyObject : public RefCounted {
		ORBLIT_CLASS(TileSetAtlasSourceProxyObject, RefCounted);

	private:
		Ref<TileSet> tile_set;
		Ref<TileSetAtlasSource> tile_set_atlas_source;
		int source_id = TileSet::INVALID_SOURCE;

		[[nodiscard]] static String _stored_name(const StringName &in_name);

	protected:
		static void register_members();
		bool _set(const StringName &in_name_arg, const Variant &in_value);
		bool _get(const StringName &in_name_arg, Variant &out_ret) const;
		void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	public:
		void edit(Ref<TileSet> in_tile_set, Ref<TileSetAtlasSource> in_tile_set_atlas_source, int in_source_id);
		Ref<TileSetAtlasSource> get_edited() { return tile_set_atlas_source; }

		void set_id(int in_id_arg);
		int get_id() const;
	};

	// The selected tiles as the inspector sees them. Properties are read from the first tile and written to all.
	class AtlasTileProxyObject : public RefCounted {
		ORBLIT_CLASS(AtlasTileProxyObject, RefCounted);

	private:
		TileSetAtlasSourceEditor *host = nullptr;
		Ref<TileSetAtlasSource> source;
		RBSet<TileSelection> edited;

		// Whether a helper dealt with a property, and what it answered.
		enum class Verdict {
			SKIP,
			ACCEPT,
			REJECT,
		};

		[[nodiscard]] bool _edits_only_base_tiles() const;
		[[nodiscard]] TileData *_find_tile_data(const TileSelection &in_tile) const;
		[[nodiscard]] bool _fits_with(const Vector2i &in_tile, const Vector2i &in_coords, const Vector2i &in_size, int in_columns, const Vector2i &in_separation, int in_frames) const;
		void _announce(const String &in_property);

		bool _move_base_tile(const Vector2i &in_coords, const Vector2i &in_target);
		bool _resize_base_tile(const Vector2i &in_coords, const Vector2i &in_size);
		bool _renumber_alternative(const Vector2i &in_coords, int in_alternative, int in_new_id);
		void _set_columns_on_all(const Variant &in_value);
		void _set_separation_on_all(const Variant &in_value);
		void _set_frame_count_on_all(const Variant &in_value);

		Verdict _set_placement(const StringName &in_name, const Variant &in_value);
		Verdict _set_animation(const StringName &in_name, const Variant &in_value);
		void _set_frame_field(int in_frame, const String &in_field, const Variant &in_value);
		bool _set_tile_data(const StringName &in_name, const Variant &in_value);

		Verdict _get_placement(const StringName &in_name, Variant &out_ret) const;
		Verdict _get_animation(const StringName &in_name, Variant &out_ret) const;
		bool _get_tile_data(const StringName &in_name, Variant &out_ret) const;

		void _list_placement(List<PropertyInfo> *out_list) const;
		void _list_animation(List<PropertyInfo> *out_list) const;
		void _list_tile_data(List<PropertyInfo> *out_list) const;

	protected:
		static void register_members();
		bool _set(const StringName &in_name_arg, const Variant &in_value);
		bool _get(const StringName &in_name_arg, Variant &out_ret) const;
		void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	public:
		Ref<TileSetAtlasSource> get_edited_tile_set_atlas_source() const { return source; }
		RBSet<TileSelection> get_edited_tiles() const { return RBSet<TileSelection>(edited); }

		bool is_different(const Ref<TileSetAtlasSource> &in_tile_set_atlas_source, const RBSet<TileSelection> &in_tiles) const;
		void edit(Ref<TileSetAtlasSource> in_tile_set_atlas_source, const RBSet<TileSelection> &in_tiles = RBSet<TileSelection>());

		explicit AtlasTileProxyObject(TileSetAtlasSourceEditor *in_editor) :
				host(in_editor) {}
	};

	// Draws nothing itself. It exists to answer the cursor question for the handles of the selected tile.
	class TileAtlasControl : public Control {
		TileSetAtlasSourceEditor *editor = nullptr;

	public:
		virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg) const override;
		explicit TileAtlasControl(TileSetAtlasSourceEditor *in_editor_arg) :
				editor(in_editor_arg) {}
	};
	friend class TileAtlasControl;

	void edit(Ref<TileSet> in_tile_set, TileSetAtlasSource *in_tile_set_source, int in_source_id);
	void init_new_atlases(const Vector<Ref<TileSetAtlasSource>> &in_atlases);

	TileSetAtlasSourceEditor();
	~TileSetAtlasSourceEditor();

protected:
	static void register_members();
	void _notification(int in_what);
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

private:
	// What the pointer is doing while a button is held down.
	enum class Gesture {
		NONE,
		CREATE_TILES,
		CREATE_TILES_IN_RECT,
		CREATE_BIG_TILE,
		REMOVE_TILES,
		REMOVE_TILES_IN_RECT,
		MOVE_TILE,
		SELECT_RECT,
		MAY_OPEN_MENU,
		RESIZE_TILE,
	};

	struct DragState {
		Gesture gesture = Gesture::NONE;
		int handle = TileAtlasRules::NO_HANDLE; // Set only while resizing.
		Vector2i press_pos;
		Vector2i last_pos;
		Vector2i tile;
		Rect2i start_shape;
		RBSet<Vector2i> touched;
	};

	enum MenuAction {
		TILE_DELETE,
		TILE_CREATE_ALTERNATIVE,
		TILE_CREATE,
		ADVANCED_CLEANUP_TILES,
		ADVANCED_AUTO_REMOVE_TILES,
		ADVANCED_AUTO_CREATE_TILES,
	};

	// A control over the atlas that scales with the view and one that keeps the screen scale.
	struct OverlayPair {
		Control *scaled = nullptr;
		Control *unscaled = nullptr;

		void queue_redraw() const {
			scaled->queue_redraw();
			unscaled->queue_redraw();
		}
	};

	struct ToolWidgets {
		Ref<ButtonGroup> group;
		Button *setup = nullptr;
		Button *select = nullptr;
		Button *paint = nullptr;
		Label *tile_id = nullptr;
		HBoxContainer *settings_row = nullptr;
		HBoxContainer *data_toolbar_host = nullptr;
		Button *erase = nullptr;
		MenuButton *advanced = nullptr;
		TextureRect *outside_warning = nullptr;
	};

	// The list of properties that can be painted onto tiles.
	struct PalettePanel {
		ScrollContainer *scroll = nullptr;
		VBoxContainer *editor_host = nullptr;
		Label *title = nullptr;
		Button *dropdown = nullptr;
		Popup *popup = nullptr;
		Tree *tree = nullptr;
	};

	struct ContextMenus {
		PopupMenu *base_tile = nullptr;
		PopupMenu *empty_cell = nullptr;
		PopupMenu *alternative = nullptr;
		Vector2i coords;
		int alternative_id = TileSetSource::INVALID_TILE_ALTERNATIVE;
	};

	struct LayerEditorSpec;

	[[nodiscard]] static Vector3i _no_hovered_alternative() {
		return Vector3i(TileSetSource::INVALID_ATLAS_COORDS.x, TileSetSource::INVALID_ATLAS_COORDS.y, TileSetSource::INVALID_TILE_ALTERNATIVE);
	}

	bool read_only = false;
	bool needs_refresh = false;

	Ref<TileSet> edited_set;
	TileSetAtlasSource *edited_source = nullptr;
	int edited_source_id = TileSet::INVALID_SOURCE;
	Ref<Texture2D> watched_texture;
	RBSet<TileSelection> selected_tiles;

	ToolWidgets tools;
	PalettePanel palette;
	ContextMenus menus;
	DragState drag;

	EditorInspector *tile_inspector = nullptr;
	Label *no_tile_label = nullptr;
	EditorInspector *source_inspector = nullptr;
	Ref<AtlasTileProxyObject> tile_proxy;
	Ref<TileSetAtlasSourceProxyObject> source_proxy;
	String selected_property;

	String current_property;
	HashMap<String, TileDataEditor *> data_editors;
	TileDataEditor *active_data_editor = nullptr;

	TileAtlasView *atlas_view = nullptr;
	Label *help_label = nullptr;
	OverlayPair atlas_overlay;
	OverlayPair alternatives_overlay;
	Ref<Texture2D> handle_icon;
	Ref<Texture2D> handle_icon_disabled;
	Vector2i hovered_cell = TileSetSource::INVALID_ATLAS_COORDS;
	Vector3i hovered_alternative = _no_hovered_alternative();

	AcceptDialog *confirm_auto_create = nullptr;
	Vector<Ref<TileSetAtlasSource>> pending_auto_create;

	[[nodiscard]] bool _paint_active() const;
	[[nodiscard]] bool _select_active() const;
	[[nodiscard]] bool _setup_active() const;
	[[nodiscard]] bool _tile_is_selected(const Vector2i &in_tile, int in_alternative) const;

	// Building the widgets.
	Button *_make_tool_button(const char *in_text);
	void _build_tool_row(VBoxContainer *in_column);
	void _build_tile_inspector(VBoxContainer *in_column);
	void _build_palette(VBoxContainer *in_column);
	void _build_source_inspector(VBoxContainer *in_column);
	void _build_settings_row(VBoxContainer *in_column);
	void _build_atlas_panel(VBoxContainer *in_column);
	void _build_atlas_overlays();
	void _build_alternatives_overlays();
	void _build_popup_menus();
	void _build_confirm_dialog();
	void _describe_inspector_properties();
	void _apply_editor_theme();
	void _refresh_if_set_changed();
	void _detach_data_toolbars();

	// Keeping the panels in step.
	void _refresh_all();
	void _refresh_selection_views();
	void _queue_redraw_all();
	void _update_tile_id_label();
	void _update_source_inspector();
	void _update_fix_selected_and_hovered_tiles();
	void _update_atlas_source_inspector();
	void _update_tile_inspector();
	void _update_current_tile_data_editor();
	void _update_atlas_view();
	void _update_toolbar();
	void _update_buttons();
	void _update_help_text();
	void _update_alternative_buttons();
	void _update_source_texture();
	void _check_outside_tiles();

	// The list of tile data editors.
	void _update_tile_data_editors();
	TreeItem *_add_tile_data_editor_group(TreeItem *in_root, const char *in_text, const Color &in_color);
	TreeItem *_add_tile_data_editor(TreeItem *in_parent, const String &in_property, const String &in_previously_selected, const String &in_text = String());
	void _register_data_editor(const String &in_key, TileDataEditor *in_editor);
	void _drop_data_editors_from(const char *in_key_format, int in_first);
	void _update_layer_editors(TreeItem *in_group, const String &in_previously_selected, const Color &in_hint_color, const LayerEditorSpec &in_spec);
	void _update_custom_data_editors(TreeItem *in_group, const String &in_previously_selected, const Color &in_hint_color);
	void _add_hint_item(TreeItem *in_group, const char *in_text, const char *in_tooltip, const Color &in_color);
	void _attach_data_editors();
	void _tile_data_editor_dropdown_button_draw();
	void _tile_data_editor_dropdown_button_pressed();
	void _tile_data_editors_tree_selected();
	void _inspector_property_selected(const String &in_property);

	// Pointer input on the atlas.
	void _tile_atlas_control_gui_input(const Ref<InputEvent> &in_event);
	void _tile_atlas_control_mouse_exited();
	void _tile_atlas_view_transform_changed();
	void _on_atlas_motion();
	void _on_atlas_button(const Ref<InputEventMouseButton> &in_button);
	void _begin_drag(Gesture in_gesture, const Vector2 &in_pos);
	void _press_with_setup_tool(const Ref<InputEventMouseButton> &in_button, const Vector2 &in_pos);
	void _press_with_erase(const Ref<InputEventMouseButton> &in_button, const Vector2 &in_pos);
	void _press_with_create(const Ref<InputEventMouseButton> &in_button, const Vector2 &in_pos);
	void _press_with_select_tool(const Ref<InputEventMouseButton> &in_button, const Vector2 &in_pos);
	bool _try_begin_resize(const Vector2 &in_pos);
	void _drag_big_tile();
	void _drag_create_tiles();
	void _drag_remove_tiles();
	void _drag_move_tile();
	void _drag_resize_tile();
	void _select_dragged_tile(const Vector2i &in_coords);
	[[nodiscard]] Vector<Point2i> _cells_along_drag() const;
	[[nodiscard]] bool _tile_fits_at(const Vector2i &in_coords, const Vector2i &in_size, const Vector2i &in_tile) const;
	[[nodiscard]] TileAtlasRules::HandleLayout _handle_layout(const Vector2i &in_tile) const;
	[[nodiscard]] Vector2i _get_drag_offset_tile_coords(const Vector2i &in_offset_arg) const;
	[[nodiscard]] Rect2i _dragged_cells() const;

	// Finishing a drag.
	void _end_dragging();
	void _commit_created_tiles();
	void _commit_big_tile();
	void _commit_removed_tiles();
	void _commit_rect_create();
	void _commit_rect_remove();
	void _commit_tile_reshape(const String &in_title);
	void _commit_rect_select(const Vector2i &in_from, const Vector2i &in_to);
	void _open_context_menu();

	// Drawing.
	void _tile_atlas_control_draw();
	void _tile_atlas_control_unscaled_draw();
	void _tile_alternatives_control_draw();
	void _tile_alternatives_control_unscaled_draw();
	void _draw_selected_base_tiles();
	void _draw_resize_handles();
	void _draw_drag_preview();
	void _draw_hovered_cell();
	void _outline_area_tiles(const Color &in_color);
	void _outline_empty_area_cells();
	void _outline_tile_frames(const Vector2i &in_coords, const Color &in_first, const Color &in_rest);
	void _draw_data_over_tile(Control *in_scaled_overlay, Control *in_canvas, const Vector2 &in_center, const TileSelection &in_tile, bool in_selected);

	// The alternatives column and the menus.
	void _tile_alternatives_control_gui_input(const Ref<InputEvent> &in_event);
	void _tile_alternatives_control_mouse_exited();
	void _tile_alternatives_create_button_pressed(const Vector2i &in_atlas_coords);
	void _pick_alternative_at(const Vector2 &in_pos);
	void _menu_option(int in_option);
	void _delete_selected_tiles();
	void _create_menu_tile();
	void _create_alternatives_for_selection();
	void _set_selection_from_array(const Array &in_selection);
	Array _get_selection_as_array();

	// Tools in the advanced menu.
	void _auto_create_tiles();
	void _auto_remove_tiles();
	void _cancel_auto_create_tiles();
	void _create_tiles_in_opaque_regions(const Ref<TileSetAtlasSource> &in_atlas);
	void _cleanup_outside_tiles();

	// Reacting to the edited objects.
	void _tile_set_changed();
	void _tile_proxy_object_changed(const String &in_what);
	void _atlas_source_proxy_object_changed(const String &in_what, const Ref<TileSetAtlasSourceProxyObject> &in_object);
	void _undo_redo_inspector_callback(Object *in_undo_redo, Object *in_edited, const String &in_property, const Variant &in_new_value);
};
