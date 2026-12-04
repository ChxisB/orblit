/**************************************************************************/
/*  editor_folding.cpp                                                    */

#include "editor_folding.h"

#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "editor/file_system/editor_paths.h"
#include "editor/inspector/editor_inspector.h"
#include "scene/animation/animation_mixer.h"
#include "scene/resources/animation.h"

Vector<String> EditorFolding::_get_unfolds(const Object *in_object) {
	Vector<String> sections;
	sections.resize(in_object->editor_get_section_folding().size());
	if (sections.size()) {
		String *w = sections.ptrw();
		int idx = 0;
		for (const String &E : in_object->editor_get_section_folding()) {
			w[idx++] = E;
		}
	}

	return sections;
}

void EditorFolding::save_resource_folding(const Ref<Resource> &in_resource, const String &in_path) {
	Ref<ConfigFile> config;
	config.instantiate();
	Vector<String> unfolds = _get_unfolds(in_resource.ptr());
	config->set_value("folding", "sections_unfolded", unfolds);

	Ref<Animation> as_anim = in_resource;
	if (as_anim.is_valid()) {
		Vector<String> folded_groups = _get_animation_folds(as_anim.ptr());
		config->set_value("folding", "animation_groups_folded", folded_groups);
	}

	String file = in_path.get_file() + "-folding-" + in_path.md5_text() + ".cfg";
	file = EditorPaths::get_singleton()->get_project_settings_dir().path_join(file);
	config->save(file);

	if (as_anim.is_valid()) {
		// Folding state have been stored into the .cfg, clear the dirty flag.
		as_anim->editor_set_folding_dirty(false);
	}
}

void EditorFolding::_set_unfolds(Object *in_object, const Vector<String> &in_unfolds) {
	int uc = in_unfolds.size();
	const String *r = in_unfolds.ptr();
	in_object->editor_clear_section_folding();
	for (int i = 0; i < uc; i++) {
		in_object->editor_set_section_unfold(r[i], true, true);
	}
}

void EditorFolding::load_resource_folding(Ref<Resource> in_resource, const String &in_path) {
	Ref<ConfigFile> config;
	config.instantiate();

	String file = in_path.get_file() + "-folding-" + in_path.md5_text() + ".cfg";
	file = EditorPaths::get_singleton()->get_project_settings_dir().path_join(file);

	if (config->load(file) != OK) {
		return;
	}

	Vector<String> unfolds;

	if (config->has_section_key("folding", "sections_unfolded")) {
		unfolds = config->get_value("folding", "sections_unfolded");
	}
	_set_unfolds(in_resource.ptr(), unfolds);

	Ref<Animation> anim = in_resource;
	if (anim.is_valid() && config->has_section_key("folding", "animation_groups_folded")) {
		Vector<String> folded_groups = config->get_value("folding", "animation_groups_folded");
		_set_animation_folds(anim.ptr(), folded_groups);
	}
}

void EditorFolding::_fill_folds(const Entity *in_root, const Entity *in_node_arg, Array &in_folds, Array &resource_folds, Array &nodes_folded, HashSet<Ref<Resource>> &resources, HashSet<Ref<Animation>> &animations, Array &anim_groups_folded, HashSet<Ref<Animation>> &out_external_anims) {
	if (in_root != in_node_arg) {
		if (!in_node_arg->get_owner()) {
			return; //not owned, bye
		}
		if (in_node_arg->get_owner() != in_root && !in_root->is_editable_instance(in_node_arg->get_owner())) {
			return;
		}
	}

	if (in_node_arg->is_displayed_folded()) {
		nodes_folded.push_back(in_root->get_path_to(in_node_arg));
	}
	Vector<String> unfolds = _get_unfolds(in_node_arg);

	if (unfolds.size()) {
		in_folds.push_back(in_root->get_path_to(in_node_arg));
		in_folds.push_back(unfolds);
	}

	const AnimationMixer *anim_mixer = Object::cast_to<AnimationMixer>(in_node_arg);
	if (anim_mixer) {
		LocalVector<StringName> anim_names;
		anim_mixer->get_animation_list(&anim_names);
		for (const StringName &anim_name : anim_names) {
			Ref<Animation> anim = anim_mixer->get_animation(anim_name);
			if (anim.is_valid() && !animations.has(anim) && !anim->get_path().is_empty()) {
				if (anim->get_path().is_resource_file()) {
					// Save .cfg separate from external animation resource.
					if (anim->editor_is_folding_dirty()) {
						out_external_anims.insert(anim);
					}
				} else {
					Vector<String> anim_folds = _get_animation_folds(anim.ptr());
					anim_groups_folded.push_back(anim->get_path());
					anim_groups_folded.push_back(anim_folds);
				}
				animations.insert(anim);
			}
		}
	}

	List<PropertyInfo> plist;
	in_node_arg->get_property_list(&plist);
	for (const PropertyInfo &E : plist) {
		if (E.usage & PROPERTY_USAGE_EDITOR) {
			if (E.type == Variant::OBJECT) {
				Ref<Resource> res = in_node_arg->get(E.name);
				if (res.is_valid() && !resources.has(res) && !res->get_path().is_empty() && !res->get_path().is_resource_file()) {
					Vector<String> res_unfolds = _get_unfolds(res.ptr());
					resource_folds.push_back(res->get_path());
					resource_folds.push_back(res_unfolds);
					resources.insert(res);
				}
			}
		}
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_fill_folds(in_root, in_node_arg->get_child(i), in_folds, resource_folds, nodes_folded, resources, animations, anim_groups_folded, out_external_anims);
	}
}

void EditorFolding::save_scene_folding(const Entity *in_scene_arg, const String &in_path) {
	RETURN_IF_NULL(in_scene_arg);

	Ref<FileAccess> file_check = FileAccess::create(FileAccess::ACCESS_RESOURCES);
	if (!file_check->file_exists(in_path)) { //This can happen when creating scene from FilesystemDock. It has path, but no file.
		return;
	}

	Ref<ConfigFile> config;
	config.instantiate();

	Array unfolds, res_unfolds;
	HashSet<Ref<Resource>> resources;
	Array nodes_folded;
	HashSet<Ref<Animation>> animations;
	Array anim_groups_folded;
	HashSet<Ref<Animation>> external_anims;
	_fill_folds(in_scene_arg, in_scene_arg, unfolds, res_unfolds, nodes_folded, resources, animations, anim_groups_folded, external_anims);

	config->set_value("folding", "node_unfolds", unfolds);
	config->set_value("folding", "resource_unfolds", res_unfolds);
	config->set_value("folding", "nodes_folded", nodes_folded);
	config->set_value("folding", "animation_groups_folded", anim_groups_folded);

	String file = in_path.get_file() + "-folding-" + in_path.md5_text() + ".cfg";
	file = EditorPaths::get_singleton()->get_project_settings_dir().path_join(file);
	config->save(file);

	// Special case for persist folding for external (resource-file) animations referenced by the scene.
	for (const Ref<Animation> &anim : external_anims) {
		save_resource_folding(anim, anim->get_path());
	}
}

void EditorFolding::load_scene_folding(Entity *in_scene_arg, const String &in_path) {
	Ref<ConfigFile> config;
	config.instantiate();

	String file = in_path.get_file() + "-folding-" + in_path.md5_text() + ".cfg";
	file = EditorPaths::get_singleton()->get_project_settings_dir().path_join(file);

	if (config->load(file) != OK) {
		return;
	}

	Array unfolds;
	if (config->has_section_key("folding", "node_unfolds")) {
		unfolds = config->get_value("folding", "node_unfolds");
	}
	Array res_unfolds;
	if (config->has_section_key("folding", "resource_unfolds")) {
		res_unfolds = config->get_value("folding", "resource_unfolds");
	}
	Array nodes_folded;
	if (config->has_section_key("folding", "nodes_folded")) {
		nodes_folded = config->get_value("folding", "nodes_folded");
	}
	Array animation_groups_folded;
	if (config->has_section_key("folding", "animation_groups_folded")) {
		animation_groups_folded = config->get_value("folding", "animation_groups_folded");
	}

	RETURN_IF(unfolds.size() & 1);
	RETURN_IF(res_unfolds.size() & 1);
	RETURN_IF(animation_groups_folded.size() & 1);

	for (int i = 0; i < unfolds.size(); i += 2) {
		EntityPath path2 = unfolds[i];
		Vector<String> un = unfolds[i + 1];
		Entity *node = in_scene_arg->get_entity_or_null(path2);
		if (!node) {
			continue;
		}
		_set_unfolds(node, un);
	}

	for (int i = 0; i < res_unfolds.size(); i += 2) {
		String path2 = res_unfolds[i];
		Ref<Resource> res = ResourceCache::get_ref(path2);
		if (res.is_null()) {
			continue;
		}

		Vector<String> unfolds2 = res_unfolds[i + 1];
		_set_unfolds(res.ptr(), unfolds2);
	}

	for (int i = 0; i < nodes_folded.size(); i++) {
		EntityPath fold_path = nodes_folded[i];
		if (in_scene_arg->has_entity(fold_path)) {
			Entity *node = in_scene_arg->get_entity(fold_path);
			node->set_display_folded(true);
		}
	}

	for (int i = 0; i < animation_groups_folded.size(); i += 2) {
		String path2 = animation_groups_folded[i];
		Ref<Animation> anim = ResourceCache::get_ref(path2);
		if (anim.is_null()) {
			continue;
		}

		Vector<String> folded_groups = animation_groups_folded[i + 1];
		_set_animation_folds(anim.ptr(), folded_groups);
	}
}

bool EditorFolding::has_folding_data(const String &in_path) {
	String file = in_path.get_file() + "-folding-" + in_path.md5_text() + ".cfg";
	file = EditorPaths::get_singleton()->get_project_settings_dir().path_join(file);
	return FileAccess::exists(file);
}

void EditorFolding::_do_object_unfolds(Object *in_object, HashSet<Ref<Resource>> &resources) {
	List<PropertyInfo> plist;
	in_object->get_property_list(&plist);
	String group_base;
	String group;

	HashSet<String> unfold_group;

	for (const PropertyInfo &E : plist) {
		if (E.usage & PROPERTY_USAGE_CATEGORY) {
			group = "";
			group_base = "";
		}
		if (E.usage & PROPERTY_USAGE_GROUP) {
			group = E.name;
			group_base = E.hint_string;
			if (group_base.ends_with("_")) {
				group_base = group_base.substr(0, group_base.length() - 1);
			}
		}

		//can unfold
		if (E.usage & PROPERTY_USAGE_EDITOR) {
			if (!group.is_empty()) { //group
				if (group_base.is_empty() || E.name.begins_with(group_base)) {
					bool can_revert = EditorPropertyRevert::can_property_revert(in_object, E.name);
					if (can_revert) {
						unfold_group.insert(group);
					}
				}
			} else { //path
				int last = E.name.rfind_char('/');
				if (last != -1) {
					bool can_revert = EditorPropertyRevert::can_property_revert(in_object, E.name);
					if (can_revert) {
						unfold_group.insert(E.name.substr(0, last));
					}
				}
			}

			if (E.type == Variant::OBJECT) {
				Ref<Resource> res = in_object->get(E.name);
				if (res.is_valid() && !resources.has(res) && !res->get_path().is_empty() && !res->get_path().is_resource_file()) {
					resources.insert(res);
					_do_object_unfolds(res.ptr(), resources);
				}
			}
		}
	}

	for (const String &E : unfold_group) {
		in_object->editor_set_section_unfold(E, true);
	}
}

void EditorFolding::_do_node_unfolds(Entity *in_root, Entity *in_node_arg, HashSet<Ref<Resource>> &resources) {
	if (in_root != in_node_arg) {
		if (!in_node_arg->get_owner()) {
			return; //not owned, bye
		}
		if (in_node_arg->get_owner() != in_root && !in_root->is_editable_instance(in_node_arg)) {
			return;
		}
	}

	_do_object_unfolds(in_node_arg, resources);

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_do_node_unfolds(in_root, in_node_arg->get_child(i), resources);
	}
}

void EditorFolding::unfold_scene(Entity *in_scene_arg) {
	HashSet<Ref<Resource>> resources;
	_do_node_unfolds(in_scene_arg, in_scene_arg, resources);
}

Vector<String> EditorFolding::_get_animation_folds(const Animation *in_animation) {
	Vector<String> folded_groups;
	folded_groups.resize(in_animation->editor_get_folded_groups().size());
	if (folded_groups.size()) {
		String *w = folded_groups.ptrw();
		int idx = 0;
		for (const StringName &group_name : in_animation->editor_get_folded_groups()) {
			w[idx++] = group_name;
		}
	}

	return folded_groups;
}

void EditorFolding::_set_animation_folds(Animation *in_animation, const Vector<String> &in_folds) {
	in_animation->editor_clear_folded_groups();
	for (const String &group_name : in_folds) {
		in_animation->editor_add_folded_group(group_name);
	}
}
