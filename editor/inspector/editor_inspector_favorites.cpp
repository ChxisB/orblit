/**************************************************************************/
/*  editor_inspector_favorites.cpp                                        */

#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/doc/doc_tools.h"
#include "editor/doc/editor_help.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/settings/editor_settings.h"

namespace {

using FavoriteMap = HashMap<String, PackedStringArray>;

List<PropertyInfo> list_script_properties(const Ref<Script> &in_script) {
	List<PropertyInfo> properties;
	if (in_script.is_valid()) {
		in_script->get_script_property_list(&properties);
	}
	return properties;
}

StringName get_edited_class(const Object *in_object) {
	const MultiEntityEdit *multi_edit = Object::cast_to<MultiEntityEdit>(in_object);
	return multi_edit ? multi_edit->get_edited_class_name() : in_object->get_class_name();
}

// Groups the variables of a script by the category they sit in. Only categories with favorites are kept.
HashMap<String, LocalVector<String>> group_variables_by_favorited_category(const Ref<Script> &in_script, const FavoriteMap &in_favorites) {
	HashMap<String, LocalVector<String>> variables;
	String category;
	for (const PropertyInfo &info : list_script_properties(in_script)) {
		if (info.usage & PROPERTY_USAGE_CATEGORY) {
			category = in_favorites.has(info.hint_string) ? info.hint_string : String();
		} else if ((info.usage & PROPERTY_USAGE_SCRIPT_VARIABLE) && !category.is_empty()) {
			variables[category].push_back(info.name);
		}
	}
	return variables;
}

// Appends favorites that still exist and drops the others. Returns true if any were dropped.
bool keep_existing_favorites(const HashMap<String, LocalVector<String>> &in_variables, FavoriteMap &io_favorites, PackedStringArray &r_current) {
	bool dropped = false;
	for (const KeyValue<String, LocalVector<String>> &entry : in_variables) {
		PackedStringArray kept;
		for (const String &favorite : io_favorites[entry.key]) {
			if (entry.value.has(favorite)) {
				kept.append(favorite);
			} else {
				dropped = true;
			}
		}
		r_current.append_array(kept);

		if (kept.is_empty()) {
			io_favorites.erase(entry.key);
		} else {
			io_favorites[entry.key] = kept;
		}
	}
	return dropped;
}

bool theme_item_documented(const StringName &in_class, const String &in_item) {
	HashMap<String, DocData::ClassDoc>::ConstIterator doc = EditorHelp::get_doc_data()->class_list.find(in_class);
	if (!doc) {
		return false;
	}
	for (const DocData::ThemeItemDoc &item : doc->value.theme_properties) {
		if (item.name == in_item) {
			return true;
		}
	}
	return false;
}

// Walks up from the edited class to the first one that declares the property.
StringName find_declaring_class(const StringName &in_start, const String &in_path) {
	const String theme_item = in_path.begins_with("theme_override_") ? in_path.get_slicec('/', 1) : String();

	StringName last_tried;
	for (StringName current = in_start; !current.is_empty(); current = ClassRegistry::get_parent_class_nocheck(last_tried)) {
		last_tried = current;
		const bool declared = theme_item.is_empty() ? ClassRegistry::has_property(current, in_path, true) : theme_item_documented(current, theme_item);
		if (declared) {
			return current;
		}
	}
	// "script" isn't a real property, so the root class is used for it.
	return in_path == "script" ? last_tried : StringName();
}

// Finds the script category (class name) that holds the given variable.
String find_variable_category(const Ref<Script> &in_script, const String &in_variable) {
	String category;
	for (const PropertyInfo &info : list_script_properties(in_script)) {
		if (info.usage & PROPERTY_USAGE_CATEGORY) {
			category = info.hint_string;
		} else if ((info.usage & PROPERTY_USAGE_SCRIPT_VARIABLE) && info.name == in_variable) {
			return category;
		}
	}
	return String();
}

void remove_favorite(FavoriteMap &io_favorites, const StringName &in_class, const String &in_path) {
	FavoriteMap::Iterator entry = io_favorites.find(in_class);
	if (!entry || !entry->value.has(in_path)) {
		return;
	}
	if (entry->value.size() > 1) {
		entry->value.erase(in_path);
	} else {
		io_favorites.erase(in_class);
	}
}

} // namespace

void EditorInspector::_update_current_favorites() {
	current_favorites.clear();
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	if (!can_favorite || !object) {
		return;
	}

	FavoriteMap favorites = EditorSettings::get_singleton()->get_favorite_properties();

	// Only properties from a saved script are available, so unsaved ones are ignored.
	const Ref<Script> script = object->get_script();
	const bool dropped = keep_existing_favorites(group_variables_by_favorited_category(script, favorites), favorites, current_favorites);
	if (dropped) {
		EditorSettings::get_singleton()->set_favorite_properties(favorites);
	}

	const StringName edited_class = get_edited_class(object);
	for (const KeyValue<String, PackedStringArray> &entry : favorites) {
		if (ClassRegistry::is_parent_class(edited_class, entry.key)) {
			current_favorites.append_array(entry.value);
		}
	}
}

void EditorInspector::_set_property_favorited(const String &in_path, bool in_favorited) {
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	if (!object) {
		return;
	}

	StringName owner = find_declaring_class(get_edited_class(object), in_path);
	if (owner.is_empty()) {
		owner = find_variable_category(object->get_script(), in_path);
		RETURN_IF_MSG(owner.is_empty(), "Can't favorite invalid property. If said property was from a script and recently renamed, try saving it first.");
	}

	FavoriteMap favorites = EditorSettings::get_singleton()->get_favorite_properties();
	if (in_favorited) {
		favorites[owner].append(in_path);
		current_favorites.append(in_path);
	} else {
		current_favorites.erase(in_path);
		remove_favorite(favorites, owner, in_path);
	}
	EditorSettings::get_singleton()->set_favorite_properties(favorites);

	update_tree();
}

void EditorInspector::_clear_current_favorites() {
	current_favorites.clear();
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	if (!object) {
		return;
	}

	FavoriteMap favorites = EditorSettings::get_singleton()->get_favorite_properties();
	for (const PropertyInfo &info : list_script_properties(object->get_script())) {
		if (info.usage & PROPERTY_USAGE_CATEGORY) {
			favorites.erase(info.hint_string);
		}
	}
	for (StringName current = object->get_class_name(); current; current = ClassRegistry::get_parent_class(current)) {
		favorites.erase(current);
	}

	EditorSettings::get_singleton()->set_favorite_properties(favorites);
	update_tree();
}
