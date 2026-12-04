/**************************************************************************/
/*  openxr_interaction_profile_editor.cpp                                 */

#include "openxr_interaction_profile_editor.h"

#include "../openxr_api.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"

///////////////////////////////////////////////////////////////////////////
// Interaction profile editor base

void OpenXRInteractionProfileEditorBase::register_members() {
	ClassRegistry::bind_method(D_METHOD("setup", "action_map", "interaction_profile"), &OpenXRInteractionProfileEditorBase::setup);

	ClassRegistry::bind_method(D_METHOD("_add_binding", "action", "path"), &OpenXRInteractionProfileEditorBase::_add_binding);
	ClassRegistry::bind_method(D_METHOD("_remove_binding", "action", "path"), &OpenXRInteractionProfileEditorBase::_remove_binding);
}

void OpenXRInteractionProfileEditorBase::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_update_interaction_profile();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_theme_changed();
		} break;
	}
}

void OpenXRInteractionProfileEditorBase::_do_update_interaction_profile() {
	if (!is_dirty) {
		is_dirty = true;
		member_callable(this, &OpenXRInteractionProfileEditorBase::_update_interaction_profile).call_deferred();
	}
}

void OpenXRInteractionProfileEditorBase::_set_dirty() {
	is_dirty = true;
}

void OpenXRInteractionProfileEditorBase::_add_binding(const String &in_action_arg, const String &in_path) {
	RETURN_IF(action_map.is_null());
	RETURN_IF(interaction_profile.is_null());

	Ref<OpenXRAction> action = action_map->get_action(in_action_arg);
	RETURN_IF(action.is_null());

	Ref<OpenXRIPBinding> binding = interaction_profile->find_binding(action, in_path);
	if (binding.is_null()) {
		// create a new binding
		binding.instantiate();
		binding->set_action(action);
		binding->set_binding_path(in_path);

		// add it to our interaction profile
		interaction_profile->add_binding(binding);
		interaction_profile->set_edited(true);

		binding->set_edited(true);
	}

	// Update our toplevel paths
	action->set_toplevel_paths(action_map->get_top_level_paths(action));

	_do_update_interaction_profile();
}

void OpenXRInteractionProfileEditorBase::_remove_binding(const String &in_action_arg, const String &in_path) {
	RETURN_IF(action_map.is_null());
	RETURN_IF(interaction_profile.is_null());

	Ref<OpenXRAction> action = action_map->get_action(in_action_arg);
	RETURN_IF(action.is_null());

	Ref<OpenXRIPBinding> binding = interaction_profile->find_binding(action, in_path);
	if (binding.is_valid()) {
		interaction_profile->remove_binding(binding);
		interaction_profile->set_edited(true);

		// Update our toplevel paths
		action->set_toplevel_paths(action_map->get_top_level_paths(action));

		_do_update_interaction_profile();
	}
}

void OpenXRInteractionProfileEditorBase::_update_interaction_profile() {
	if (!is_dirty) {
		// no need to update
		return;
	}

	// Nothing to do here for now..

	// and we've updated it...
	is_dirty = false;
}

void OpenXRInteractionProfileEditorBase::_theme_changed() {
	if (binding_modifiers_btn) {
		binding_modifiers_btn->set_button_icon(get_theme_icon(CACHED_NAME("Modifiers"), EditorStringName(EditorIcons)));
	}
}

void OpenXRInteractionProfileEditorBase::remove_all_for_action_set(const Ref<OpenXRActionSet> &in_action_set) {
	// Note, don't need to remove bindings themselves as remove_all_for_action will be called for each before this is called.

	// TODO update binding modifiers
}

void OpenXRInteractionProfileEditorBase::remove_all_for_action(const Ref<OpenXRAction> &in_action_arg) {
	Vector<Ref<OpenXRIPBinding>> bindings = interaction_profile->get_bindings_for_action(in_action_arg);
	if (bindings.size() > 0) {
		String action_name = in_action_arg->get_name_with_set();

		// For our undo/redo we process all paths
		undo_redo->create_action(TTR("Remove action from interaction profile"));
		for (const Ref<OpenXRIPBinding> &binding : bindings) {
			undo_redo->add_do_method(this, "_remove_binding", action_name, binding->get_binding_path());
			undo_redo->add_undo_method(this, "_add_binding", action_name, binding->get_binding_path());
		}
		undo_redo->commit_action(false);

		// But remove them all in one go so we're more efficient in updating our UI.
		for (const Ref<OpenXRIPBinding> &binding : bindings) {
			interaction_profile->remove_binding(binding);
		}
		interaction_profile->set_edited(true);

		// Update our toplevel paths
		in_action_arg->set_toplevel_paths(action_map->get_top_level_paths(in_action_arg));

		_do_update_interaction_profile();
	}
}
void OpenXRInteractionProfileEditorBase::_on_open_binding_modifiers() {
	binding_modifiers_dialog->popup_centered(Size2i(500, 400));
}

OpenXRInteractionProfileEditorBase::OpenXRInteractionProfileEditorBase() {
	undo_redo = EditorUndoRedoManager::get_singleton();

	set_h_size_flags(SIZE_EXPAND_FILL);
	set_v_size_flags(SIZE_EXPAND_FILL);

	interaction_profile_sc = heap_new(ScrollContainer);
	interaction_profile_sc->set_theme_type_variation("ScrollContainerSecondary");
	interaction_profile_sc->set_h_size_flags(SIZE_EXPAND_FILL);
	interaction_profile_sc->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(interaction_profile_sc);

	binding_modifiers_dialog = heap_new(OpenXRBindingModifiersDialog);
	add_child(binding_modifiers_dialog);

	toolbar_vb = heap_new(VBoxContainer);
	toolbar_vb->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(toolbar_vb);

	binding_modifiers_btn = heap_new(Button);
	binding_modifiers_btn->set_tooltip_text(TTR("Edit binding modifiers"));
	binding_modifiers_btn->connect("pressed", member_callable(this, &OpenXRInteractionProfileEditorBase::_on_open_binding_modifiers));
	// TODO show visual difference if there are binding modifiers for this interaction profile
	toolbar_vb->add_child(binding_modifiers_btn);
}

void OpenXRInteractionProfileEditorBase::setup(const Ref<OpenXRActionMap> &in_action_map, const Ref<OpenXRInteractionProfile> &in_interaction_profile) {
	RETURN_IF_NULL(binding_modifiers_dialog);
	binding_modifiers_dialog->setup(in_action_map, in_interaction_profile);

	action_map = in_action_map;
	interaction_profile = in_interaction_profile;
	String profile_path = interaction_profile->get_interaction_profile_path();
	String profile_name = profile_path;

	profile_def = OpenXRInteractionProfileMetadata::get_singleton()->get_profile(profile_path);
	if (profile_def != nullptr) {
		profile_name = profile_def->display_name;

		if (!profile_def->openxr_extension_names.is_empty()) {
			profile_name += "*";

			tooltip = vformat(TTR("Note: This interaction profile requires extension %s support."), profile_def->openxr_extension_names);
		}
	}

	set_name(profile_name);

	// Make sure it is updated when it enters the tree...
	is_dirty = true;
}

///////////////////////////////////////////////////////////////////////////
// Default interaction profile editor

void OpenXRInteractionProfileEditor::select_action_for(const String &in_io_path) {
	selecting_for_io_path = in_io_path;
	select_action_dialog->open();
}

void OpenXRInteractionProfileEditor::_on_action_selected(const String &in_action_arg) {
	undo_redo->create_action(TTR("Add binding"));
	undo_redo->add_do_method(this, "_add_binding", in_action_arg, selecting_for_io_path);
	undo_redo->add_undo_method(this, "_remove_binding", in_action_arg, selecting_for_io_path);
	undo_redo->commit_action(true);

	selecting_for_io_path = "";
}

void OpenXRInteractionProfileEditor::_on_remove_pressed(const String &in_action_arg, const String &in_for_io_path) {
	undo_redo->create_action(TTR("Remove binding"));
	undo_redo->add_do_method(this, "_remove_binding", in_action_arg, in_for_io_path);
	undo_redo->add_undo_method(this, "_add_binding", in_action_arg, in_for_io_path);
	undo_redo->commit_action(true);
}

void OpenXRInteractionProfileEditor::_add_io_path(VBoxContainer *in_container_arg, const OpenXRInteractionProfileMetadata::IOPath *in_io_path) {
	HBoxContainer *path_hb = heap_new(HBoxContainer);
	path_hb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_container_arg->add_child(path_hb);

	Label *path_label = heap_new(Label);
	path_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	if (in_io_path->openxr_extension_names.is_empty()) {
		path_label->set_text(in_io_path->display_name);
	} else {
		path_label->set_text(in_io_path->display_name + "*");

		String extension_names = in_io_path->openxr_extension_names.replace(",", " or ").replace(XR_OPENXR_1_1_NAME, "OpenXR 1.1");
		path_hb->set_tooltip_text(vformat(TTR("Note: This binding path requires extension %s support."), extension_names));
	}
	path_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	path_hb->add_child(path_label);

	Label *type_label = heap_new(Label);
	type_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	switch (in_io_path->action_type) {
		case OpenXRAction::OPENXR_ACTION_BOOL: {
			type_label->set_text(TTR("Boolean"));
		} break;
		case OpenXRAction::OPENXR_ACTION_FLOAT: {
			type_label->set_text(TTR("Float"));
		} break;
		case OpenXRAction::OPENXR_ACTION_VECTOR2: {
			type_label->set_text(TTR("Vector2"));
		} break;
		case OpenXRAction::OPENXR_ACTION_POSE: {
			type_label->set_text(TTR("Pose"));
		} break;
		case OpenXRAction::OPENXR_ACTION_HAPTIC: {
			type_label->set_text(TTR("Haptic"));
		} break;
		default: {
			type_label->set_text(TTR("Unknown"));
		} break;
	}
	type_label->set_custom_minimum_size(Size2(50.0, 0.0));
	path_hb->add_child(type_label);

	Button *path_add = heap_new(Button);
	path_add->set_button_icon(get_theme_icon(CACHED_NAME("Add"), EditorStringName(EditorIcons)));
	path_add->set_flat(true);
	path_add->connect(SCENE_NAME(pressed), member_callable(this, &OpenXRInteractionProfileEditor::select_action_for).bind(String(in_io_path->openxr_path)));
	path_hb->add_child(path_add);

	if (interaction_profile.is_valid()) {
		String io_path = String(in_io_path->openxr_path);
		Array bindings = interaction_profile->get_bindings();
		for (Ref<OpenXRIPBinding> binding : bindings) {
			if (binding->get_binding_path() == io_path) {
				Ref<OpenXRAction> action = binding->get_action();

				HBoxContainer *action_hb = heap_new(HBoxContainer);
				action_hb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
				in_container_arg->add_child(action_hb);

				Control *indent_node = heap_new(Control);
				indent_node->set_custom_minimum_size(Size2(10.0, 0.0));
				action_hb->add_child(indent_node);

				Label *action_label = heap_new(Label);
				action_label->set_focus_mode(FOCUS_ACCESSIBILITY);
				action_label->set_text(action->get_name_with_set() + ": " + action->get_localized_name());
				action_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
				action_hb->add_child(action_label);

				OpenXRBindingModifiersDialog *action_binding_modifiers_dialog = heap_new(OpenXRBindingModifiersDialog);
				action_binding_modifiers_dialog->setup(action_map, interaction_profile, binding);
				action_hb->add_child(action_binding_modifiers_dialog);

				Button *action_binding_modifiers_btn = heap_new(Button);
				action_binding_modifiers_btn->set_flat(true);
				action_binding_modifiers_btn->set_button_icon(get_theme_icon(CACHED_NAME("Modifiers"), EditorStringName(EditorIcons)));
				action_binding_modifiers_btn->connect(SCENE_NAME(pressed), member_callable((Window *)action_binding_modifiers_dialog, &Window::popup_centered).bind(Size2i(500, 400)));
				action_binding_modifiers_btn->set_accessibility_name(TTRC("Modifiers"));
				// TODO change style of button if there are binding modifiers
				action_hb->add_child(action_binding_modifiers_btn);

				Button *action_rem = heap_new(Button);
				action_rem->set_flat(true);
				action_rem->set_button_icon(get_theme_icon(CACHED_NAME("Remove"), EditorStringName(EditorIcons)));
				action_rem->connect(SCENE_NAME(pressed), member_callable((OpenXRInteractionProfileEditor *)this, &OpenXRInteractionProfileEditor::_on_remove_pressed).bind(action->get_name_with_set(), String(in_io_path->openxr_path)));
				action_rem->set_accessibility_name(TTRC("Remove"));
				action_hb->add_child(action_rem);
			}
		}
	}
}

void OpenXRInteractionProfileEditor::_update_interaction_profile() {
	RETURN_IF_NULL(profile_def);

	if (!is_dirty) {
		// no need to update
		return;
	}

	PackedStringArray requested_extensions = OpenXRAPI::get_all_requested_extensions(0);

	// out with the old...
	while (interaction_profile_hb->get_child_count() > 0) {
		heap_delete(interaction_profile_hb->get_child(0));
	}

	// in with the new...

	// Determine toplevel paths
	Vector<String> top_level_paths;
	for (int i = 0; i < profile_def->io_paths.size(); i++) {
		const OpenXRInteractionProfileMetadata::IOPath *io_path = &profile_def->io_paths[i];

		if (!top_level_paths.has(io_path->top_level_path)) {
			top_level_paths.push_back(io_path->top_level_path);
		}
	}

	for (int i = 0; i < top_level_paths.size(); i++) {
		PanelContainer *panel = heap_new(PanelContainer);
		panel->set_v_size_flags(Control::SIZE_EXPAND_FILL);
		interaction_profile_hb->add_child(panel);
		panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("TabContainer")));

		VBoxContainer *container = heap_new(VBoxContainer);
		panel->add_child(container);

		Label *label = heap_new(Label);
		label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
		label->set_text(OpenXRInteractionProfileMetadata::get_singleton()->get_top_level_name(top_level_paths[i]));
		container->add_child(label);

		for (int j = 0; j < profile_def->io_paths.size(); j++) {
			const OpenXRInteractionProfileMetadata::IOPath *io_path = &profile_def->io_paths[j];

			const Vector<String> extensions = io_path->openxr_extension_names.split(",", false);
			bool extension_is_requested = extensions.is_empty(); // If none, then yes we can use this.
			for (const String &extension : extensions) {
				extension_is_requested |= requested_extensions.has(extension);
			}

			if (io_path->top_level_path == top_level_paths[i] && extension_is_requested) {
				_add_io_path(container, io_path);
			}
		}
	}

	OpenXRInteractionProfileEditorBase::_update_interaction_profile();
}

void OpenXRInteractionProfileEditor::_theme_changed() {
	OpenXRInteractionProfileEditorBase::_theme_changed();

	const bool is_theme_classic = GET_EDITOR_SETTING("interface/theme/style") == "Classic";
	if (is_theme_classic) {
		interaction_profile_sc->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Tree")));
	}

	for (int i = 0; i < interaction_profile_hb->get_child_count(); i++) {
		Control *panel = Object::cast_to<Control>(interaction_profile_hb->get_child(i));
		if (panel) {
			panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("TabContainer")));
		}
	}
}

OpenXRInteractionProfileEditor::OpenXRInteractionProfileEditor() {
	interaction_profile_hb = heap_new(HBoxContainer);
	interaction_profile_sc->add_child(interaction_profile_hb);
}

void OpenXRInteractionProfileEditor::setup(const Ref<OpenXRActionMap> &in_action_map, const Ref<OpenXRInteractionProfile> &in_interaction_profile) {
	OpenXRInteractionProfileEditorBase::setup(in_action_map, in_interaction_profile);

	select_action_dialog = heap_new(OpenXRSelectActionDialog(in_action_map));
	select_action_dialog->connect("action_selected", member_callable(this, &OpenXRInteractionProfileEditor::_on_action_selected));
	add_child(select_action_dialog);
}
