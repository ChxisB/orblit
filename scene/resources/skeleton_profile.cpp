/**************************************************************************/
/*  skeleton_profile.cpp                                                  */

#include "skeleton_profile.h"

#include "core/config/engine.h"
#include "core/containers/span.h"
#include "core/object/class_registry.h"

namespace SkeletonProfileFields {

// The per-group and per-bone properties are not registered one by one. The
// inspector and scene files address them by path, such as "bones/3/bone_name",
// so reads and writes go through these tables.
struct Field {
	const char *name;
	void (*write)(SkeletonProfile &profile, int index, const Variant &value);
	Variant (*read)(const SkeletonProfile &profile, int index);
};

struct FieldRef {
	const Field *field = nullptr;
	int index = 0;
};

const Field GROUP_FIELDS[] = {
	{ "group_name",
			[](SkeletonProfile &profile, int index, const Variant &value) { profile.set_group_name(index, value); },
			[](const SkeletonProfile &profile, int index) -> Variant { return profile.get_group_name(index); } },
	{ "texture",
			[](SkeletonProfile &profile, int index, const Variant &value) { profile.set_texture(index, value); },
			[](const SkeletonProfile &profile, int index) -> Variant { return profile.get_texture(index); } },
};

const Field BONE_FIELDS[] = {
	{ "bone_name",
			[](SkeletonProfile &profile, int index, const Variant &value) { profile.set_bone_name(index, value); },
			[](const SkeletonProfile &profile, int index) -> Variant { return profile.get_bone_name(index); } },
	{ "bone_parent",
			[](SkeletonProfile &profile, int index, const Variant &value) { profile.set_bone_parent(index, value); },
			[](const SkeletonProfile &profile, int index) -> Variant { return profile.get_bone_parent(index); } },
	{ "tail_direction",
			[](SkeletonProfile &profile, int index, const Variant &value) { profile.set_tail_direction(index, static_cast<SkeletonProfile::TailDirection>((int)value)); },
			[](const SkeletonProfile &profile, int index) -> Variant { return (int)profile.get_tail_direction(index); } },
	{ "bone_tail",
			[](SkeletonProfile &profile, int index, const Variant &value) { profile.set_bone_tail(index, value); },
			[](const SkeletonProfile &profile, int index) -> Variant { return profile.get_bone_tail(index); } },
	{ "reference_pose",
			[](SkeletonProfile &profile, int index, const Variant &value) { profile.set_reference_pose(index, value); },
			[](const SkeletonProfile &profile, int index) -> Variant { return profile.get_reference_pose(index); } },
	{ "handle_offset",
			[](SkeletonProfile &profile, int index, const Variant &value) { profile.set_handle_offset(index, value); },
			[](const SkeletonProfile &profile, int index) -> Variant { return profile.get_handle_offset(index); } },
	{ "group",
			[](SkeletonProfile &profile, int index, const Variant &value) { profile.set_group(index, value); },
			[](const SkeletonProfile &profile, int index) -> Variant { return profile.get_group(index); } },
	{ "require",
			[](SkeletonProfile &profile, int index, const Variant &value) { profile.set_required(index, value); },
			[](const SkeletonProfile &profile, int index) -> Variant { return profile.is_required(index); } },
};

// Returns an empty reference when the path is not a group or bone property.
// A group or bone index outside the arrays prints an error and also gives an empty reference.
FieldRef locate(const String &path, int group_count, int bone_count) {
	const bool is_group = path.begins_with("groups/");
	if (!is_group && !path.begins_with("bones/")) {
		return FieldRef();
	}
	const int index = path.get_slicec('/', 1).to_int();
	RETURN_VALUE_IF_BAD_INDEX(index, is_group ? group_count : bone_count, FieldRef());

	const String name = path.get_slicec('/', 2);
	const Span<Field> fields = is_group ? Span<Field>(GROUP_FIELDS) : Span<Field>(BONE_FIELDS);
	for (const Field &field : fields) {
		if (name == field.name) {
			return FieldRef{ &field, index };
		}
	}
	return FieldRef();
}

} // namespace SkeletonProfileFields

bool SkeletonProfile::_set(const StringName &in_path, const Variant &in_value) {
	RETURN_VALUE_IF(is_read_only, false);
	const SkeletonProfileFields::FieldRef target = SkeletonProfileFields::locate(in_path, groups.size(), bones.size());
	if (target.field == nullptr) {
		return false;
	}
	target.field->write(*this, target.index, in_value);
	return true;
}

bool SkeletonProfile::_get(const StringName &in_path, Variant &out_ret) const {
	const SkeletonProfileFields::FieldRef target = SkeletonProfileFields::locate(in_path, groups.size(), bones.size());
	if (target.field == nullptr) {
		return false;
	}
	out_ret = target.field->read(*this, target.index);
	return true;
}

void SkeletonProfile::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const bool is_bone_picker = in_property.name == "root_bone" || in_property.name == "scale_base_bone";
	if (is_read_only) {
		// A locked profile has nothing to edit, so its structure stays out of the inspector.
		const bool is_size = in_property.name == "group_size" || in_property.name == "bone_size";
		if (is_bone_picker || is_size) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
		return;
	}
	if (is_bone_picker) {
		in_property.hint_string = String(",").join(get_bone_names());
	}
}

void SkeletonProfile::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (is_read_only) {
		return;
	}
	for (int i = 0; i < groups.size(); i++) {
		append_group_properties(i, in_list_arg);
	}
	const String group_names = joined_group_names();
	for (int i = 0; i < bones.size(); i++) {
		append_bone_properties(i, group_names, in_list_arg);
	}
}

void SkeletonProfile::append_group_properties(int in_group_idx, List<PropertyInfo> *out_list) const {
	const String prefix = "groups/" + itos(in_group_idx) + "/";
	out_list->push_back(PropertyInfo(Variant::STRING_NAME, prefix + "group_name"));
	out_list->push_back(PropertyInfo(Variant::OBJECT, prefix + "texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()));
}

void SkeletonProfile::append_bone_properties(int in_bone_idx, const String &in_group_names, List<PropertyInfo> *out_list) const {
	const String prefix = "bones/" + itos(in_bone_idx) + "/";
	// The tail bone is only read when the tail points at one specific child.
	const bool uses_tail_bone = bones[in_bone_idx].tail_direction == TAIL_DIRECTION_SPECIFIC_CHILD;
	const uint32_t tail_bone_usage = uses_tail_bone ? PROPERTY_USAGE_DEFAULT : PROPERTY_USAGE_NONE;

	out_list->push_back(PropertyInfo(Variant::STRING_NAME, prefix + "bone_name"));
	out_list->push_back(PropertyInfo(Variant::STRING_NAME, prefix + "bone_parent"));
	out_list->push_back(PropertyInfo(Variant::INT, prefix + "tail_direction", PROPERTY_HINT_ENUM, "AverageChildren,SpecificChild,End"));
	out_list->push_back(PropertyInfo(Variant::STRING_NAME, prefix + "bone_tail", PROPERTY_HINT_NONE, "", tail_bone_usage));
	out_list->push_back(PropertyInfo(Variant::TRANSFORM3D, prefix + "reference_pose"));
	out_list->push_back(PropertyInfo(Variant::VECTOR2, prefix + "handle_offset"));
	out_list->push_back(PropertyInfo(Variant::STRING_NAME, prefix + "group", PROPERTY_HINT_ENUM, in_group_names));
	out_list->push_back(PropertyInfo(Variant::BOOL, prefix + "require"));
}

String SkeletonProfile::joined_group_names() const {
	Vector<String> names;
	for (const SkeletonProfileGroup &group : groups) {
		names.push_back(group.group_name);
	}
	return String(",").join(names);
}

const SkeletonProfile::SkeletonProfileGroup *SkeletonProfile::group_at(int in_group_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_group_idx, groups.size(), nullptr);
	return &groups[in_group_idx];
}

const SkeletonProfile::SkeletonProfileBone *SkeletonProfile::bone_at(int in_bone_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_bone_idx, bones.size(), nullptr);
	return &bones[in_bone_idx];
}

SkeletonProfile::SkeletonProfileGroup *SkeletonProfile::editable_group(int in_group_idx) {
	if (is_read_only) {
		return nullptr;
	}
	RETURN_VALUE_IF_BAD_INDEX(in_group_idx, groups.size(), nullptr);
	return &groups.ptrw()[in_group_idx];
}

SkeletonProfile::SkeletonProfileBone *SkeletonProfile::editable_bone(int in_bone_idx) {
	if (is_read_only) {
		return nullptr;
	}
	RETURN_VALUE_IF_BAD_INDEX(in_bone_idx, bones.size(), nullptr);
	return &bones.ptrw()[in_bone_idx];
}

StringName SkeletonProfile::get_root_bone() {
	return root_bone;
}

void SkeletonProfile::set_root_bone(const StringName &in_bone_name) {
	if (!is_read_only) {
		root_bone = in_bone_name;
	}
}

StringName SkeletonProfile::get_scale_base_bone() {
	return scale_base_bone;
}

void SkeletonProfile::set_scale_base_bone(const StringName &in_bone_name) {
	if (!is_read_only) {
		scale_base_bone = in_bone_name;
	}
}

int SkeletonProfile::get_group_size() {
	return groups.size();
}

void SkeletonProfile::set_group_size(int in_size_arg) {
	if (is_read_only) {
		return;
	}
	RETURN_IF(in_size_arg < 0);
	groups.resize(in_size_arg);
	emit_signal("profile_updated");
	notify_property_list_changed();
}

StringName SkeletonProfile::get_group_name(int in_group_idx) const {
	const SkeletonProfileGroup *group = group_at(in_group_idx);
	return group ? group->group_name : StringName();
}

void SkeletonProfile::set_group_name(int in_group_idx, const StringName &in_group_name) {
	if (SkeletonProfileGroup *group = editable_group(in_group_idx)) {
		group->group_name = in_group_name;
		emit_signal("profile_updated");
	}
}

Ref<Texture2D> SkeletonProfile::get_texture(int in_group_idx) const {
	const SkeletonProfileGroup *group = group_at(in_group_idx);
	return group ? group->texture : Ref<Texture2D>();
}

void SkeletonProfile::set_texture(int in_group_idx, const Ref<Texture2D> &in_texture) {
	if (SkeletonProfileGroup *group = editable_group(in_group_idx)) {
		group->texture = in_texture;
		emit_signal("profile_updated");
	}
}

int SkeletonProfile::get_bone_size() {
	return bones.size();
}

void SkeletonProfile::set_bone_size(int in_size_arg) {
	if (is_read_only) {
		return;
	}
	RETURN_IF(in_size_arg < 0);
	bones.resize(in_size_arg);
	emit_signal("profile_updated");
	notify_property_list_changed();
}

int SkeletonProfile::find_bone(const StringName &in_bone_name) const {
	if (in_bone_name == StringName()) {
		return -1;
	}
	for (int i = 0; i < bones.size(); i++) {
		if (bones[i].bone_name == in_bone_name) {
			return i;
		}
	}
	return -1;
}

bool SkeletonProfile::has_bone(const StringName &in_bone_name) const {
	for (const SkeletonProfileBone &bone : bones) {
		if (bone.bone_name == in_bone_name) {
			return true;
		}
	}
	return false;
}

PackedStringArray SkeletonProfile::get_bone_names() const {
	PackedStringArray names;
	names.resize(bones.size());
	String *out_names = names.ptrw();
	for (int i = 0; i < bones.size(); i++) {
		out_names[i] = bones[i].bone_name;
	}
	return names;
}

StringName SkeletonProfile::get_bone_name(int in_bone_idx) const {
	const SkeletonProfileBone *bone = bone_at(in_bone_idx);
	return bone ? bone->bone_name : StringName();
}

void SkeletonProfile::set_bone_name(int in_bone_idx, const StringName &in_bone_name) {
	if (SkeletonProfileBone *bone = editable_bone(in_bone_idx)) {
		bone->bone_name = in_bone_name;
		emit_signal("profile_updated");
	}
}

StringName SkeletonProfile::get_bone_parent(int in_bone_idx) const {
	const SkeletonProfileBone *bone = bone_at(in_bone_idx);
	return bone ? bone->bone_parent : StringName();
}

void SkeletonProfile::set_bone_parent(int in_bone_idx, const StringName &in_bone_parent) {
	if (SkeletonProfileBone *bone = editable_bone(in_bone_idx)) {
		bone->bone_parent = in_bone_parent;
		emit_signal("profile_updated");
	}
}

SkeletonProfile::TailDirection SkeletonProfile::get_tail_direction(int in_bone_idx) const {
	const SkeletonProfileBone *bone = bone_at(in_bone_idx);
	return bone ? bone->tail_direction : TAIL_DIRECTION_AVERAGE_CHILDREN;
}

void SkeletonProfile::set_tail_direction(int in_bone_idx, TailDirection in_tail_direction) {
	if (SkeletonProfileBone *bone = editable_bone(in_bone_idx)) {
		bone->tail_direction = in_tail_direction;
		emit_signal("profile_updated");
		// The tail bone property is only listed for the specific child direction.
		notify_property_list_changed();
	}
}

StringName SkeletonProfile::get_bone_tail(int in_bone_idx) const {
	const SkeletonProfileBone *bone = bone_at(in_bone_idx);
	return bone ? bone->bone_tail : StringName();
}

void SkeletonProfile::set_bone_tail(int in_bone_idx, const StringName &in_bone_tail) {
	if (SkeletonProfileBone *bone = editable_bone(in_bone_idx)) {
		bone->bone_tail = in_bone_tail;
		emit_signal("profile_updated");
	}
}

Transform3D SkeletonProfile::get_reference_pose(int in_bone_idx) const {
	const SkeletonProfileBone *bone = bone_at(in_bone_idx);
	return bone ? bone->reference_pose : Transform3D();
}

void SkeletonProfile::set_reference_pose(int in_bone_idx, const Transform3D &in_reference_pose) {
	if (SkeletonProfileBone *bone = editable_bone(in_bone_idx)) {
		bone->reference_pose = in_reference_pose;
		emit_signal("profile_updated");
	}
}

Vector2 SkeletonProfile::get_handle_offset(int in_bone_idx) const {
	const SkeletonProfileBone *bone = bone_at(in_bone_idx);
	return bone ? bone->handle_offset : Vector2();
}

void SkeletonProfile::set_handle_offset(int in_bone_idx, const Vector2 &in_handle_offset) {
	if (SkeletonProfileBone *bone = editable_bone(in_bone_idx)) {
		bone->handle_offset = in_handle_offset;
		emit_signal("profile_updated");
	}
}

StringName SkeletonProfile::get_group(int in_bone_idx) const {
	const SkeletonProfileBone *bone = bone_at(in_bone_idx);
	return bone ? bone->group : StringName();
}

void SkeletonProfile::set_group(int in_bone_idx, const StringName &in_group_arg) {
	if (SkeletonProfileBone *bone = editable_bone(in_bone_idx)) {
		bone->group = in_group_arg;
		emit_signal("profile_updated");
	}
}

bool SkeletonProfile::is_required(int in_bone_idx) const {
	const SkeletonProfileBone *bone = bone_at(in_bone_idx);
	return bone && bone->required;
}

void SkeletonProfile::set_required(int in_bone_idx, bool in_required) {
	if (SkeletonProfileBone *bone = editable_bone(in_bone_idx)) {
		bone->required = in_required;
		emit_signal("profile_updated");
	}
}

void SkeletonProfile::register_members() {
	// Whole-profile bones.
	ClassRegistry::bind_method(D_METHOD("set_root_bone", "bone_name"), &SkeletonProfile::set_root_bone);
	ClassRegistry::bind_method(D_METHOD("get_root_bone"), &SkeletonProfile::get_root_bone);
	ClassRegistry::bind_method(D_METHOD("set_scale_base_bone", "bone_name"), &SkeletonProfile::set_scale_base_bone);
	ClassRegistry::bind_method(D_METHOD("get_scale_base_bone"), &SkeletonProfile::get_scale_base_bone);

	// Groups.
	ClassRegistry::bind_method(D_METHOD("set_group_size", "size"), &SkeletonProfile::set_group_size);
	ClassRegistry::bind_method(D_METHOD("get_group_size"), &SkeletonProfile::get_group_size);
	ClassRegistry::bind_method(D_METHOD("get_group_name", "group_idx"), &SkeletonProfile::get_group_name);
	ClassRegistry::bind_method(D_METHOD("set_group_name", "group_idx", "group_name"), &SkeletonProfile::set_group_name);
	ClassRegistry::bind_method(D_METHOD("get_texture", "group_idx"), &SkeletonProfile::get_texture);
	ClassRegistry::bind_method(D_METHOD("set_texture", "group_idx", "texture"), &SkeletonProfile::set_texture);

	// Bones: count, lookup, name and place in the hierarchy.
	ClassRegistry::bind_method(D_METHOD("set_bone_size", "size"), &SkeletonProfile::set_bone_size);
	ClassRegistry::bind_method(D_METHOD("get_bone_size"), &SkeletonProfile::get_bone_size);
	ClassRegistry::bind_method(D_METHOD("find_bone", "bone_name"), &SkeletonProfile::find_bone);
	ClassRegistry::bind_method(D_METHOD("get_bone_name", "bone_idx"), &SkeletonProfile::get_bone_name);
	ClassRegistry::bind_method(D_METHOD("set_bone_name", "bone_idx", "bone_name"), &SkeletonProfile::set_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_bone_parent", "bone_idx"), &SkeletonProfile::get_bone_parent);
	ClassRegistry::bind_method(D_METHOD("set_bone_parent", "bone_idx", "bone_parent"), &SkeletonProfile::set_bone_parent);

	// Bones: where the tail points.
	ClassRegistry::bind_method(D_METHOD("get_tail_direction", "bone_idx"), &SkeletonProfile::get_tail_direction);
	ClassRegistry::bind_method(D_METHOD("set_tail_direction", "bone_idx", "tail_direction"), &SkeletonProfile::set_tail_direction);
	ClassRegistry::bind_method(D_METHOD("get_bone_tail", "bone_idx"), &SkeletonProfile::get_bone_tail);
	ClassRegistry::bind_method(D_METHOD("set_bone_tail", "bone_idx", "bone_tail"), &SkeletonProfile::set_bone_tail);

	// Bones: rest pose, picture handle, group and whether the bone must be mapped.
	ClassRegistry::bind_method(D_METHOD("get_reference_pose", "bone_idx"), &SkeletonProfile::get_reference_pose);
	ClassRegistry::bind_method(D_METHOD("set_reference_pose", "bone_idx", "bone_name"), &SkeletonProfile::set_reference_pose);
	ClassRegistry::bind_method(D_METHOD("get_handle_offset", "bone_idx"), &SkeletonProfile::get_handle_offset);
	ClassRegistry::bind_method(D_METHOD("set_handle_offset", "bone_idx", "handle_offset"), &SkeletonProfile::set_handle_offset);
	ClassRegistry::bind_method(D_METHOD("get_group", "bone_idx"), &SkeletonProfile::get_group);
	ClassRegistry::bind_method(D_METHOD("set_group", "bone_idx", "group"), &SkeletonProfile::set_group);
	ClassRegistry::bind_method(D_METHOD("is_required", "bone_idx"), &SkeletonProfile::is_required);
	ClassRegistry::bind_method(D_METHOD("set_required", "bone_idx", "required"), &SkeletonProfile::set_required);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "root_bone", PROPERTY_HINT_ENUM_SUGGESTION, ""), "set_root_bone", "get_root_bone");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "scale_base_bone", PROPERTY_HINT_ENUM_SUGGESTION, ""), "set_scale_base_bone", "get_scale_base_bone");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "group_size", PROPERTY_HINT_RANGE, "0,100,1", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ARRAY, "Groups,groups/"), "set_group_size", "get_group_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "bone_size", PROPERTY_HINT_RANGE, "0,100,1", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ARRAY, "Bones,bones/"), "set_bone_size", "get_bone_size");

	ADD_SIGNAL(MethodInfo("profile_updated"));

	BIND_ENUM_VALUE(TAIL_DIRECTION_AVERAGE_CHILDREN);
	BIND_ENUM_VALUE(TAIL_DIRECTION_SPECIFIC_CHILD);
	BIND_ENUM_VALUE(TAIL_DIRECTION_END);
}

namespace HumanoidProfile {

enum Group {
	GROUP_BODY,
	GROUP_FACE,
	GROUP_LEFT_HAND,
	GROUP_RIGHT_HAND,
};

const char *const GROUP_NAMES[] = { "Body", "Face", "LeftHand", "RightHand" };

constexpr SkeletonProfile::TailDirection TAIL_SPECIFIC = SkeletonProfile::TAIL_DIRECTION_SPECIFIC_CHILD;
constexpr SkeletonProfile::TailDirection TAIL_END = SkeletonProfile::TAIL_DIRECTION_END;

struct BoneRow {
	const char *name;
	const char *parent;
	Group group;
	// Where the bone's button sits on the group picture, as a fraction of its width and height.
	real_t handle[2];
	// Rest pose local to the parent: the three basis rows, then the origin.
	real_t pose[12];
	bool required = false;
	SkeletonProfile::TailDirection tail_direction = SkeletonProfile::TAIL_DIRECTION_AVERAGE_CHILDREN;
	const char *tail_bone = "";
};

// The standard humanoid bone set. Parents come before their children and only
// the root has an empty parent. The columns follow BoneRow.
// clang-format off
const BoneRow BONES[] = {
	{ "Root",                    "",                        GROUP_BODY,       {0.5, 0.91},    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0} },
	{ "Hips",                    "Root",                    GROUP_BODY,       {0.5, 0.5},     {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.75, 0}, true, TAIL_SPECIFIC, "Spine" },
	{ "Spine",                   "Hips",                    GROUP_BODY,       {0.5, 0.43},    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.1, 0}, true },
	{ "Chest",                   "Spine",                   GROUP_BODY,       {0.5, 0.36},    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.1, 0} },
	{ "UpperChest",              "Chest",                   GROUP_BODY,       {0.5, 0.29},    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.1, 0} },
	{ "Neck",                    "UpperChest",              GROUP_BODY,       {0.5, 0.23},    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.1, 0}, false, TAIL_SPECIFIC, "Head" },
	{ "Head",                    "Neck",                    GROUP_BODY,       {0.5, 0.18},    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.1, 0}, true, TAIL_END },
	{ "LeftEye",                 "Head",                    GROUP_FACE,       {0.6, 0.46},    {1, 0, 0, 0, 0, -1, 0, 1, 0, 0.05, 0.15, 0} },
	{ "RightEye",                "Head",                    GROUP_FACE,       {0.37, 0.46},   {1, 0, 0, 0, 0, -1, 0, 1, 0, -0.05, 0.15, 0} },
	{ "Jaw",                     "Head",                    GROUP_FACE,       {0.46, 0.75},   {-1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0.05, 0.05} },
	{ "LeftShoulder",            "UpperChest",              GROUP_BODY,       {0.55, 0.235},  {0, 1, 0, 0, 0, 1, 1, 0, 0, 0.05, 0.1, 0}, true },
	{ "LeftUpperArm",            "LeftShoulder",            GROUP_BODY,       {0.6, 0.24},    {-1, 0, 0, 0, 1, 0, 0, 0, -1, 0, 0.05, 0}, true },
	{ "LeftLowerArm",            "LeftUpperArm",            GROUP_BODY,       {0.7, 0.24},    {0, 0, -1, 0, 1, 0, 1, 0, 0, 0, 0.25, 0}, true },
	{ "LeftHand",                "LeftLowerArm",            GROUP_BODY,       {0.82, 0.235},  {0, 0, 1, 0, 1, 0, -1, 0, 0, 0, 0.25, 0}, true, TAIL_SPECIFIC, "LeftMiddleProximal" },
	{ "LeftThumbMetacarpal",     "LeftHand",                GROUP_LEFT_HAND,  {0.4, 0.8},     {0, -0.577, 0.816, 0, 0.816, 0.577, -1, 0, 0, -0.025, 0.025, 0} },
	{ "LeftThumbProximal",       "LeftThumbMetacarpal",     GROUP_LEFT_HAND,  {0.3, 0.69},    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.043, 0} },
	{ "LeftThumbDistal",         "LeftThumbProximal",       GROUP_LEFT_HAND,  {0.23, 0.555},  {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.043, 0} },
	{ "LeftIndexProximal",       "LeftHand",                GROUP_LEFT_HAND,  {0.413, 0.52},  {1, 0, 0, 0, 1, 0, 0, 0, 1, -0.025, 0.075, 0} },
	{ "LeftIndexIntermediate",   "LeftIndexProximal",       GROUP_LEFT_HAND,  {0.403, 0.36},  {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.05, 0} },
	{ "LeftIndexDistal",         "LeftIndexIntermediate",   GROUP_LEFT_HAND,  {0.403, 0.255}, {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.025, 0} },
	{ "LeftMiddleProximal",      "LeftHand",                GROUP_LEFT_HAND,  {0.5, 0.51},    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.075, 0} },
	{ "LeftMiddleIntermediate",  "LeftMiddleProximal",      GROUP_LEFT_HAND,  {0.5, 0.345},   {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.075, 0} },
	{ "LeftMiddleDistal",        "LeftMiddleIntermediate",  GROUP_LEFT_HAND,  {0.5, 0.22},    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.025, 0} },
	{ "LeftRingProximal",        "LeftHand",                GROUP_LEFT_HAND,  {0.586, 0.52},  {1, 0, 0, 0, 1, 0, 0, 0, 1, 0.025, 0.075, 0} },
	{ "LeftRingIntermediate",    "LeftRingProximal",        GROUP_LEFT_HAND,  {0.59, 0.36},   {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.05, 0} },
	{ "LeftRingDistal",          "LeftRingIntermediate",    GROUP_LEFT_HAND,  {0.591, 0.25},  {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.025, 0} },
	{ "LeftLittleProximal",      "LeftHand",                GROUP_LEFT_HAND,  {0.663, 0.543}, {1, 0, 0, 0, 1, 0, 0, 0, 1, 0.05, 0.05, 0} },
	{ "LeftLittleIntermediate",  "LeftLittleProximal",      GROUP_LEFT_HAND,  {0.672, 0.415}, {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.05, 0} },
	{ "LeftLittleDistal",        "LeftLittleIntermediate",  GROUP_LEFT_HAND,  {0.672, 0.32},  {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.025, 0} },
	{ "RightShoulder",           "UpperChest",              GROUP_BODY,       {0.45, 0.235},  {0, -1, 0, 0, 0, 1, -1, 0, 0, -0.05, 0.1, 0}, true },
	{ "RightUpperArm",           "RightShoulder",           GROUP_BODY,       {0.4, 0.24},    {-1, 0, 0, 0, 1, 0, 0, 0, -1, 0, 0.05, 0}, true },
	{ "RightLowerArm",           "RightUpperArm",           GROUP_BODY,       {0.3, 0.24},    {0, 0, 1, 0, 1, 0, -1, 0, 0, 0, 0.25, 0}, true },
	{ "RightHand",               "RightLowerArm",           GROUP_BODY,       {0.18, 0.235},  {0, 0, -1, 0, 1, 0, 1, 0, 0, 0, 0.25, 0}, true, TAIL_SPECIFIC, "RightMiddleProximal" },
	{ "RightThumbMetacarpal",    "RightHand",               GROUP_RIGHT_HAND, {0.6, 0.8},     {0, 0.577, -0.816, 0, 0.816, 0.577, 1, 0, 0, 0.025, 0.025, 0} },
	{ "RightThumbProximal",      "RightThumbMetacarpal",    GROUP_RIGHT_HAND, {0.7, 0.69},    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.043, 0} },
	{ "RightThumbDistal",        "RightThumbProximal",      GROUP_RIGHT_HAND, {0.77, 0.555},  {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.043, 0} },
	{ "RightIndexProximal",      "RightHand",               GROUP_RIGHT_HAND, {0.587, 0.52},  {1, 0, 0, 0, 1, 0, 0, 0, 1, 0.025, 0.075, 0} },
	{ "RightIndexIntermediate",  "RightIndexProximal",      GROUP_RIGHT_HAND, {0.597, 0.36},  {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.05, 0} },
	{ "RightIndexDistal",        "RightIndexIntermediate",  GROUP_RIGHT_HAND, {0.597, 0.255}, {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.025, 0} },
	{ "RightMiddleProximal",     "RightHand",               GROUP_RIGHT_HAND, {0.5, 0.51},    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.075, 0} },
	{ "RightMiddleIntermediate", "RightMiddleProximal",     GROUP_RIGHT_HAND, {0.5, 0.345},   {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.075, 0} },
	{ "RightMiddleDistal",       "RightMiddleIntermediate", GROUP_RIGHT_HAND, {0.5, 0.22},    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.025, 0} },
	{ "RightRingProximal",       "RightHand",               GROUP_RIGHT_HAND, {0.414, 0.52},  {1, 0, 0, 0, 1, 0, 0, 0, 1, -0.025, 0.075, 0} },
	{ "RightRingIntermediate",   "RightRingProximal",       GROUP_RIGHT_HAND, {0.41, 0.36},   {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.05, 0} },
	{ "RightRingDistal",         "RightRingIntermediate",   GROUP_RIGHT_HAND, {0.409, 0.25},  {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.025, 0} },
	{ "RightLittleProximal",     "RightHand",               GROUP_RIGHT_HAND, {0.337, 0.543}, {1, 0, 0, 0, 1, 0, 0, 0, 1, -0.05, 0.05, 0} },
	{ "RightLittleIntermediate", "RightLittleProximal",     GROUP_RIGHT_HAND, {0.328, 0.415}, {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.05, 0} },
	{ "RightLittleDistal",       "RightLittleIntermediate", GROUP_RIGHT_HAND, {0.328, 0.32},  {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0.025, 0} },
	{ "LeftUpperLeg",            "Hips",                    GROUP_BODY,       {0.549, 0.49},  {-1, 0, 0, 0, -1, 0, 0, 0, 1, 0.1, 0, 0}, true },
	{ "LeftLowerLeg",            "LeftUpperLeg",            GROUP_BODY,       {0.548, 0.683}, {-1, 0, 0, 0, 1, 0, 0, 0, -1, 0, 0.375, 0}, true },
	{ "LeftFoot",                "LeftLowerLeg",            GROUP_BODY,       {0.545, 0.9},   {-1, 0, 0, 0, 0, -1, 0, -1, 0, 0, 0.375, 0}, true },
	{ "LeftToes",                "LeftFoot",                GROUP_BODY,       {0.545, 0.95},  {-1, 0, 0, 0, 1, 0, 0, 0, -1, 0, 0.15, 0} },
	{ "RightUpperLeg",           "Hips",                    GROUP_BODY,       {0.451, 0.49},  {-1, 0, 0, 0, -1, 0, 0, 0, 1, -0.1, 0, 0}, true },
	{ "RightLowerLeg",           "RightUpperLeg",           GROUP_BODY,       {0.452, 0.683}, {-1, 0, 0, 0, 1, 0, 0, 0, -1, 0, 0.375, 0}, true },
	{ "RightFoot",               "RightLowerLeg",           GROUP_BODY,       {0.455, 0.9},   {-1, 0, 0, 0, 0, -1, 0, -1, 0, 0, 0.375, 0}, true },
	{ "RightToes",               "RightFoot",               GROUP_BODY,       {0.455, 0.95},  {-1, 0, 0, 0, 1, 0, 0, 0, -1, 0, 0.15, 0} },
};
// clang-format on

} // namespace HumanoidProfile

SkeletonProfileHumanoid::SkeletonProfileHumanoid() {
	is_read_only = true;
	root_bone = "Root";
	scale_base_bone = "Hips";

	groups.resize(std_size(HumanoidProfile::GROUP_NAMES));
	for (int i = 0; i < groups.size(); i++) {
		groups.write[i].group_name = HumanoidProfile::GROUP_NAMES[i];
	}

	bones.resize(std_size(HumanoidProfile::BONES));
	for (int i = 0; i < bones.size(); i++) {
		const HumanoidProfile::BoneRow &row = HumanoidProfile::BONES[i];
		SkeletonProfileBone &bone = bones.write[i];
		bone.bone_name = row.name;
		bone.bone_parent = row.parent;
		bone.tail_direction = row.tail_direction;
		bone.bone_tail = row.tail_bone;
		bone.reference_pose = Transform3D(row.pose[0], row.pose[1], row.pose[2], row.pose[3], row.pose[4], row.pose[5], row.pose[6], row.pose[7], row.pose[8], row.pose[9], row.pose[10], row.pose[11]);
		bone.handle_offset = Vector2(row.handle[0], row.handle[1]);
		bone.group = HumanoidProfile::GROUP_NAMES[row.group];
		bone.required = row.required;
	}
}
