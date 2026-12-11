/**************************************************************************/
/*  animation_multi_transition_edit.cpp                                   */

#include "editor/animation/animation_state_machine_editor.h"
#include "editor/animation/animation_state_machine_rules.h"

void EditorAnimationMultiTransitionEdit::add_transition(const StringName &in_from, const StringName &in_to, Ref<AnimationNodeStateMachineTransition> in_transition) {
	transitions.push_back({ in_from, in_to, in_transition });
}

// Properties are exposed as "<index>/<name>", one group per transition.
bool EditorAnimationMultiTransitionEdit::_set(const StringName &in_name_arg, const Variant &in_property) {
	const String text = in_name_arg;
	const int index = text.get_slicec('/', 0).to_int();
	const StringName property = text.get_slicec('/', 1);

	bool found = false;
	transitions.write[index].transition->set(property, in_property, &found);
	return found;
}

bool EditorAnimationMultiTransitionEdit::_get(const StringName &in_name_arg, Variant &out_property) const {
	const String text = in_name_arg;
	const int index = text.get_slicec('/', 0).to_int();
	const StringName property = text.get_slicec('/', 1);

	if (property == "transition_path") {
		out_property = StateMachineRules::arrow_text(transitions[index].from, transitions[index].to);
		return true;
	}

	bool found = false;
	out_property = transitions[index].transition->get(property, &found);
	return found;
}

void EditorAnimationMultiTransitionEdit::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (int i = 0; i < transitions.size(); i++) {
		const String prefix = itos(i) + "/";

		PropertyInfo path_info;
		path_info.type = Variant::STRING;
		path_info.name = prefix + "transition_path";
		in_list_arg->push_back(path_info);

		List<PropertyInfo> inner;
		transitions[i].transition->get_property_list(&inner, true);
		for (const PropertyInfo &info : inner) {
			const bool hidden = info.name == "script" || info.name == "resource_name" || info.name == "resource_path" || info.name == "resource_local_to_scene";
			if (hidden || info.usage != PROPERTY_USAGE_DEFAULT) {
				continue;
			}
			PropertyInfo shown = info;
			shown.name = prefix + info.name;
			in_list_arg->push_back(shown);
		}
	}
}
