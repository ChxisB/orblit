/**************************************************************************/
/*  skeleton_spatial.cpp                                                  */

#include "skeleton_spatial.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/spatial/skeleton_modifier_spatial.h"
#include "systems/rendering/rendering_system.h"

namespace {

const Vector3 DEFAULT_SKIN_SCALE(1, 1, 1);

// Tracks address bones by path, so path separators cannot be part of a name.
bool is_valid_bone_name(const String &in_name) {
	return !in_name.is_empty() && !in_name.contains_char(':') && !in_name.contains_char('/');
}

template <auto Setter>
void write_bone_field(Skeleton3D &io_skeleton, int in_bone, const Variant &in_value) {
	(io_skeleton.*Setter)(in_bone, in_value);
}

template <auto Getter>
Variant read_bone_field(const Skeleton3D &in_skeleton, int in_bone) {
	return (in_skeleton.*Getter)(in_bone);
}

// One "bones/N/field" property.
struct BoneField {
	const char *name;
	void (*write)(Skeleton3D &, int, const Variant &);
	Variant (*read)(const Skeleton3D &, int);
};

const BoneField BONE_FIELDS[] = {
	{ "name", nullptr, &read_bone_field<&Skeleton3D::get_bone_name> }, // Set by adding the bone.
	{ "parent", &write_bone_field<&Skeleton3D::set_bone_parent>, &read_bone_field<&Skeleton3D::get_bone_parent> },
	{ "rest", &write_bone_field<&Skeleton3D::set_bone_rest>, &read_bone_field<&Skeleton3D::get_bone_rest> },
	{ "enabled", &write_bone_field<&Skeleton3D::set_bone_enabled>, &read_bone_field<&Skeleton3D::is_bone_enabled> },
	{ "position", &write_bone_field<&Skeleton3D::set_bone_pose_position>, &read_bone_field<&Skeleton3D::get_bone_pose_position> },
	{ "rotation", &write_bone_field<&Skeleton3D::set_bone_pose_rotation>, &read_bone_field<&Skeleton3D::get_bone_pose_rotation> },
	{ "scale", &write_bone_field<&Skeleton3D::set_bone_pose_scale>, &read_bone_field<&Skeleton3D::get_bone_pose_scale> },
	{ "skin_scale", &write_bone_field<&Skeleton3D::set_bone_skin_scale>, &read_bone_field<&Skeleton3D::get_bone_skin_scale> },
};

const BoneField *find_bone_field(const String &in_name) {
	for (const BoneField &field : BONE_FIELDS) {
		if (in_name == field.name) {
			return &field;
		}
	}
	return nullptr;
}

} // namespace

void SkinReference::_skin_changed() {
	skeleton_version = 0; // Resolve the binds again.
	if (skeleton_node) {
		skeleton_node->_make_dirty();
	}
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
	const String path = in_path;
	if (!path.begins_with("bones/")) {
		return false;
	}
	const uint32_t bone = path.get_slicec('/', 1).to_int();
	const String what = path.get_slicec('/', 2);

	// A loading scene gives each bone's name first.
	if (bone == bones.size() && what == "name") {
		add_bone(in_value);
		return true;
	}
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(bone, bones.size(), false);

	if (what == "bone_meta") {
		set_bone_meta(bone, path.get_slicec('/', 3), in_value);
		return true;
	}
	const BoneField *field = find_bone_field(what);
	if (!field || !field->write) {
		return false;
	}
	field->write(*this, bone, in_value);
	return true;
}

bool Skeleton3D::_get(const StringName &in_path, Variant &out_ret) const {
	const String path = in_path;
	if (!path.begins_with("bones/")) {
		return false;
	}
	const uint32_t bone = path.get_slicec('/', 1).to_int();
	const String what = path.get_slicec('/', 2);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(bone, bones.size(), false);

	if (what == "bone_meta") {
		out_ret = get_bone_meta(bone, path.get_slicec('/', 3));
		return true;
	}
	const BoneField *field = find_bone_field(what);
	if (!field) {
		return false;
	}
	out_ret = field->read(*this, bone);
	return true;
}

// The bone of a "bones/N/skin_scale" path, or -1 for anything else.
int Skeleton3D::_find_skin_scale_bone(const String &in_path) const {
	if (!in_path.begins_with("bones/") || in_path.get_slicec('/', 2) != "skin_scale") {
		return -1;
	}
	const uint32_t bone = in_path.get_slicec('/', 1).to_int();
	return bone < bones.size() ? (int)bone : -1;
}

bool Skeleton3D::_property_can_revert(const StringName &in_name_arg) const {
	const int bone = _find_skin_scale_bone(in_name_arg);
	return bone >= 0 && bones[bone].skin_scale != DEFAULT_SKIN_SCALE;
}

bool Skeleton3D::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	if (_find_skin_scale_bone(in_name_arg) < 0) {
		return false;
	}
	out_property = DEFAULT_SKIN_SCALE;
	return true;
}

void Skeleton3D::_list_bone_properties(int in_bone, List<PropertyInfo> *out_list) const {
	const uint32_t stored = PROPERTY_USAGE_NO_EDITOR;
	const uint32_t locked = stored | PROPERTY_USAGE_READ_ONLY;
	const uint32_t switchable = show_rest_only ? locked : stored;
	const uint32_t posable = show_rest_only || !bones[in_bone].enabled ? locked : stored;
	const PropertyInfo fields[] = {
		PropertyInfo(Variant::STRING, "name", PROPERTY_HINT_NONE, "", stored),
		PropertyInfo(Variant::INT, "parent", PROPERTY_HINT_RANGE, "-1," + itos(bones.size() - 1) + ",1", stored),
		PropertyInfo(Variant::TRANSFORM3D, "rest", PROPERTY_HINT_NONE, "", locked),
		PropertyInfo(Variant::BOOL, "enabled", PROPERTY_HINT_NONE, "", switchable),
		PropertyInfo(Variant::VECTOR3, "position", PROPERTY_HINT_NONE, "", posable),
		PropertyInfo(Variant::QUATERNION, "rotation", PROPERTY_HINT_NONE, "", posable),
		PropertyInfo(Variant::VECTOR3, "scale", PROPERTY_HINT_NONE, "", posable),
		PropertyInfo(Variant::VECTOR3, "skin_scale", PROPERTY_HINT_NONE, "", posable),
	};

	const String prefix = vformat("bones/%d/", in_bone);
	for (PropertyInfo field : fields) {
		field.name = prefix + field.name;
		out_list->push_back(field);
	}
	for (const KeyValue<StringName, Variant> &entry : bones[in_bone].metadata) {
		out_list->push_back(PropertyInfo(entry.value.get_type(), prefix + "bone_meta/" + entry.key, PROPERTY_HINT_NONE, "", stored));
	}
}

void Skeleton3D::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (uint32_t i = 0; i < bones.size(); i++) {
		_list_bone_properties(i, in_list_arg);
	}
}

///////////////////////////////////////
// Hierarchy.

void Skeleton3D::_update_process_order() const {
	if (!process_order_dirty) {
		return;
	}
	_drop_missing_parents();
	_cut_parent_loops();
	_link_children();
	_number_bones();
	process_order_dirty = false;
	const_cast<Skeleton3D *>(this)->emit_signal("bone_list_changed");
}

void Skeleton3D::_drop_missing_parents() const {
	for (uint32_t i = 0; i < bones.size(); i++) {
		if (bones[i].parent >= (int)bones.size()) {
			PRINT_ERROR("Bone " + itos(i) + " has invalid parent: " + itos(bones[i].parent));
			bones[i].parent = -1;
		}
	}
}

// A loop has no root, so nothing would ever walk into it.
void Skeleton3D::_cut_parent_loops() const {
	LocalVector<uint32_t> reached_by; // The walk that first reached each bone, plus one.
	reached_by.resize_initialized(bones.size());
	for (uint32_t start = 0; start < bones.size(); start++) {
		int last = -1;
		int bone = start;
		while (bone >= 0 && reached_by[bone] == 0) {
			reached_by[bone] = start + 1;
			last = bone;
			bone = bones[bone].parent;
		}
		if (last >= 0 && bone >= 0 && reached_by[bone] == start + 1) {
			PRINT_ERROR("Skeleton3D parenthood graph is cyclic");
			bones[last].parent = -1;
		}
	}
}

void Skeleton3D::_link_children() const {
	parentless_bones.clear();
	for (Bone &bone : bones) {
		bone.child_bones.clear();
	}
	for (uint32_t i = 0; i < bones.size(); i++) {
		const int parent = bones[i].parent;
		if (parent < 0) {
			parentless_bones.push_back(i);
		} else {
			bones[parent].child_bones.push_back(i);
		}
	}
}

// Numbers the bones depth first. A subtree is then one run of offsets.
void Skeleton3D::_number_bones() const {
	nested_set_offset_to_bone_index.resize(bones.size());
	bone_global_pose_dirty.resize(bones.size());
	_make_bone_global_poses_dirty();

	int offset = 0;
	for (int root : parentless_bones) {
		_number_subtree(root, offset);
	}
}

void Skeleton3D::_number_subtree(int in_bone, int &io_offset) const {
	const int start = io_offset++;
	nested_set_offset_to_bone_index[start] = in_bone;
	for (int child : bones[in_bone].child_bones) {
		_number_subtree(child, io_offset);
	}
	bones[in_bone].nested_set_offset = start;
	bones[in_bone].nested_set_span = io_offset - start;
}

///////////////////////////////////////
// Global transforms.

// A bone that is switched off, or a skeleton showing rests, holds its rest.
const Transform3D &Skeleton3D::_get_local_pose(Bone &io_bone) const {
	if (!io_bone.enabled || show_rest_only) {
		return io_bone.rest;
	}
	io_bone.update_pose_cache();
	return io_bone.pose_cache;
}

void Skeleton3D::_update_global_transforms() const {
	_update_process_order();
	// Offset order visits every parent before its children.
	for (uint32_t offset = 0; offset < bones.size(); offset++) {
		Bone &bone = bones[nested_set_offset_to_bone_index[offset]];
		const Bone *parent = bone.parent >= 0 ? &bones[bone.parent] : nullptr;
		if (rest_dirty) {
			bone.global_rest = parent ? parent->global_rest * bone.rest : bone.rest;
		}
		if (bone_global_pose_dirty[offset]) {
			const Transform3D &local = _get_local_pose(bone);
			bone.global_pose = parent ? parent->global_pose * local : local;
			bone_global_pose_dirty[offset] = false;
		}
	}
}

void Skeleton3D::_update_all_bone_transforms() const {
	_update_global_transforms();
	const bool rest_changed = rest_dirty;
	rest_dirty = false;
	if (rest_changed) {
		const_cast<Skeleton3D *>(this)->emit_signal(CACHED_NAME("rest_updated"));
	}
	dirty = false;
	if (!updating) {
		const_cast<Skeleton3D *>(this)->emit_signal(SCENE_NAME(pose_updated));
	}
}

void Skeleton3D::force_update_all_dirty_bones() {
	if (dirty) {
		_update_all_bone_transforms();
	}
}

void Skeleton3D::force_update_all_bone_transforms() {
	_update_all_bone_transforms();
}

void Skeleton3D::force_update_bone_children_transforms(int in_bone) {
	RETURN_IF_BAD_INDEX(in_bone, get_bone_count());
	_update_global_transforms();
}

void Skeleton3D::_update_bone_global_pose(int in_bone) const {
	_update_process_order();
	Bone &bone = bones[in_bone];
	if (!bone_global_pose_dirty[bone.nested_set_offset]) {
		return;
	}
	Transform3D parent_pose;
	if (bone.parent >= 0) {
		_update_bone_global_pose(bone.parent);
		parent_pose = bones[bone.parent].global_pose;
	}
	bone.global_pose = parent_pose * _get_local_pose(bone);
	bone_global_pose_dirty[bone.nested_set_offset] = false;
}

void Skeleton3D::_make_bone_global_poses_dirty() const {
	for (bool &is_dirty : bone_global_pose_dirty) {
		is_dirty = true;
	}
}

void Skeleton3D::_make_bone_global_pose_subtree_dirty(int in_bone) const {
	if (process_order_dirty) {
		return; // The rebuild marks every bone.
	}
	const Bone &bone = bones[in_bone];
	// A dirty bone always has a dirty subtree.
	if (bone_global_pose_dirty[bone.nested_set_offset]) {
		return;
	}
	for (int i = bone.nested_set_offset; i < bone.nested_set_offset + bone.nested_set_span; i++) {
		bone_global_pose_dirty[i] = true;
	}
}

///////////////////////////////////////
// Updates.

void Skeleton3D::_make_dirty() {
	// A change made while the skins were being written has no update pending.
	if (dirty && update_flags != UPDATE_FLAG_NONE) {
		return;
	}
	dirty = true;
	_update_deferred(modifiers.is_empty() ? UPDATE_FLAG_POSE : (UpdateFlag)(UPDATE_FLAG_POSE | UPDATE_FLAG_MODIFIER));
}

void Skeleton3D::_update_deferred(UpdateFlag in_update_flag) {
	if (!is_inside_stage()) {
		return;
	}
#ifdef TOOLS_ENABLED
	if (saving) {
		// The file is written before a deferred call would run.
		update_flags |= in_update_flag;
		_update_skeleton();
		return;
	}
#endif // TOOLS_ENABLED
	// One notification a frame is enough.
	if (update_flags == UPDATE_FLAG_NONE && !updating) {
		notify_deferred_thread_group(NOTIFICATION_UPDATE_SKELETON);
	}
	update_flags |= in_update_flag;
}

void Skeleton3D::force_update_deferred() {
	_make_dirty();
}

void Skeleton3D::_update_skeleton() {
	force_update_all_dirty_bones();
	updating = true;

	_find_modifiers();
	const bool has_modifiers = !modifiers.is_empty();
	LocalVector<BonePoseBackup> backup;
	if (has_modifiers) {
		backup.resize(bones.size());
		for (uint32_t i = 0; i < bones.size(); i++) {
			backup[i].save(bones[i]);
		}
		if (update_flags & UPDATE_FLAG_MODIFIER) {
			_process_modifiers();
		}
	}

	if (update_flags & UPDATE_FLAG_POSE) {
		emit_signal(SCENE_NAME(skeleton_updated));
		_update_skins();
		if (has_modifiers) {
			// A listener may have changed the bone count.
			for (uint32_t i = 0; i < MIN(backup.size(), bones.size()); i++) {
				backup[i].restore(bones[i]);
			}
			_make_bone_global_poses_dirty();
		}
	}

	updating = false;
	update_flags = UPDATE_FLAG_NONE;
}

// The bone a bind follows. A bind that matches no bone follows the first.
int Skeleton3D::_find_bound_bone(const Skin &in_skin, int in_bind) const {
	const StringName bind_name = in_skin.get_bind_name(in_bind);
	if (bind_name != StringName()) {
		if (const int *found = name_to_bone_index.getptr(bind_name)) {
			return *found;
		}
		PRINT_ERROR("Skin bind #" + itos(in_bind) + " contains named bind '" + String(bind_name) + "' but Skeleton3D has no bone by that name.");
		return 0;
	}
	const int bone = in_skin.get_bind_bone(in_bind);
	if (bone >= get_bone_count()) {
		PRINT_ERROR("Skin bind #" + itos(in_bind) + " contains bone index bind: " + itos(bone) + " , which is greater than the skeleton bone count: " + itos(get_bone_count()) + ".");
		return 0;
	}
	if (bone < 0) {
		PRINT_ERROR("Skin bind #" + itos(in_bind) + " does not contain a name nor a bone index.");
		return 0;
	}
	return bone;
}

// Writes each bound skin's bone transforms to the renderer.
void Skeleton3D::_update_skins() {
	_update_global_transforms();
	RenderingSystem *rs = RenderingSystem::get_singleton();
	for (SkinReference *binding : skin_bindings) {
		const Skin &skin = **binding->skin;
		const uint32_t bind_count = skin.get_bind_count();
		if (binding->skin_bone_indices.size() != bind_count) {
			rs->skeleton_allocate_data(binding->skeleton, bind_count);
			binding->skin_bone_indices.resize(bind_count);
			binding->skeleton_version = 0;
		}
		if (bones.is_empty()) {
			continue; // The binds resolve once there are bones again.
		}
		if (binding->skeleton_version != version) {
			for (uint32_t i = 0; i < bind_count; i++) {
				binding->skin_bone_indices[i] = _find_bound_bone(skin, i);
			}
			binding->skeleton_version = version;
		}
		for (uint32_t i = 0; i < bind_count; i++) {
			const Bone &bone = bones[binding->skin_bone_indices[i]];
			const Transform3D bind_pose = skin.get_bind_pose(i);
			rs->skeleton_bone_set_transform(binding->skeleton, i, bone.global_pose * (bone.is_skin_scaled ? bind_pose.scaled(bone.skin_scale) : bind_pose));
		}
	}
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
			_update_skeleton();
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
			_update_skeleton();
		} break;
		case NOTIFICATION_INTERNAL_FRAME: {
			advance(get_frame_delta());
		} break;
		case NOTIFICATION_INTERNAL_STEP: {
			advance(get_step_delta());
		} break;
	}
}

///////////////////////////////////////
// Modifiers.

void Skeleton3D::advance(double in_delta_arg) {
	_find_modifiers();
	if (!modifiers.is_empty()) {
		update_delta += in_delta_arg; // Summed until the deferred update runs.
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
	set_internal_frame_enabled(modifier_callback_mode_process == MODIFIER_CALLBACK_MODE_PROCESS_IDLE);
	set_internal_step_enabled(modifier_callback_mode_process == MODIFIER_CALLBACK_MODE_PROCESS_PHYSICS);
}

void Skeleton3D::_make_modifiers_dirty() {
	modifiers_dirty = true;
	_update_deferred(UPDATE_FLAG_MODIFIER);
}

void Skeleton3D::_find_modifiers() {
	if (!modifiers_dirty) {
		return;
	}
	modifiers.clear();
	for (int i = 0; i < get_child_count(); i++) {
		const SkeletonModifier3D *modifier = Object::cast_to<SkeletonModifier3D>(get_child(i));
		if (modifier) {
			modifiers.push_back(modifier->get_instance_id());
		}
	}
	modifiers_dirty = false;
}

void Skeleton3D::_process_modifiers() {
	for (const ObjectID &id : modifiers) {
		SkeletonModifier3D *modifier = Object::cast_to<SkeletonModifier3D>(ObjectRegistry::get_instance(id));
		if (!modifier) {
			continue;
		}
#ifdef TOOLS_ENABLED
		if (saving && !modifier->is_processed_on_saving()) {
			continue;
		}
#endif // TOOLS_ENABLED
		_process_modifier(*modifier);
		force_update_all_dirty_bones();
	}
	update_delta = 0;
}

void Skeleton3D::_process_modifier(SkeletonModifier3D &io_modifier) {
	const real_t influence = io_modifier.get_influence();
	modifier_updating = influence < 1.0;
	io_modifier.process_modification(update_delta);
	modifier_updating = false;
	if (influence < 1.0) {
		_blend_modified_bones(influence);
	}
}

// Mixes the pose a modifier left with the one it started from.
void Skeleton3D::_blend_modified_bones(real_t in_influence) {
	for (uint32_t i = 0; i < bones.size(); i++) {
		Bone &bone = bones[i];
		if (!bone.modifier_applied) {
			continue;
		}
		bone.modifier_applied = false;
		bone.update_pose_cache();
		if (bone.pose_cache != bone.modifier_pose_cache) {
			set_bone_pose(i, bone.modifier_pose_cache.interpolate_with(bone.pose_cache, in_influence));
		}
	}
}

void Skeleton3D::_child_changed(const Entity *in_child) {
	if (Object::cast_to<SkeletonModifier3D>(in_child)) {
		_make_modifiers_dirty();
	}
}

void Skeleton3D::add_child_notify(Entity *in_child) {
	_child_changed(in_child);
}

void Skeleton3D::move_child_notify(Entity *in_child) {
	_child_changed(in_child);
}

void Skeleton3D::remove_child_notify(Entity *in_child) {
	_child_changed(in_child);
}

///////////////////////////////////////
// Bones.

uint64_t Skeleton3D::get_version() const {
	return version;
}

int Skeleton3D::add_bone(const String &in_name_arg) {
	RETURN_VALUE_IF_MSG(!is_valid_bone_name(in_name_arg), -1, "Bone name cannot be empty or contain ':' or '/'.");
	RETURN_VALUE_IF_MSG(name_to_bone_index.has(in_name_arg), -1, vformat("Skeleton3D \"%s\" already has a bone with name \"%s\".", to_string(), in_name_arg));

	Bone bone;
	bone.name = in_name_arg;
	bones.push_back(bone);
	const int index = bones.size() - 1;
	name_to_bone_index.insert(in_name_arg, index);
	concatenated_bone_names = StringName();
	process_order_dirty = true;
	version++;
	rest_dirty = true;
	_make_dirty();
	update_gizmos();
	return index;
}

int Skeleton3D::find_bone(const String &in_name_arg) const {
	const int *index = name_to_bone_index.getptr(in_name_arg);
	return index ? *index : -1;
}

String Skeleton3D::get_bone_name(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), "");
	return bones[in_bone].name;
}

void Skeleton3D::set_bone_name(int in_bone, const String &in_name_arg) {
	RETURN_IF_BAD_INDEX(in_bone, get_bone_count());

	const int *owner = name_to_bone_index.getptr(in_name_arg);
	if (owner) {
		RETURN_IF_MSG(*owner != in_bone, "Skeleton3D: '" + get_name() + "', bone name:  '" + in_name_arg + "' already exists.");
		return; // The bone already has the name.
	}
	RETURN_IF_MSG(!is_valid_bone_name(in_name_arg), "Bone name cannot be empty or contain ':' or '/'.");

	name_to_bone_index.erase(bones[in_bone].name);
	bones[in_bone].name = in_name_arg;
	name_to_bone_index.insert(in_name_arg, in_bone);
	concatenated_bone_names = StringName();
	version++;
}

StringName Skeleton3D::get_concatenated_bone_names() const {
	if (concatenated_bone_names == StringName()) {
		PackedStringArray names;
		for (const Bone &bone : bones) {
			names.push_back(bone.name);
		}
		concatenated_bone_names = StringName(String(",").join(names));
	}
	return concatenated_bone_names;
}

Variant Skeleton3D::get_bone_meta(int in_bone, const StringName &in_key) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), Variant());
	const Variant *value = bones[in_bone].metadata.getptr(in_key);
	return value ? *value : Variant();
}

TypedArray<StringName> Skeleton3D::_get_bone_meta_list_bind(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), TypedArray<StringName>());
	TypedArray<StringName> keys;
	for (const KeyValue<StringName, Variant> &entry : bones[in_bone].metadata) {
		keys.push_back(entry.key);
	}
	return keys;
}

void Skeleton3D::get_bone_meta_list(int in_bone, List<StringName> *in_list_arg) const {
	RETURN_IF_BAD_INDEX(in_bone, get_bone_count());
	for (const KeyValue<StringName, Variant> &entry : bones[in_bone].metadata) {
		in_list_arg->push_back(entry.key);
	}
}

bool Skeleton3D::has_bone_meta(int in_bone, const StringName &in_key) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), false);
	return bones[in_bone].metadata.has(in_key);
}

void Skeleton3D::set_bone_meta(int in_bone, const StringName &in_key, const Variant &in_value) {
	RETURN_IF_BAD_INDEX(in_bone, get_bone_count());
	if (in_value.get_type() == Variant::NIL) {
		bones[in_bone].metadata.erase(in_key);
		return;
	}
	bones[in_bone].metadata[in_key] = in_value;
}

bool Skeleton3D::is_bone_parent_of(int in_bone, int in_parent_bone_id) const {
	for (int parent = get_bone_parent(in_bone); parent != -1; parent = get_bone_parent(parent)) {
		if (parent == in_parent_bone_id) {
			return true;
		}
	}
	return false;
}

int Skeleton3D::get_bone_count() const {
	return bones.size();
}

void Skeleton3D::set_bone_parent(int in_bone, int in_parent) {
	RETURN_IF_BAD_INDEX(in_bone, get_bone_count());
	RETURN_IF(in_parent < -1);
	RETURN_IF(in_bone == in_parent);

	bones[in_bone].parent = in_parent;
	process_order_dirty = true;
	rest_dirty = true;
	_make_dirty();
}

void Skeleton3D::unparent_bone_and_rest(int in_bone) {
	RETURN_IF_BAD_INDEX(in_bone, get_bone_count());
	_update_process_order();

	for (int parent = bones[in_bone].parent; parent >= 0; parent = bones[parent].parent) {
		bones[in_bone].rest = bones[parent].rest * bones[in_bone].rest;
	}
	bones[in_bone].parent = -1;
	process_order_dirty = true;
	rest_dirty = true;
	_make_dirty();
}

int Skeleton3D::get_bone_parent(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), -1);
	_update_process_order();
	return bones[in_bone].parent;
}

Vector<int> Skeleton3D::get_bone_children(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), Vector<int>());
	_update_process_order();
	return bones[in_bone].child_bones;
}

Vector<int> Skeleton3D::get_parentless_bones() const {
	_update_process_order();
	return parentless_bones;
}

void Skeleton3D::set_bone_rest(int in_bone, const Transform3D &in_rest) {
	RETURN_IF_BAD_INDEX(in_bone, get_bone_count());
	bones[in_bone].rest = in_rest;
	rest_dirty = true;
	_make_bone_global_pose_subtree_dirty(in_bone);
	_make_dirty();
}

Transform3D Skeleton3D::get_bone_rest(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), Transform3D());
	return bones[in_bone].rest;
}

Transform3D Skeleton3D::get_bone_global_rest(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), Transform3D());
	if (rest_dirty) {
		_update_all_bone_transforms();
	}
	return bones[in_bone].global_rest;
}

// Signals go out last, so listeners read the new poses.
void Skeleton3D::set_bone_enabled(int in_bone, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_bone, get_bone_count());
	bones[in_bone].enabled = in_enabled;
	_make_bone_global_pose_subtree_dirty(in_bone);
	_make_dirty();
	emit_signal(SCENE_NAME(bone_enabled_changed), in_bone);
}

bool Skeleton3D::is_bone_enabled(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), false);
	return bones[in_bone].enabled;
}

void Skeleton3D::set_show_rest_only(bool in_enabled) {
	show_rest_only = in_enabled;
	_make_bone_global_poses_dirty();
	_make_dirty();
	emit_signal(SCENE_NAME(show_rest_only_changed));
}

bool Skeleton3D::is_show_rest_only() const {
	return show_rest_only;
}

// Skins stay bound. They resolve against the next bone list.
void Skeleton3D::clear_bones() {
	bones.clear();
	name_to_bone_index.clear();
	concatenated_bone_names = StringName();
	parentless_bones.clear();
	nested_set_offset_to_bone_index.clear();
	bone_global_pose_dirty.clear();

	process_order_dirty = true;
	version++;
	_make_dirty();
}

void Skeleton3D::set_motion_scale(float in_motion_scale) {
	if (in_motion_scale <= 0) {
		motion_scale = 1;
		RETURN_AFTER_ERROR_MSG("Motion scale must be larger than 0.");
	}
	motion_scale = in_motion_scale;
}

float Skeleton3D::get_motion_scale() const {
	return motion_scale;
}

///////////////////////////////////////
// Poses.

// Every pose write goes through here, so the cache and a modifier run hear of it.
template <typename Change>
void Skeleton3D::_change_pose(int in_bone, Change &&in_change) {
	RETURN_IF_BAD_INDEX(in_bone, get_bone_count());
	Bone &bone = bones[in_bone];
	if (modifier_updating) {
		bone.make_bone_modified();
	}
	in_change(bone);
	bone.pose_cache_dirty = true;
	_make_bone_global_pose_subtree_dirty(in_bone);
	_make_dirty();
}

void Skeleton3D::set_bone_pose(int in_bone, const Transform3D &in_pose) {
	_change_pose(in_bone, [&](Bone &io_bone) {
		io_bone.pose_position = in_pose.origin;
		io_bone.pose_rotation = in_pose.basis.get_rotation_quaternion();
		io_bone.pose_scale = in_pose.basis.get_scale();
	});
}

void Skeleton3D::set_bone_pose_position(int in_bone, const Vector3 &in_position) {
	_change_pose(in_bone, [&](Bone &io_bone) { io_bone.pose_position = in_position; });
}

void Skeleton3D::set_bone_pose_rotation(int in_bone, const Quaternion &in_rotation) {
	_change_pose(in_bone, [&](Bone &io_bone) { io_bone.pose_rotation = in_rotation; });
}

void Skeleton3D::set_bone_pose_scale(int in_bone, const Vector3 &in_scale) {
	_change_pose(in_bone, [&](Bone &io_bone) { io_bone.pose_scale = in_scale; });
}

Transform3D Skeleton3D::get_bone_pose(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), Transform3D());
	bones[in_bone].update_pose_cache();
	return bones[in_bone].pose_cache;
}

Vector3 Skeleton3D::get_bone_pose_position(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), Vector3());
	return bones[in_bone].pose_position;
}

Quaternion Skeleton3D::get_bone_pose_rotation(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), Quaternion());
	return bones[in_bone].pose_rotation;
}

Vector3 Skeleton3D::get_bone_pose_scale(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), Vector3());
	return bones[in_bone].pose_scale;
}

Transform3D Skeleton3D::get_bone_global_pose(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), Transform3D());
	_update_bone_global_pose(in_bone);
	return bones[in_bone].global_pose;
}

void Skeleton3D::set_bone_global_pose(int in_bone, const Transform3D &in_pose) {
	RETURN_IF_BAD_INDEX(in_bone, get_bone_count());
	const int parent = bones[in_bone].parent;
	const Transform3D parent_pose = parent >= 0 ? get_bone_global_pose(parent) : Transform3D();
	set_bone_pose(in_bone, parent_pose.affine_inverse() * in_pose);
}

void Skeleton3D::set_bone_skin_scale(int in_bone, const Vector3 &in_skin_scale) {
	RETURN_IF_BAD_INDEX(in_bone, get_bone_count());
	bones[in_bone].skin_scale = in_skin_scale;
	bones[in_bone].is_skin_scaled = !in_skin_scale.is_equal_approx(DEFAULT_SKIN_SCALE);
	_make_dirty();
}

Vector3 Skeleton3D::get_bone_skin_scale(int in_bone) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone, get_bone_count(), Vector3());
	return bones[in_bone].skin_scale;
}

void Skeleton3D::reset_bone_pose(int in_bone, bool in_reset_bone_skin_scale) {
	RETURN_IF_BAD_INDEX(in_bone, get_bone_count());
	set_bone_pose(in_bone, bones[in_bone].rest);
	if (in_reset_bone_skin_scale) {
		set_bone_skin_scale(in_bone, DEFAULT_SKIN_SCALE);
	}
}

void Skeleton3D::reset_bone_poses(bool in_reset_bone_skin_scale) {
	for (uint32_t i = 0; i < bones.size(); i++) {
		reset_bone_pose(i, in_reset_bone_skin_scale);
	}
}

///////////////////////////////////////
// Rests and skins.

// Loaders give rests in skeleton space. Bones hold them relative to the parent.
void Skeleton3D::localize_rests() {
	_update_process_order();
	// Backwards, so a parent is still in skeleton space when its children read it.
	for (int offset = get_bone_count() - 1; offset >= 0; offset--) {
		const int bone = nested_set_offset_to_bone_index[offset];
		const int parent = bones[bone].parent;
		if (parent >= 0) {
			set_bone_rest(bone, bones[parent].rest.affine_inverse() * bones[bone].rest);
		}
	}
}

Ref<Skin> Skeleton3D::create_skin_from_rest_transforms() {
	_update_process_order();
	LocalVector<Transform3D> global_rests;
	global_rests.resize(bones.size());
	for (int bone : nested_set_offset_to_bone_index) {
		const int parent = bones[bone].parent;
		global_rests[bone] = parent >= 0 ? global_rests[parent] * bones[bone].rest : bones[bone].rest;
	}

	Ref<Skin> skin;
	skin.instantiate();
	skin->set_bind_count(bones.size());
	for (uint32_t i = 0; i < bones.size(); i++) {
		skin->set_bind_bone(i, i);
		skin->set_bind_pose(i, global_rests[i].affine_inverse());
	}
	return skin;
}

Ref<SkinReference> Skeleton3D::register_skin(const Ref<Skin> &in_skin) {
	RETURN_VALUE_IF(in_skin.is_null(), Ref<SkinReference>());

	for (SkinReference *binding : skin_bindings) {
		if (binding->skin == in_skin) {
			return Ref<SkinReference>(binding);
		}
	}

	Ref<SkinReference> binding;
	binding.instantiate();
	binding->skeleton_node = this;
	binding->skeleton = RenderingSystem::get_singleton()->skeleton_create();
	binding->skin = in_skin;
	skin_bindings.insert(binding.ptr());
	in_skin->connect_changed(member_callable(binding.ptr(), &SkinReference::_skin_changed));

	_make_dirty();
	return binding;
}

///////////////////////////////////////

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

Skeleton3D::~Skeleton3D() {
	// Skins can outlive the skeleton.
	for (SkinReference *binding : skin_bindings) {
		binding->skeleton_node = nullptr;
	}
}
