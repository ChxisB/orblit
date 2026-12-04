/**************************************************************************/
/*  tool_button_editor_plugin.cpp                                         */

#include "tool_button_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/inspector/multi_entity_edit.h"

void EditorInspectorToolButtonPlugin::_call_action(const Variant &in_object, const StringName &in_property) {
	Object *object = in_object.get_validated_object();
	RETURN_IF_NULL_MSG(object, vformat(R"(Failed to get property "%s" on a previously freed instance.)", in_property));

	const Variant value = object->get(in_property);
	RETURN_IF_MSG(value.get_type() != Variant::CALLABLE, vformat(R"(The value of property "%s" is %s, but Callable was expected.)", in_property, Variant::get_type_name(value.get_type())));

	const Callable callable = value;
	RETURN_IF_MSG(!callable.is_valid(), vformat(R"(Tool button action "%s" is an invalid callable.)", callable));

	Ref<MultiEntityEdit> multinode = in_object;
	if (multinode.is_valid()) {
		Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
		if (edited_scene) {
			const StringName method = callable.get_method();
			for (int i = 0; i < multinode->get_entity_count(); i++) {
				Callable retarget(edited_scene->get_entity(multinode->get_entity(i)), method);
				_invoke_callable(retarget);
			}
		}
	} else {
		_invoke_callable(callable);
	}
}

void EditorInspectorToolButtonPlugin::_invoke_callable(const Callable &in_callable) {
	Variant ret;
	Callable::CallError ce;
	in_callable.callp(nullptr, 0, ret, ce);
	RETURN_IF_MSG(ce.error != Callable::CallError::CALL_OK, vformat(R"(Error calling tool button action "%s": %s)", in_callable, Variant::get_call_error_text(in_callable.get_method(), nullptr, 0, ce)));
}

bool EditorInspectorToolButtonPlugin::can_handle(Object *in_object) {
	return true;
}

bool EditorInspectorToolButtonPlugin::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	if (in_type_arg != Variant::CALLABLE || in_hint != PROPERTY_HINT_TOOL_BUTTON || !in_usage.has_flag(PROPERTY_USAGE_EDITOR)) {
		return false;
	}

	const PackedStringArray splits = in_hint_text.rsplit(",", true, 1);
	const String &hint_text = splits[0]; // Safe since `splits` cannot be empty.
	const String &hint_icon = splits.size() > 1 ? splits[1] : "Callable";

	EditorInspectorActionButton *action_button = heap_new(EditorInspectorActionButton(hint_text, hint_icon));
	action_button->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	bool is_multinode = Object::cast_to<MultiEntityEdit>(in_object);
	if (in_usage & PROPERTY_USAGE_READ_ONLY) {
		action_button->set_disabled(true);
	} else if (is_multinode) {
		const Callable callback = in_object->get(in_path);
		if (callback.is_custom()) {
			action_button->set_disabled(true);
			action_button->set_tooltip_text(TTR("The assigned tool button callback can't be used with multiple nodes."));
		}
	}
	action_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorInspectorToolButtonPlugin::_call_action).bind(in_object, in_path));

	add_custom_control(action_button);
	return true;
}

ToolButtonEditorPlugin::ToolButtonEditorPlugin() {
	Ref<EditorInspectorToolButtonPlugin> plugin;
	plugin.instantiate();
	add_inspector_plugin(plugin);
}
