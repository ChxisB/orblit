/**************************************************************************/
/*  tile_data_editors.h                                                   */

#pragma once

#include "tile_atlas_view.h"
#include "tile_polygon_math.h"

#include "editor/inspector/editor_properties.h"
#include "scene/ui/box_container.h"

class Label;
class MenuButton;
class SpinBox;
class EditorUndoRedoManager;

class TileDataEditor : public VBoxContainer {
	ORBLIT_CLASS(TileDataEditor, VBoxContainer);

private:
	void _tile_set_changed_deferred_update();
	void _tile_set_changed_plan_update();
	bool _tile_set_changed_update_needed = false;

protected:
	TileData *_get_tile_data(TileMapCell in_cell);
	virtual void _tile_set_changed() {}
	Ref<TileSet> tile_set;

	static void register_members();

public:
	// Draws the value of the edited property over a tile.
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) {}
	virtual void forward_draw_over_atlas(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) {}
	virtual void forward_draw_over_alternatives(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) {}

	// Mouse input that paints values.
	virtual void forward_painting_alternatives_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, const Ref<InputEvent> &in_event) {}
	virtual void forward_painting_atlas_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, const Ref<InputEvent> &in_event) {}

	virtual Control *get_toolbar() { return nullptr; }
	void set_tile_set(Ref<TileSet> in_tile_set);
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
	// The polygons, and the one that is being drawn.
	LocalVector<Vector<Point2>> polygons;
	Vector<Point2> in_creation_polygon;
	Color polygon_color = Color(1.0, 0.0, 0.0);
	bool multiple_polygon_mode = false;
	Ref<TileSet> tile_set;
	bool use_undo_redo = true;
	bool initializing = true;

	// The tile that is drawn behind the polygons.
	int background_alternative_id;
	Vector2i background_atlas_coords;
	Ref<TileSetAtlasSource> background_atlas_source;

	// What the pointer is over.
	Vector2 hovered_segment_point;
	int hovered_segment_index = -1;
	int hovered_point_index = -1;
	int hovered_polygon_index = -1;

	enum DragType {
		DRAG_TYPE_NONE,
		DRAG_TYPE_PAN,
		DRAG_TYPE_CREATE_POINT,
		DRAG_TYPE_DRAG_POINT,
	};
	DragType drag_type = DRAG_TYPE_NONE;
	PackedVector2Array drag_old_polygon;
	Vector2 drag_last_pos;
	int drag_polygon_index = 0;
	int drag_point_index = 0;

	enum Snap {
		SNAP_NONE,
		SNAP_HALF_PIXEL,
		SNAP_GRID,
	};
	SpinBox *snap_subdivision = nullptr;
	MenuButton *button_pixel_snap = nullptr;
	int current_snap_option = SNAP_HALF_PIXEL;

	// The view with its zoom and pan.
	Panel *panel = nullptr;
	Control *base_control = nullptr;
	EditorZoomWidget *editor_zoom_widget = nullptr;
	Button *button_center_view = nullptr;
	Vector2 panning;

	// The toolbar.
	HBoxContainer *toolbar = nullptr;
	Ref<ButtonGroup> tools_button_group;
	MenuButton *button_advanced_menu = nullptr;
	Button *button_delete = nullptr;
	Button *button_edit = nullptr;
	Button *button_create = nullptr;
	Button *button_expand = nullptr;

	enum AdvancedMenuOption {
		FLIP_VERTICALLY,
		FLIP_HORIZONTALLY,
		ROTATE_LEFT,
		ROTATE_RIGHT,
		CLEAR_TILE,
		RESET_TO_DEFAULT_TILE,
	};

	void _base_control_draw();
	void _zoom_changed();
	void _advanced_menu_item_pressed(int in_item_pressed);
	void _center_view();
	void _base_control_gui_input(Ref<InputEvent> in_event);
	void _set_snap_option(int in_index);
	void _store_snap_options();
	void _toggle_expand(bool in_expand);

	// Drawing.
	Transform2D _view_transform() const;
	Rect2 _draw_tile_background(const TileData *in_tile_data, const Rect2 &in_region);
	void _draw_snap_grid(const Rect2 &in_area, const Size2 &in_tile_size);
	void _draw_polygons();
	void _draw_handles(const Transform2D &in_xform, const Point2 &in_creation_point);

	// Picking and snapping, in the screen space of `in_xform`.
	Point2 _snapped_position(const Point2 &in_point) const;
	TilePolygonMath::Hit _vertex_near(const Point2 &in_position, const Transform2D &in_xform) const;
	TilePolygonMath::Hit _edge_point_near(const Point2 &in_position, const Transform2D &in_xform) const;

	// Mouse handling.
	bool _drag_motion(const Point2 &in_position, const Transform2D &in_xform);
	void _mouse_button(const Ref<InputEventMouseButton> &in_event, const Transform2D &in_xform, EditorUndoRedoManager *in_undo_redo);
	void _press_left(const Point2 &in_position, const Transform2D &in_xform, EditorUndoRedoManager *in_undo_redo);
	void _release_left(const Point2 &in_position, const Transform2D &in_xform, EditorUndoRedoManager *in_undo_redo);
	void _press_right(const Point2 &in_position, const Transform2D &in_xform, EditorUndoRedoManager *in_undo_redo);
	void _start_pan(const Point2 &in_position);
	void _begin_point_drag(int in_polygon, int in_point);
	void _close_creation_polygon(EditorUndoRedoManager *in_undo_redo);
	bool _remove_vertex_at(const Point2 &in_position, const Transform2D &in_xform, EditorUndoRedoManager *in_undo_redo);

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
	HBoxContainer *toolbar = heap_new(HBoxContainer);
	Button *picker_button = nullptr;

	EditorProperty *property_editor = nullptr;
	Label *label = nullptr;
	Ref<Texture2D> tile_bool_unchecked;
	Ref<Texture2D> tile_bool_checked;

	// A paint stroke in progress, and the cells that it changed.
	enum DragType {
		DRAG_TYPE_NONE = 0,
		DRAG_TYPE_PAINT_RECT,
		DRAG_TYPE_PAINT,
	};
	Variant drag_painted_value;
	HashMap<TileMapCell, Variant, TileMapCell> drag_modified;
	Vector2 drag_last_pos;
	Vector2 drag_start_pos;
	DragType drag_type = DRAG_TYPE_NONE;

	void _property_value_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field);

	void _begin_painting(DragType in_type);
	void _paint_cell(TileSetAtlasSource *in_source, const Vector2i &in_coords, int in_alternative);
	void _commit_painting(TileSetAtlasSource *in_source, bool in_execute);
	void _press_in_atlas(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Ref<InputEventMouseButton> &in_event);
	void _release_in_atlas(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Ref<InputEventMouseButton> &in_event);

protected:
	DummyObject *dummy_object = heap_new(DummyObject);

	Variant::Type property_type;
	String property;
	StringName type;
	void _notification(int in_what);

	virtual Variant _get_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile);
	virtual void _set_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile, const Variant &in_value);
	virtual Variant _get_painted_value();
	virtual void _set_painted_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile);
	virtual void _setup_undo_redo_action(TileSetAtlasSource *in_tile_set_atlas_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value);

public:
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) override;
	virtual void forward_draw_over_alternatives(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) override;
	virtual void forward_draw_over_atlas(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) override;
	virtual void forward_painting_alternatives_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, const Ref<InputEvent> &in_event) override;
	virtual void forward_painting_atlas_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, const Ref<InputEvent> &in_event) override;
	virtual Control *get_toolbar() override { return toolbar; }

	TileDataDefaultEditor();
	~TileDataDefaultEditor();

	Variant::Type get_property_type();
	void setup_property_editor(Variant::Type in_type_arg, const String &in_property, const String &in_label = "", const Variant &in_default_value = Variant());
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

	virtual Variant _get_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) override;
	virtual void _set_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile, const Variant &in_value) override;
	virtual Variant _get_painted_value() override;
	virtual void _set_painted_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) override;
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
	void _add_property_editor(Variant::Type in_type, const StringName &in_name, const String &in_label);

	virtual Variant _get_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) override;
	virtual void _set_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile, const Variant &in_value) override;
	virtual Variant _get_painted_value() override;
	virtual void _set_painted_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) override;
	virtual void _setup_undo_redo_action(TileSetAtlasSource *in_tile_set_atlas_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value) override;

protected:
	virtual void _tile_set_changed() override;

	void _notification(int in_what);

public:
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) override;

	TileDataCollisionEditor();
	~TileDataCollisionEditor();

	void set_physics_layer(int in_physics_layer) { physics_layer = in_physics_layer; }
};

class TileDataTerrainsEditor : public TileDataEditor {
	ORBLIT_CLASS(TileDataTerrainsEditor, TileDataEditor);

private:
	HBoxContainer *toolbar = heap_new(HBoxContainer);
	Button *picker_button = nullptr;

	// The two selectors for the terrain set and the terrain.
	Label *label = nullptr;
	DummyObject *dummy_object = heap_new(DummyObject);
	EditorPropertyEnum *terrain_property_editor = nullptr;
	EditorPropertyEnum *terrain_set_property_editor = nullptr;

	// A paint stroke in progress, and the cells that it changed.
	enum DragType {
		DRAG_TYPE_NONE = 0,
		DRAG_TYPE_PAINT_TERRAIN_BITS,
		DRAG_TYPE_PAINT_TERRAIN_BITS_RECT,
		DRAG_TYPE_PAINT_TERRAIN_SET,
		DRAG_TYPE_PAINT_TERRAIN_SET_RECT,
	};
	Variant drag_painted_value;
	HashMap<TileMapCell, Variant, TileMapCell> drag_modified;
	Vector2 drag_last_pos;
	Vector2 drag_start_pos;
	DragType drag_type = DRAG_TYPE_NONE;

	void _property_value_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field);

	void _update_terrain_selector();

	void _draw_dimmed_tile(CanvasItem *in_canvas_item, const Transform2D &in_transform, const Rect2i &in_region, const TileData *in_tile_data);
	void _draw_hovered_tile(CanvasItem *in_canvas_item, const Transform2D &in_transform, const Vector2i &in_mouse, int in_terrain_set, const Vector2i &in_centre, bool in_matches);
	void _draw_bits_rect(TileAtlasView *in_view, TileSetAtlasSource *in_source, CanvasItem *in_canvas_item, const Transform2D &in_transform);

	void _pick_terrain(TileData *in_tile_data, const Point2 &in_tile_point);
	void _begin_drag(DragType in_type, const Variant &in_painted_value);
	void _remember_tile(const TileMapCell &in_cell, TileData *in_tile_data);
	void _commit_bits_rect(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Point2 &in_position);
	void _commit_terrain_bits_paint(TileSetAtlasSource *in_source);

	// Mouse handling on the atlas, and then on the alternative tiles.
	void _atlas_press(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Ref<InputEventMouseButton> &in_event);
	void _atlas_motion(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Point2 &in_position);
	void _atlas_release(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Point2 &in_position);
	void _alternatives_press(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Ref<InputEventMouseButton> &in_event);
	void _alternatives_motion(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Point2 &in_position);
	void _alternatives_release(TileSetAtlasSource *in_source);

protected:
	virtual void _tile_set_changed() override;

	void _notification(int in_what);

public:
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) override;
	virtual void forward_draw_over_alternatives(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) override;
	virtual void forward_draw_over_atlas(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) override;
	virtual void forward_painting_alternatives_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, const Ref<InputEvent> &in_event) override;
	virtual void forward_painting_atlas_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_atlas_source, const Ref<InputEvent> &in_event) override;
	virtual Control *get_toolbar() override { return toolbar; }

	~TileDataTerrainsEditor();
	TileDataTerrainsEditor();
};

class TileDataNavigationEditor : public TileDataDefaultEditor {
	ORBLIT_CLASS(TileDataNavigationEditor, TileDataDefaultEditor);

private:
	GenericTilePolygonEditor *polygon_editor = nullptr;
	PackedVector2Array navigation_polygon;
	int navigation_layer = -1;

	void _polygon_changed(const PackedVector2Array &in_polygon);

	virtual Variant _get_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) override;
	virtual void _set_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile, const Variant &in_value) override;
	virtual Variant _get_painted_value() override;
	virtual void _set_painted_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) override;
	virtual void _setup_undo_redo_action(TileSetAtlasSource *in_tile_set_atlas_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value) override;

protected:
	virtual void _tile_set_changed() override;

	void _notification(int in_what);

public:
	virtual void draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected = false) override;

	void set_navigation_layer(int in_navigation_layer) { navigation_layer = in_navigation_layer; }

	TileDataNavigationEditor();
};
