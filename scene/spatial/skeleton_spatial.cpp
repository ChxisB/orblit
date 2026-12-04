/**************************************************************************/
/*  skeleton_spatial.cpp                                                       */

#include "skeleton_spatial.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/spatial/skeleton_modifier_spatial.h"
#include "systems/rendering/rendering_system.h"

void SkinReference::_skin_changed() {
	if (skeleton_node) {
		skeleton_node->_make_dirty();
	}
	skeleton_version = 0;
}

void SkinReference::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_skeleton"), &SkinReference::get_skeleton);
	ClassRegistry::bind_method(D_METHOD("get_skin"), &SkinReference::get_skin);
}

RID SkinReference::get_skeleton() const {
	return skeleton;
}

Ref<Skin> SkinReference::get_skin() const {
	return skin;
}

SkinReference::~SkinReference() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	if (skeleton_node) {
		skeleton_node->skin_bindings.erase(this);
	}
	RS::get_singleton()->free_rid(skeleton);
}

///////////////////////////////////////

bool Skeleton3D::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;

	if (!path.begins_with("bones/")) {
		return false;
	}

	uint32_t which = path.get_slicec('/', 1).to_int();
	String what = path.get_slicec('/', 2);

	if (which == bones.size() && what == "name") {
		add_bone(in_value);
		return true;
	}

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(which, bones.size(), false);

	if (what == "parent") {
		set_bone_parent(which, in_value);
	} else if (what == "rest") {
		set_bone_rest(which, in_value);
	} else if (what == "enabled") {
		set_bone_enabled(which, in_value);
	} else if (what == "position") {
		set_bone_pose_position(which, in_value);
	} else if (what == "rotation") {
		set_bone_pose_rotation(which, in_value);
	} else if (what == "scale") {
		set_bone_pose_scale(which, in_value);
	} else if (what == "skin_scale") {
		set_bone_skin_scale(which, in_value);
	} else if (what == "bone_meta") {
		set_bone_meta(which, path.get_slicec('/', 3), in_value);
	} else {
		return false;
	}

	return true;
}

bool Skeleton3D::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;

	if (!path.begins_with("bones/")) {
		return false;
	}

	uint32_t which = path.get_slicec('/', 1).to_int();
	String what = path.get_slicec('/', 2);

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(which, bones.size(), false);

	if (what == "name") {
		out_ret = get_bone_name(which);
	} else if (what == "parent") {
		out_ret = get_bone_parent(which);
	} else if (what == "rest") {
		out_ret = get_bone_rest(which);
	} else if (what == "enabled") {
		out_ret = is_bone_enabled(which);
	} else if (what == "position") {
		out_ret = get_bone_pose_position(which);
	} else if (what == "rotation") {
		out_ret = get_bone_pose_rotation(which);
	} else if (what == "scale") {
		out_ret = get_bone_pose_scale(which);
	} else if (what == "skin_scale") {
		out_ret = get_bone_skin_scale(which);
	} else if (what == "bone_meta") {
		out_ret = get_bone_meta(which, path.get_slicec('/', 3));
	} else {
		return false;
	}

	return true;
}

bool Skeleton3D::_property_can_revert(const StringName &in_name_arg) const {
	String path = in_name_arg;
	if (!path.begins_with("bones/")) {
		return false;
	}
	uint32_t which = path.get_slicec('/', 1).to_int();
	if (which >= bones.size()) {
		return false;
	}
	String what = path.get_slicec('/', 2);
	if (what == "skin_scale") {
		return bones[which].skin_scale != DEFAULT_SKIN_SCALE;
	}
	return false;
}

bool Skeleton3D::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	String path = in_name_arg;
	if (!path.begins_with("bones/")) {
		return false;
	}
	uint32_t which = path.get_slicec('/', 1).to_int();
	if (which >= bones.size()) {
		return false;
	}
	String what = path.get_slicec('/', 2);
	if (what == "skin_scale") {
		out_property = DEFAULT_SKIN_SCALE;
		return true;
	}
	return false;
}

void Skeleton3D::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (uint32_t i = 0; i < bones.size(); i++) {
		const String prep = vformat("%s/%d/", "bones", i);

		int enabled_usage = PROPERTY_USAGE_NO_EDITOR;
		int xform_usage = PROPERTY_USAGE_NO_EDITOR;
		if (is_show_rest_only()) {
			enabled_usage |= PROPERTY_USAGE_READ_ONLY;
			xform_usage |= PROPERTY_USAGE_READ_ONLY;
		} else if (!is_bone_enabled(i)) {
			xform_usage |= PROPERTY_USAGE_READ_ONLY;
		}

		in_list_arg->push_back(PropertyInfo(Variant::STRING, prep + "name", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		in_list_arg->push_back(PropertyInfo(Variant::INT, prep + "parent", PROPERTY_HINT_RANGE, "-1," + itos(bones.size() - 1) + ",1", PROPERTY_USAGE_NO_EDITOR));
		in_list_arg->push_back(PropertyInfo(Variant::TRANSFORM3D, prep + "rest", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_READ_ONLY));
		in_list_arg->push_back(PropertyInfo(Variant::BOOL, prep + "enabled", PROPERTY_HINT_NONE, "", enabled_usage));
		in_list_arg->push_back(PropertyInfo(Variant::VECTOR3, prep + "position", PROPERTY_HINT_NONE, "", xform_usage));
		in_list_arg->push_back(PropertyInfo(Variant::QUATERNION, prep + "rotation", PROPERTY_HINT_NONE, "", xform_usage));
		in_list_arg->push_back(PropertyInfo(Variant::VECTOR3, prep + "scale", PROPERTY_HINT_NONE, "", xform_usage));
		in_list_arg->push_back(PropertyInfo(Variant::VECTOR3, prep + "skin_scale", PROPERTY_HINT_NONE, "", xform_usage));

		for (const KeyValue<StringName, Variant> &K : bones[i].metadata) {
			PropertyInfo pi = PropertyInfo(bones[i].metadata[K.key].get_type(), prep + "bone_meta/" + K.key, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR);
			in_list_arg->push_back(pi);
		}
	}
}

void Skeleton3D::_update_process_order() const {
	if (!process_order_dirty) {
		return;
	}

	Bone *bonesptr = bones.ptr();
	int len = bones.size();

	parentless_bones.clear();

	for (int i = 0; i < len; i++) {
		bonesptr[i].child_bones.clear();
	}

	for (int i = 0; i < len; i++) {
		if (bonesptr[i].parent >= len) {
			// Validate this just in case.
			PRINT_ERROR("Bone " + itos(i) + " has invalid parent: " + itos(bonesptr[i].parent));
			bonesptr[i].parent = -1;
		}

		if (bonesptr[i].parent != -1) {
			int parent_bone_idx = bonesptr[i].parent;

			// Check to see if this node is already added to the parent.
			if (!bonesptr[parent_bone_idx].child_bones.has(i)) {
				// Add the child node.
				bonesptr[parent_bone_idx].child_bones.push_back(i);
			} else {
				PRINT_ERROR("Skeleton3D parenthood graph is cyclic");
			}
		} else {
			parentless_bones.push_back(i);
		}
	}

	concatenated_bone_names = StringName();

	_update_bones_nested_set();

	process_order_dirty = false;

	const_cast<Skeleton3D *>(this)->emit_signal("bone_list_changed");
}

void Skeleton3D::_update_bone_names() const {
	String names;
	for (uint32_t i = 0; i < bones.size(); i++) {
		if (i > 0) {
			names += ",";
		}
		names += bones[i].name;
	}
	concatenated_bone_names = StringName(names);
}

StringName Skeleton3D::get_concatenated_bone_names() const {
	if (concatenated_bone_names == StringName()) {
		_update_bone_names();
	}
	return concatenated_bone_names;
}

void Skeleton3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_process_changed();
		} break;
		case NOTIFICATION_POST_ENTER_STAGE: {
			_make_dirty();
			_make_modifiers_dirty();
			force_update_all_dirty_bones();
			update_flags |= UPDATE_FLAG_POSE;
			_notification(NOTIFICATION_UPDATE_SKELETON);
		} break;
#ifdef TOOLS_ENABLED
		case NOTIFICATION_EDITOR_PRE_SAVE: {
			saving = true;
		} break;
		case NOTIFICATION_EDITOR_POST_SAVE: {
			saving = false;
		} break;
#endif // TOOLS_ENABLED
		case NOTIFICATION_UPDATE_SKELETON: {
			// Update bone transforms to apply unprocessed poses.
			force_update_all_dirty_bones();

			updating = true;

			Bone *bonesptr = bones.ptr();
			int len = bones.size();

			LocalVector<bool> bone_global_pose_dirty_backup;

			// Process modifiers.

			LocalVector<BonePoseBackup> bones_backup;
			_find_modifiers();
			if (!modifiers.is_empty()) {
				bones_backup.resize(bones.size());
				// Store unmodified bone poses.
				for (uint32_t i = 0; i < bones.size(); i++) {
					bones_backup[i].save(bonesptr[i]);
				}
				// Store dirty flags for global bone poses.
				bone_global_pose_dirty_backup = bone_global_pose_dirty;

				if (update_flags & UPDATE_FLAG_MODIFIER) {
					_process_modifiers();
				}
			}

			// Abort if pose is not changed.
			if (!(update_flags & UPDATE_FLAG_POSE)) {
				updating = false;
				update_flags = UPDATE_FLAG_NONE;
				return;
			}

			emit_signal(SCENE_NAME(skeleton_updated));

			// Update skins.
			RenderingSystem *rs = RenderingSystem::get_singleton();
			for (SkinReference *E : skin_bindings) {
				const Skin *skin = E->skin.operator->();
				RID skeleton = E->skeleton;
				uint32_t bind_count = skin->get_bind_count();

				if (E->bind_count != bind_count) {
					RS::get_singleton()->skeleton_allocate_data(skeleton, bind_count);
					E->bind_count = bind_count;
					E->skin_bone_indices.resize(bind_count);
					E->skin_bone_indices_ptrs = E->skin_bone_indices.ptrw();
				}

				if (E->skeleton_version != version) {
					for (uint32_t i = 0; i < bind_count; i++) {
						StringName bind_name = skin->get_bind_name(i);

						if (bind_name != StringName()) {
							// Bind name used, use this.
							bool found = false;
							for (int j = 0; j < len; j++) {
								if (bonesptr[j].name == bind_name) {
									E->skin_bone_indices_ptrs[i] = j;
									found = true;
									break;
								}
							}

							if (!found) {
								PRINT_ERROR("Skin bind #" + itos(i) + " contains named bind '" + String(bind_name) + "' but Skeleton3D has no bone by that name.");
								E->skin_bone_indices_ptrs[i] = 0;
							}
						} else if (skin->get_bind_bone(i) >= 0) {
							int bind_index = skin->get_bind_bone(i);
							if (bind_index >= len) {
								PRINT_ERROR("Skin bind #" + itos(i) + " contains bone index bind: " + itos(bind_index) + " , which is greater than the skeleton bone count: " + itos(len) + ".");
								E->skin_bone_indices_ptrs[i] = 0;
							} else {
								E->skin_bone_indices_ptrs[i] = bind_index;
							}
						} else {
							PRINT_ERROR("Skin bind #" + itos(i) + " does not contain a name nor a bone index.");
							E->skin_bone_indices_ptrs[i] = 0;
						}
					}

					E->skeleton_version = version;
				}

				for (uint32_t i = 0; i < bind_count; i++) {
					uint32_t bone_index = E->skin_bone_indices_ptrs[i];
					CONTINUE_IF(bone_index >= (uint32_t)len);
					Transform3D bind_pose_transform = skin->get_bind_pose(i);
					if (bonesptr[bone_index].is_skin_scaled) {
						bind_pose_transform = bind_pose_transform.scaled(bonesptr[bone_index].skin_scale);
					}
					rs->skeleton_bone_set_transform(skeleton, i, bonesptr[bone_index].global_pose * bind_pose_transform);
				}
			}

			if (!modifiers.is_empty()) {
				// Restore unmodified bone poses.
				for (uint32_t i = 0; i < bones.size(); i++) {
					bones_backup[i].restore(bones[i]);
				}
				// Restore dirty flags for global bone poses.
				bone_global_pose_dirty = bone_global_pose_dirty_backup;
			}

			updating = false;
			update_flags = UPDATE_FLAG_NONE;
		} break;
		case NOTIFICATION_INTERNAL_FRAME: {
			advance(get_frame_delta());
		} break;
		case NOTIFICATION_INTERNAL_STEP: {
			advance(get_step_delta());
		} break;
	}
}

void Skeleton3D::advance(double in_delta_arg) {
	_find_modifiers();
	if (!modifiers.is_empty()) {
		update_delta += in_delta_arg; // Accumulate delta for manual advance as it needs to process in deferred update.
		_update_deferred(UPDATE_FLAG_MODIFIER);
	}
}

void Skeleton3D::set_modifier_callback_mode_process(Skeleton3D::ModifierCallbackModeProcess in_mode) {
	if (modifier_callback_mode_process == in_mode) {
		return;
	}
	modifier_callback_mode_process = in_mode;
	_process_changed();
}

Skeleton3D::ModifierCallbackModeProcess Skeleton3D::get_modifier_callback_mode_process() const {
	return modifier_callback_mode_process;
}

void Skeleton3D::_process_changed() {
	if (modifier_callback_mode_process == MODIFIER_CALLBACK_MODE_PROCESS_IDLE) {
		set_internal_frame_enabled(true);
		set_internal_step_enabled(false);
	} else if (modifier_callback_mode_process == MODIFIER_CALLBACK_MODE_PROCESS_PHYSICS) {
		set_internal_frame_enabled(false);
		set_internal_step_enabled(true);
	} else {
		set_internal_frame_enabled(false);
		set_internal_step_enabled(false);
	}
}

void Skeleton3D::_make_modifiers_dirty() {
	modifiers_dirty = true;
	_update_deferred(UPDATE_FLAG_MODIFIER);
}

void Skeleton3D::_update_bones_nested_set() const {
	nested_set_offset_to_bone_index.resize(bones.size());
	bone_global_pose_dirty.resize(bones.size());
	_make_bone_global_poses_dirty();

	int offset = 0;
	for (int bone : parentless_bones) {
		offset += _update_bone_nested_set(bone, offset);
	}
}

int Skeleton3D::_update_bone_nested_set(int in_bone, int in_offset_arg) const {
	Bone &bone = bones[in_bone];
	int offset = in_offset_arg + 1;
	int span = 1;

	for (int child_bone : bone.child_bones) {
		int subspan = _update_bone_nested_set(child_bone, offset);
		offset += subspan;
		span += subspan;
	}

	nested_set_offset_to_bone_index[in_offset_arg] = in_bone;
	bone.nested_set_offset = in_offset_arg;
	bone.nested_set_span = span;

	return span;
}

void Skeleton3D::_make_bone_global_poses_dirty() const {
	for (uint32_t i = 0; i < bone_global_pose_dirty.size(); i++) {
		bone_global_pose_dirty[i] = true;
	}
}

void Skeleton3D::_make_bone_global_pose_subtree_dirty(int in_bone) const {
	if (process_order_dirty) {
		return;
	}

	const Bone &bone = bones[in_bone];
	int span_offset = bone.nested_set_offset;
	// No need to make subtree dirty when bone is already dirty.
	if (bone_global_pose_dirty[span_offset]) {
		return;
	}

	// Make global poses of subtree dirty.
	int span_end = span_offset + bone.nested_set_span;
	for (int i = span_offset; i < span_end; i++) {
		bone_global_pose_dirty[i] = true;
	}
}

void Skeleton3D::_update_bone_global_pose(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);

	_update_process_order();

	// Global pose is already calculated.
	int nested_set_offset = bones[in_bone].nested_set_offset;
	if (!bone_global_pose_dirty[nested_set_offset]) {
		return;
	}

	thread_local LocalVector<int> bone_list;
	bone_list.clear();
	Transform3D global_pose;

	// Create list of parent bones for which the global pose needs to be recalculated.
	for (int bone = in_bone; bone >= 0; bone = bones[bone].parent) {
		int offset = bones[bone].nested_set_offset;
		// Stop searching when global pose is not dirty.
		if (!bone_global_pose_dirty[offset]) {
			global_pose = bones[bone].global_pose;
			break;
		}

		bone_list.push_back(bone);
	}

	// Calculate global poses for all parent bones and the current bone.
	for (int i = bone_list.size() - 1; i >= 0; i--) {
		int bone_idx = bone_list[i];
		Bone &bone = bones[bone_idx];
		bool bone_enabled = bone.enabled && !show_rest_only;
		Transform3D bone_pose = bone_enabled ? get_bone_pose(bone_idx) : get_bone_rest(bone_idx);

		global_pose *= bone_pose;

		bone.global_pose = global_pose;
		bone_global_pose_dirty[bone.nested_set_offset] = false;
	}
}

Transform3D Skeleton3D::get_bone_global_pose(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, Transform3D());
	_update_bone_global_pose(in_bone);
	return bones[in_bone].global_pose;
}

void Skeleton3D::set_bone_global_pose(int in_bone, const Transform3D &in_pose) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);

	Transform3D pt;
	if (bones[in_bone].parent >= 0) {
		pt = get_bone_global_pose(bones[in_bone].parent);
	}
	Transform3D t = pt.affine_inverse() * in_pose;
	set_bone_pose(in_bone, t);
}

void Skeleton3D::set_motion_scale(float in_motion_scale) {
	if (in_motion_scale <= 0) {
		motion_scale = 1;
		RETURN_AFTER_ERROR_MSG("Motion scale must be larger than 0.");
	}
	motion_scale = in_motion_scale;
}

float Skeleton3D::get_motion_scale() const {
	RETURN_VALUE_IF(motion_scale <= 0, 1);
	return motion_scale;
}

// Skeleton creation api

uint64_t Skeleton3D::get_version() const {
	return version;
}

int Skeleton3D::add_bone(const String &in_name_arg) {
	RETURN_VALUE_IF_MSG(in_name_arg.is_empty() || in_name_arg.contains_char(':') || in_name_arg.contains_char('/'), -1, vformat("Bone name cannot be empty or contain ':' or '/'.", in_name_arg));
	RETURN_VALUE_IF_MSG(name_to_bone_index.has(in_name_arg), -1, vformat("Skeleton3D \"%s\" already has a bone with name \"%s\".", to_string(), in_name_arg));

	Bone b;
	b.name = in_name_arg;
	bones.push_back(b);
	int new_idx = bones.size() - 1;
	name_to_bone_index.insert(in_name_arg, new_idx);
	process_order_dirty = true;
	version++;
	rest_dirty = true;
	_make_dirty();
	update_gizmos();
	return new_idx;
}

int Skeleton3D::find_bone(const String &in_name_arg) const {
	const int *bone_index_ptr = name_to_bone_index.getptr(in_name_arg);
	return bone_index_ptr != nullptr ? *bone_index_ptr : -1;
}

String Skeleton3D::get_bone_name(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, "");
	return bones[in_bone].name;
}

void Skeleton3D::set_bone_name(int in_bone, const String &in_name_arg) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);

	const int *bone_index_ptr = name_to_bone_index.getptr(in_name_arg);
	if (bone_index_ptr != nullptr) {
		RETURN_IF_MSG(*bone_index_ptr != in_bone, "Skeleton3D: '" + get_name() + "', bone name:  '" + in_name_arg + "' already exists.");
		return; // No need to rename, the bone already has the given name.
	}

	name_to_bone_index.erase(bones[in_bone].name);
	bones[in_bone].name = in_name_arg;
	name_to_bone_index.insert(in_name_arg, in_bone);

	version++;
}

Variant Skeleton3D::get_bone_meta(int in_bone, const StringName &in_key) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, Variant());

	if (!bones[in_bone].metadata.has(in_key)) {
		return Variant();
	}
	return bones[in_bone].metadata[in_key];
}

TypedArray<StringName> Skeleton3D::_get_bone_meta_list_bind(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, TypedArray<StringName>());

	TypedArray<StringName> _metaret;
	for (const KeyValue<StringName, Variant> &K : bones[in_bone].metadata) {
		_metaret.push_back(K.key);
	}
	return _metaret;
}

void Skeleton3D::get_bone_meta_list(int in_bone, List<StringName> *in_list_arg) const {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);

	for (const KeyValue<StringName, Variant> &K : bones[in_bone].metadata) {
		in_list_arg->push_back(K.key);
	}
}

bool Skeleton3D::has_bone_meta(int in_bone, const StringName &in_key) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, false);

	return bones[in_bone].metadata.has(in_key);
}

void Skeleton3D::set_bone_meta(int in_bone, const StringName &in_key, const Variant &in_value) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);

	if (in_value.get_type() == Variant::NIL) {
		if (bones[in_bone].metadata.has(in_key)) {
			bones[in_bone].metadata.erase(in_key);
		}
		return;
	}

	bones[in_bone].metadata.insert(in_key, in_value, false);
}

bool Skeleton3D::is_bone_parent_of(int in_bone, int in_parent_bone_id) const {
	int parent_of_bone = get_bone_parent(in_bone);

	if (-1 == parent_of_bone) {
		return false;
	}

	if (parent_of_bone == in_parent_bone_id) {
		return true;
	}

	return is_bone_parent_of(parent_of_bone, in_parent_bone_id);
}

int Skeleton3D::get_bone_count() const {
	return bones.size();
}

void Skeleton3D::set_bone_parent(int in_bone, int in_parent) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);
	RETURN_IF(in_parent != -1 && (in_parent < 0));
	RETURN_IF(in_bone == in_parent);

	bones[in_bone].parent = in_parent;
	process_order_dirty = true;
	rest_dirty = true;
	_make_dirty();
}

void Skeleton3D::unparent_bone_and_rest(int in_bone) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);

	_update_process_order();

	int parent = bones[in_bone].parent;
	while (parent >= 0) {
		bones[in_bone].rest = bones[parent].rest * bones[in_bone].rest;
		parent = bones[parent].parent;
	}

	bones[in_bone].parent = -1;
	process_order_dirty = true;

	rest_dirty = true;
	_make_dirty();
}

int Skeleton3D::get_bone_parent(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, -1);
	if (process_order_dirty) {
		_update_process_order();
	}
	return bones[in_bone].parent;
}

Vector<int> Skeleton3D::get_bone_children(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, Vector<int>());
	if (process_order_dirty) {
		_update_process_order();
	}
	return bones[in_bone].child_bones;
}

Vector<int> Skeleton3D::get_parentless_bones() const {
	if (process_order_dirty) {
		_update_process_order();
	}
	return parentless_bones;
}

void Skeleton3D::set_bone_rest(int in_bone, const Transform3D &in_rest) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);

	bones[in_bone].rest = in_rest;
	rest_dirty = true;
	_make_dirty();
	_make_bone_global_pose_subtree_dirty(in_bone);
}
Transform3D Skeleton3D::get_bone_rest(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, Transform3D());

	return bones[in_bone].rest;
}
Transform3D Skeleton3D::get_bone_global_rest(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, Transform3D());
	if (rest_dirty) {
		_force_update_all_bone_transforms();
	}
	return bones[in_bone].global_rest;
}

void Skeleton3D::set_bone_enabled(int in_bone, bool in_enabled) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);

	bones[in_bone].enabled = in_enabled;
	emit_signal(SCENE_NAME(bone_enabled_changed), in_bone);
	_make_dirty();
	_make_bone_global_pose_subtree_dirty(in_bone);
}

bool Skeleton3D::is_bone_enabled(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, false);
	return bones[in_bone].enabled;
}

void Skeleton3D::set_show_rest_only(bool in_enabled) {
	show_rest_only = in_enabled;
	emit_signal(SCENE_NAME(show_rest_only_changed));
	_make_dirty();
	_make_bone_global_poses_dirty();
}

bool Skeleton3D::is_show_rest_only() const {
	return show_rest_only;
}

void Skeleton3D::clear_bones() {
	bones.clear();
	name_to_bone_index.clear();

	// All these structures contain references to now invalid bone indices.
	skin_bindings.clear();
	bone_global_pose_dirty.clear();
	parentless_bones.clear();
	nested_set_offset_to_bone_index.clear();

	process_order_dirty = true;
	version++;
	_make_dirty();
}

// Posing api

void Skeleton3D::set_bone_pose(int in_bone, const Transform3D &in_pose) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);
	if (modifier_updating) {
		bones[in_bone].make_bone_modified();
	}
	bones[in_bone].pose_position = in_pose.origin;
	bones[in_bone].pose_rotation = in_pose.basis.get_rotation_quaternion();
	bones[in_bone].pose_scale = in_pose.basis.get_scale();
	bones[in_bone].pose_cache_dirty = true;
	if (is_inside_stage()) {
		_make_dirty();
		_make_bone_global_pose_subtree_dirty(in_bone);
	}
}

void Skeleton3D::set_bone_pose_position(int in_bone, const Vector3 &in_position) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);
	if (modifier_updating) {
		bones[in_bone].make_bone_modified();
	}
	bones[in_bone].pose_position = in_position;
	bones[in_bone].pose_cache_dirty = true;
	if (is_inside_stage()) {
		_make_dirty();
		_make_bone_global_pose_subtree_dirty(in_bone);
	}
}
void Skeleton3D::set_bone_pose_rotation(int in_bone, const Quaternion &in_rotation) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);
	if (modifier_updating) {
		bones[in_bone].make_bone_modified();
	}
	bones[in_bone].pose_rotation = in_rotation;
	bones[in_bone].pose_cache_dirty = true;
	if (is_inside_stage()) {
		_make_dirty();
		_make_bone_global_pose_subtree_dirty(in_bone);
	}
}
void Skeleton3D::set_bone_pose_scale(int in_bone, const Vector3 &in_scale) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);
	if (modifier_updating) {
		bones[in_bone].make_bone_modified();
	}
	bones[in_bone].pose_scale = in_scale;
	bones[in_bone].pose_cache_dirty = true;
	if (is_inside_stage()) {
		_make_dirty();
		_make_bone_global_pose_subtree_dirty(in_bone);
	}
}

Vector3 Skeleton3D::get_bone_pose_position(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, Vector3());
	return bones[in_bone].pose_position;
}

Quaternion Skeleton3D::get_bone_pose_rotation(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, Quaternion());
	return bones[in_bone].pose_rotation;
}

Vector3 Skeleton3D::get_bone_pose_scale(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, Vector3());
	return bones[in_bone].pose_scale;
}

void Skeleton3D::set_bone_skin_scale(int in_bone, const Vector3 &in_skin_scale) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);
	bones[in_bone].skin_scale = in_skin_scale;
	bones[in_bone].is_skin_scaled = !bones[in_bone].skin_scale.is_equal_approx(DEFAULT_SKIN_SCALE);
	if (is_inside_stage()) {
		_make_dirty();
	}
}

Vector3 Skeleton3D::get_bone_skin_scale(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, Vector3());
	return bones[in_bone].skin_scale;
}

void Skeleton3D::reset_bone_pose(int in_bone, bool in_reset_bone_skin_scale) {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone, bone_size);
	set_bone_pose_position(in_bone, bones[in_bone].rest.origin);
	set_bone_pose_rotation(in_bone, bones[in_bone].rest.basis.get_rotation_quaternion());
	set_bone_pose_scale(in_bone, bones[in_bone].rest.basis.get_scale());
	if (!in_reset_bone_skin_scale) {
		return;
	}
	set_bone_skin_scale(in_bone, DEFAULT_SKIN_SCALE);
}

void Skeleton3D::reset_bone_poses(bool in_reset_bone_skin_scale) {
	for (uint32_t i = 0; i < bones.size(); i++) {
		reset_bone_pose(i, in_reset_bone_skin_scale);
	}
}

Transform3D Skeleton3D::get_bone_pose(int in_bone) const {
	const int bone_size = bones.size();
	RETURN_VALUE_IF_BAD_INDEX(in_bone, bone_size, Transform3D());
	bones[in_bone].update_pose_cache();
	return bones[in_bone].pose_cache;
}

void Skeleton3D::_make_dirty() {
	if (dirty) {
		return;
	}
	dirty = true;
	_update_deferred(modifiers.is_empty() ? UPDATE_FLAG_POSE : (UpdateFlag)(UPDATE_FLAG_POSE | UPDATE_FLAG_MODIFIER));
}

void Skeleton3D::_update_deferred(UpdateFlag in_update_flag) {
	if (is_inside_stage()) {
#ifdef TOOLS_ENABLED
		if (saving) {
			update_flags |= in_update_flag;
			_notification(NOTIFICATION_UPDATE_SKELETON);
			return;
		}
#endif // TOOLS_ENABLED
		if (update_flags == UPDATE_FLAG_NONE && !updating) {
			notify_deferred_thread_group(NOTIFICATION_UPDATE_SKELETON); // It must never be called more than once in a single frame.
		}
		update_flags |= in_update_flag;
	}
}

void Skeleton3D::localize_rests() {
	Vector<int> bones_to_process = get_parentless_bones();
	while (bones_to_process.size() > 0) {
		int current_bone_idx = bones_to_process[0];
		bones_to_process.erase(current_bone_idx);

		if (bones[current_bone_idx].parent >= 0) {
			set_bone_rest(current_bone_idx, bones[bones[current_bone_idx].parent].rest.affine_inverse() * bones[current_bone_idx].rest);
		}

		// Add the bone's children to the list of bones to be processed.
		int child_bone_size = bones[current_bone_idx].child_bones.size();
		for (int i = 0; i < child_bone_size; i++) {
			bones_to_process.push_back(bones[current_bone_idx].child_bones[i]);
		}
	}
}

void Skeleton3D::_skin_changed() {
	_make_dirty();
}

Ref<Skin> Skeleton3D::create_skin_from_rest_transforms() {
	Ref<Skin> skin;

	skin.instantiate();
	skin->set_bind_count(bones.size());

	// Pose changed, rebuild cache of inverses.
	const Bone *bonesptr = bones.ptr();
	uint32_t len = bones.size();

	// Calculate global rests and invert them.
	LocalVector<int> bones_to_process;
	bones_to_process = get_parentless_bones();
	while (bones_to_process.size() > 0) {
		int current_bone_idx = bones_to_process[0];
		const Bone &b = bonesptr[current_bone_idx];
		bones_to_process.erase(current_bone_idx);
		LocalVector<int> child_bones_vector;
		child_bones_vector = get_bone_children(current_bone_idx);
		int child_bones_size = child_bones_vector.size();
		if (b.parent < 0) {
			skin->set_bind_pose(current_bone_idx, b.rest);
		}
		for (int i = 0; i < child_bones_size; i++) {
			int child_bone_idx = child_bones_vector[i];
			const Bone &cb = bonesptr[child_bone_idx];
			skin->set_bind_pose(child_bone_idx, skin->get_bind_pose(current_bone_idx) * cb.rest);
			// Add the bone's children to the list of bones to be processed.
			bones_to_process.push_back(child_bones_vector[i]);
		}
	}

	for (uint32_t i = 0; i < len; i++) {
		// The inverse is what is actually required.
		skin->set_bind_bone(i, i);
		skin->set_bind_pose(i, skin->get_bind_pose(i).affine_inverse());
	}

	return skin;
}

Ref<SkinReference> Skeleton3D::register_skin(const Ref<Skin> &in_skin) {
	RETURN_VALUE_IF(in_skin.is_null(), Ref<SkinReference>());

	for (const SkinReference *E : skin_bindings) {
		if (E->skin == in_skin) {
			return Ref<SkinReference>(E);
		}
	}

	Ref<SkinReference> skin_ref;
	skin_ref.instantiate();

	skin_ref->skeleton_node = this;
	skin_ref->bind_count = 0;
	skin_ref->skeleton = RenderingSystem::get_singleton()->skeleton_create();
	skin_ref->skeleton_node = this;
	skin_ref->skin = in_skin;

	skin_bindings.insert(skin_ref.operator->());

	skin_ref->skin->connect_changed(member_callable(skin_ref.operator->(), &SkinReference::_skin_changed));

	_make_dirty(); // Skin needs to be updated, so update skeleton.

	return skin_ref;
}

void Skeleton3D::force_update_deferred() {
	_make_dirty();
}

void Skeleton3D::force_update_all_dirty_bones() {
	_force_update_all_dirty_bones();
}

void Skeleton3D::_force_update_all_dirty_bones() const {
	if (!dirty) {
		return;
	}
	_force_update_all_bone_transforms();
}

void Skeleton3D::force_update_all_bone_transforms() {
	_force_update_all_bone_transforms();
}

void Skeleton3D::_force_update_all_bone_transforms() const {
	_update_process_order();
	for (int i = 0; i < parentless_bones.size(); i++) {
		_force_update_bone_children_transforms(parentless_bones[i]);
	}
	if (rest_dirty) {
		rest_dirty = false;
		const_cast<Skeleton3D *>(this)->emit_signal(CACHED_NAME("rest_updated"));
	} else {
		rest_dirty = false;
	}
	dirty = false;
	if (updating) {
		return;
	}
	const_cast<Skeleton3D *>(this)->emit_signal(SCENE_NAME(pose_updated));
}

void Skeleton3D::force_update_bone_children_transforms(int in_bone_idx) {
	_force_update_bone_children_transforms(in_bone_idx);
}

void Skeleton3D::_force_update_bone_children_transforms(int in_bone_idx) const {
	const int bone_size = bones.size();
	RETURN_IF_BAD_INDEX(in_bone_idx, bone_size);

	_update_process_order();

	Bone *bonesptr = bones.ptr();

	// Loop through nested set.
	for (int offset = 0; offset < bone_size; offset++) {
		if (rest_dirty) {
			int current_bone_idx = nested_set_offset_to_bone_index[offset];
			Bone &b = bonesptr[current_bone_idx];
			b.global_rest = b.parent >= 0 ? bonesptr[b.parent].global_rest * b.rest : b.rest; // Rest needs update apert from pose.
		}

		if (!bone_global_pose_dirty[offset]) {
			continue;
		}

		int current_bone_idx = nested_set_offset_to_bone_index[offset];
		Bone &b = bonesptr[current_bone_idx];
		bool bone_enabled = b.enabled && !show_rest_only;

		if (bone_enabled) {
			b.update_pose_cache();
			Transform3D pose = b.pose_cache;

			if (b.parent >= 0) {
				b.global_pose = bonesptr[b.parent].global_pose * pose;
			} else {
				b.global_pose = pose;
			}
		} else {
			if (b.parent >= 0) {
				b.global_pose = bonesptr[b.parent].global_pose * b.rest;
			} else {
				b.global_pose = b.rest;
			}
		}

		bone_global_pose_dirty[offset] = false;
	}
}

void Skeleton3D::_find_modifiers() {
	if (!modifiers_dirty) {
		return;
	}
	modifiers.clear();
	for (int i = 0; i < get_child_count(); i++) {
		SkeletonModifier3D *c = Object::cast_to<SkeletonModifier3D>(get_child(i));
		if (c) {
			modifiers.push_back(c->get_instance_id());
		}
	}
	modifiers_dirty = false;
}

void Skeleton3D::_process_modifiers() {
	for (const ObjectID &oid : modifiers) {
		Object *t_obj = ObjectRegistry::get_instance(oid);
		if (!t_obj) {
			continue;
		}
		SkeletonModifier3D *mod = cast_to<SkeletonModifier3D>(t_obj);
		if (!mod) {
			continue;
		}
#ifdef TOOLS_ENABLED
		if (saving && !mod->is_processed_on_saving()) {
			continue;
		}
#endif // TOOLS_ENABLED
		real_t influence = mod->get_influence();
		if (influence < 1.0) {
			modifier_updating = true;
			mod->process_modification(update_delta);
			modifier_updating = false;
			for (int i = 0; i < get_bone_count(); i++) {
				if (!bones[i].modifier_applied) {
					continue; // Avoid unneeded calculation.
				}
				bones[i].update_pose_cache(); // Update new pose which is 100% of modified result.
				if (bones[i].pose_cache == bones[i].modifier_pose_cache) {
					continue; // Avoid unneeded calculation.
				}
				set_bone_pose(i, bones[i].modifier_pose_cache.interpolate_with(bones[i].pose_cache, influence)); // Interpolation by infuluence.
				bones[i].modifier_applied = false;
			}
		} else {
			mod->process_modification(update_delta);
		}
		force_update_all_dirty_bones();
	}
	// Reset accumulated delta.
	update_delta = 0;
}

void Skeleton3D::add_child_notify(Entity *in_child) {
	if (Object::cast_to<SkeletonModifier3D>(in_child)) {
		_make_modifiers_dirty();
	}
}

void Skeleton3D::move_child_notify(Entity *in_child) {
	if (Object::cast_to<SkeletonModifier3D>(in_child)) {
		_make_modifiers_dirty();
	}
}

void Skeleton3D::remove_child_notify(Entity *in_child) {
	if (Object::cast_to<SkeletonModifier3D>(in_child)) {
		_make_modifiers_dirty();
	}
}

void Skeleton3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_bone", "name"), &Skeleton3D::add_bone);
	ClassRegistry::bind_method(D_METHOD("find_bone", "name"), &Skeleton3D::find_bone);
	ClassRegistry::bind_method(D_METHOD("get_bone_name", "bone_idx"), &Skeleton3D::get_bone_name);
	ClassRegistry::bind_method(D_METHOD("set_bone_name", "bone_idx", "name"), &Skeleton3D::set_bone_name);

	ClassRegistry::bind_method(D_METHOD("get_bone_meta", "bone_idx", "key"), &Skeleton3D::get_bone_meta);
	ClassRegistry::bind_method(D_METHOD("get_bone_meta_list", "bone_idx"), &Skeleton3D::_get_bone_meta_list_bind);
	ClassRegistry::bind_method(D_METHOD("has_bone_meta", "bone_idx", "key"), &Skeleton3D::has_bone_meta);
	ClassRegistry::bind_method(D_METHOD("set_bone_meta", "bone_idx", "key", "value"), &Skeleton3D::set_bone_meta);

	ClassRegistry::bind_method(D_METHOD("get_concatenated_bone_names"), &Skeleton3D::get_concatenated_bone_names);

	ClassRegistry::bind_method(D_METHOD("get_bone_parent", "bone_idx"), &Skeleton3D::get_bone_parent);
	ClassRegistry::bind_method(D_METHOD("set_bone_parent", "bone_idx", "parent_idx"), &Skeleton3D::set_bone_parent);

	ClassRegistry::bind_method(D_METHOD("get_bone_count"), &Skeleton3D::get_bone_count);
	ClassRegistry::bind_method(D_METHOD("get_version"), &Skeleton3D::get_version);

	ClassRegistry::bind_method(D_METHOD("unparent_bone_and_rest", "bone_idx"), &Skeleton3D::unparent_bone_and_rest);

	ClassRegistry::bind_method(D_METHOD("get_bone_children", "bone_idx"), &Skeleton3D::get_bone_children);

	ClassRegistry::bind_method(D_METHOD("get_parentless_bones"), &Skeleton3D::get_parentless_bones);

	ClassRegistry::bind_method(D_METHOD("get_bone_rest", "bone_idx"), &Skeleton3D::get_bone_rest);
	ClassRegistry::bind_method(D_METHOD("set_bone_rest", "bone_idx", "rest"), &Skeleton3D::set_bone_rest);
	ClassRegistry::bind_method(D_METHOD("get_bone_global_rest", "bone_idx"), &Skeleton3D::get_bone_global_rest);

	ClassRegistry::bind_method(D_METHOD("create_skin_from_rest_transforms"), &Skeleton3D::create_skin_from_rest_transforms);
	ClassRegistry::bind_method(D_METHOD("register_skin", "skin"), &Skeleton3D::register_skin);

	ClassRegistry::bind_method(D_METHOD("localize_rests"), &Skeleton3D::localize_rests);

	ClassRegistry::bind_method(D_METHOD("clear_bones"), &Skeleton3D::clear_bones);

	ClassRegistry::bind_method(D_METHOD("get_bone_pose", "bone_idx"), &Skeleton3D::get_bone_pose);
	ClassRegistry::bind_method(D_METHOD("set_bone_pose", "bone_idx", "pose"), &Skeleton3D::set_bone_pose);
	ClassRegistry::bind_method(D_METHOD("set_bone_pose_position", "bone_idx", "position"), &Skeleton3D::set_bone_pose_position);
	ClassRegistry::bind_method(D_METHOD("set_bone_pose_rotation", "bone_idx", "rotation"), &Skeleton3D::set_bone_pose_rotation);
	ClassRegistry::bind_method(D_METHOD("set_bone_pose_scale", "bone_idx", "scale"), &Skeleton3D::set_bone_pose_scale);

	ClassRegistry::bind_method(D_METHOD("get_bone_pose_position", "bone_idx"), &Skeleton3D::get_bone_pose_position);
	ClassRegistry::bind_method(D_METHOD("get_bone_pose_rotation", "bone_idx"), &Skeleton3D::get_bone_pose_rotation);
	ClassRegistry::bind_method(D_METHOD("get_bone_pose_scale", "bone_idx"), &Skeleton3D::get_bone_pose_scale);

	ClassRegistry::bind_method(D_METHOD("set_bone_skin_scale", "bone_idx", "skin_scale"), &Skeleton3D::set_bone_skin_scale);
	ClassRegistry::bind_method(D_METHOD("get_bone_skin_scale", "bone_idx"), &Skeleton3D::get_bone_skin_scale);

	ClassRegistry::bind_method(D_METHOD("reset_bone_pose", "bone_idx", "reset_bone_skin_scale"), &Skeleton3D::reset_bone_pose, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("reset_bone_poses", "reset_bone_skin_scale"), &Skeleton3D::reset_bone_poses, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("is_bone_enabled", "bone_idx"), &Skeleton3D::is_bone_enabled);
	ClassRegistry::bind_method(D_METHOD("set_bone_enabled", "bone_idx", "enabled"), &Skeleton3D::set_bone_enabled, DEFVAL(true));

	ClassRegistry::bind_method(D_METHOD("get_bone_global_pose", "bone_idx"), &Skeleton3D::get_bone_global_pose);
	ClassRegistry::bind_method(D_METHOD("set_bone_global_pose", "bone_idx", "pose"), &Skeleton3D::set_bone_global_pose);

	ClassRegistry::bind_method(D_METHOD("force_update_all_bone_transforms"), &Skeleton3D::force_update_all_bone_transforms);
	ClassRegistry::bind_method(D_METHOD("force_update_bone_child_transform", "bone_idx"), &Skeleton3D::force_update_bone_children_transforms);

	ClassRegistry::bind_method(D_METHOD("set_motion_scale", "motion_scale"), &Skeleton3D::set_motion_scale);
	ClassRegistry::bind_method(D_METHOD("get_motion_scale"), &Skeleton3D::get_motion_scale);

	ClassRegistry::bind_method(D_METHOD("set_show_rest_only", "enabled"), &Skeleton3D::set_show_rest_only);
	ClassRegistry::bind_method(D_METHOD("is_show_rest_only"), &Skeleton3D::is_show_rest_only);

	ClassRegistry::bind_method(D_METHOD("set_modifier_callback_mode_process", "mode"), &Skeleton3D::set_modifier_callback_mode_process);
	ClassRegistry::bind_method(D_METHOD("get_modifier_callback_mode_process"), &Skeleton3D::get_modifier_callback_mode_process);

	ClassRegistry::bind_method(D_METHOD("advance", "delta"), &Skeleton3D::advance);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "motion_scale", PROPERTY_HINT_RANGE, "0.001,10,0.001,or_greater"), "set_motion_scale", "get_motion_scale");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_rest_only"), "set_show_rest_only", "is_show_rest_only");

	ADD_GROUP("Modifier", "modifier_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "modifier_callback_mode_process", PROPERTY_HINT_ENUM, "Physics,Idle,Manual"), "set_modifier_callback_mode_process", "get_modifier_callback_mode_process");

	ADD_SIGNAL(MethodInfo("rest_updated"));
	ADD_SIGNAL(MethodInfo("pose_updated"));
	ADD_SIGNAL(MethodInfo("skeleton_updated"));
	ADD_SIGNAL(MethodInfo("bone_enabled_changed", PropertyInfo(Variant::INT, "bone_idx")));
	ADD_SIGNAL(MethodInfo("bone_list_changed"));
	ADD_SIGNAL(MethodInfo("show_rest_only_changed"));

	BIND_CONSTANT(NOTIFICATION_UPDATE_SKELETON);
	BIND_ENUM_VALUE(MODIFIER_CALLBACK_MODE_PROCESS_PHYSICS);
	BIND_ENUM_VALUE(MODIFIER_CALLBACK_MODE_PROCESS_IDLE);
	BIND_ENUM_VALUE(MODIFIER_CALLBACK_MODE_PROCESS_MANUAL);
}

Skeleton3D::Skeleton3D() {
}

Skeleton3D::~Skeleton3D() {
	// Some skins may remain bound.
	for (SkinReference *E : skin_bindings) {
		E->skeleton_node = nullptr;
	}
}
