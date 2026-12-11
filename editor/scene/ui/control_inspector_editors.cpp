/**************************************************************************/
/*  control_inspector_editors.cpp                                         */

#include "control_inspector_editors.h"

#include "core/containers/hash_set.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/scene/ui/control_layout_rules.h"
#include "scene/ui/check_box.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/label.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/texture_rect.h"

namespace {

struct ControlPlacementNote {
	const char *icon;
	const char *title;
	const char *hint;
};

ControlPlacementNote _describe_control_placement(const Entity *in_parent_control) {
	if (!in_parent_control) {
		return { "SubViewport", TTRC("This node doesn't have a control parent."), TTRC("Use the appropriate layout properties depending on where you are going to put it.") };
	}
	if (Object::cast_to<Container>(in_parent_control)) {
		return { "ContainerLayout", TTRC("This node is a child of a container."), TTRC("Use container properties for positioning.") };
	}
	return { "ControlLayout", TTRC("This node is a child of a regular control."), TTRC("Use anchors and the rectangle for positioning.") };
}

TextureRect *_add_note_icon(GridContainer *in_grid) {
	TextureRect *icon = heap_new(TextureRect);
	icon->set_stretch_mode(TextureRect::StretchMode::STRETCH_KEEP_CENTERED);
	in_grid->add_child(icon);
	return icon;
}

Label *_add_note_label(GridContainer *in_grid) {
	Label *label = heap_new(Label);
	label->set_autowrap_mode(TextSystem::AutowrapMode::AUTOWRAP_WORD);
	label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	label->set_vertical_alignment(VerticalAlignment::VERTICAL_ALIGNMENT_CENTER);
	in_grid->add_child(label);
	return label;
}

Control *_add_note_filler(GridContainer *in_grid) {
	Control *filler = heap_new(Control);
	filler->hide();
	in_grid->add_child(filler);
	return filler;
}

OptionButton *_make_inspector_option_button() {
	OptionButton *button = heap_new(OptionButton);
	button->set_clip_text(true);
	button->set_fit_to_longest_item(false);
	button->set_flat(true);
	button->set_theme_type_variation(CACHED_NAME("EditorInspectorButton"));
	return button;
}

} // namespace

ControlPositioningWarning::ControlPositioningWarning() {
	set_mouse_filter(MOUSE_FILTER_STOP);

	bg_panel = heap_new(PanelContainer);
	bg_panel->set_mouse_filter(MOUSE_FILTER_IGNORE);
	add_child(bg_panel);

	GridContainer *grid = heap_new(GridContainer);
	grid->set_columns(3);
	bg_panel->add_child(grid);

	title_icon = _add_note_icon(grid);
	title_label = _add_note_label(grid);
	hint_icon = _add_note_icon(grid);
	hint_filler_left = _add_note_filler(grid);
	hint_label = _add_note_label(grid);
	hint_label->hide();
	hint_filler_right = _add_note_filler(grid);
}

void ControlPositioningWarning::set_control(Control *in_node_arg) {
	control_node = in_node_arg;
	_update_warning();
}

void ControlPositioningWarning::_update_warning() {
	if (!control_node) {
		title_icon->set_texture(nullptr);
		title_label->set_text("");
		hint_label->set_text("");
		return;
	}

	const ControlPlacementNote note = _describe_control_placement(control_node->get_parent_control());
	title_icon->set_texture(get_editor_theme_icon(StringName(note.icon)));
	title_label->set_text(note.title);
	hint_label->set_text(note.hint);

	bg_panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("bg_group_note"), CACHED_NAME("EditorProperty")));
}

void ControlPositioningWarning::_update_toggler() {
	const bool open = hint_label->is_visible();
	StringName arrow = CACHED_NAME("arrow");
	if (!open) {
		arrow = is_layout_rtl() ? CACHED_NAME("arrow_collapsed") : CACHED_NAME("arrow_collapsed_mirrored");
	}
	set_tooltip_text(open ? TTRC("Collapse positioning hint.") : TTRC("Expand positioning hint."));
	hint_icon->set_texture(get_theme_icon(arrow, CACHED_NAME("Tree")));
}

void ControlPositioningWarning::gui_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> click = in_event;
	if (click.is_null() || !click->is_pressed() || click->get_button_index() != MouseButton::LEFT) {
		return;
	}

	const bool open = !hint_label->is_visible();
	hint_filler_left->set_visible(open);
	hint_label->set_visible(open);
	hint_filler_right->set_visible(open);
	_update_toggler();
}

void ControlPositioningWarning::_notification(int in_notification) {
	switch (in_notification) {
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_THEME_CHANGED:
			_update_warning();
			_update_toggler();
			break;
	}
}

EditorPropertyAnchorsPreset::EditorPropertyAnchorsPreset() {
	options = _make_inspector_option_button();
	add_child(options);
	add_focusable(options);
	options->connect(SCENE_NAME(item_selected), member_callable(this, &EditorPropertyAnchorsPreset::_option_selected));
}

void EditorPropertyAnchorsPreset::setup(const Vector<String> &in_options) {
	options->clear();

	// A separator follows the last entry of each group in the menu.
	const Vector<int> group_ends = { -1, PRESET_FULL_RECT, PRESET_BOTTOM_LEFT, PRESET_CENTER };

	for (const String &option : in_options) {
		const Vector<String> parts = option.split(":");
		const int64_t preset = parts[1].to_int();
		options->add_item(parts[0]);
		options->set_item_metadata(-1, preset);
		if (group_ends.has(preset)) {
			options->add_separator();
		}
	}
}

void EditorPropertyAnchorsPreset::_set_read_only(bool in_read_only) {
	options->set_disabled(in_read_only);
}

void EditorPropertyAnchorsPreset::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	for (int i = 0; i < options->get_item_count(); i++) {
		if (options->is_item_separator(i)) {
			continue;
		}
		const int64_t preset = options->get_item_metadata(i);
		if (preset < 0 || PRESET_FULL_RECT < preset) {
			continue; // Custom has no icon.
		}
		options->set_item_icon(i, get_editor_theme_icon(StringName(ControlLayoutRules::get_anchor_preset_icon(LayoutPreset(preset)))));
	}
}

void EditorPropertyAnchorsPreset::_option_selected(int in_which) {
	const int64_t preset = options->get_item_metadata(in_which);
	emit_changed(get_edited_property(), preset);
}

void EditorPropertyAnchorsPreset::update_property() {
	const int64_t current = get_edited_property_value();
	for (int i = 0; i < options->get_item_count(); i++) {
		const Variant preset = options->get_item_metadata(i);
		if (preset != Variant() && current == (int64_t)preset) {
			options->select(i);
			return;
		}
	}
}

EditorPropertySizeFlags::EditorPropertySizeFlags() {
	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);

	flag_presets = _make_inspector_option_button();
	column->add_child(flag_presets);
	add_focusable(flag_presets);
	set_label_reference(flag_presets);
	flag_presets->connect(SCENE_NAME(item_selected), member_callable(this, &EditorPropertySizeFlags::_preset_selected));

	flag_options = heap_new(VBoxContainer);
	flag_options->hide();
	column->add_child(flag_options);

	flag_expand = _add_modifier_check(column, TTRC("Expand"), member_callable(this, &EditorPropertySizeFlags::_expand_toggled));
	flag_maximize = _add_modifier_check(column, TTRC("Maximize"), member_callable(this, &EditorPropertySizeFlags::_maximize_toggled));
}

CheckBox *EditorPropertySizeFlags::_add_modifier_check(VBoxContainer *in_box, const String &in_text, const Callable &in_pressed) {
	CheckBox *check = heap_new(CheckBox);
	check->set_text(in_text);
	check->set_clip_text(true);
	in_box->add_child(check);
	add_focusable(check);
	check->connect(SCENE_NAME(pressed), in_pressed);
	return check;
}

void EditorPropertySizeFlags::setup(const Vector<String> &in_options, bool in_vertical) {
	if (in_options.is_empty()) {
		flag_presets->clear();
		flag_presets->add_item(TTRC("Container Default"));
		flag_presets->set_disabled(true);
		flag_expand->set_visible(false);
		flag_maximize->set_visible(false);
		return;
	}

	HashSet<int64_t> offered;
	_add_flag_checks(in_options, offered);
	_fill_presets(offered, in_vertical);
	flag_expand->set_visible(offered.has(SIZE_EXPAND));
	flag_maximize->set_visible(offered.has(SIZE_MAXIMIZE));
}

void EditorPropertySizeFlags::_add_flag_checks(const Vector<String> &in_options, HashSet<int64_t> &r_offered) {
	for (const String &option : in_options) {
		const Vector<String> parts = option.split(":");
		const int64_t flag = parts[1].to_int();
		r_offered.insert(flag);
		if (flag == SIZE_EXPAND || flag == SIZE_MAXIMIZE) {
			continue; // These two have their own check boxes.
		}

		CheckBox *check = heap_new(CheckBox);
		check->set_text(parts[0]);
		check->set_clip_text(true);
		check->set_meta("_value", flag);
		check->connect(SCENE_NAME(pressed), member_callable(this, &EditorPropertySizeFlags::_flag_toggled));
		add_focusable(check);
		flag_options->add_child(check);
		flag_checks.append(check);
	}
}

void EditorPropertySizeFlags::_fill_presets(const HashSet<int64_t> &in_offered, bool in_vertical) {
	struct Choice {
		SizeFlags flag;
		ControlLayoutRules::SizeFlagPreset preset;
		const char *label;
	};
	const Choice choices[] = {
		{ SIZE_FILL, ControlLayoutRules::SIZE_FLAGS_PRESET_FILL, TTRC("Fill") },
		{ SIZE_SHRINK_BEGIN, ControlLayoutRules::SIZE_FLAGS_PRESET_SHRINK_BEGIN, TTRC("Shrink Begin") },
		{ SIZE_SHRINK_CENTER, ControlLayoutRules::SIZE_FLAGS_PRESET_SHRINK_CENTER, TTRC("Shrink Center") },
		{ SIZE_SHRINK_END, ControlLayoutRules::SIZE_FLAGS_PRESET_SHRINK_END, TTRC("Shrink End") },
	};

	const Control *gui_base = EditorNode::get_singleton()->get_gui_base();
	flag_presets->clear();
	for (const Choice &choice : choices) {
		// Shrink Begin means no flags at all, so it cannot be turned off.
		if (choice.flag != SIZE_SHRINK_BEGIN && !in_offered.has(choice.flag)) {
			continue;
		}
		const StringName icon(ControlLayoutRules::get_size_flag_icon(choice.flag, in_vertical));
		flag_presets->add_icon_item(gui_base->get_editor_theme_icon(icon), choice.label, choice.preset);
	}
	flag_presets->add_separator();
	flag_presets->add_item(TTRC("Custom"), ControlLayoutRules::SIZE_FLAGS_PRESET_CUSTOM);
}

void EditorPropertySizeFlags::_set_read_only(bool in_read_only) {
	for (CheckBox *check : flag_checks) {
		check->set_disabled(in_read_only);
	}
	flag_presets->set_disabled(in_read_only);
}

uint32_t EditorPropertySizeFlags::_get_checked_modifiers() const {
	uint32_t modifiers = 0;
	if (flag_expand->is_visible() && flag_expand->is_pressed()) {
		modifiers |= Control::SIZE_EXPAND;
	}
	if (flag_maximize->is_visible() && flag_maximize->is_pressed()) {
		modifiers |= Control::SIZE_MAXIMIZE;
	}
	return modifiers;
}

void EditorPropertySizeFlags::_preset_selected(int in_which) {
	const int preset = flag_presets->get_item_id(in_which);
	const bool custom = preset == ControlLayoutRules::SIZE_FLAGS_PRESET_CUSTOM;
	flag_options->set_visible(custom);
	if (!custom) {
		emit_changed(get_edited_property(), ControlLayoutRules::get_preset_size_flags(preset) | _get_checked_modifiers());
	}
}

void EditorPropertySizeFlags::_emit_custom(uint32_t in_value) {
	keep_selected_preset = true;
	emit_changed(get_edited_property(), in_value);
}

void EditorPropertySizeFlags::_toggle_modifier(const CheckBox *in_check, uint32_t in_flag) {
	uint32_t value = get_edited_property_value();
	if (in_check->is_visible() && in_check->is_pressed()) {
		value |= in_flag;
	} else {
		value ^= in_flag;
	}
	_emit_custom(value);
}

void EditorPropertySizeFlags::_expand_toggled() {
	_toggle_modifier(flag_expand, Control::SIZE_EXPAND);
}

void EditorPropertySizeFlags::_maximize_toggled() {
	_toggle_modifier(flag_maximize, Control::SIZE_MAXIMIZE);
}

void EditorPropertySizeFlags::_flag_toggled() {
	uint32_t value = _get_checked_modifiers();
	for (const CheckBox *check : flag_checks) {
		if (check->is_pressed()) {
			value |= (int)check->get_meta("_value");
		}
	}
	_emit_custom(value);
}

void EditorPropertySizeFlags::update_property() {
	const uint32_t value = get_edited_property_value();

	for (CheckBox *check : flag_checks) {
		check->set_pressed(value & (int)check->get_meta("_value"));
	}
	flag_expand->set_pressed(value & Control::SIZE_EXPAND);
	flag_maximize->set_pressed(value & Control::SIZE_MAXIMIZE);

	if (keep_selected_preset) {
		keep_selected_preset = false;
		return;
	}

	const ControlLayoutRules::SizeFlagPreset preset = ControlLayoutRules::get_size_flags_preset(value);
	const int index = flag_presets->get_item_index(preset);
	if (index >= 0) {
		flag_presets->select(index);
	}
	flag_options->set_visible(preset == ControlLayoutRules::SIZE_FLAGS_PRESET_CUSTOM);
}

bool EditorInspectorPluginControl::can_handle(Object *in_object) {
	return Object::cast_to<Control>(in_object) != nullptr;
}

void EditorInspectorPluginControl::parse_category(Object *in_object, const String &in_category) {
	inside_control_category = in_category == "Control";
}

void EditorInspectorPluginControl::parse_group(Object *in_object, const String &in_group_arg) {
	Control *control = Object::cast_to<Control>(in_object);
	if (!inside_control_category || !control || in_group_arg != "Layout") {
		return;
	}

	ControlPositioningWarning *warning = heap_new(ControlPositioningWarning);
	warning->set_control(control);
	add_custom_control(warning);
}

bool EditorInspectorPluginControl::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	if (!Object::cast_to<Control>(in_object)) {
		return false;
	}

	if (in_path == "anchors_preset") {
		EditorPropertyAnchorsPreset *editor = heap_new(EditorPropertyAnchorsPreset);
		editor->setup(in_hint_text.split(","));
		add_property_editor(in_path, editor);
		return true;
	}

	if (in_path == "size_flags_horizontal" || in_path == "size_flags_vertical") {
		EditorPropertySizeFlags *editor = heap_new(EditorPropertySizeFlags);
		const Vector<String> options = in_hint_text.is_empty() ? Vector<String>() : in_hint_text.split(",");
		editor->setup(options, in_path == "size_flags_vertical");
		add_property_editor(in_path, editor);
		return true;
	}

	return false;
}
