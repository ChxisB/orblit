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
#include "editor/widgets/ui_build_helpers.h"
#include "scene/resources/font.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup.h"
#include "scene/ui/popup_menu.h"

namespace {

constexpr int LAYER_DOT = 32;
constexpr int LAYER_DOT_GAP = 8;
constexpr int LAYER_CHIP_DISC = 20;
constexpr int LAYER_CHIP_GAP = 4;
// The row names this many layers and counts the rest.
constexpr int LAYER_CHIPS = 4;

// Where the names of a layer kind live in the project settings, how the discs
// are cut up and what the picker says about them.
struct LayersSpec {
	const char *settings_group;
	int group_size;
	int count;
	const char *hint;
};

// Indexed by EditorPropertyLayers::LayerType.
const LayersSpec layers_specs[] = {
	{ "layer_names/planar_physics", 4, 32, TTRC("Things only touch where one looks for a layer the other is on.") },
	{ "layer_names/planar_render", 5, 20, TTRC("Cameras and lights only use things on layers they share.") },
	{ "layer_names/planar_navigation", 4, 32, TTRC("A path only uses regions on layers it shares.") },
	{ "layer_names/spatial_physics", 4, 32, TTRC("Things only touch where one looks for a layer the other is on.") },
	{ "layer_names/spatial_render", 5, 20, TTRC("Cameras and lights only use things on layers they share.") },
	{ "layer_names/spatial_navigation", 4, 32, TTRC("A path only uses regions on layers it shares.") },
	{ "layer_names/avoidance", 4, 32, TTRC("Agents only steer round agents on layers they avoid.") },
};

String layers_setting_path(const String &in_group, int in_index) {
	return in_group + vformat("/layer_%d", in_index + 1);
}

// The name is saved as a project setting key part, so path and key separators are out.
bool layers_name_is_valid(const String &in_name) {
	return !in_name.contains_char('/') && !in_name.contains_char('\\') && !in_name.contains_char(':');
}

// The first layer is the one everything starts on.
String layers_unnamed(int in_index) {
	return in_index == 0 ? String(TTR("Default")) : vformat(TTR("Layer %d"), in_index + 1);
}

String layers_display_name(const String &in_group, int in_index) {
	const String setting = layers_setting_path(in_group, in_index);
	String name;
	if (ProjectSettings::get_singleton()->has_setting(setting)) {
		name = GET_PROJECT_SETTING(setting);
	}
	return name.is_empty() ? layers_unnamed(in_index) : name;
}

struct LayerDisc {
	Point2 center;
	real_t radius = 0;
	int number = 0;
	bool on = false;
	bool lit = false;
};

void layers_draw_disc(Control *in_canvas, const LayerDisc &in_disc) {
	const StringName type = CACHED_NAME("EditorLayerDisc");
	Color fill = in_canvas->get_theme_color(in_disc.on ? CACHED_NAME("on_fill") : CACHED_NAME("off_fill"), type);
	if (in_disc.lit) {
		fill = fill.lightened(0.15);
	}
	in_canvas->draw_circle(in_disc.center, in_disc.radius, fill, true, -1.0, true);

	const Ref<Font> font = in_canvas->get_theme_font(SCENE_NAME(font), CACHED_NAME("Button"));
	const int font_size = in_canvas->get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Button"));
	const Point2 at(in_disc.center.x - in_disc.radius, in_disc.center.y + (font->get_ascent(font_size) - font->get_descent(font_size)) / 2);
	const Color color = in_canvas->get_theme_color(in_disc.on ? CACHED_NAME("on_text") : CACHED_NAME("off_text"), type);
	in_canvas->draw_string(font, at.round(), itos(in_disc.number), HORIZONTAL_ALIGNMENT_CENTER, in_disc.radius * 2, font_size, color);
}

Label *layers_add_note(Control *in_column) {
	Label *note = add_new_child<Label>(in_column);
	note->set_theme_type_variation(CACHED_NAME("EditorLayerNote"));
	note->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	return note;
}

void layers_add_action(Control *in_row, const String &in_text, const Callable &in_pressed) {
	Button *action = add_new_child<Button>(in_row);
	action->set_text(in_text);
	action->connect(SCENE_NAME(pressed), in_pressed);
}

} //namespace

// A layer that is on: its number on a disc, then its name.
class EditorLayerChip final : public Button {
	ORBLIT_CLASS(EditorLayerChip, Button);

	int number = 0;

protected:
	void _notification(int in_what) {
		if (in_what == NOTIFICATION_DRAW) {
			const real_t radius = EDSCALE_RND(LAYER_CHIP_DISC) / 2.0;
			const real_t from_edge = get_theme_stylebox(CoreStringName(normal))->get_margin(SIDE_LEFT) + radius;
			layers_draw_disc(this, { Point2(is_layout_rtl() ? get_size().x - from_edge : from_edge, get_size().y / 2), radius, number, true });
		}
	}

public:
	// The disc takes its room beside the name, which is aligned away from it.
	virtual Size2 get_minimum_size() const override {
		Size2 size = Button::get_minimum_size();
		size.x += EDSCALE_RND(LAYER_CHIP_DISC + LAYER_CHIP_GAP);
		size.y = MAX(size.y, EDSCALE_RND(LAYER_CHIP_DISC + LAYER_CHIP_GAP * 2));
		return size;
	}

	EditorLayerChip(int in_layer, const String &in_name) :
			number(in_layer + 1) {
		set_text(in_name);
		set_text_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
		set_theme_type_variation(CACHED_NAME("LayerChip"));
		set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	}
};

// EditorPropertyLayersGrid

EditorPropertyLayersGrid::EditorPropertyLayersGrid() {
	layer_rename = heap_new(PopupMenu);
	layer_rename->add_item(TTR("Rename Layer"), 0);
	layer_rename->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyLayersGrid::_rename_pressed));
	add_child(layer_rename);
	set_focus_mode(FOCUS_ALL);
}

void EditorPropertyLayersGrid::_rename_pressed(int in_menu) {
	emit_signal(CACHED_NAME("rename_requested"), renamed_layer_index);
}

// Discs run in rows of two groups.
int EditorPropertyLayersGrid::_get_dots_per_row() const {
	return MAX(1, layer_group_size * 2);
}

Rect2 EditorPropertyLayersGrid::get_dot_rect(int in_layer) const {
	const real_t side = EDSCALE_RND(LAYER_DOT);
	const real_t step = side + EDSCALE_RND(LAYER_DOT_GAP);
	real_t x = (in_layer % _get_dots_per_row()) * step;
	if (is_layout_rtl()) {
		x = get_size().x - x - side;
	}
	return Rect2(x, (in_layer / _get_dots_per_row()) * step, side, side);
}

uint32_t EditorPropertyLayersGrid::_get_dot_at(const Point2 &in_position) const {
	for (uint32_t i = 0; i < layer_count; i++) {
		if (get_dot_rect(i).has_point(in_position)) {
			return i;
		}
	}
	return HOVERED_INDEX_NONE;
}

void EditorPropertyLayersGrid::set_read_only(bool in_read_only) {
	read_only = in_read_only;
	set_modulate(Color(1, 1, 1, read_only ? 0.5 : 1.0));
}

Size2 EditorPropertyLayersGrid::get_minimum_size() const {
	if (layer_count == 0) {
		return Size2();
	}
	const int rows = (layer_count + _get_dots_per_row() - 1) / _get_dots_per_row();
	const real_t gap = EDSCALE_RND(LAYER_DOT_GAP);
	return Size2(_get_dots_per_row(), rows) * (EDSCALE_RND(LAYER_DOT) + gap) - Size2(gap, gap);
}

String EditorPropertyLayersGrid::get_tooltip(const Point2 &in_pos_arg) const {
	const uint32_t layer = _get_dot_at(in_pos_arg);
	return layer < uint32_t(tooltips.size()) ? tooltips[layer] : String();
}

void EditorPropertyLayersGrid::_update_hovered(const Point2 &in_position) {
	const uint32_t layer = _get_dot_at(in_position);
	if (layer == hovered_index) {
		return;
	}
	hovered_index = layer;
	if (layer != HOVERED_INDEX_NONE) {
		cursor_index = layer;
	}
	queue_redraw();
}

void EditorPropertyLayersGrid::_on_hover_exit() {
	if (hovered_index != HOVERED_INDEX_NONE) {
		hovered_index = HOVERED_INDEX_NONE;
		queue_redraw();
	}
	dragging = false;
}

void EditorPropertyLayersGrid::_update_flag(bool in_replace_arg) {
	if (hovered_index == HOVERED_INDEX_NONE) {
		return;
	}
	// The hovered disc decides, so the result always matches what the pointer shows.
	value = EditorPropertyRules::toggle_layer_cell(value, hovered_index, in_replace_arg);
	emit_signal(CACHED_NAME("flag_changed"), value);
	queue_redraw();
}

// How far an arrow press moves the cursor. Zero for any other event.
int EditorPropertyLayersGrid::_get_key_step(const Ref<InputEvent> &in_event) const {
	const int forward = is_layout_rtl() ? -1 : 1;
	if (in_event->is_action_pressed(CACHED_NAME("ui_right"), true)) {
		return forward;
	}
	if (in_event->is_action_pressed(CACHED_NAME("ui_left"), true)) {
		return -forward;
	}
	if (in_event->is_action_pressed(CACHED_NAME("ui_down"), true)) {
		return _get_dots_per_row();
	}
	return in_event->is_action_pressed(CACHED_NAME("ui_up"), true) ? -_get_dots_per_row() : 0;
}

// Arrows move the cursor and accept toggles the disc under it. An arrow that
// would leave the discs is left to move the focus on.
bool EditorPropertyLayersGrid::_key_input(const Ref<InputEvent> &in_event) {
	const bool accept = in_event->is_action_pressed(CACHED_NAME("ui_accept"));
	const int step = _get_key_step(in_event);
	const int to = int(cursor_index) + step;
	if ((!accept && step == 0) || to < 0 || to >= int(layer_count)) {
		return false;
	}
	cursor_index = to;
	hovered_index = to;
	if (accept) {
		const Ref<InputEventWithModifiers> held = in_event;
		_update_flag(held.is_valid() && held->is_command_or_control_pressed());
	}
	_describe_cursor();
	queue_redraw();
	return true;
}

// A screen reader reads the layer under the cursor and whether it is on.
void EditorPropertyLayersGrid::_describe_cursor() {
	if (cursor_index >= uint32_t(tooltips.size())) {
		return;
	}
	const bool on = value & (1u << cursor_index);
	set_accessibility_name(vformat(on ? TTR("%s, on") : TTR("%s, off"), tooltips[cursor_index].get_slicec('\n', 0)));
}

void EditorPropertyLayersGrid::_on_mouse_motion(const Vector2 &in_position) {
	_update_hovered(in_position);
	if (!dragging || hovered_index == HOVERED_INDEX_NONE) {
		return;
	}
	// A drag paints every disc it crosses with the state of the first one.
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
	} else if (button == MouseButton::RIGHT && in_event->is_pressed()) {
		_update_hovered(in_event->get_position());
		if (hovered_index != HOVERED_INDEX_NONE) {
			renamed_layer_index = hovered_index;
			layer_rename->set_position(get_screen_position() + in_event->get_position());
			layer_rename->reset_size();
			layer_rename->popup();
		}
	}
}

void EditorPropertyLayersGrid::gui_input(const Ref<InputEvent> &in_ev) {
	if (read_only) {
		return;
	}
	if (_key_input(in_ev)) {
		accept_event();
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

void EditorPropertyLayersGrid::_draw_dots() {
	for (uint32_t i = 0; i < layer_count; i++) {
		const Rect2 rect = get_dot_rect(i);
		layers_draw_disc(this, { rect.get_center(), rect.size.x / 2, int(i + 1), bool(value & (1u << i)), i == hovered_index });
		if (i == cursor_index && has_focus(true)) {
			draw_arc(rect.get_center(), rect.size.x / 2 + EDSCALE_RND(2), 0, Math::TAU, 32, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)), EDSCALE_RND(2), true);
		}
	}
}

void EditorPropertyLayersGrid::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			_draw_dots();
		} break;
		// A keyboard user needs to see where they start.
		case NOTIFICATION_FOCUS_ENTER: {
			if (has_focus(true)) {
				_describe_cursor();
			}
		} break;
		case NOTIFICATION_MOUSE_EXIT: {
			_on_hover_exit();
		} break;
	}
}

void EditorPropertyLayersGrid::set_flag(uint32_t p_flag) {
	value = p_flag;
	queue_redraw();
}

void EditorPropertyLayersGrid::register_members() {
	ADD_SIGNAL(MethodInfo("flag_changed", PropertyInfo(Variant::INT, "flag")));
	ADD_SIGNAL(MethodInfo("rename_requested", PropertyInfo(Variant::INT, "layer_id")));
}

// EditorPropertyLayers

EditorPropertyLayers::EditorPropertyLayers() {
	VBoxContainer *column = add_new_child<VBoxContainer>(this);
	set_bottom_editor(column);
	chips = add_new_child<HFlowContainer>(column);
	note = layers_add_note(column);
	note->hide();
	// The chips are their own shapes, so they sit straight on the card.
	set_draw_background(false);

	add_button = add_new_child<Button>(chips);
	add_button->set_accessibility_name(TTRC("Add layer"));
	add_button->set_tooltip_text(TTRC("Choose layers"));
	add_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyLayers::_open_picker));
	add_focusable(add_button);

	_build_picker();
	_build_rename_dialog();
	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &EditorPropertyLayers::_refresh_names));
}

void EditorPropertyLayers::_build_picker() {
	picker = add_new_child<PopupPanel>(this);
	picker->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);

	VBoxContainer *column = add_new_child<VBoxContainer>(picker);
	column->add_theme_constant_override("separation", EDSCALE_RND(8));

	picker_title = add_new_child<Label>(column);
	picker_title->set_theme_type_variation(CACHED_NAME("HeaderSmall"));
	picker_hint = layers_add_note(column);

	grid = add_new_child<EditorPropertyLayersGrid>(column);
	grid->connect("flag_changed", member_callable(this, &EditorPropertyLayers::_grid_changed));
	grid->connect("rename_requested", member_callable(this, &EditorPropertyLayers::_rename_requested));

	summary = layers_add_note(column);
	_build_picker_actions(column);
}

void EditorPropertyLayers::_build_picker_actions(Control *in_column) {
	HBoxContainer *actions = add_new_child<HBoxContainer>(in_column);
	layers_add_action(actions, TTR("All"), member_callable(this, &EditorPropertyLayers::_set_listed_layers).bind(true));
	layers_add_action(actions, TTR("None"), member_callable(this, &EditorPropertyLayers::_set_listed_layers).bind(false));

	Control *gap = add_new_child<Control>(actions);
	gap->set_h_size_flags(SIZE_EXPAND_FILL);
	layers_add_action(actions, TTR("Edit names"), member_callable(this, &EditorPropertyLayers::_edit_names));
}

void EditorPropertyLayers::_build_rename_dialog() {
	rename_dialog = add_new_child<ConfirmationDialog>(this);
	VBoxContainer *column = add_new_child<VBoxContainer>(rename_dialog);
	rename_dialog_text = heap_new(LineEdit);
	column->add_margin_child(TTR("Name:"), rename_dialog_text);
	rename_dialog->set_ok_button_text(TTR("Rename"));
	rename_dialog->register_text_enter(rename_dialog_text);
	rename_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &EditorPropertyLayers::_rename_confirmed));
}

void EditorPropertyLayers::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		add_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
	}
}

void EditorPropertyLayers::_set_read_only(bool in_read_only) {
	add_button->set_disabled(in_read_only);
	grid->set_read_only(in_read_only);
	_show_value(grid->value);
}

void EditorPropertyLayers::_grid_changed(uint32_t in_grid) {
	_show_value(in_grid);
	emit_changed(get_edited_property(), in_grid);
}

void EditorPropertyLayers::update_property() {
	_show_value(get_edited_property_value());
}

void EditorPropertyLayers::_show_value(uint32_t in_value) {
	grid->set_flag(in_value);
	_show_chips(in_value);

	Vector<String> on;
	for (int i = 0; i < names.size(); i++) {
		if (in_value & (1u << i)) {
			on.push_back(vformat("%d %s", i + 1, names[i]));
		}
	}
	summary->set_text(vformat(TTR("On: %s"), on.is_empty() ? TTR("none") : String(U" · ").join(on)));
}

// The first layers that are on, then a count of the rest, then the button that adds one.
void EditorPropertyLayers::_show_chips(uint32_t in_value) {
	while (chips->get_child_count() > 1) {
		Entity *old = chips->get_child(0);
		chips->remove_child(old);
		old->queue_destroy();
	}

	int on = 0;
	for (int i = 0; i < names.size(); i++) {
		if (!(in_value & (1u << i))) {
			continue;
		}
		on++;
		if (on <= LAYER_CHIPS) {
			_add_chip(heap_new(EditorLayerChip(i, names[i])), grid->tooltips[i]);
		}
	}
	if (on > LAYER_CHIPS) {
		Button *rest = heap_new(Button);
		rest->set_text(vformat("+%d", on - LAYER_CHIPS));
		_add_chip(rest, TTR("Show every layer"));
	}
}

void EditorPropertyLayers::_add_chip(Button *in_chip, const String &in_tooltip) {
	in_chip->set_tooltip_text(in_tooltip);
	in_chip->set_disabled(is_read_only());
	in_chip->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertyLayers::_open_picker));
	chips->add_child(in_chip);
	chips->move_child(add_button, -1);
}

// The picker hangs under the row and lines up with its end.
void EditorPropertyLayers::_open_picker() {
	picker_title->set_text(get_label());
	picker->reset_size();
	const Rect2 row = chips->get_screen_rect();
	picker->set_position(Point2(row.get_end().x - picker->get_contents_minimum_size().x, row.get_end().y));
	// Keyboard users land on the discs. A click leaves the focus ring hidden.
	const Control *opener = get_viewport()->gui_get_focus_owner();
	picker->popup();
	grid->grab_focus(opener == nullptr || !opener->has_focus(true));
}

// All and None leave any bits past the listed layers as they are.
void EditorPropertyLayers::_set_listed_layers(bool in_on) {
	const uint32_t listed = names.size() >= 32 ? UINT32_MAX : (1u << names.size()) - 1;
	_grid_changed(in_on ? grid->value | listed : grid->value & ~listed);
}

void EditorPropertyLayers::_edit_names() {
	picker->hide();
	ProjectSettingsEditor::get_singleton()->popup_project_settings(true);
	ProjectSettingsEditor::get_singleton()->set_general_page(basename);
}

void EditorPropertyLayers::_rename_requested(int in_layer) {
	RETURN_IF_BAD_INDEX(in_layer, names.size());
	renamed_layer_index = in_layer;
	picker->hide();
	rename_dialog->set_title(vformat(TTR("Renaming Layer %d:"), in_layer + 1));
	rename_dialog_text->set_text(names[in_layer]);
	// Leaving it blank gives the layer this name back.
	rename_dialog_text->set_placeholder(layers_unnamed(in_layer));
	rename_dialog_text->select(0, names[in_layer].length());
	rename_dialog->popup_centered(Size2(300, 80) * EDSCALE);
	rename_dialog_text->grab_focus();
}

void EditorPropertyLayers::_rename_confirmed() {
	const String new_name = rename_dialog_text->get_text().strip_edges();
	if (!layers_name_is_valid(new_name)) {
		EditorNode::get_singleton()->show_warning(TTR("Name contains invalid characters."));
		return;
	}
	set_layer_name(renamed_layer_index, new_name);
}

void EditorPropertyLayers::setup(LayerType in_layer_type) {
	layer_type = in_layer_type;
	const LayersSpec &spec = layers_specs[in_layer_type];
	basename = spec.settings_group;

	names.clear();
	Vector<String> tooltips;
	for (int i = 0; i < spec.count; i++) {
		const String name = layers_display_name(basename, i);
		names.push_back(name);
		tooltips.push_back(vformat("%s\n%s", name, vformat(TTR("Bit %d, value %d"), i, 1u << i)));
	}

	grid->tooltips = tooltips;
	grid->layer_group_size = spec.group_size;
	grid->layer_count = spec.count;
	grid->update_minimum_size();

	// Text that wraps takes its width from the discs.
	const Size2 width(grid->get_minimum_size().x, 0);
	picker_hint->set_custom_minimum_size(width);
	summary->set_custom_minimum_size(width);
	picker_hint->set_text(TTR(spec.hint));
	_show_value(grid->value);
}

void EditorPropertyLayers::set_layer_name(int in_index, const String &in_name_arg) {
	const String setting_path = layers_setting_path(basename, in_index);
	if (ProjectSettings::get_singleton()->has_setting(setting_path)) {
		ProjectSettings::get_singleton()->set(setting_path, in_name_arg);
		ProjectSettings::get_singleton()->save();
	}
}

void EditorPropertyLayers::set_note(const String &in_note) {
	note->set_text(in_note);
	note->set_visible(!in_note.is_empty());
}

void EditorPropertyLayers::_refresh_names() {
	setup(layer_type);
}
