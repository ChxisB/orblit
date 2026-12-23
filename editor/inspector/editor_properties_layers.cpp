/**************************************************************************/
/*  editor_properties_layers.cpp                                          */

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_property_rules.h"
#include "editor/settings/project_settings_editor.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/font.h"
#include "scene/ui/box_container.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/texture_button.h"

namespace {

// Where the names of a layer kind live in the project settings, and how the grid is cut up.
struct LayersSpec {
	const char *settings_group;
	int group_size;
	int count;
};

// Indexed by EditorPropertyLayers::LayerType.
const LayersSpec layers_specs[] = {
	{ "layer_names/planar_physics", 4, 32 },
	{ "layer_names/planar_render", 5, 20 },
	{ "layer_names/planar_navigation", 4, 32 },
	{ "layer_names/spatial_physics", 4, 32 },
	{ "layer_names/spatial_render", 5, 20 },
	{ "layer_names/spatial_navigation", 4, 32 },
	{ "layer_names/avoidance", 4, 32 },
};

String layers_setting_path(const String &in_group, int in_index) {
	return in_group + vformat("/layer_%d", in_index + 1);
}

// The name is saved as a project setting key part, so path and key separators are out.
bool layers_name_is_valid(const String &in_name) {
	return !in_name.contains_char('/') && !in_name.contains_char('\\') && !in_name.contains_char(':');
}

// Layers without a saved name are shown as "Layer N".
String layers_display_name(const EditorPropertyLayers *in_owner, int in_index) {
	const String saved = in_owner->get_layer_name(in_index);
	return saved.is_empty() ? vformat(TTR("Layer %d"), in_index + 1) : saved;
}

} //namespace

// EditorPropertyLayersGrid

EditorPropertyLayersGrid::EditorPropertyLayersGrid() {
	rename_dialog = heap_new(ConfirmationDialog);
	rename_dialog_text = heap_new(LineEdit);
	VBoxContainer *dialog_column = heap_new(VBoxContainer);
	dialog_column->add_margin_child(TTR("Name:"), rename_dialog_text);
	rename_dialog->add_child(dialog_column);
	rename_dialog->set_ok_button_text(TTR("Rename"));
	add_child(rename_dialog);
	rename_dialog->register_text_enter(rename_dialog_text);
	rename_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &EditorPropertyLayersGrid::_rename_operation_confirm));

	layer_rename = heap_new(PopupMenu);
	layer_rename->add_item(TTR("Rename Layer"), 0);
	layer_rename->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyLayersGrid::_rename_pressed));
	add_child(layer_rename);
}

void EditorPropertyLayersGrid::_rename_pressed(int in_menu) {
	RETURN_IF_BAD_INDEX(renamed_layer_index, names.size());
	const String current_name = names[renamed_layer_index];
	rename_dialog->set_title(vformat(TTR("Renaming Layer %d:"), renamed_layer_index + 1));
	rename_dialog_text->set_text(current_name);
	// An empty name falls back to "Layer N", and the placeholder says so.
	rename_dialog_text->set_placeholder(vformat(TTR("Layer %d"), renamed_layer_index + 1));
	rename_dialog_text->select(0, current_name.length());
	rename_dialog->popup_centered(Size2(300, 80) * EDSCALE);
	rename_dialog_text->grab_focus();
}

void EditorPropertyLayersGrid::_rename_operation_confirm() {
	const String new_name = rename_dialog_text->get_text().strip_edges();
	if (!layers_name_is_valid(new_name)) {
		EditorNode::get_singleton()->show_warning(TTR("Name contains invalid characters."));
		return;
	}

	names.set(renamed_layer_index, new_name);
	tooltips.set(renamed_layer_index, new_name + "\n" + vformat(TTR("Bit %d, Value %d"), renamed_layer_index, 1u << renamed_layer_index));
	emit_signal(CACHED_NAME("rename_confirmed"), renamed_layer_index, new_name);
}

Size2 EditorPropertyLayersGrid::get_grid_size() const {
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	return Vector2(0, font->get_height(font_size) * 3);
}

void EditorPropertyLayersGrid::set_read_only(bool in_read_only) {
	read_only = in_read_only;
}

Size2 EditorPropertyLayersGrid::get_minimum_size() const {
	Size2 min_size = get_grid_size();
	if (expanded) {
		const int cell = (min_size.height * 80 / 100) / 2;
		min_size.y += expansion_rows * (2 * (cell + 1) + 3);
	}
	return min_size;
}

String EditorPropertyLayersGrid::get_tooltip(const Point2 &in_pos_arg) const {
	const int shown = MIN(flag_rects.size(), tooltips.size());
	for (int i = 0; i < shown; i++) {
		if (flag_rects[i].has_point(in_pos_arg)) {
			return tooltips[i];
		}
	}
	return String();
}

uint32_t EditorPropertyLayersGrid::_find_cell_at(const Vector2 &in_position) const {
	for (int i = 0; i < flag_rects.size(); i++) {
		if (flag_rects[i].has_point(in_position)) {
			return i;
		}
	}
	return HOVERED_INDEX_NONE;
}

void EditorPropertyLayersGrid::_set_expand_hovered(bool in_hovered) {
	if (expand_hovered != in_hovered) {
		expand_hovered = in_hovered;
		queue_redraw();
	}
}

void EditorPropertyLayersGrid::_clear_hovered_cell() {
	if (hovered_index != HOVERED_INDEX_NONE) {
		hovered_index = HOVERED_INDEX_NONE;
		queue_redraw();
	}
}

void EditorPropertyLayersGrid::_update_hovered(const Vector2 &in_position) {
	_set_expand_hovered(expand_rect.has_point(in_position));

	const uint32_t cell = expand_hovered ? HOVERED_INDEX_NONE : _find_cell_at(in_position);
	if (cell == HOVERED_INDEX_NONE) {
		_clear_hovered_cell();
		return;
	}
	// The cell is redrawn on every move, so the hover highlight never lags behind the pointer.
	hovered_index = cell;
	queue_redraw();
}

void EditorPropertyLayersGrid::_on_hover_exit() {
	_set_expand_hovered(false);
	_clear_hovered_cell();
	dragging = false;
}

void EditorPropertyLayersGrid::_update_flag(bool in_replace_arg) {
	if (hovered_index != HOVERED_INDEX_NONE) {
		// The hovered cell decides, so the result always matches what the pointer shows.
		value = EditorPropertyRules::toggle_layer_cell(value, hovered_index, in_replace_arg);
		emit_signal(CACHED_NAME("flag_changed"), value);
		queue_redraw();
	} else if (expand_hovered) {
		expanded = !expanded;
		queue_redraw();
		update_minimum_size();
	}
}

void EditorPropertyLayersGrid::_on_mouse_motion(const Vector2 &in_position) {
	_update_hovered(in_position);
	if (!dragging || hovered_index == HOVERED_INDEX_NONE) {
		return;
	}
	// A drag paints every cell it crosses with the state of the first one.
	const bool cell_is_set = value & (1u << hovered_index);
	if (cell_is_set != dragging_value_to_set) {
		value ^= 1u << hovered_index;
		emit_signal(CACHED_NAME("flag_changed"), value);
		queue_redraw();
	}
}

void EditorPropertyLayersGrid::_on_mouse_button(const Ref<InputEventMouseButton> &in_event) {
	const MouseButton button = in_event->get_button_index();
	if (button == MouseButton::LEFT) {
		if (!in_event->is_pressed()) {
			dragging = false;
			return;
		}
		_update_hovered(in_event->get_position());
		const bool replace_mode = in_event->is_command_or_control_pressed();
		_update_flag(replace_mode);
		if (!replace_mode && hovered_index != HOVERED_INDEX_NONE) {
			dragging_value_to_set = bool(value & (1u << hovered_index));
			dragging = true;
		}
	} else if (button == MouseButton::RIGHT && in_event->is_pressed() && hovered_index != HOVERED_INDEX_NONE) {
		renamed_layer_index = hovered_index;
		layer_rename->set_position(get_screen_position() + in_event->get_position());
		layer_rename->reset_size();
		layer_rename->popup();
	}
}

void EditorPropertyLayersGrid::gui_input(const Ref<InputEvent> &in_ev) {
	if (read_only) {
		return;
	}

	const Ref<InputEventMouseMotion> motion = in_ev;
	if (motion.is_valid()) {
		_on_mouse_motion(motion->get_position());
		return;
	}

	const Ref<InputEventMouseButton> button = in_ev;
	if (button.is_valid()) {
		_on_mouse_button(button);
	}
}

void EditorPropertyLayersGrid::_draw_cells(const EditorPropertyRules::LayersGridLayout &in_layout) {
	Color fill = get_theme_color(read_only ? CACHED_NAME("highlight_disabled_color") : CACHED_NAME("highlight_color"), EditorStringName(Editor));

	Color text_off = get_theme_color(read_only ? CACHED_NAME("font_disabled_color") : SCENE_NAME(font_color), EditorStringName(Editor));
	text_off.a *= 0.5;
	Color text_on = get_theme_color(read_only ? CACHED_NAME("font_disabled_color") : CACHED_NAME("font_hover_color"), EditorStringName(Editor));
	text_on.a *= 0.7;

	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));

	for (int i = 0; i < in_layout.cells.size(); i++) {
		const Rect2 &cell = in_layout.cells[i];
		const bool on = value & (1u << uint32_t(i));

		fill.a = on ? 0.6 : 0.2;
		if (uint32_t(i) == hovered_index) {
			fill.a += 0.15;
		}
		draw_rect(cell, fill);
		draw_string(font, cell.position + Vector2(0, cell.size.y * 0.75), itos(i + 1), HORIZONTAL_ALIGNMENT_CENTER, cell.size.x, font_size, on ? text_on : text_off);
	}
}

void EditorPropertyLayersGrid::_draw_expand_arrow(const Point2 &in_anchor) {
	const Ref<Texture2D> arrow = get_theme_icon(CACHED_NAME("arrow"), CACHED_NAME("Tree"));
	RETURN_IF(arrow.is_null());

	Color arrow_color = get_theme_color(CACHED_NAME("highlight_color"), EditorStringName(Editor));
	arrow_color.a = expand_hovered ? 1.0 : 0.6;

	Rect2 arrow_rect(Point2(in_anchor.x + 2.0, in_anchor.y - arrow->get_height()), arrow->get_size());
	expand_rect = arrow_rect;
	if (expanded) {
		arrow_rect.size.y *= -1.0; // A flipped arrow tells that the grid can be folded again.
	}
	arrow->draw_rect(get_canvas_item(), arrow_rect, false, arrow_color);
}

void EditorPropertyLayersGrid::_draw_grid() {
	Size2 grid_size = get_grid_size();
	grid_size.x = get_size().x;

	const int previous_rows = expansion_rows;
	const EditorPropertyRules::LayersGridLayout layout = EditorPropertyRules::layout_layers_grid(grid_size, layer_group_size, layer_count, expanded);
	flag_rects = layout.cells;
	expansion_rows = layout.expansion_rows;
	_draw_cells(layout);

	if (expansion_rows != previous_rows && expanded) {
		update_minimum_size();
	}

	// Every cell fits, so there is nothing to expand.
	if (expansion_rows == 0 && layout.laid_out == layer_count) {
		return;
	}
	_draw_expand_arrow(layout.arrow_position);
}

void EditorPropertyLayersGrid::_notification(int in_what) {
	if (in_what == NOTIFICATION_DRAW) {
		_draw_grid();
	} else if (in_what == NOTIFICATION_MOUSE_EXIT) {
		_on_hover_exit();
	}
}

void EditorPropertyLayersGrid::set_flag(uint32_t p_flag) {
	value = p_flag;
	queue_redraw();
}

void EditorPropertyLayersGrid::register_members() {
	ADD_SIGNAL(MethodInfo("flag_changed", PropertyInfo(Variant::INT, "flag")));
	ADD_SIGNAL(MethodInfo("rename_confirmed", PropertyInfo(Variant::INT, "layer_id"), PropertyInfo(Variant::STRING, "new_name")));
}

// EditorPropertyLayers

EditorPropertyLayers::EditorPropertyLayers() {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_clip_contents(true);
	add_child(row);

	grid = heap_new(EditorPropertyLayersGrid);
	grid->set_h_size_flags(SIZE_EXPAND_FILL);
	grid->connect("flag_changed", member_callable(this, &EditorPropertyLayers::_grid_changed));
	grid->connect("rename_confirmed", member_callable(this, &EditorPropertyLayers::set_layer_name));
	row->add_child(grid);

	button = heap_new(TextureButton);
	button->set_toggle_mode(true);
	button->set_stretch_mode(TextureButton::STRETCH_KEEP_CENTERED);
	button->set_accessibility_name(TTRC("Layers"));
	button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyLayers::_button_pressed));
	row->add_child(button);
	set_bottom_editor(row);

	layers = heap_new(PopupMenu);
	layers->set_hide_on_checkable_item_selection(false);
	layers->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	add_child(layers);
	layers->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyLayers::_menu_pressed));
	layers->connect("popup_hide", member_callable((BaseButton *)button, &BaseButton::set_pressed).bind(false));
	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &EditorPropertyLayers::_refresh_names));
}

void EditorPropertyLayers::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	const Ref<Texture2D> highlighted = get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl"));
	button->set_texture_normal(highlighted);
	button->set_texture_pressed(highlighted);
	button->set_texture_disabled(get_editor_theme_icon(CACHED_NAME("GuiTabMenu")));
}

void EditorPropertyLayers::_set_read_only(bool in_read_only) {
	button->set_disabled(in_read_only);
	grid->set_read_only(in_read_only);
}

void EditorPropertyLayers::_grid_changed(uint32_t in_grid) {
	emit_changed(get_edited_property(), in_grid);
}

void EditorPropertyLayers::update_property() {
	const uint32_t mask = get_edited_property_value();
	grid->set_flag(mask);
}

void EditorPropertyLayers::setup(LayerType in_layer_type) {
	layer_type = in_layer_type;
	const LayersSpec &spec = layers_specs[in_layer_type];
	basename = spec.settings_group;

	Vector<String> names;
	Vector<String> tooltips;
	for (int i = 0; i < spec.count; i++) {
		const String name = layers_display_name(this, i);
		names.push_back(name);
		tooltips.push_back(vformat("%s\n%s", name, vformat(TTR("Bit %d, value %d"), i, 1u << i)));
	}

	grid->names = names;
	grid->tooltips = tooltips;
	grid->layer_group_size = spec.group_size;
	grid->layer_count = spec.count;
}

void EditorPropertyLayers::set_layer_name(int in_index, const String &in_name_arg) {
	const String setting_path = layers_setting_path(basename, in_index);
	if (ProjectSettings::get_singleton()->has_setting(setting_path)) {
		ProjectSettings::get_singleton()->set(setting_path, in_name_arg);
		ProjectSettings::get_singleton()->save();
	}
}

String EditorPropertyLayers::get_layer_name(int in_index) const {
	const String setting_path = layers_setting_path(basename, in_index);
	if (ProjectSettings::get_singleton()->has_setting(setting_path)) {
		return GET_PROJECT_SETTING(setting_path);
	}
	return String();
}

void EditorPropertyLayers::_fill_layer_menu() {
	layers->clear();
	int named_layers = 0;
	for (uint32_t i = 0; i < grid->layer_count; i++) {
		const String name = get_layer_name(i);
		if (!name.is_empty()) {
			layers->add_check_item(name, i);
			layers->set_item_checked(layers->get_item_index(i), grid->value & (1u << i));
			named_layers++;
		}
	}

	if (named_layers == 0) {
		layers->add_item(TTR("No Named Layers"));
		layers->set_item_disabled(0, true);
	}
	layers->add_separator();
	layers->add_icon_item(get_editor_theme_icon("Edit"), TTR("Edit Layer Names"), grid->layer_count);
}

void EditorPropertyLayers::_button_pressed() {
	_fill_layer_menu();

	layers->reset_size();
	// The menu opens to the left of the button so it stays inside the inspector.
	layers->set_position(button->get_screen_rect().position - Vector2(layers->get_contents_minimum_size().x, 0));
	layers->popup();
}

void EditorPropertyLayers::_menu_pressed(int in_menu) {
	if (uint32_t(in_menu) == grid->layer_count) {
		ProjectSettingsEditor::get_singleton()->popup_project_settings(true);
		ProjectSettingsEditor::get_singleton()->set_general_page(basename);
		return;
	}

	grid->value ^= 1u << in_menu;
	grid->queue_redraw();
	layers->set_item_checked(layers->get_item_index(in_menu), grid->value & (1u << in_menu));
	_grid_changed(grid->value);
}

void EditorPropertyLayers::_refresh_names() {
	setup(layer_type);
}
