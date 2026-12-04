/**************************************************************************/
/*  openxr_action_map_editor.h                                            */

#pragma once

#include "../action_map/openxr_action_map.h"
#include "openxr_action_set_editor.h"
#include "openxr_interaction_profile_editor.h"
#include "openxr_select_interaction_profile_dialog.h"

#include "core/containers/hash_map.h"
#include "editor/docks/editor_dock.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/tab_container.h"

class OpenXRActionMapEditor : public EditorDock {
	ORBLIT_CLASS(OpenXRActionMapEditor, EditorDock);

private:
	static HashMap<String, String> interaction_profile_editors; // interaction profile path, interaction profile editor
	static HashMap<String, String> binding_modifier_editors; // binding modifier class, binding modifiers editor

	EditorUndoRedoManager *undo_redo;
	String edited_path;
	Ref<OpenXRActionMap> action_map;

	HBoxContainer *top_hb = nullptr;
	Label *header_label = nullptr;
	Button *add_action_set = nullptr;
	Button *add_interaction_profile = nullptr;
	Button *load = nullptr;
	Button *save_as = nullptr;
	Button *_default = nullptr;
	TabContainer *tabs = nullptr;
	MarginContainer *actionsets_mc = nullptr;
	ScrollContainer *actionsets_scroll = nullptr;
	VBoxContainer *actionsets_vb = nullptr;
	OpenXRSelectInteractionProfileDialog *select_interaction_profile_dialog = nullptr;

	OpenXRActionSetEditor *_add_action_set_editor(const Ref<OpenXRActionSet> &in_action_set);
	void _create_action_sets();
	OpenXRInteractionProfileEditorBase *_add_interaction_profile_editor(const Ref<OpenXRInteractionProfile> &in_interaction_profile);
	void _create_interaction_profiles();

	OpenXRActionSetEditor *_add_action_set(const String &in_name_arg);
	void _remove_action_set(const String &in_name_arg);

	void _on_add_action_set();
	void _set_focus_on_action_set(OpenXRActionSetEditor *in_action_set_editor);
	void _on_remove_action_set(Object *in_action_set_editor);
	void _on_action_removed(const Ref<OpenXRAction> &in_action_arg);
	void _on_action_renamed(const Ref<OpenXRAction> &in_action_arg);

	void _on_add_interaction_profile();
	void _on_interaction_profile_selected(const String &in_path);

	void _load_action_map(const String &in_path, bool in_create_new_if_missing = false);
	void _on_save_action_map();
	void _on_reset_to_default_layout();

	void _on_tabs_tab_changed(int in_tab);
	void _on_tab_button_pressed(int in_tab);

protected:
	static void register_members();
	void _notification(int in_what);

	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) override;

	void _clear_action_map();

	// used for undo/redo
	void _do_add_action_set_editor(OpenXRActionSetEditor *in_action_set_editor);
	void _do_remove_action_set_editor(OpenXRActionSetEditor *in_action_set_editor);
	void _do_add_interaction_profile_editor(OpenXRInteractionProfileEditorBase *in_interaction_profile_editor);
	void _do_remove_interaction_profile_editor(OpenXRInteractionProfileEditorBase *in_interaction_profile_editor);

public:
	static void register_interaction_profile_editor(const String &in_for_path, const String &in_editor_class);
	static void register_binding_modifier_editor(const String &in_binding_modifier_class, const String &in_editor_class);
	static String get_binding_modifier_editor_class(const String &in_binding_modifier_class);

	void open_action_map(const String &in_path);

	OpenXRActionMapEditor();
};
