/**************************************************************************/
/*  openxr_binding_modifier_editor.cpp                                    */

#include "openxr_binding_modifier_editor.h"

#include "../action_map/openxr_interaction_profile_metadata.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_string_names.h"
#include "scene/ui/option_button.h"

///////////////////////////////////////////////////////////////////////////////////////////////////
// EditorPropertyActionSet

void EditorPropertyActionSet::_set_read_only(bool in_read_only) {
	options->set_disabled(in_read_only);
}

void EditorPropertyActionSet::_option_selected(int in_which) {
	Ref<OpenXRActionSet> val = options->get_item_metadata(in_which);
	emit_changed(get_edited_property(), val);
}

void EditorPropertyActionSet::update_property() {
	Variant current = get_edited_property_value();
	if (current.get_type() == Variant::NIL) {
		options->select(-1);
		return;
	}

	Ref<OpenXRActionSet> which = current;
	for (int i = 0; i < options->get_item_count(); i++) {
		if (which == (Ref<OpenXRActionSet>)options->get_item_metadata(i)) {
			options->select(i);
			return;
		}
	}

	// Couldn't find it? deselect..
	options->select(-1);
}

void EditorPropertyActionSet::setup(const Ref<OpenXRActionMap> &in_action_map) {
	options->clear();

	Array action_sets = in_action_map->get_action_sets();
	for (Ref<OpenXRActionSet> action_set : action_sets) {
		options->add_item(action_set->get_localized_name());
		options->set_item_metadata(-1, action_set);
	}
}

void EditorPropertyActionSet::set_option_button_clip(bool in_enable) {
	options->set_clip_text(in_enable);
}

EditorPropertyActionSet::EditorPropertyActionSet() {
	options = heap_new(OptionButton);
	options->set_clip_text(true);
	options->set_fit_to_longest_item(false);
	options->set_flat(true);
	options->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	add_child(options);
	add_focusable(options);
	options->connect(SCENE_NAME(item_selected), member_callable(this, &EditorPropertyActionSet::_option_selected));
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// EditorPropertyBindingPath

void EditorPropertyBindingPath::_set_read_only(bool in_read_only) {
	options->set_disabled(in_read_only);
}

void EditorPropertyBindingPath::_option_selected(int in_which) {
	String val = options->get_item_metadata(in_which);
	emit_changed(get_edited_property(), val);
}

void EditorPropertyBindingPath::update_property() {
	Variant current = get_edited_property_value();
	if (current.get_type() == Variant::NIL) {
		options->select(-1);
		return;
	}

	String which = current;
	for (int i = 0; i < options->get_item_count(); i++) {
		if (which == (String)options->get_item_metadata(i)) {
			options->select(i);
			return;
		}
	}

	// Couldn't find it? deselect..
	options->select(-1);
}

void EditorPropertyBindingPath::setup(const String &in_interaction_profile_path, Vector<OpenXRAction::ActionType> in_include_action_types) {
	options->clear();

	const OpenXRInteractionProfileMetadata::InteractionProfile *profile_def = OpenXRInteractionProfileMetadata::get_singleton()->get_profile(in_interaction_profile_path);

	// Determine toplevel paths
	Vector<String> top_level_paths;
	for (const OpenXRInteractionProfileMetadata::IOPath &io_path : profile_def->io_paths) {
		if (!top_level_paths.has(io_path.top_level_path)) {
			top_level_paths.push_back(io_path.top_level_path);
		}
	}

	for (const String &top_level_path : top_level_paths) {
		String top_level_name = OpenXRInteractionProfileMetadata::get_singleton()->get_top_level_name(top_level_path);

		for (const OpenXRInteractionProfileMetadata::IOPath &io_path : profile_def->io_paths) {
			if (io_path.top_level_path == top_level_path && in_include_action_types.has(io_path.action_type)) {
				options->add_item(top_level_name + "/" + io_path.display_name);
				options->set_item_metadata(-1, io_path.openxr_path);
			}
		}
	}
}

void EditorPropertyBindingPath::set_option_button_clip(bool in_enable) {
	options->set_clip_text(in_enable);
}

EditorPropertyBindingPath::EditorPropertyBindingPath() {
	options = heap_new(OptionButton);
	options->set_clip_text(true);
	options->set_fit_to_longest_item(false);
	options->set_flat(true);
	options->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	add_child(options);
	add_focusable(options);
	options->connect(SCENE_NAME(item_selected), member_callable(this, &EditorPropertyBindingPath::_option_selected));
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// OpenXRBindingModifierEditor

bool EditorInspectorPluginBindingModifier::can_handle(Object *in_object) {
	Ref<OpenXRBindingModifier> binding_modifier(Object::cast_to<OpenXRBindingModifier>(in_object));
	return binding_modifier.is_valid();
}

bool EditorInspectorPluginBindingModifier::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	Ref<OpenXRActionBindingModifier> action_binding_modifier(Object::cast_to<OpenXRActionBindingModifier>(in_object));
	if (action_binding_modifier.is_valid()) {
		if (in_type_arg == Variant::OBJECT && in_hint == PROPERTY_HINT_RESOURCE_TYPE && in_hint_text == OpenXRActionSet::get_static_class_name()) {
			OpenXRIPBinding *ip_binding = action_binding_modifier->get_ip_binding();
			RETURN_VALUE_IF_NULL(ip_binding, false);

			OpenXRActionMap *action_map = ip_binding->get_action_map();
			RETURN_VALUE_IF_NULL(action_map, false);

			EditorPropertyActionSet *action_set_property = heap_new(EditorPropertyActionSet);
			action_set_property->setup(action_map);
			add_property_editor(in_path, action_set_property);
			return true;
		}

		return false;
	}

	Ref<OpenXRIPBindingModifier> ip_binding_modifier(Object::cast_to<OpenXRIPBindingModifier>(in_object));
	if (ip_binding_modifier.is_valid()) {
		if (in_type_arg == Variant::OBJECT && in_hint == PROPERTY_HINT_RESOURCE_TYPE && in_hint_text == OpenXRActionSet::get_static_class_name()) {
			OpenXRInteractionProfile *interaction_profile = ip_binding_modifier->get_interaction_profile();
			RETURN_VALUE_IF_NULL(interaction_profile, false);

			OpenXRActionMap *action_map = interaction_profile->get_action_map();
			RETURN_VALUE_IF_NULL(action_map, false);

			EditorPropertyActionSet *action_set_property = heap_new(EditorPropertyActionSet);
			action_set_property->setup(action_map);
			add_property_editor(in_path, action_set_property);
			return true;
		}

		if (in_type_arg == Variant::STRING && in_hint == PROPERTY_HINT_TYPE_STRING && in_hint_text == "binding_path") {
			EditorPropertyBindingPath *binding_path_property = heap_new(EditorPropertyBindingPath);

			OpenXRInteractionProfile *interaction_profile = ip_binding_modifier->get_interaction_profile();
			RETURN_VALUE_IF_NULL(interaction_profile, false);

			Vector<OpenXRAction::ActionType> action_types;
			action_types.push_back(OpenXRAction::OPENXR_ACTION_VECTOR2);
			binding_path_property->setup(interaction_profile->get_interaction_profile_path(), action_types);

			add_property_editor(in_path, binding_path_property);
			return true;
		}

		return false;
	}

	return false;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// OpenXRBindingModifierEditor

void OpenXRBindingModifierEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_binding_modifier"), &OpenXRBindingModifierEditor::get_binding_modifier);
	ClassRegistry::bind_method(D_METHOD("setup", "action_map", "binding_modifier"), &OpenXRBindingModifierEditor::setup);

	ADD_SIGNAL(MethodInfo("binding_modifier_removed", PropertyInfo(Variant::OBJECT, "binding_modifier_editor")));
}

void OpenXRBindingModifierEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			rem_binding_modifier_btn->set_button_icon(get_theme_icon(CACHED_NAME("Remove"), EditorStringName(EditorIcons)));
		} break;
	}
}

void OpenXRBindingModifierEditor::_on_remove_binding_modifier() {
	// Tell parent to remove us
	emit_signal("binding_modifier_removed", this);
}

OpenXRBindingModifierEditor::OpenXRBindingModifierEditor() {
	undo_redo = EditorUndoRedoManager::get_singleton();

	set_h_size_flags(Control::SIZE_EXPAND_FILL);

	main_vb = heap_new(VBoxContainer);
	main_vb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	add_child(main_vb);

	header_hb = heap_new(HBoxContainer);
	header_hb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	main_vb->add_child(header_hb);

	binding_modifier_title = heap_new(Label);
	binding_modifier_title->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	header_hb->add_child(binding_modifier_title);

	rem_binding_modifier_btn = heap_new(Button);
	rem_binding_modifier_btn->set_tooltip_text(TTR("Remove this binding modifier."));
	rem_binding_modifier_btn->connect(SCENE_NAME(pressed), member_callable(this, &OpenXRBindingModifierEditor::_on_remove_binding_modifier));
	rem_binding_modifier_btn->set_flat(true);
	header_hb->add_child(rem_binding_modifier_btn);

	editor_inspector = heap_new(EditorInspector);
	editor_inspector->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	editor_inspector->set_vertical_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	editor_inspector->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	main_vb->add_child(editor_inspector);
}

void OpenXRBindingModifierEditor::setup(const Ref<OpenXRActionMap> &in_action_map, const Ref<OpenXRBindingModifier> &in_binding_modifier) {
	RETURN_IF_NULL(binding_modifier_title);
	RETURN_IF_NULL(editor_inspector);

	action_map = in_action_map;
	binding_modifier = in_binding_modifier;

	if (in_binding_modifier.is_valid()) {
		binding_modifier_title->set_text(in_binding_modifier->get_description());

		editor_inspector->set_object_class(in_binding_modifier->get_class());
		editor_inspector->edit(in_binding_modifier.ptr());
	}
}
