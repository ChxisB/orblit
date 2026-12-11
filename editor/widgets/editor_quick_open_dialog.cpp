/**************************************************************************/
/*  editor_quick_open_dialog.cpp                                          */

#include "editor_quick_open_dialog.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_quick_open_results.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"

EditorQuickOpenDialog::EditorQuickOpenDialog() {
	VBoxContainer *column = heap_new(VBoxContainer);
	column->add_theme_constant_override("separation", 0);
	add_child(column);

	_build_search_box(column);

	container = heap_new(QuickOpenResultContainer);
	column->add_child(container);
	container->connect("selection_changed", member_callable(this, &EditorQuickOpenDialog::selection_changed));
	container->connect("result_clicked", member_callable(this, &EditorQuickOpenDialog::item_pressed));
	search_box->connect(SCENE_NAME(gui_input), member_callable(container, &QuickOpenResultContainer::handle_search_box_input));

	get_ok_button()->hide();
}

void EditorQuickOpenDialog::_build_search_box(Control *in_parent) {
	MarginContainer *margins = heap_new(MarginContainer);
	for (const char *side : { "margin_top", "margin_bottom" }) {
		margins->add_theme_constant_override(side, 6);
	}
	for (const char *side : { "margin_left", "margin_right" }) {
		margins->add_theme_constant_override(side, 1);
	}
	in_parent->add_child(margins);

	search_box = heap_new(LineEdit);
	search_box->set_placeholder(TTR("Search files..."));
	search_box->set_accessibility_name(TTRC("Search"));
	search_box->set_clear_button_enabled(true);
	search_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	search_box->connect(SCENE_NAME(text_changed), member_callable(this, &EditorQuickOpenDialog::_search_box_text_changed));
	margins->add_child(search_box);
	register_text_enter(search_box);
}

String EditorQuickOpenDialog::get_dialog_title(const Vector<StringName> &in_base_types) {
	if (in_base_types.size() > 1) {
		return TTR("Select Resource");
	}
	const StringName &base_type = in_base_types[0];
	if (base_type == CACHED_NAME("Prefab")) {
		return TTR("Select Scene");
	}
	return vformat(TTR("Select %s"), base_type);
}

void EditorQuickOpenDialog::popup_dialog(const Vector<StringName> &in_base_types, const Callable &in_item_selected_callback, bool in_allow_type_switching) {
	RETURN_IF(in_base_types.is_empty());
	RETURN_IF(!in_item_selected_callback.is_valid());

	item_selected_callback = in_item_selected_callback;
	allow_type_switching = in_allow_type_switching;
	is_cycling_items = false;
	property_object = nullptr;
	property_path = "";

	container->init(in_base_types);
	container->set_instant_preview_toggle_visible(false);
	_finish_dialog_setup(in_base_types);
}

void EditorQuickOpenDialog::popup_dialog_for_property(const Vector<StringName> &in_base_types, Object *in_obj, const StringName &in_path, const Callable &in_item_selected_callback) {
	RETURN_IF_NULL(in_obj);
	RETURN_IF(in_base_types.is_empty());
	RETURN_IF(!in_item_selected_callback.is_valid());

	item_selected_callback = in_item_selected_callback;
	allow_type_switching = false;
	property_object = in_obj;
	property_path = in_path;
	initial_property_value = property_object->get(property_path);
	// The selection made while opening must not be previewed.
	initial_selection_performed = false;

	container->init(in_base_types);
	container->set_instant_preview_toggle_visible(true);
	_finish_dialog_setup(in_base_types);
}

void EditorQuickOpenDialog::_finish_dialog_setup(const Vector<StringName> &in_base_types) {
	set_shortcut_input_enabled(allow_type_switching);
	get_ok_button()->set_disabled(container->has_nothing_selected());
	set_title(get_dialog_title(in_base_types));
	popup_centered_clamped(Size2(780, 650) * EDSCALE, 0.8f);
	search_box->grab_focus();
}

void EditorQuickOpenDialog::_search_box_text_changed(const String &in_query) {
	container->set_query_and_update(in_query);
	get_ok_button()->set_disabled(container->has_nothing_selected());
}

void EditorQuickOpenDialog::shortcut_input(const Ref<InputEvent> &in_event) {
	// Letting go of the keys after stepping down the list picks the current file.
	const Ref<InputEventWithModifiers> keys = in_event;
	if (is_cycling_items && keys.is_valid() && in_event->is_released() && keys->get_modifiers_mask().is_empty()) {
		ok_pressed();
		return;
	}

	if (in_event.is_null() || !in_event->is_pressed() || in_event->is_echo()) {
		return;
	}
	const StringName base_type = get_shortcut_base_type(in_event);
	if (base_type == StringName()) {
		return;
	}
	_cycle_or_switch(base_type);
	set_input_as_handled();
}

// The type a quick open shortcut lists, or an empty name for any other event.
StringName EditorQuickOpenDialog::get_shortcut_base_type(const Ref<InputEvent> &in_event) {
	EditorSettings *settings = EditorSettings::get_singleton();
	if (!settings) {
		return StringName();
	}

	struct QuickOpenShortcut {
		const char *id;
		const char *base_type;
	};
	static constexpr QuickOpenShortcut SHORTCUTS[] = {
		{ "editor/quick_open", "Resource" },
		{ "editor/quick_open_scene", "Prefab" },
		{ "editor/quick_open_script", "Script" },
	};
	for (const QuickOpenShortcut &shortcut : SHORTCUTS) {
		if (settings->is_shortcut(shortcut.id, in_event)) {
			return shortcut.base_type;
		}
	}
	return StringName();
}

void EditorQuickOpenDialog::_cycle_or_switch(const StringName &in_base_type) {
	const Vector<StringName> &shown = container->get_base_types();
	is_cycling_items = shown.size() == 1 && shown[0] == in_base_type;
	if (is_cycling_items) {
		// The shortcut of the listed type steps down the list, like the arrow key.
		Ref<InputEventKey> down = heap_new(InputEventKey);
		down->set_keycode(Key::DOWN);
		down->set_pressed(true);
		container->handle_search_box_input(down);
		return;
	}

	const Vector<StringName> base_types = { in_base_type };
	container->init(base_types);
	container->set_instant_preview_toggle_visible(false);
	set_title(get_dialog_title(base_types));
	search_box->clear();
	search_box->grab_focus();
}

void EditorQuickOpenDialog::ok_pressed() {
	container->save_selected_item();
	update_property();
	container->cleanup();
	search_box->clear();
	hide();
}

void EditorQuickOpenDialog::cancel_pressed() {
	if (property_object) {
		_write_property(initial_property_value);
	}
	container->cleanup();
	search_box->clear();
}

void EditorQuickOpenDialog::selection_changed() {
	if (!initial_selection_performed) {
		initial_selection_performed = true;
		return;
	}
	if (_is_instant_preview_active()) {
		preview_property();
	}
}

// A single click picks the file, unless it only previews it. A double click always picks.
void EditorQuickOpenDialog::item_pressed(bool in_double_click) {
	if (in_double_click || !_is_instant_preview_active()) {
		ok_pressed();
	}
}

bool EditorQuickOpenDialog::_is_instant_preview_active() const {
	return property_object != nullptr && container->is_instant_preview_enabled();
}

bool EditorQuickOpenDialog::_would_contain_itself(const Ref<Resource> &in_resource) const {
	Resource *owner = Object::cast_to<Resource>(property_object);
	if (!owner) {
		return false;
	}
	HashSet<Resource *> owners;
	owners.insert(owner);
	return EditorNode::find_recursive_resources(in_resource, owners);
}

void EditorQuickOpenDialog::preview_property() {
	RETURN_IF(container->get_selected() == ResourceUID::INVALID_ID);
	const String path = container->get_selected_path();

	Ref<Resource> loaded_resource = ResourceLoader::load(path);
	RETURN_IF_MSG(loaded_resource.is_null(), "Cannot load resource from path '" + path + "'.");

	if (_would_contain_itself(loaded_resource)) {
		EditorToaster::get_singleton()->popup_str(TTR("Recursion detected, Instant Preview failed."), EditorToaster::SEVERITY_ERROR);
		loaded_resource = Ref<Resource>();
	}

	// A preview is not an edit, so nothing hears about it.
	property_object->set_block_signals(true);
	_write_property(loaded_resource);
	property_object->set_block_signals(false);
}

void EditorQuickOpenDialog::update_property() {
	// The callback records the undo step, which has to start from the value before any preview.
	if (property_object) {
		_write_property(initial_property_value);
	}

	if (!item_selected_callback.is_valid()) {
		String err_msg = "The callback provided to the Quick Open dialog was invalid.";
		if (_is_instant_preview_active()) {
			err_msg += " Try disabling \"Instant Preview\" as a workaround.";
		}
		RETURN_AFTER_ERROR_MSG(err_msg);
	}

	item_selected_callback.call(container->get_selected_path());
}

void EditorQuickOpenDialog::_write_property(const Variant &in_value) {
	// The setter of a MultiEntityEdit adds its own undo step, so it has a second one that can skip it.
	if (MultiEntityEdit *multi_edit = Object::cast_to<MultiEntityEdit>(property_object)) {
		multi_edit->_set_impl(property_path, in_value, "", false);
		return;
	}
	property_object->set(property_path, in_value);
}
