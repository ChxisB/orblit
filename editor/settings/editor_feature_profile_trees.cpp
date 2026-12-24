/**************************************************************************/
/*  editor_feature_profile_trees.cpp                                      */

// The two trees of the profile dialog: what the edited profile turns off.

#include "editor/settings/editor_feature_profile.h"

#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_property_name_processor.h"
#include "editor/settings/feature_profile_rules.h"

static TreeItem *add_profile_check_item(Tree *in_tree, TreeItem *in_parent, int in_index = -1) {
	TreeItem *item = in_tree->create_item(in_parent, in_index);
	// Setting the mode clears the cell, so it comes before any text or icon.
	item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
	item->set_editable(0, true);
	item->set_selectable(0, true);
	return item;
}

static void label_profile_property_item(TreeItem *in_item, const String &in_class, const PropertyInfo &in_info, EditorPropertyNameProcessor::Style in_style) {
	const String name = in_info.name;
	const EditorPropertyNameProcessor::Style tooltip_style = EditorPropertyNameProcessor::get_tooltip_style(in_style);
	in_item->set_text(0, EditorPropertyNameProcessor::get_singleton()->process_name(name, in_style, name, in_class));
	in_item->set_tooltip_text(0, EditorPropertyNameProcessor::get_singleton()->process_name(name, tooltip_style, name, in_class));
	in_item->set_metadata(0, name);
	in_item->set_icon(0, EditorNode::get_singleton()->get_class_icon(Variant::get_type_name(in_info.type)));
	in_item->set_autowrap_mode(0, TextSystem::AUTOWRAP_WORD_SMART);
}

void EditorFeatureProfileManager::_fill_classes_from(TreeItem *in_parent, const String &in_class, const String &in_selected, int in_class_insert_index) {
	TreeItem *class_item = add_profile_check_item(class_pane.tree, in_parent, in_class_insert_index);
	class_item->set_icon(0, EditorNode::get_singleton()->get_class_icon(in_class));

	const bool disabled = edited->is_class_disabled(in_class);
	String text = in_class;
	if (disabled) {
		class_item->set_custom_color(0, class_pane.tree->get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
	} else {
		const String note = FeatureProfileRules::get_class_note(edited->is_class_editor_disabled(in_class), edited->has_class_properties_disabled(in_class));
		if (!note.is_empty()) {
			text += " " + TTR(note);
		}
	}
	class_item->set_text(0, text);
	class_item->set_metadata(0, in_class);
	class_item->set_text_overrun_behavior(0, TextSystem::OVERRUN_NO_TRIMMING);
	class_item->set_collapsed(edited->is_item_collapsed(in_class));
	// Selecting can refill the option tree at once, so it waits for the metadata above.
	if (in_class == in_selected) {
		class_item->select(0);
	}

	// A class that is off hides the classes under it.
	if (!disabled) {
		class_item->set_checked(0, true);
		_fill_child_classes(class_item, in_class, in_selected);
	}
}

void EditorFeatureProfileManager::_fill_child_classes(TreeItem *in_parent, const String &in_class, const String &in_selected) {
	List<StringName> child_classes;
	ClassRegistry::get_direct_inheriters_from_class(in_class, &child_classes);
	child_classes.sort_custom<StringName::AlphCompare>();
	for (const StringName &name : child_classes) {
		// Only engine classes are listed, not those of extensions or editor plugins.
		if (ClassRegistry::get_api_type(name) == ClassRegistry::API_CORE) {
			_fill_classes_from(in_parent, name, in_selected);
		}
	}
}

void EditorFeatureProfileManager::_fill_feature_items(TreeItem *in_root, int in_selected_feature) {
	TreeItem *features = class_pane.tree->create_item(in_root);
	features->set_text(0, TTR("Main Features:"));
	TreeItem *last_feature = nullptr;
	for (int i = 0; i < EditorFeatureProfile::FEATURE_MAX; i++) {
		const EditorFeatureProfile::Feature id = EditorFeatureProfile::Feature(i);
		if (id == EditorFeatureProfile::FEATURE_ASSET_LIB) {
			continue; // The editor has no Asset Store to turn off.
		}
		// The import dock needs the dock listed before it, so it hangs under that one.
		const bool nested = id == EditorFeatureProfile::FEATURE_IMPORT_DOCK;
		TreeItem *item = add_profile_check_item(class_pane.tree, nested ? last_feature : features);
		if (!nested) {
			last_feature = item;
		}
		item->set_text(0, TTR(EditorFeatureProfile::get_feature_name(id)));
		item->set_metadata(0, i);
		if (!edited->is_feature_disabled(id)) {
			item->set_checked(0, true);
		}
		if (i == in_selected_feature) {
			item->select(0);
		}
	}
}

void EditorFeatureProfileManager::_fill_profile_tree(const String &in_class_selected, int in_feature_selected) {
	updating_features = true;
	TreeItem *root = class_pane.tree->create_item();
	_fill_feature_items(root, in_feature_selected);
	TreeItem *classes = class_pane.tree->create_item(root);
	classes->set_text(0, TTR("Nodes and Classes:"));
	_fill_classes_from(classes, "Entity", in_class_selected);
	_fill_classes_from(classes, "Resource", in_class_selected);
	updating_features = false;
}

void EditorFeatureProfileManager::_fill_class_options(TreeItem *in_root, const String &in_class) {
	TreeItem *heading = option_pane.tree->create_item(in_root);
	heading->set_text(0, TTR("Class Options:"));

	TreeItem *option = add_profile_check_item(option_pane.tree, heading);
	option->set_checked(0, !edited->is_class_editor_disabled(in_class));
	option->set_text(0, TTR("Enable Contextual Editor"));
	option->set_metadata(0, CLASS_OPTION_DISABLE_EDITOR);
}

void EditorFeatureProfileManager::_fill_class_properties(TreeItem *in_root, const String &in_class) {
	List<PropertyInfo> props;
	ClassRegistry::get_property_list(in_class, &props, true);

	const EditorPropertyNameProcessor::Style text_style = EditorPropertyNameProcessor::get_settings_style();
	TreeItem *heading = nullptr;
	for (const PropertyInfo &info : props) {
		if (!(info.usage & PROPERTY_USAGE_EDITOR)) {
			continue;
		}
		// A class with nothing to edit gets no heading at all.
		if (!heading) {
			heading = option_pane.tree->create_item(in_root);
			heading->set_text(0, TTR("Class Properties:"));
		}
		TreeItem *item = add_profile_check_item(option_pane.tree, heading);
		item->set_checked(0, !edited->is_class_property_disabled(in_class, info.name));
		label_profile_property_item(item, in_class, info, text_style);
	}
}

void EditorFeatureProfileManager::_describe_feature(const TreeItem *in_item, int in_feature) {
	const String description = EditorFeatureProfile::get_feature_description(EditorFeatureProfile::Feature(in_feature));
	option_pane.help->set_custom_text(TTR(in_item->get_text(0)), String(), TTR(description));
}

void EditorFeatureProfileManager::_class_list_item_selected() {
	if (updating_features) {
		return;
	}

	option_pane.tree->clear();

	TreeItem *item = class_pane.tree->get_selected();
	if (!item) {
		return;
	}

	// Feature items carry the feature number and class items the class name.
	const Variant md = item->get_metadata(0);
	if (md.get_type() == Variant::INT) {
		_describe_feature(item, int(md));
		return;
	}
	if (!md.is_string()) {
		return;
	}
	const String class_name = md;
	option_pane.help->parse_symbol("class|" + class_name + "|");
	if (edited->is_class_disabled(class_name)) {
		return;
	}

	updating_features = true;
	TreeItem *root = option_pane.tree->create_item();
	_fill_class_options(root, class_name);
	_fill_class_properties(root, class_name);
	updating_features = false;
}

void EditorFeatureProfileManager::_update_selected_profile() {
	// Clearing the tree loses the selection, so note which row to pick again.
	const TreeItem *picked = class_pane.tree->get_selected();
	const Variant md = picked ? picked->get_metadata(0) : Variant();
	const String class_selected = md.is_string() ? String(md) : String();
	const int feature_selected = md.get_type() == Variant::INT ? int(md) : -1;
	class_pane.tree->clear();

	const String profile = _get_selected_profile();
	picker.actions[PROFILE_SET]->set_disabled(profile == current_profile);

	if (profile.is_empty()) {
		option_pane.tree->clear();
		edited.unref();
		return;
	}
	if (profile == current_profile) {
		// The editor holds this very object, so it is edited in place.
		edited = current;
		RETURN_IF(current.is_null());
	} else {
		edited.instantiate();
		Error err = edited->load_from_file(_get_profile_path(profile));
		RETURN_IF_MSG(err != OK, "Error when loading editor feature profile from file '" + _get_profile_path(profile) + "'.");
	}

	_fill_profile_tree(class_selected, feature_selected);
	_class_list_item_selected();
}

void EditorFeatureProfileManager::_update_profile_tree_from(TreeItem *in_edited) {
	const String edited_class = in_edited->get_metadata(0);
	TreeItem *edited_parent = in_edited->get_parent();
	const int class_insert_index = in_edited->get_index();
	edited_parent->remove_child(in_edited);
	_fill_classes_from(edited_parent, edited_class, edited_class, class_insert_index);
}

void EditorFeatureProfileManager::_class_list_item_edited() {
	if (updating_features) {
		return;
	}
	TreeItem *item = class_pane.tree->get_edited();
	if (!item) {
		return;
	}

	const bool disabled = !item->is_checked(0);
	const Variant md = item->get_metadata(0);
	if (md.is_string()) {
		const String class_name = md;
		edited->set_disable_class(class_name, disabled);
		_save_and_update();
		_update_profile_tree_from(item);
	} else if (md.get_type() == Variant::INT) {
		edited->set_disable_feature(EditorFeatureProfile::Feature(int(md)), disabled);
		_save_and_update();
	}
}

void EditorFeatureProfileManager::_class_list_item_collapsed(Object *in_item) {
	if (updating_features) {
		return;
	}
	TreeItem *item = Object::cast_to<TreeItem>(in_item);
	if (item && item->get_metadata(0).is_string()) {
		const String class_name = item->get_metadata(0);
		edited->set_item_collapsed(class_name, item->is_collapsed());
	}
}

void EditorFeatureProfileManager::_property_item_edited() {
	if (updating_features) {
		return;
	}
	const TreeItem *class_item = class_pane.tree->get_selected();
	if (!class_item) {
		return;
	}
	const Variant class_md = class_item->get_metadata(0);
	const TreeItem *item = option_pane.tree->get_edited();
	if (!class_md.is_string() || !item) {
		return;
	}

	const String class_name = class_md;
	const bool disabled = !item->is_checked(0);
	const Variant md = item->get_metadata(0);
	if (md.is_string()) {
		const String property = md;
		edited->set_disable_class_property(class_name, property, disabled);
	} else if (md.get_type() == Variant::INT && int(md) == CLASS_OPTION_DISABLE_EDITOR) {
		edited->set_disable_class_editor(class_name, disabled);
	} else {
		return;
	}
	_save_and_update();
	_update_profile_tree_from(class_pane.tree->get_selected());
}
