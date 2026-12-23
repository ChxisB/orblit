/**************************************************************************/
/*  theme_type_editor_items.cpp                                           */

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_resource_picker.h"
#include "editor/scene/ui/theme_editor_plugin.h"
#include "editor/scene/ui/theme_item_rules.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/check_button.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/separator.h"

namespace {

void clear_type_item_list(VBoxContainer *in_list) {
	for (int i = in_list->get_child_count() - 1; i >= 0; i--) {
		Entity *stale_row = in_list->get_child(i);
		stale_row->queue_destroy();
		in_list->remove_child(stale_row);
	}
}

// A flat button that sits next to the name of an item.
Button *make_row_button(const Control *in_owner, const char *in_icon, const char *in_tooltip) {
	Button *button = heap_new(Button);
	button->set_button_icon(in_owner->get_editor_theme_icon(StringName(in_icon)));
	button->set_tooltip_text(in_tooltip);
	button->set_flat(true);
	return button;
}

Button *make_pin_button(const Control *in_owner) {
	Button *button = heap_new(Button);
	button->set_flat(true);
	button->set_toggle_mode(true);
	button->set_button_icon(in_owner->get_editor_theme_icon(CACHED_NAME("Pin")));
	return button;
}

EditorSpinSlider *make_integer_slider() {
	EditorSpinSlider *slider = heap_new(EditorSpinSlider);
	slider->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	slider->set_min(-100000);
	slider->set_max(100000);
	slider->set_step(1);
	slider->set_editing_integer(true);
	slider->set_allow_lesser(true);
	slider->set_allow_greater(true);
	return slider;
}

} // namespace

Vector<ThemeItemRules::ItemRow> ThemeTypeEditor::_get_type_items(const String &in_type_name, Theme::DataType in_data_type, bool in_include_default) const {
	List<StringName> registered_names;
	if (in_include_default) {
		const Ref<Theme> default_theme = ThemeDB::get_singleton()->get_default_theme();
		const StringName class_type = ThemeItemRules::get_default_item_type(edited_theme.ptr(), default_theme.ptr(), in_type_name);

		List<ThemeDB::ThemeItemBind> class_binds;
		ThemeDB::get_singleton()->get_class_items(class_type, &class_binds, true, in_data_type);
		for (const ThemeDB::ThemeItemBind &bind : class_binds) {
			registered_names.push_back(bind.item_name);
		}
	}

	List<StringName> own_names;
	edited_theme->get_theme_item_list(in_data_type, in_type_name, &own_names);
	return ThemeItemRules::merge_item_rows(registered_names, own_names);
}

void ThemeTypeEditor::_add_editable_item_buttons(HBoxContainer *in_name_box, Theme::DataType in_data_type, const String &in_item_name) {
	// Other code reaches these children by index: the label, the edit, then four buttons.
	LineEdit *rename_edit = heap_new(LineEdit);
	rename_edit->set_h_size_flags(SIZE_EXPAND_FILL);
	rename_edit->set_text(in_item_name);
	in_name_box->add_child(rename_edit);
	rename_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &ThemeTypeEditor::_item_rename_entered).bind(in_data_type, in_item_name, in_name_box));
	rename_edit->hide();

	Button *rename_button = make_row_button(this, "Edit", TTRC("Rename Item"));
	in_name_box->add_child(rename_button);
	rename_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_item_rename_cbk).bind(in_item_name, in_name_box));

	Button *remove_button = make_row_button(this, "Remove", TTRC("Remove Item"));
	in_name_box->add_child(remove_button);
	remove_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_item_remove_cbk).bind(in_data_type, in_item_name));

	Button *confirm_button = make_row_button(this, "ImportCheck", TTRC("Confirm Item Rename"));
	in_name_box->add_child(confirm_button);
	confirm_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_item_rename_confirmed).bind(in_data_type, in_item_name, in_name_box));
	confirm_button->hide();

	Button *cancel_button = make_row_button(this, "ImportFail", TTRC("Cancel Item Rename"));
	in_name_box->add_child(cancel_button);
	cancel_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_item_rename_canceled).bind(in_name_box));
	cancel_button->hide();
}

void ThemeTypeEditor::_add_override_button(HBoxContainer *in_name_box, Theme::DataType in_data_type, const String &in_item_name) {
	Button *override_button = make_row_button(this, "Add", TTRC("Override Item"));
	in_name_box->add_child(override_button);
	override_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_item_override_cbk).bind(in_data_type, in_item_name));
}

HBoxContainer *ThemeTypeEditor::_create_property_control(Theme::DataType in_data_type, String in_item_name, bool in_editable) {
	HBoxContainer *property_row = heap_new(HBoxContainer);

	HBoxContainer *name_box = heap_new(HBoxContainer);
	name_box->set_h_size_flags(SIZE_EXPAND_FILL);
	name_box->set_stretch_ratio(2.0);
	property_row->add_child(name_box);

	Label *name_label = heap_new(ThemeItemLabel);
	name_label->set_h_size_flags(SIZE_EXPAND_FILL);
	name_label->set_clip_text(true);
	name_label->set_text(in_item_name);
	// The tooltip is a key for `EditorHelpBit`, so its parts use the same `|` separators.
	name_label->set_tooltip_text("theme_item|" + edited_type + "|" + in_item_name);
	name_label->set_mouse_filter(Control::MOUSE_FILTER_STOP);
	name_box->add_child(name_label);

	if (in_editable) {
		_add_editable_item_buttons(name_box, in_data_type, in_item_name);
	} else {
		name_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
		_add_override_button(name_box, in_data_type, in_item_name);
	}

	return property_row;
}

void ThemeTypeEditor::_add_focusable(Control *in_control) {
	focusables.append(in_control);
}

EditorResourcePicker *ThemeTypeEditor::_create_resource_picker(const char *in_base_type, bool in_owned_by_theme) {
	EditorResourcePicker *picker = heap_new(EditorResourcePicker);
	picker->set_h_size_flags(SIZE_EXPAND_FILL);
	picker->set_base_type(in_base_type);
	if (in_owned_by_theme) {
		picker->set_resource_owner(*edited_theme);
	}
	return picker;
}

void ThemeTypeEditor::_load_picker_resource(EditorResourcePicker *in_picker, Theme::DataType in_data_type, const StringName &in_name, bool in_is_own) {
	const Ref<Theme> default_theme = ThemeDB::get_singleton()->get_default_theme();
	const Theme *source = in_is_own ? edited_theme.ptr() : default_theme.ptr();

	if (!ThemeItemRules::has_own_item(source, in_data_type, in_name, edited_type)) {
		in_picker->set_edited_resource(Ref<Resource>());
		return;
	}

	in_picker->set_edited_resource(Ref<Resource>(source->get_theme_item(in_data_type, in_name, edited_type)));
	// Items of the default theme are shared, so editing one must make a copy first.
	in_picker->set_force_allow_unique(!in_is_own);
}

void ThemeTypeEditor::_fill_color_items(bool in_show_default) {
	const Ref<Theme> default_theme = ThemeDB::get_singleton()->get_default_theme();

	for (const ThemeItemRules::ItemRow &row : _get_type_items(edited_type, Theme::DATA_TYPE_COLOR, in_show_default)) {
		HBoxContainer *property_row = _create_property_control(Theme::DATA_TYPE_COLOR, row.name, row.is_own);
		ColorPickerButton *color_button = heap_new(ColorPickerButton);
		color_button->set_h_size_flags(SIZE_EXPAND_FILL);
		property_row->add_child(color_button);

		if (row.is_own) {
			color_button->set_pick_color(edited_theme->get_color(row.name, edited_type));
			color_button->connect("color_changed", member_callable(this, &ThemeTypeEditor::_color_item_changed).bind(row.name));
			color_button->get_popup()->connect("about_to_popup", member_callable(EditorNode::get_singleton(), &EditorNode::setup_color_picker).bind(color_button->get_picker()));
		} else {
			color_button->set_pick_color(default_theme->get_color(row.name, edited_type));
			color_button->set_disabled(true);
		}

		_add_focusable(color_button);
		items_lists[Theme::DATA_TYPE_COLOR]->add_child(property_row);
	}
}

void ThemeTypeEditor::_fill_integer_items(Theme::DataType in_data_type, const Callable &in_changed, bool in_show_default) {
	const Ref<Theme> default_theme = ThemeDB::get_singleton()->get_default_theme();

	for (const ThemeItemRules::ItemRow &row : _get_type_items(edited_type, in_data_type, in_show_default)) {
		HBoxContainer *property_row = _create_property_control(in_data_type, row.name, row.is_own);
		EditorSpinSlider *slider = make_integer_slider();
		property_row->add_child(slider);

		if (row.is_own) {
			slider->set_value((double)edited_theme->get_theme_item(in_data_type, row.name, edited_type));
			slider->connect(SCENE_NAME(value_changed), in_changed.bind(row.name));
		} else {
			slider->set_value((double)default_theme->get_theme_item(in_data_type, row.name, edited_type));
			slider->set_read_only(true);
		}

		_add_focusable(slider);
		items_lists[in_data_type]->add_child(property_row);
	}
}

void ThemeTypeEditor::_fill_picker_items(Theme::DataType in_data_type, const char *in_base_type, const Callable &in_changed, bool in_show_default) {
	for (const ThemeItemRules::ItemRow &row : _get_type_items(edited_type, in_data_type, in_show_default)) {
		HBoxContainer *property_row = _create_property_control(in_data_type, row.name, row.is_own);
		EditorResourcePicker *picker = _create_resource_picker(in_base_type, true);
		property_row->add_child(picker);

		_load_picker_resource(picker, in_data_type, row.name, row.is_own);
		if (row.is_own) {
			picker->connect("resource_selected", member_callable(this, &ThemeTypeEditor::_edit_resource_item));
		}
		picker->connect("resource_changed", in_changed.bind(row.name));

		_add_focusable(picker);
		items_lists[in_data_type]->add_child(property_row);
	}
}

void ThemeTypeEditor::_fill_pinned_stylebox_row() {
	HBoxContainer *property_row = _create_property_control(Theme::DATA_TYPE_STYLEBOX, leading_stylebox.item_name, true);

	Button *unpin_button = make_pin_button(this);
	unpin_button->set_pressed(true);
	unpin_button->set_tooltip_text(TTRC("Unpin this StyleBox as a main style."));
	property_row->add_child(unpin_button);
	unpin_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_on_unpin_leader_button_pressed));

	EditorResourcePicker *picker = _create_resource_picker("StyleBox", true);
	picker->set_stretch_ratio(1.5);
	property_row->add_child(picker);

	const bool is_held = edited_theme->has_stylebox(leading_stylebox.item_name, edited_type);
	picker->set_edited_resource(is_held ? Ref<Resource>(leading_stylebox.stylebox) : Ref<Resource>());
	picker->connect("resource_selected", member_callable(this, &ThemeTypeEditor::_edit_resource_item));
	picker->connect("resource_changed", member_callable(this, &ThemeTypeEditor::_stylebox_item_changed).bind(leading_stylebox.item_name));

	items_lists[Theme::DATA_TYPE_STYLEBOX]->add_child(property_row);
	items_lists[Theme::DATA_TYPE_STYLEBOX]->add_child(heap_new(HSeparator));
}

void ThemeTypeEditor::_fill_stylebox_items(bool in_show_default) {
	if (leading_stylebox.pinned) {
		_fill_pinned_stylebox_row();
	}

	for (const ThemeItemRules::ItemRow &row : _get_type_items(edited_type, Theme::DATA_TYPE_STYLEBOX, in_show_default)) {
		// The pinned row above already shows this one.
		if (leading_stylebox.pinned && leading_stylebox.item_name == row.name) {
			continue;
		}

		HBoxContainer *property_row = _create_property_control(Theme::DATA_TYPE_STYLEBOX, row.name, row.is_own);
		EditorResourcePicker *picker = _create_resource_picker("StyleBox", true);
		picker->set_stretch_ratio(1.5);

		_load_picker_resource(picker, Theme::DATA_TYPE_STYLEBOX, row.name, row.is_own);
		if (row.is_own) {
			picker->connect("resource_selected", member_callable(this, &ThemeTypeEditor::_edit_resource_item));

			Button *pin_button = make_pin_button(this);
			pin_button->set_tooltip_text(TTRC("Pin this StyleBox as a main style. Editing its properties will update the same properties in all other StyleBoxes of this type."));
			pin_button->set_accessibility_name(TTRC("Pin this StyleBox as a main style."));
			property_row->add_child(pin_button);
			pin_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeTypeEditor::_on_pin_leader_button_pressed).bind(picker, row.name));
		}
		picker->connect("resource_changed", member_callable(this, &ThemeTypeEditor::_stylebox_item_changed).bind(row.name));

		property_row->add_child(picker);
		_add_focusable(picker);
		items_lists[Theme::DATA_TYPE_STYLEBOX]->add_child(property_row);
	}
}

void ThemeTypeEditor::_fill_sound_items(bool in_show_default) {
	const Ref<Theme> default_theme = ThemeDB::get_singleton()->get_default_theme();

	for (const ThemeItemRules::ItemRow &row : _get_type_items(edited_type, Theme::DATA_TYPE_SOUND, in_show_default)) {
		HBoxContainer *property_row = _create_property_control(Theme::DATA_TYPE_SOUND, row.name, row.is_own);
		EditorResourcePicker *picker = _create_resource_picker("AudioStream", false);
		property_row->add_child(picker);

		const Theme *source = row.is_own ? edited_theme.ptr() : default_theme.ptr();
		Ref<Resource> sound;
		if (source->has_sound(row.name, edited_type)) {
			sound = source->get_sound(row.name, edited_type);
		}
		picker->set_edited_resource(sound);

		if (row.is_own) {
			picker->connect("resource_selected", member_callable(this, &ThemeTypeEditor::_edit_resource_item));
			picker->connect("resource_changed", member_callable(this, &ThemeTypeEditor::_sound_item_changed).bind(row.name));
		} else {
			picker->set_editable(false);
		}

		_add_focusable(picker);
		items_lists[Theme::DATA_TYPE_SOUND]->add_child(property_row);
	}
}

void ThemeTypeEditor::_update_variation_settings() {
	// A type that names a built-in class cannot be a variation of another type.
	const bool is_locked = edited_type.is_empty() || ClassRegistry::class_exists(edited_type);

	type_variation_edit->set_editable(!is_locked);
	type_variation_edit->set_text(is_locked ? String() : String(edited_theme->get_type_variation_base(edited_type)));
	type_variation_button->set_visible(!is_locked);
	type_variation_locked->set_visible(is_locked && !edited_type.is_empty());

	if (!is_locked) {
		_add_focusable(type_variation_edit);
	}
}

void ThemeTypeEditor::_update_type_items() {
	const bool show_default = show_default_items_button->is_pressed();

	focusables.clear();
	for (VBoxContainer *item_list : items_lists) {
		clear_type_item_list(item_list);
	}

	_fill_color_items(show_default);
	_fill_integer_items(Theme::DATA_TYPE_CONSTANT, member_callable(this, &ThemeTypeEditor::_constant_item_changed), show_default);
	_fill_picker_items(Theme::DATA_TYPE_FONT, "Font", member_callable(this, &ThemeTypeEditor::_font_item_changed), show_default);
	_fill_integer_items(Theme::DATA_TYPE_FONT_SIZE, member_callable(this, &ThemeTypeEditor::_font_size_item_changed), show_default);
	_fill_picker_items(Theme::DATA_TYPE_ICON, "Texture2D", member_callable(this, &ThemeTypeEditor::_icon_item_changed), show_default);
	_fill_stylebox_items(show_default);
	_fill_sound_items(show_default);
	_update_variation_settings();
}
