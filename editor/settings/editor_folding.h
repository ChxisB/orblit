/**************************************************************************/
/*  editor_folding.h                                                      */

#pragma once

#include "scene/stage/entity.h"

class Animation;

class EditorFolding {
	Vector<String> _get_unfolds(const Object *in_object);
	void _set_unfolds(Object *in_object, const Vector<String> &in_unfolds);

	void _fill_folds(const Entity *in_root, const Entity *in_node_arg, Array &in_folds, Array &resource_folds, Array &nodes_folded, HashSet<Ref<Resource>> &resources, HashSet<Ref<Animation>> &animations, Array &anim_groups_folded, HashSet<Ref<Animation>> &out_external_anims);

	void _do_object_unfolds(Object *in_object, HashSet<Ref<Resource>> &resources);
	void _do_node_unfolds(Entity *in_root, Entity *in_node_arg, HashSet<Ref<Resource>> &resources);

	Vector<String> _get_animation_folds(const Animation *in_animation);
	void _set_animation_folds(Animation *in_animation, const Vector<String> &in_unfolds);

public:
	void save_resource_folding(const Ref<Resource> &in_resource, const String &in_path);
	void load_resource_folding(Ref<Resource> in_resource, const String &in_path);

	void save_scene_folding(const Entity *in_scene_arg, const String &in_path);
	void load_scene_folding(Entity *in_scene_arg, const String &in_path);

	void unfold_scene(Entity *in_scene_arg);

	bool has_folding_data(const String &in_path);
};
