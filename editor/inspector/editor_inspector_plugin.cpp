/**************************************************************************/
/*  editor_inspector_plugin.cpp                                           */

#include "core/object/class_registry.h"
#include "editor/inspector/editor_inspector.h"

namespace {

EditorInspectorPlugin::AddedEditor make_added_editor(Control *in_control, const Vector<String> &in_properties, const String &in_label, bool in_add_to_end) {
	EditorInspectorPlugin::AddedEditor added;
	added.property_editor = in_control;
	added.properties = in_properties;
	added.label = in_label;
	added.add_to_end = in_add_to_end;
	return added;
}

} // namespace

void EditorInspectorPlugin::register_members() {
	// The order of these calls fixes the order in the extension API dump.
	ClassRegistry::bind_method(D_METHOD("add_custom_control", "control"), &EditorInspectorPlugin::add_custom_control);
	ClassRegistry::bind_method(D_METHOD("add_property_editor", "property", "editor", "add_to_end", "label"), &EditorInspectorPlugin::add_property_editor, DEFVAL(false), DEFVAL(String()));
	ClassRegistry::bind_method(D_METHOD("add_property_editor_for_multiple_properties", "label", "properties", "editor"), &EditorInspectorPlugin::add_property_editor_for_multiple_properties);

	ORBLIT_VIRTUAL_BIND(_can_handle, "object")
	ORBLIT_VIRTUAL_BIND(_parse_begin, "object")
	ORBLIT_VIRTUAL_BIND(_parse_category, "object", "category")
	ORBLIT_VIRTUAL_BIND(_parse_group, "object", "group")
	ORBLIT_VIRTUAL_BIND(_parse_property, "object", "type", "name", "hint_type", "hint_string", "usage_flags", "wide");
	ORBLIT_VIRTUAL_BIND(_parse_end, "object")
}

void EditorInspectorPlugin::add_custom_control(Control *control) {
	added_editors.push_back(make_added_editor(control, Vector<String>(), String(), false));
}

void EditorInspectorPlugin::add_property_editor(const String &in_for_property, Control *in_prop, bool in_add_to_end, const String &in_label) {
	Vector<String> single;
	single.push_back(in_for_property);
	added_editors.push_back(make_added_editor(in_prop, single, in_label, in_add_to_end));
}

void EditorInspectorPlugin::add_property_editor_for_multiple_properties(const String &in_label, const Vector<String> &in_properties, Control *in_prop) {
	added_editors.push_back(make_added_editor(in_prop, in_properties, in_label, false));
}

bool EditorInspectorPlugin::can_handle(Object *in_object) {
	bool handled = false;
	ORBLIT_VIRTUAL_CALL(_can_handle, in_object, handled);
	return handled;
}

bool EditorInspectorPlugin::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	bool replaced = false;
	ORBLIT_VIRTUAL_CALL(_parse_property, in_object, in_type_arg, in_path, in_hint, in_hint_text, in_usage, in_wide, replaced);
	return replaced;
}

void EditorInspectorPlugin::parse_group(Object *in_object, const String &in_group_arg) {
	ORBLIT_VIRTUAL_CALL(_parse_group, in_object, in_group_arg);
}

void EditorInspectorPlugin::parse_category(Object *in_object, const String &in_category) {
	ORBLIT_VIRTUAL_CALL(_parse_category, in_object, in_category);
}

void EditorInspectorPlugin::parse_end(Object *in_object) {
	ORBLIT_VIRTUAL_CALL(_parse_end, in_object);
}

void EditorInspectorPlugin::parse_begin(Object *in_object) {
	ORBLIT_VIRTUAL_CALL(_parse_begin, in_object);
}
