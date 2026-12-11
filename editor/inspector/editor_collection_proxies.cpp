/**************************************************************************/
/*  editor_collection_proxies.cpp                                         */

#include "editor_collection_proxies.h"

#include "core/io/marshalls.h"

namespace {

int collection_element_index(const String &in_property) {
	return in_property.get_slicec('/', 1).to_int();
}

// A remote inspection sends objects as ID wrappers. The element editor takes the ID itself.
void collection_unwrap_object_id(Variant &io_value) {
	if (io_value.get_type() != Variant::OBJECT) {
		return;
	}
	if (const EncodedObjectAsID *wrapper = Object::cast_to<EncodedObjectAsID>(io_value)) {
		io_value = wrapper->get_object_id();
	}
}

} // namespace

bool EditorPropertyArrayObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const String name = in_name_arg;
	if (!name.begins_with("indices")) {
		return false;
	}
	bool found = false;
	out_ret = array.get(collection_element_index(name), &found);
	collection_unwrap_object_id(out_ret);
	return found;
}

bool EditorPropertyArrayObject::_set(const StringName &in_name_arg, const Variant &in_value) {
	const String name = in_name_arg;
	if (!name.begins_with("indices")) {
		return false;
	}
	array.set(collection_element_index(name), in_value);
	return true;
}

bool EditorPropertyDictionaryObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (!get_by_property_name(in_name_arg, out_ret)) {
		return false;
	}
	collection_unwrap_object_id(out_ret);
	return true;
}

bool EditorPropertyDictionaryObject::_set(const StringName &in_name_arg, const Variant &in_value) {
	const String name = in_name_arg;
	if (name == "new_item_key") {
		new_item_key = in_value;
		return true;
	}
	if (name == "new_item_value") {
		new_item_value = in_value;
		return true;
	}
	if (!name.begins_with("indices")) {
		return false;
	}
	// The edited object still holds the old dictionary for undo, so the edit goes to a copy.
	dict = dict.duplicate();
	dict[dict.get_key_at_index(collection_element_index(name))] = in_value;
	return true;
}

bool EditorPropertyDictionaryObject::get_by_property_name(const String &in_name_arg, Variant &out_ret) const {
	if (in_name_arg == "new_item_key") {
		out_ret = new_item_key;
	} else if (in_name_arg == "new_item_value") {
		out_ret = new_item_value;
	} else if (in_name_arg == "new_item_key_name") {
		out_ret = TTR("New Key:");
	} else if (in_name_arg == "new_item_value_name") {
		out_ret = TTR("New Value:");
	} else if (in_name_arg.begins_with("indices")) {
		out_ret = dict[dict.get_key_at_index(collection_element_index(in_name_arg))];
	} else if (in_name_arg.begins_with("keys")) {
		out_ret = dict.get_key_at_index(collection_element_index(in_name_arg));
	} else {
		return false;
	}
	return true;
}

String EditorPropertyDictionaryObject::get_property_name_for_index(int in_index) const {
	if (in_index == NEW_KEY_INDEX) {
		return "new_item_key";
	}
	return in_index == NEW_VALUE_INDEX ? String("new_item_value") : "indices/" + itos(in_index);
}

String EditorPropertyDictionaryObject::get_key_name_for_index(int in_index) const {
	if (in_index == NEW_KEY_INDEX) {
		return "new_item_key_name";
	}
	return in_index == NEW_VALUE_INDEX ? String("new_item_value_name") : "keys/" + itos(in_index);
}

String EditorPropertyDictionaryObject::get_label_for_index(int in_index) const {
	if (in_index == NEW_KEY_INDEX) {
		return TTR("New Key:");
	}
	if (in_index == NEW_VALUE_INDEX) {
		return TTR("New Value:");
	}
	return dict.get_key_at_index(in_index).get_construct_string();
}
