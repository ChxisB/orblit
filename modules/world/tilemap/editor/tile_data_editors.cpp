/**************************************************************************/
/*  tile_data_editors.cpp                                                 */

#include "tile_data_editors.h"

#include "tile_editor_support.h"
#include "tile_set_editor.h"

#include "core/math/geometry_planar.h"
#include "core/object/callable_mp.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_properties.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/label.h"

void TileDataEditor::_tile_set_changed_plan_update() {
	_tile_set_changed_update_needed = true;
	member_callable(this, &TileDataEditor::_tile_set_changed_deferred_update).call_deferred();
}

void TileDataEditor::_tile_set_changed_deferred_update() {
	if (!_tile_set_changed_update_needed) {
		return;
	}
	_tile_set_changed();
	_tile_set_changed_update_needed = false;
}

TileData *TileDataEditor::_get_tile_data(TileMapCell in_cell) {
	RETURN_VALUE_IF(tile_set.is_null(), nullptr);
	RETURN_VALUE_IF(!tile_set->has_source(in_cell.source_id), nullptr);

	TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(*tile_set->get_source(in_cell.source_id));
	if (!atlas_source) {
		return nullptr;
	}
	const Vector2i coords = in_cell.get_atlas_coords();
	if (!atlas_source->has_tile(coords)) {
		return nullptr;
	}
	if (!atlas_source->has_alternative_tile(coords, in_cell.alternative_tile)) {
		return nullptr;
	}
	return atlas_source->get_tile_data(coords, in_cell.alternative_tile);
}

void TileDataEditor::register_members() {
	ADD_SIGNAL(MethodInfo("needs_redraw"));
}

void TileDataEditor::set_tile_set(Ref<TileSet> in_tile_set) {
	const Callable on_change = member_callable(this, &TileDataEditor::_tile_set_changed_plan_update);
	if (tile_set.is_valid()) {
		tile_set->disconnect_changed(on_change);
	}
	tile_set = in_tile_set;
	if (tile_set.is_valid()) {
		tile_set->connect_changed(on_change);
	}
	_tile_set_changed_plan_update();
}

bool DummyObject::_set(const StringName &in_name_arg, const Variant &in_value) {
	Variant *slot = properties.getptr(in_name_arg);
	if (!slot) {
		return false;
	}
	*slot = in_value;
	return true;
}

bool DummyObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const Variant *slot = properties.getptr(in_name_arg);
	if (!slot) {
		return false;
	}
	out_ret = *slot;
	return true;
}

bool DummyObject::has_dummy_property(const StringName &in_name_arg) {
	return properties.has(in_name_arg);
}

void DummyObject::add_dummy_property(const StringName &in_name_arg) {
	RETURN_IF(properties.has(in_name_arg));
	properties.insert(in_name_arg, Variant());
}

void DummyObject::remove_dummy_property(const StringName &in_name_arg) {
	RETURN_IF(!properties.has(in_name_arg));
	properties.erase(in_name_arg);
}

void DummyObject::clear_dummy_properties() {
	properties.clear();
}

void TileDataDefaultEditor::_property_value_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field) {
	RETURN_IF_NULL(dummy_object);
	dummy_object->set(in_property, in_value);
	emit_signal(CACHED_NAME("needs_redraw"));
}

Variant TileDataDefaultEditor::_get_painted_value() {
	RETURN_VALUE_IF_NULL(dummy_object, Variant());
	return dummy_object->get(property);
}

void TileDataDefaultEditor::_set_painted_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) {
	TileData *tile_data = in_tile_set_atlas_source->get_tile_data(in_coords, in_alternative_tile);
	RETURN_IF_NULL(tile_data);
	dummy_object->set(property, tile_data->get(property));
	if (property_editor) {
		property_editor->update_property();
	}
}

void TileDataDefaultEditor::_set_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile, const Variant &in_value) {
	TileData *tile_data = in_tile_set_atlas_source->get_tile_data(in_coords, in_alternative_tile);
	RETURN_IF_NULL(tile_data);
	tile_data->set(property, in_value);
}

Variant TileDataDefaultEditor::_get_value(TileSetAtlasSource *in_tile_set_atlas_source, Vector2 in_coords, int in_alternative_tile) {
	TileData *tile_data = in_tile_set_atlas_source->get_tile_data(in_coords, in_alternative_tile);
	RETURN_VALUE_IF_NULL(tile_data, Variant());
	return tile_data->get(property);
}

void TileDataDefaultEditor::_setup_undo_redo_action(TileSetAtlasSource *in_tile_set_atlas_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value) {
	TileEditorSupport::add_property_undo(in_tile_set_atlas_source, in_previous_values, in_new_value, property);
}

void TileDataDefaultEditor::_begin_painting(DragType in_type) {
	drag_type = in_type;
	drag_modified.clear();
	drag_painted_value = _get_painted_value();
}

void TileDataDefaultEditor::_paint_cell(TileSetAtlasSource *in_source, const Vector2i &in_coords, int in_alternative) {
	const TileMapCell cell = TileEditorSupport::atlas_cell(in_coords, in_alternative);
	if (!drag_modified.has(cell)) {
		drag_modified[cell] = _get_value(in_source, in_coords, in_alternative);
	}
	_set_value(in_source, in_coords, in_alternative, drag_painted_value);
}

void TileDataDefaultEditor::_commit_painting(TileSetAtlasSource *in_source, bool in_execute) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Painting Tiles Property"));
	_setup_undo_redo_action(in_source, drag_modified, drag_painted_value);
	undo_redo->commit_action(in_execute);
	drag_type = DRAG_TYPE_NONE;
}

void TileDataDefaultEditor::_press_in_atlas(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Ref<InputEventMouseButton> &in_event) {
	const Point2 position = in_event->get_position();
	const bool control = in_event->is_command_or_control_pressed();
	const bool shift = in_event->is_shift_pressed();
	const Vector2i coords = in_source->get_tile_at_coords(in_view->get_atlas_tile_coords_at_pos(position, true));
	const bool on_tile = coords != TileSetSource::INVALID_ATLAS_COORDS;

	if (picker_button->is_pressed() || (control && !shift)) {
		if (on_tile) {
			_set_painted_value(in_source, coords, 0);
			picker_button->set_pressed(false);
		}
	} else if (control && shift) {
		_begin_painting(DRAG_TYPE_PAINT_RECT);
		drag_start_pos = position;
	} else {
		_begin_painting(DRAG_TYPE_PAINT);
		if (on_tile) {
			_paint_cell(in_source, coords, 0);
		}
		drag_last_pos = position;
	}
}

void TileDataDefaultEditor::_release_in_atlas(TileAtlasView *in_view, TileSetAtlasSource *in_source, const Ref<InputEventMouseButton> &in_event) {
	if (drag_type == DRAG_TYPE_PAINT_RECT) {
		const Rect2i rect = TileEditorSupport::dragged_rect(in_view, drag_start_pos, in_event->get_position());
		drag_modified.clear();
		for (const TileMapCell &cell : TileEditorSupport::cells_in_rect(in_source, rect, [](const Vector2i &) { return true; })) {
			drag_modified[cell] = _get_value(in_source, cell.get_atlas_coords(), 0);
		}
		_commit_painting(in_source, true);
	} else if (drag_type == DRAG_TYPE_PAINT) {
		_commit_painting(in_source, false);
	}
}

void TileDataDefaultEditor::forward_draw_over_atlas(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_set_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) {
	if (drag_type == DRAG_TYPE_PAINT_RECT) {
		TileEditorSupport::draw_rect_selection(in_canvas_item, in_transform, in_tile_atlas_view, in_tile_set_atlas_source, drag_start_pos);
	}
}

void TileDataDefaultEditor::forward_draw_over_alternatives(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_set_atlas_source, CanvasItem *in_canvas_item, Transform2D in_transform) {
}

void TileDataDefaultEditor::forward_painting_atlas_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_set_atlas_source, const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid() && drag_type == DRAG_TYPE_PAINT) {
		const Vector2i from = in_tile_atlas_view->get_atlas_tile_coords_at_pos(drag_last_pos, true);
		const Vector2i to = in_tile_atlas_view->get_atlas_tile_coords_at_pos(motion->get_position(), true);
		for (const Vector2i &step : Geometry2D::bresenham_line(from, to)) {
			const Vector2i coords = in_tile_set_atlas_source->get_tile_at_coords(step);
			if (coords != TileSetSource::INVALID_ATLAS_COORDS) {
				_paint_cell(in_tile_set_atlas_source, coords, 0);
			}
		}
		drag_last_pos = motion->get_position();
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_null() || button->get_button_index() != MouseButton::LEFT) {
		return;
	}
	if (button->is_pressed()) {
		_press_in_atlas(in_tile_atlas_view, in_tile_set_atlas_source, button);
	} else {
		_release_in_atlas(in_tile_atlas_view, in_tile_set_atlas_source, button);
	}
}

void TileDataDefaultEditor::forward_painting_alternatives_gui_input(TileAtlasView *in_tile_atlas_view, TileSetAtlasSource *in_tile_set_atlas_source, const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid() && drag_type == DRAG_TYPE_PAINT) {
		const TileEditorSupport::AlternativeAt hit = TileEditorSupport::alternative_at(in_tile_atlas_view, motion->get_position());
		if (hit.coords != TileSetSource::INVALID_ATLAS_COORDS) {
			_paint_cell(in_tile_set_atlas_source, hit.coords, hit.alternative);
		}
		drag_last_pos = motion->get_position();
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_null() || button->get_button_index() != MouseButton::LEFT) {
		return;
	}
	if (!button->is_pressed()) {
		// A release always records an action, even for a press that was never painted.
		_commit_painting(in_tile_set_atlas_source, false);
		return;
	}

	const Point2 position = button->get_position();
	const TileEditorSupport::AlternativeAt hit = TileEditorSupport::alternative_at(in_tile_atlas_view, position);
	const bool on_tile = hit.coords != TileSetSource::INVALID_ATLAS_COORDS;
	if (picker_button->is_pressed()) {
		if (on_tile) {
			_set_painted_value(in_tile_set_atlas_source, hit.coords, hit.alternative);
			picker_button->set_pressed(false);
		}
		return;
	}
	_begin_painting(DRAG_TYPE_PAINT);
	if (on_tile) {
		_paint_cell(in_tile_set_atlas_source, hit.coords, hit.alternative);
	}
	drag_last_pos = position;
}

namespace {

// The text a tile shows for a property value. Floats and vectors are cut to two digits, as tiles have little room.
String tile_value_text(const Variant &in_value) {
	switch (in_value.get_type()) {
		case Variant::FLOAT:
			return vformat("%.2f", in_value);
		case Variant::VECTOR2:
		case Variant::VECTOR3:
		case Variant::VECTOR4:
			return vformat("%.2v", in_value);
		default:
			return in_value.stringify();
	}
}

bool values_match(const Variant &in_first, const Variant &in_second) {
	const bool both_float = in_first.get_type() == Variant::FLOAT && in_second.get_type() == Variant::FLOAT;
	return both_float ? Math::is_equal_approx(float(in_first), float(in_second)) : in_first == in_second;
}

} // namespace

void TileDataDefaultEditor::draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected) {
	TileData *tile_data = _get_tile_data(in_cell);
	RETURN_IF_NULL(tile_data);

	bool valid;
	const Variant value = tile_data->get(property, &valid);
	if (!valid) {
		return;
	}

	const Vector2 texture_origin = tile_data->get_texture_origin();
	const Variant::Type value_type = value.get_type();
	if (value_type == Variant::BOOL || value_type == Variant::COLOR) {
		const int size = MIN(tile_set->get_tile_size().x, tile_set->get_tile_size().y) / 3;
		const Rect2 rect = in_transform.xform(Rect2(Vector2(-size / 2, -size / 2) - texture_origin, Vector2(size, size)));
		if (value_type == Variant::COLOR) {
			in_canvas_item->draw_rect(rect, value);
		} else {
			in_canvas_item->draw_texture_rect((bool)value ? tile_bool_checked : tile_bool_unchecked, rect);
		}
		return;
	}

	// A value that equals the painted one is dimmed, so the odd ones out stand out.
	Color color(1, 1, 1);
	if (in_selected) {
		color = TileEditorSupport::selection_color();
		color.set_v(0.9);
	} else if (is_visible_in_stage() && values_match(_get_painted_value(), value)) {
		color = Color(0.7, 0.7, 0.7);
	}
	TileEditorSupport::draw_tile_label(in_canvas_item, in_transform.xform(-texture_origin), tile_value_text(value), color, { 3, 4 });
}

void TileDataDefaultEditor::setup_property_editor(Variant::Type in_type_arg, const String &in_property, const String &in_label, const Variant &in_default_value) {
	RETURN_IF_MSG(!property.is_empty(), "Cannot setup TileDataDefaultEditor twice");
	property = in_property;
	property_type = in_type_arg;

	if (property_editor) {
		property_editor->queue_destroy();
	}

	// The dummy object starts at the given value, or else at the default of the type.
	dummy_object->add_dummy_property(in_property);
	Variant initial_value = in_default_value;
	if (initial_value == Variant()) {
		Callable::CallError error;
		Variant::construct(in_type_arg, initial_value, nullptr, 0, error);
	}
	dummy_object->set(in_property, initial_value);

	property_editor = EditorInspectorDefaultPlugin::get_editor_for_property(dummy_object, in_type_arg, in_property, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT);
	property_editor->set_object_and_property(dummy_object, in_property);
	const String shown_name = EditorPropertyNameProcessor::get_singleton()->process_name(in_property, EditorPropertyNameProcessor::get_default_inspector_style(), in_property);
	property_editor->set_label(in_label.is_empty() ? shown_name : in_label);
	property_editor->connect("property_changed", member_callable(this, &TileDataDefaultEditor::_property_value_changed).unbind(1));
	property_editor->set_tooltip_text(in_property);
	property_editor->update_property();
	add_child(property_editor);
}

void TileDataDefaultEditor::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	picker_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ColorPick")));
	tile_bool_checked = get_editor_theme_icon(CACHED_NAME("TileChecked"));
	tile_bool_unchecked = get_editor_theme_icon(CACHED_NAME("TileUnchecked"));
}

Variant::Type TileDataDefaultEditor::get_property_type() {
	return property_type;
}

TileDataDefaultEditor::TileDataDefaultEditor() {
	label = heap_new(Label);
	label->set_text(TTR("Painting:"));
	label->set_theme_type_variation("HeaderSmall");
	add_child(label);

	picker_button = heap_new(Button);
	picker_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	picker_button->set_toggle_mode(true);
	picker_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/picker"));
	toolbar->add_child(picker_button);
}

TileDataDefaultEditor::~TileDataDefaultEditor() {
	toolbar->queue_destroy();
	heap_delete(dummy_object);
}

void TileDataTextureOriginEditor::draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected) {
	TileData *tile_data = _get_tile_data(in_cell);
	RETURN_IF_NULL(tile_data);

	const Vector2i tile_size = tile_set->get_tile_size();
	const Color color = TileEditorSupport::marker_color(in_selected);
	TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(*tile_set->get_source(in_cell.source_id));

	const Vector2i coords = in_cell.get_atlas_coords();
	if (atlas_source->is_rect_in_tile_texture_region(coords, in_cell.alternative_tile, Rect2(Vector2(-tile_size) / 2, tile_size))) {
		tile_set->draw_tile_shape(in_canvas_item, in_transform.scaled_local(tile_size), color);
	}

	if (atlas_source->is_position_in_tile_texture_region(coords, in_cell.alternative_tile, Vector2())) {
		TileEditorSupport::draw_position_icon(in_canvas_item, in_transform, Vector2(), color);
		return;
	}
	const Vector2 texture_origin = tile_data->get_texture_origin();
	TileEditorSupport::draw_tile_label(in_canvas_item, in_transform.xform(-texture_origin), vformat("%s", texture_origin), color, { 1, 2 });
}

void TileDataPositionEditor::draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected) {
	TileData *tile_data = _get_tile_data(in_cell);
	RETURN_IF_NULL(tile_data);

	bool valid;
	const Variant value = tile_data->get(property, &valid);
	if (!valid) {
		return;
	}
	RETURN_IF(value.get_type() != Variant::VECTOR2I && value.get_type() != Variant::VECTOR2);

	TileEditorSupport::draw_position_icon(in_canvas_item, in_transform, Vector2(value), TileEditorSupport::marker_color(in_selected));
}

void TileDataYSortEditor::draw_over_tile(CanvasItem *in_canvas_item, Transform2D in_transform, TileMapCell in_cell, bool in_selected) {
	TileData *tile_data = _get_tile_data(in_cell);
	RETURN_IF_NULL(tile_data);

	const Color color = TileEditorSupport::marker_color(in_selected);
	const Vector2 sort_origin(0, tile_data->get_y_sort_origin());
	TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(*tile_set->get_source(in_cell.source_id));
	if (atlas_source->is_position_in_tile_texture_region(in_cell.get_atlas_coords(), in_cell.alternative_tile, sort_origin)) {
		TileEditorSupport::draw_position_icon(in_canvas_item, in_transform, sort_origin, color);
		return;
	}
	TileEditorSupport::draw_tile_label(in_canvas_item, in_transform.xform(-Vector2(tile_data->get_texture_origin())), vformat("%s", tile_data->get_y_sort_origin()), color, { 1, 2 });
}
