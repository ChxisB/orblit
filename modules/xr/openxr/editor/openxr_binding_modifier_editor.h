/**************************************************************************/
/*  openxr_binding_modifier_editor.h                                      */

#pragma once

#include "../action_map/openxr_action_map.h"
#include "../action_map/openxr_binding_modifier.h"

#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/panel_container.h"

class EditorPropertyActionSet : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyActionSet, EditorProperty);
	OptionButton *options = nullptr;

	void _option_selected(int in_which);

protected:
	virtual void _set_read_only(bool in_read_only) override;

public:
	void setup(const Ref<OpenXRActionMap> &in_action_map);
	virtual void update_property() override;
	void set_option_button_clip(bool in_enable);
	EditorPropertyActionSet();
};

class EditorPropertyBindingPath : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyBindingPath, EditorProperty);
	OptionButton *options = nullptr;

	void _option_selected(int in_which);

protected:
	virtual void _set_read_only(bool in_read_only) override;

public:
	void setup(const String &in_interaction_profile_path, Vector<OpenXRAction::ActionType> in_include_action_types);
	virtual void update_property() override;
	void set_option_button_clip(bool in_enable);
	EditorPropertyBindingPath();
};

class EditorInspectorPluginBindingModifier : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginBindingModifier, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) override;
};

class OpenXRBindingModifierEditor : public PanelContainer {
	ORBLIT_CLASS(OpenXRBindingModifierEditor, PanelContainer);

private:
	HBoxContainer *header_hb = nullptr;
	Label *binding_modifier_title = nullptr;
	Button *rem_binding_modifier_btn = nullptr;
	EditorInspector *editor_inspector = nullptr;

protected:
	VBoxContainer *main_vb = nullptr;

	EditorUndoRedoManager *undo_redo;
	Ref<OpenXRBindingModifier> binding_modifier;
	Ref<OpenXRActionMap> action_map;

	static void register_members();
	void _notification(int in_what);

	void _on_remove_binding_modifier();

public:
	Ref<OpenXRBindingModifier> get_binding_modifier() const { return binding_modifier; }

	virtual void setup(const Ref<OpenXRActionMap> &in_action_map, const Ref<OpenXRBindingModifier> &in_binding_modifier);

	OpenXRBindingModifierEditor();
};
