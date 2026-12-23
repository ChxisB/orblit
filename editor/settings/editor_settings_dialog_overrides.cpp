/**************************************************************************/
/*  editor_settings_dialog_overrides.cpp                                  */

#include "editor_settings_dialog_overrides.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_sectioned_inspector.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_dialog.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/texture_rect.h"

void EditorSettingsPropertyWrapper::setup(const String &in_property, EditorProperty *in_editor_property, PropertyHint in_hint, const String &in_hint_text, uint32_t in_usage) {
	property = in_property;
	hint = in_hint;
	hint_text = in_hint_text;
	usage = in_usage;
	editor_property = in_editor_property;
	add_child(editor_property);

	_update_override();

	// The wrapper stands in for the editor it holds, so signals pass through it.
	connect(CACHED_NAME("property_overridden"), member_callable(this, &EditorSettingsPropertyWrapper::_create_override));
	editor_property->connect("property_changed", member_callable((EditorProperty *)this, &EditorProperty::emit_changed));
}

void EditorSettingsPropertyWrapper::update_property() {
	editor_property->update_property();
}

void EditorSettingsPropertyWrapper::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED || !override_container) {
		return;
	}
	override_icon->set_texture(get_editor_theme_icon(CACHED_NAME("Hierarchy")));
	goto_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("MethodOverride")));
	remove_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Close")));
}

// A read-only editor that shows the project's value.
void EditorSettingsPropertyWrapper::_add_override_mirror() {
	ProjectSettings *project = ProjectSettings::get_singleton();
	const String path = ProjectSettings::EDITOR_SETTING_OVERRIDE_PREFIX + property;
	const Variant::Type type = project->get_editor_setting_override(property).get_type();
	override_editor_property = get_parent_inspector()->instantiate_property_editor(project, type, path, hint, hint_text, usage);
	override_editor_property->set_object_and_property(project, path);
	override_editor_property->set_read_only(true);
	override_editor_property->set_label(TTR("Overridden in project"));
	override_editor_property->set_h_size_flags(SIZE_EXPAND_FILL);
	override_container->add_child(override_editor_property);
}

Button *EditorSettingsPropertyWrapper::_add_override_button(const String &in_tooltip) {
	Button *button = heap_new(Button);
	button->set_tooltip_text(in_tooltip);
	override_container->add_child(button);
	return button;
}

void EditorSettingsPropertyWrapper::_setup_override_info() {
	bottom_editor_separation = true;
	override_container = heap_new(HBoxContainer);
	override_icon = heap_new(TextureRect);
	override_icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	override_container->add_child(override_icon);
	_add_override_mirror();

	goto_button = _add_override_button(TTRC("Go to the override in the Project Settings."));
	if (EditorNode::get_singleton()) {
		goto_button->connect(SCENE_NAME(pressed), member_callable(EditorNode::get_singleton(), &EditorNode::open_setting_override).bind(property), CONNECT_DEFERRED);
	}
	remove_button = _add_override_button(TTRC("Remove this override."));
	remove_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorSettingsPropertyWrapper::_remove_override));

	add_child(override_container);
	if (is_ready()) {
		// The theme notification has passed, so fetch the icons now.
		_notification(NOTIFICATION_THEME_CHANGED);
	}
}

void EditorSettingsPropertyWrapper::_update_override() {
	// Overriding theme settings causes problems, and a project cannot override
	// the settings of the Project Manager.
	if (property.begins_with("interface/theme") || property.begins_with("project_manager") || Engine::get_singleton()->is_project_manager_hint()) {
		can_override = false;
		return;
	}

	const ProjectSettings *project = ProjectSettings::get_singleton();
	const bool overridden = project->is_project_loaded() && project->has_editor_setting_override(property);
	can_override = !overridden;
	if (!overridden) {
		if (override_container) {
			override_container->hide();
			set_bottom_editor(nullptr);
		}
		return;
	}
	if (!override_container) {
		_setup_override_info();
	}
	override_editor_property->update_property();
	set_bottom_editor(override_container);
	override_container->show();
}

void EditorSettingsPropertyWrapper::_apply_override(const Variant &in_value) {
	ProjectSettings::get_singleton()->set_editor_setting_override(property, in_value);
	ProjectSettings::get_singleton()->save();
	_update_override();
}

// The change is made here rather than by committing, so that only undo and redo
// go through the dialog.
void EditorSettingsPropertyWrapper::_create_override() {
	const Variant value = GET_EDITOR_SETTING(property);
	EditorSettingsDialog *dialog = EditorSettingsDialog::get_singleton();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Add project override for setting: %s"), property));
	undo_redo->add_do_method(dialog, "_create_setting_override", property, value);
	undo_redo->add_undo_method(dialog, "_remove_setting_override", property);
	undo_redo->commit_action(false);
	_apply_override(value);
}

void EditorSettingsPropertyWrapper::_remove_override() {
	const Variant value = ProjectSettings::get_singleton()->get_editor_setting_override(property);
	EditorSettingsDialog *dialog = EditorSettingsDialog::get_singleton();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Remove project override for setting: %s"), property));
	undo_redo->add_do_method(dialog, "_remove_setting_override", property);
	undo_redo->add_undo_method(dialog, "_create_setting_override", property, value);
	undo_redo->commit_action(false);
	_apply_override(Variant());
}

bool EditorSettingsInspectorPlugin::can_handle(Object *in_object) {
	return in_object && in_object->is_class("SectionedInspectorFilter") && in_object != current_object;
}

bool EditorSettingsInspectorPlugin::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	if (!in_object->is_class("SectionedInspectorFilter")) {
		return false;
	}
	const String setting = inspector->get_full_item_path(in_path);
	if (!EditorSettings::get_singleton()->has_setting(setting)) {
		return false;
	}

	// Making the inner editor asks the plugins again, and this one has to decline.
	current_object = in_object;
	EditorProperty *inner = inspector->get_inspector()->instantiate_property_editor(in_object, in_type_arg, in_path, in_hint, in_hint_text, in_usage, in_wide);
	inner->set_object_and_property(in_object, in_path);
	inner->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	inner->set_name_split_ratio(0.0);

	EditorSettingsPropertyWrapper *wrapper = heap_new(EditorSettingsPropertyWrapper);
	wrapper->setup(setting, inner, in_hint, in_hint_text, in_usage);
	add_property_editor(in_path, wrapper);
	current_object = nullptr;
	return true;
}
