/**************************************************************************/
/*  root_motion_editor_plugin.h                                           */

#pragma once

#include "editor/inspector/editor_inspector.h"

class Button;
class ConfirmationDialog;
class Tree;

class EditorPropertyRootMotion : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyRootMotion, EditorProperty);

	Button *assign = nullptr;
	Button *clear = nullptr;
	EntityPath base_hint;

	ConfirmationDialog *filter_dialog = nullptr;
	Tree *filters = nullptr;

	void _confirmed();
	void _node_assign();
	void _node_clear();

protected:
	void _notification(int in_what);

public:
	virtual void update_property() override;
	void setup(const EntityPath &in_base_hint);
	EditorPropertyRootMotion();
};

class EditorInspectorRootMotionPlugin : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorRootMotionPlugin, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};
