/**************************************************************************/
/*  property_utils.cpp                                                    */

#include "property_utils.h"

#include "core/config/engine.h"
#include "core/containers/local_vector.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "scene/resources/prefab.h"

#ifdef TOOLS_ENABLED
#include "editor/editor_node.h"
#endif // TOOLS_ENABLED

bool PropertyUtils::is_property_value_different(const Object *in_object, const Variant &in_a_arg, const Variant &in_b_arg) {
	if (in_a_arg.get_type() == Variant::FLOAT && in_b_arg.get_type() == Variant::FLOAT) {
		// This must be done because, as some scenes save as text, there might be a tiny difference in floats due to numerical error.
		return !Math::is_equal_approx((float)in_a_arg, (float)in_b_arg);
	} else if (in_a_arg.get_type() == Variant::ENTITY_PATH && in_b_arg.get_type() == Variant::OBJECT) {
		// With properties of type Entity, left side is EntityPath, while right side is Entity.
		const Entity *base_node = Object::cast_to<Entity>(in_object);
		const Entity *target_node = Object::cast_to<Entity>(in_b_arg);
		if (base_node && target_node) {
			return in_a_arg != base_node->get_path_to(target_node);
		}
	}

	if (in_a_arg.get_type() == Variant::ARRAY && in_b_arg.get_type() == Variant::ARRAY) {
		const Entity *base_node = Object::cast_to<Entity>(in_object);
		Array array1 = in_a_arg;
		Array array2 = in_b_arg;

		if (base_node && !array1.is_empty() && array2.size() == array1.size() && array1[0].get_type() == Variant::ENTITY_PATH && array2[0].get_type() == Variant::OBJECT) {
			// Like above, but EntityPaths/Nodes are inside arrays.
			for (int i = 0; i < array1.size(); i++) {
				const Entity *target_node = Object::cast_to<Entity>(array2[i]);
				if (!target_node || array1[i] != base_node->get_path_to(target_node)) {
					return true;
				}
			}
			return false;
		}
	}

	// For our purposes, treating null object as NIL is the right thing to do
	const Variant &a = in_a_arg.get_type() == Variant::OBJECT && (Object *)in_a_arg == nullptr ? Variant() : in_a_arg;
	const Variant &b = in_b_arg.get_type() == Variant::OBJECT && (Object *)in_b_arg == nullptr ? Variant() : in_b_arg;
	return a != b;
}

Variant PropertyUtils::get_property_default_value(const Object *in_object, const StringName &in_property, bool *out_is_valid, const Vector<SceneState::PackState> *in_states_stack_cache, bool in_update_exports, const Entity *in_owner, bool *out_is_class_default) {
	// This function obeys the way property values are set when an object is instantiated,
	// which is the following (the latter wins):
	// 1. Default value from builtin class
	// 2. Default value from script exported variable (from the topmost script)
	// 3. Value overrides from the instantiation/inheritance stack

	if (out_is_class_default) {
		*out_is_class_default = false;
	}
	if (out_is_valid) {
		*out_is_valid = false;
	}

	// Handle special case "script" property, where the default value is either null or the custom type script.
	// Do this only if there's no states stack cache to trace for default values.
	if (!in_states_stack_cache && in_property == CoreStringName(script) && in_object->has_meta(SCENE_NAME(_custom_type_script))) {
		Ref<Script> ct_scr = get_custom_type_script(in_object);
		if (out_is_valid) {
			*out_is_valid = true;
		}
		return ct_scr;
	}

	Ref<Script> topmost_script;

	if (const Entity *node = Object::cast_to<Entity>(in_object)) {
		// Check inheritance/instantiation ancestors
		const Vector<SceneState::PackState> &states_stack = in_states_stack_cache ? *in_states_stack_cache : PropertyUtils::get_node_states_stack(node, in_owner);
		for (int i = 0; i < states_stack.size(); ++i) {
			const SceneState::PackState &ia = states_stack[i];
			bool found = false;
			bool node_deferred = false;
			Variant value_in_ancestor = ia.state->get_property_value(ia.node, in_property, found, node_deferred);
			if (found) {
				if (out_is_valid) {
					*out_is_valid = true;
				}
				// Replace properties stored as EntityPaths with actual Nodes.
				// Otherwise, the property value would be considered as overridden.
				if (node_deferred) {
					if (value_in_ancestor.get_type() == Variant::ARRAY) {
						Array paths = value_in_ancestor;

						bool valid = false;
						Array array = node->get(in_property, &valid);
						CONTINUE_IF(!valid);
						array = array.duplicate();

						array.resize(paths.size());
						for (int j = 0; j < array.size(); j++) {
							array.set(j, node->get_entity_or_null(paths[j]));
						}
						value_in_ancestor = array;
					} else {
						value_in_ancestor = node->get_entity_or_null(value_in_ancestor);
					}
				}
				return value_in_ancestor;
			}
			// Save script for later
			bool has_script = false;
			Variant script = ia.state->get_property_value(ia.node, CACHED_NAME("script"), has_script, node_deferred);
			if (has_script) {
				Ref<Script> scr = script;
				if (scr.is_valid()) {
					topmost_script = scr;
				}
			}
		}
	}

	// Let's see what default is set by the topmost script having a default, if any
	if (topmost_script.is_null()) {
		topmost_script = in_object->get_script();
	}
	if (topmost_script.is_valid()) {
		// Should be called in the editor only and not at runtime,
		// otherwise it can cause problems because of missing instance state support
		if (in_update_exports && Engine::get_singleton()->is_editor_hint()) {
			topmost_script->update_exports();
		}
		Variant default_value;
		if (topmost_script->get_property_default_value(in_property, default_value)) {
			if (out_is_valid) {
				*out_is_valid = true;
			}
			return default_value;
		}
	}

	// Fall back to the default from the native class
	{
		if (out_is_class_default) {
			*out_is_class_default = true;
		}
		bool valid = false;
		Variant value = ClassRegistry::class_get_default_property_value(in_object->get_class_name(), in_property, &valid);
		if (valid) {
			if (out_is_valid) {
				*out_is_valid = true;
			}
			return value;
		} else {
			// Heuristically check if this is a synthetic property (whatever/0, whatever/1, etc.)
			// because they are not in the class DB yet must have a default (null).
			String prop_str = String(in_property);
			int p = prop_str.rfind_char('/');
			if (p != -1 && p < prop_str.length() - 1) {
				bool all_digits = true;
				for (int i = p + 1; i < prop_str.length(); i++) {
					if (!is_digit(prop_str[i])) {
						all_digits = false;
						break;
					}
				}
				if (out_is_valid) {
					*out_is_valid = all_digits;
				}
			}
			return Variant();
		}
	}
}

// Like SceneState::PackState, but using a raw pointer to avoid the cost of
// updating the reference count during the internal work of the functions below
namespace {
struct _FastPackState {
	SceneState *state = nullptr;
	int node = -1;
};
} // namespace

static bool _collect_inheritance_chain(const Ref<SceneState> &in_state_arg, const EntityPath &in_path, LocalVector<_FastPackState> &out_states_stack) {
	bool found = false;

	LocalVector<_FastPackState> inheritance_states;

	Ref<SceneState> state = in_state_arg;
	while (state.is_valid()) {
		int node = state->find_node_by_path(in_path);
		if (node >= 0) {
			// This one has state for this node
			inheritance_states.push_back({ state.ptr(), node });
			found = true;
		}
		state = state->get_base_scene_state();
	}

	if (inheritance_states.size() > 0) {
		for (int i = inheritance_states.size() - 1; i >= 0; --i) {
			out_states_stack.push_back(inheritance_states[i]);
		}
	}

	return found;
}

Vector<SceneState::PackState> PropertyUtils::get_node_states_stack(const Entity *in_node_arg, const Entity *in_owner, bool *out_instantiated_by_owner) {
	if (out_instantiated_by_owner) {
		*out_instantiated_by_owner = true;
	}

	LocalVector<_FastPackState> states_stack;
	{
		const Entity *owner = in_owner;
#ifdef TOOLS_ENABLED
		if (!in_owner && Engine::get_singleton()->is_editor_hint()) {
			owner = EditorNode::get_singleton()->get_edited_scene();
		}
#endif

		const Entity *n = in_node_arg;
		while (n) {
			if (n == owner) {
				const Ref<SceneState> &state = n->get_scene_inherited_state();
				if (_collect_inheritance_chain(state, n->get_path_to(in_node_arg), states_stack)) {
					if (out_instantiated_by_owner) {
						*out_instantiated_by_owner = false;
					}
				}
				break;
			} else if (n->is_instance()) {
				const Ref<SceneState> &state = n->get_scene_instance_state();
				_collect_inheritance_chain(state, n->get_path_to(in_node_arg), states_stack);
			}
			n = n->get_owner();
		}
	}

	// Convert to the proper type for returning, inverting the vector on the go
	// (it was more convenient to fill the vector in reverse order)
	Vector<SceneState::PackState> states_stack_ret;
	{
		states_stack_ret.resize(states_stack.size());
		_FastPackState *ps = states_stack.ptr();
		if (states_stack.size() > 0) {
			for (int i = states_stack.size() - 1; i >= 0; --i) {
				states_stack_ret.write[i].state.reference_ptr(ps->state);
				states_stack_ret.write[i].node = ps->node;
				++ps;
			}
		}
	}
	return states_stack_ret;
}

void PropertyUtils::assign_custom_type_script(Object *in_object, const Ref<Script> &in_script) {
	RETURN_IF_NULL(in_object);
	RETURN_IF(in_script.is_null());

	const String &path = in_script->get_path();
	RETURN_IF(!path.is_resource_file());

	ResourceUID::ID script_uid = ResourceLoader::get_resource_uid(path);
	if (script_uid != ResourceUID::INVALID_ID) {
		in_object->set_meta(SCENE_NAME(_custom_type_script), ResourceUID::get_singleton()->id_to_text(script_uid));
	}
}

Ref<Script> PropertyUtils::get_custom_type_script(const Object *in_object) {
	Variant custom_script = in_object->get_meta(SCENE_NAME(_custom_type_script));
	ResourceUID::ID id = ResourceUID::get_singleton()->text_to_id(custom_script);
	if (unlikely(id == ResourceUID::INVALID_ID || !ResourceUID::get_singleton()->has_id(id))) {
		const_cast<Object *>(in_object)->remove_meta(SCENE_NAME(_custom_type_script));
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<Script>(), vformat("Invalid custom type script UID: %s. Removing.", custom_script.operator String()));
	} else {
		custom_script = ResourceUID::get_singleton()->get_id_path(id);
	}
	return ResourceLoader::load(custom_script);
}
