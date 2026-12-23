/**************************************************************************/
/*  tile_data_editors.h                                                   */

#pragma once

#include "tile_atlas_view.h"

#include "editor/inspector/editor_properties.h"
#include "scene/ui/box_container.h"

class Label;
class MenuButton;
class SpinBox;
class EditorUndoRedoManager;

class TileDataEditor : public VBoxContainer {
	ORBLIT_CLASS(TileDataEditor, VBoxContainer);

private:
	bool _tile_set_changed_update_needed = false;
	void _tile_set_changed_plan_update();
	void _tile_set_changed_deferred_update();

protected:
	Ref<TileSet> tile_set;
	TileData *_get_tile_data(TileMapCell in_cell);
	virtual void _tile_set_changed() {}

	static void register_members();

public:
	void set_tile_set(Ref<TileSet> in_tile_set);

	// Input to handle painting.
	virtual Control *get_toolbar() { return nullptr; }
	virtual void forward_draw_over_atlas(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) {}
	virtual void forward_draw_over_alternatives(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) {}
	virtual void forward_painting_atlas_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, const Ref<InputEvent> &in_event) {}
	virtual void forward_painting_alternatives_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, const Ref<InputEvent> &in_event) {}

	// Used to draw the tile data property value over a tile.
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) {}
};

class DummyObject : public Object {
	ORBLIT_CLASS(DummyObject, Object)
private:
	HashMap<String, Variant> properties;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;

public:
	bool has_dummy_property(const StringName &in_name_arg);
	void add_dummy_property(const StringName &in_name_arg);
	void remove_dummy_property(const StringName &in_name_arg);
	void clear_dummy_properties();
};

class GenericTilePolygonEditor : public VBoxContainer {
	ORBLIT_CLASS(GenericTilePolygonEditor, VBoxContainer);

private:
	Ref<TileSet> tile_set;
	LocalVector<Vector<Point2>> polygons;
	bool multiple_polygon_mode = false;

	bool use_undo_redo = true;

	// UI
	int hovered_polygon_index = -1;
	int hovered_point_index = -1;
	int hovered_segment_index = -1;
	Vector2 hovered_segment_point;

	enum DragType {
		DRAG_TYPE_NONE,
		DRAG_TYPE_DRAG_POINT,
		DRAG_TYPE_CREATE_POINT,
		DRAG_TYPE_PAN,
	};
	DragType drag_type = DRAG_TYPE_NONE;
	int drag_polygon_index = 0;
	int drag_point_index = 0;
	Vector2 drag_last_pos;
	PackedVector2Array drag_old_polygon;

	HBoxContainer *toolbar = nullptr;
	Ref<ButtonGroup> tools_button_group;
	Button *button_expand = nullptr;
	Button *button_create = nullptr;
	Button *button_edit = nullptr;
	Button *button_delete = nullptr;
	MenuButton *button_advanced_menu = nullptr;

	enum Snap {
		SNAP_NONE,
		SNAP_HALF_PIXEL,
		SNAP_GRID,
	};
	int current_snap_option = SNAP_HALF_PIXEL;
	MenuButton *button_pixel_snap = nullptr;
	SpinBox *snap_subdivision = nullptr;

	Vector<Point2> in_creation_polygon;

	Panel *panel = nullptr;
	Control *base_control = nullptr;
	EditorZoomWidget *editor_zoom_widget = nullptr;
	Button *button_center_view = nullptr;
	Vector2 panning;
	bool initializing = true;

	Ref<TileSetAtlasSource> background_atlas_source;
	Vector2i background_atlas_coords;
	int background_alternative_id;

	Color polygon_color = Color(1.0, 0.0, 0.0);

	enum AdvancedMenuOption {
		RESET_TO_DEFAULT_TILE,
		CLEAR_TILE,
		ROTATE_RIGHT,
		ROTATE_LEFT,
		FLIP_HORIZONTALLY,
		FLIP_VERTICALLY,
	};

	void _base_control_draw();
	void _zoom_changed();
	void _advanced_menu_item_pressed(int in_item_pressed);
	void _center_view();
	void _base_control_gui_input(Ref<InputEvent> in_event);
	void _set_snap_option(int in_index);
	void _store_snap_options();
	void _toggle_expand(bool in_expand);

	void _snap_to_tile_shape(Point2 &out_point, float &out_current_snapped_dist, float in_snap_dist);
	void _snap_point(Point2 &out_point);
	void _grab_polygon_point(Vector2 in_pos_arg, const Transform2D &in_polygon_xform, int &out_polygon_index, int &out_point_index);
	void _grab_polygon_segment_point(Vector2 in_pos_arg, const Transform2D &in_polygon_xform, int &out_polygon_index, int &out_segment_index, Vector2 &out_point);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_use_undo_redo(bool in_use_undo_redo);

	void set_tile_set(Ref<TileSet> in_tile_set);
	void set_background_tile(const TileSetAtlasSource *in_atlas_source, const Vector2 &in_atlas_coords, int in_alternative_id);

	int get_polygon_count();
	int add_polygon(const Vector<Point2> &in_polygon, int in_index = -1);
	void remove_polygon(int in_index);
	void clear_polygons();
	void set_polygon(int in_polygon_index, const Vector<Point2> &in_polygon);
	Vector<Point2> get_polygon(int in_polygon_index);

	void set_polygons_color(Color in_color);
	void set_multiple_polygon_mode(bool in_multiple_polygon_mode);

	GenericTilePolygonEditor();
};

class TileDataDefaultEditor : public TileDataEditor {
	ORBLIT_CLASS(TileDataDefaultEditor, TileDataEditor);

private:
	// Toolbar
	HBoxContainer *toolbar = heap_new(HBoxContainer);
	Button *picker_button = nullptr;

	// UI
	Ref<Texture2D> tile_bool_checked;
	Ref<Texture2D> tile_bool_unchecked;
	Label *label = nullptr;

	EditorProperty *property_editor = nullptr;

	// Painting state.
	enum DragType {
		DRAG_TYPE_NONE = 0,
		DRAG_TYPE_PAINT,
		DRAG_TYPE_PAINT_RECT,
	};
	DragType drag_type = DRAG_TYPE_NONE;
	Vector2 drag_start_pos;
	Vector2 drag_last_pos;
	HashMap<TileMapCell, Variant, TileMapCell> drag_modified;
	Variant drag_painted_value;

	void _property_value_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field);

protected:
	DummyObject *dummy_object = heap_new(DummyObject);

	StringName type;
	String property;
	Variant::Type property_type;
	void _notification(int in_what);

	virtual Variant _get_painted_value();
	virtual void _set_painted_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile);
	virtual void _set_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile, const Variant &in_value);
	virtual Variant _get_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile);
	virtual void _setup_undo_redo_action(TileSetAtlasSource *in_tile_set_atlas_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value);

public:
	virtual Control *get_toolbar() override { return toolbar; }
	virtual void forward_draw_over_atlas(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) override;
	virtual void forward_draw_over_alternatives(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) override;
	virtual void forward_painting_atlas_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, const Ref<InputEvent> &in_event) override;
	virtual void forward_painting_alternatives_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, const Ref<InputEvent> &in_event) override;
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) override;

	void setup_property_editor(Variant::Type in_type_arg, const String &in_property, const String &in_label = "", const Variant &in_default_value = Variant());
	Variant::Type get_property_type();

	TileDataDefaultEditor();
	~TileDataDefaultEditor();
};

class TileDataTextureOriginEditor : public TileDataDefaultEditor {
	ORBLIT_CLASS(TileDataTextureOriginEditor, TileDataDefaultEditor);

public:
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) override;
};

class TileDataPositionEditor : public TileDataDefaultEditor {
	ORBLIT_CLASS(TileDataPositionEditor, TileDataDefaultEditor);

public:
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) override;
};

class TileDataYSortEditor : public TileDataDefaultEditor {
	ORBLIT_CLASS(TileDataYSortEditor, TileDataDefaultEditor);

public:
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) override;
};

class TileDataOcclusionShapeEditor : public TileDataDefaultEditor {
	ORBLIT_CLASS(TileDataOcclusionShapeEditor, TileDataDefaultEditor);

private:
	int occlusion_layer = -1;

	// UI
	GenericTilePolygonEditor *polygon_editor = nullptr;

	void _polygon_changed(const PackedVector2Array &in_polygon);

	virtual Variant _get_painted_value() override;
	virtual void _set_painted_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) override;
	virtual void _set_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile, const Variant &in_value) override;
	virtual Variant _get_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) override;
	virtual void _setup_undo_redo_action(TileSetAtlasSource *in_tile_set_atlas_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value) override;

protected:
	virtual void _tile_set_changed() override;

	void _notification(int in_what);

public:
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) override;

	void set_occlusion_layer(int in_occlusion_layer) { occlusion_layer = in_occlusion_layer; }

	TileDataOcclusionShapeEditor();
};

class TileDataCollisionEditor : public TileDataDefaultEditor {
	ORBLIT_CLASS(TileDataCollisionEditor, TileDataDefaultEditor);

	int physics_layer = -1;

	// UI
	GenericTilePolygonEditor *polygon_editor = nullptr;
	DummyObject *dummy_object = heap_new(DummyObject);
	HashMap<StringName, EditorProperty *> property_editors;

	void _property_value_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field);
	void _property_selected(const StringName &in_path, int in_focusable);
	void _polygons_changed();

	virtual Variant _get_painted_value() override;
	virtual void _set_painted_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) override;
	virtual void _set_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile, const Variant &in_value) override;
	virtual Variant _get_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) override;
	virtual void _setup_undo_redo_action(TileSetAtlasSource *in_tile_set_atlas_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value) override;

protected:
	virtual void _tile_set_changed() override;

	void _notification(int in_what);

public:
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) override;

	void set_physics_layer(int in_physics_layer) { physics_layer = in_physics_layer; }

	TileDataCollisionEditor();
	~TileDataCollisionEditor();
};

class TileDataTerrainsEditor : public TileDataEditor {
	ORBLIT_CLASS(TileDataTerrainsEditor, TileDataEditor);

private:
	// Toolbar
	HBoxContainer *toolbar = heap_new(HBoxContainer);
	Button *picker_button = nullptr;

	// Painting state.
	enum DragType {
		DRAG_TYPE_NONE = 0,
		DRAG_TYPE_PAINT_TERRAIN_SET,
		DRAG_TYPE_PAINT_TERRAIN_SET_RECT,
		DRAG_TYPE_PAINT_TERRAIN_BITS,
		DRAG_TYPE_PAINT_TERRAIN_BITS_RECT,
	};
	DragType drag_type = DRAG_TYPE_NONE;
	Vector2 drag_start_pos;
	Vector2 drag_last_pos;
	HashMap<TileMapCell, Variant, TileMapCell> drag_modified;
	Variant drag_painted_value;

	// UI
	Label *label = nullptr;
	DummyObject *dummy_object = heap_new(DummyObject);
	EditorPropertyEnum *terrain_set_property_editor = nullptr;
	EditorPropertyEnum *terrain_property_editor = nullptr;

	void _property_value_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field);

	void _update_terrain_selector();

protected:
	virtual void _tile_set_changed() override;

	void _notification(int in_what);

public:
	virtual Control *get_toolbar() override { return toolbar; }
	virtual void forward_draw_over_atlas(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) override;
	virtual void forward_draw_over_alternatives(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) override;
	virtual void forward_painting_atlas_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, const Ref<InputEvent> &in_event) override;
	virtual void forward_painting_alternatives_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, const Ref<InputEvent> &in_event) override;
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) override;

	TileDataTerrainsEditor();
	~TileDataTerrainsEditor();
};

class TileDataNavigationEditor : public TileDataDefaultEditor {
	ORBLIT_CLASS(TileDataNavigationEditor, TileDataDefaultEditor);

private:
	int navigation_layer = -1;
	PackedVector2Array navigation_polygon;

	// UI
	GenericTilePolygonEditor *polygon_editor = nullptr;

	void _polygon_changed(const PackedVector2Array &in_polygon);

	virtual Variant _get_painted_value() override;
	virtual void _set_painted_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) override;
	virtual void _set_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile, const Variant &in_value) override;
	virtual Variant _get_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) override;
	virtual void _setup_undo_redo_action(TileSetAtlasSource *in_tile_set_atlas_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value) override;

protected:
	virtual void _tile_set_changed() override;

	void _notification(int in_what);

public:
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) override;

	void set_navigation_layer(int in_navigation_layer) { navigation_layer = in_navigation_layer; }

	TileDataNavigationEditor();
};
