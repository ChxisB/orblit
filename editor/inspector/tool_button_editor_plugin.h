/**************************************************************************/
/*  tool_button_editor_plugin.h                                           */

#pragma once

#include "editor/inspector/editor_inspector.h"
#include "editor/plugins/editor_plugin.h"

class EditorInspectorToolButtonPlugin : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorToolButtonPlugin, EditorInspectorPlugin);

	void _call_action(const Variant &in_object, const StringName &in_property);
	void _invoke_callable(const Callable &in_callable);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};

class ToolButtonEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(ToolButtonEditorPlugin, EditorPlugin);

public:
	virtual String get_plugin_name() const override { return "ToolButtonEditorPlugin"; }

	ToolButtonEditorPlugin();
};
