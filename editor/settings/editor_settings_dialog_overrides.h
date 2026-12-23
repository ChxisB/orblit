/**************************************************************************/
/*  editor_settings_dialog_overrides.h                                    */

#pragma once

#include "editor/inspector/editor_inspector.h"

class Button;
class HBoxContainer;
class SectionedInspector;
class TextureRect;

// One editor setting, with the value that the project puts in its place.
class EditorSettingsPropertyWrapper : public EditorProperty {
	ORBLIT_CLASS(EditorSettingsPropertyWrapper, EditorProperty);

	String property;
	String hint_text;
	PropertyHint hint = PROPERTY_HINT_NONE;
	uint32_t usage = 0;
	EditorProperty *editor_property = nullptr;

	// Built the first time the project overrides the setting.
	HBoxContainer *override_container = nullptr;
	TextureRect *override_icon = nullptr;
	EditorProperty *override_editor_property = nullptr;
	Button *goto_button = nullptr;
	Button *remove_button = nullptr;

	void _setup_override_info();
	void _add_override_mirror();
	Button *_add_override_button(const String &in_tooltip);
	void _update_override();
	void _create_override();
	void _remove_override();
	void _apply_override(const Variant &in_value);

protected:
	void _notification(int in_what);

public:
	virtual void update_property() override;
	void setup(const String &in_property, EditorProperty *in_editor_property, PropertyHint in_hint, const String &in_hint_text, uint32_t in_usage);
};

// Wraps every editor setting that the settings inspector shows.
class EditorSettingsInspectorPlugin : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorSettingsInspectorPlugin, EditorInspectorPlugin);

	Object *current_object = nullptr;

public:
	SectionedInspector *inspector = nullptr;

	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};
