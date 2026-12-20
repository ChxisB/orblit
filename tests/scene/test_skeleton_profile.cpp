/**************************************************************************/
/*  test_skeleton_profile.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_skeleton_profile)

#include "core/config/engine.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/skeleton_profile.h"
#include "tests/signal_watcher.h"

#include <initializer_list>

namespace TestSkeletonProfile {

// A profile with named groups and bones "B0", "B1" and so on, each bone in group "G0".
Ref<SkeletonProfile> make_profile(int in_group_count, int in_bone_count) {
	Ref<SkeletonProfile> profile;
	profile.instantiate();
	profile->set_group_size(in_group_count);
	for (int i = 0; i < in_group_count; i++) {
		profile->set_group_name(i, "G" + itos(i));
	}
	profile->set_bone_size(in_bone_count);
	for (int i = 0; i < in_bone_count; i++) {
		profile->set_bone_name(i, "B" + itos(i));
		profile->set_group(i, "G0");
	}
	return profile;
}

// Returns an info with an empty name when the profile lists no such property.
PropertyInfo find_property(const Ref<SkeletonProfile> &in_profile, const String &in_name) {
	List<PropertyInfo> properties;
	in_profile->get_property_list(&properties);
	for (const PropertyInfo &info : properties) {
		if (info.name == in_name) {
			return info;
		}
	}
	return PropertyInfo();
}

int count_properties_with_prefix(const Ref<SkeletonProfile> &in_profile, const String &in_prefix) {
	List<PropertyInfo> properties;
	in_profile->get_property_list(&properties);
	int count = 0;
	for (const PropertyInfo &info : properties) {
		count += String(info.name).begins_with(in_prefix) ? 1 : 0;
	}
	return count;
}

Variant get_valid(const Ref<SkeletonProfile> &in_profile, const String &in_path) {
	bool valid = false;
	const Variant value = in_profile->get(in_path, &valid);
	CHECK_MESSAGE(valid, in_path);
	return value;
}

bool set_is_valid(const Ref<SkeletonProfile> &in_profile, const String &in_path, const Variant &in_value) {
	bool valid = false;
	in_profile->set(in_path, in_value, &valid);
	return valid;
}

TEST_CASE("[SkeletonProfile] A new profile is empty") {
	Ref<SkeletonProfile> profile;
	profile.instantiate();

	CHECK(profile->get_group_size() == 0);
	CHECK(profile->get_bone_size() == 0);
	CHECK(profile->get_root_bone() == StringName());
	CHECK(profile->get_scale_base_bone() == StringName());
	CHECK(profile->get_bone_names().is_empty());
	CHECK(profile->find_bone("Hips") == -1);
	CHECK_FALSE(profile->has_bone("Hips"));
	CHECK_FALSE(profile->has_bone(StringName()));
}

TEST_CASE("[SkeletonProfile] Reading outside the arrays gives defaults") {
	Ref<SkeletonProfile> profile = make_profile(1, 1);

	MUTE_ERROR_PRINTING;
	CHECK(profile->get_group_name(1) == StringName());
	CHECK(profile->get_texture(-1).is_null());
	CHECK(profile->get_bone_name(1) == StringName());
	CHECK(profile->get_bone_parent(1) == StringName());
	CHECK(profile->get_tail_direction(1) == SkeletonProfile::TAIL_DIRECTION_AVERAGE_CHILDREN);
	CHECK(profile->get_bone_tail(1) == StringName());
	CHECK(profile->get_reference_pose(1) == Transform3D());
	CHECK(profile->get_handle_offset(1) == Vector2());
	CHECK(profile->get_group(1) == StringName());
	CHECK_FALSE(profile->is_required(1));
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[SkeletonProfile] Each bone setter stores its field and announces one update") {
	Ref<SkeletonProfile> profile = make_profile(2, 3);
	SIGNAL_WATCH(profile.ptr(), "profile_updated");

	const Transform3D pose(Basis::from_euler(Vector3(0.3, 0.2, 0.1)), Vector3(1.5, -2.5, 3.25));

	profile->set_bone_name(2, "Tip");
	SIGNAL_CHECK("profile_updated", { {} });
	profile->set_bone_parent(2, "B1");
	SIGNAL_CHECK("profile_updated", { {} });
	profile->set_bone_tail(2, "Nub");
	SIGNAL_CHECK("profile_updated", { {} });
	profile->set_reference_pose(2, pose);
	SIGNAL_CHECK("profile_updated", { {} });
	profile->set_handle_offset(2, Vector2(0.25, 0.75));
	SIGNAL_CHECK("profile_updated", { {} });
	profile->set_group(2, "G1");
	SIGNAL_CHECK("profile_updated", { {} });
	profile->set_required(2, true);
	SIGNAL_CHECK("profile_updated", { {} });
	profile->set_tail_direction(2, SkeletonProfile::TAIL_DIRECTION_END);
	SIGNAL_CHECK("profile_updated", { {} });

	CHECK(profile->get_bone_name(2) == StringName("Tip"));
	CHECK(profile->get_bone_parent(2) == StringName("B1"));
	CHECK(profile->get_bone_tail(2) == StringName("Nub"));
	CHECK(profile->get_reference_pose(2) == pose);
	CHECK(profile->get_handle_offset(2) == Vector2(0.25, 0.75));
	CHECK(profile->get_group(2) == StringName("G1"));
	CHECK(profile->is_required(2));
	CHECK(profile->get_tail_direction(2) == SkeletonProfile::TAIL_DIRECTION_END);

	SIGNAL_UNWATCH(profile.ptr(), "profile_updated");
}

TEST_CASE("[SkeletonProfile] Setting outside the arrays changes nothing and sends no update") {
	Ref<SkeletonProfile> profile = make_profile(1, 1);
	SIGNAL_WATCH(profile.ptr(), "profile_updated");

	MUTE_ERROR_PRINTING;
	profile->set_bone_name(1, "Nope");
	profile->set_bone_name(-1, "Nope");
	profile->set_group_name(1, "Nope");
	profile->set_required(5, true);
	profile->set_group_size(-1);
	profile->set_bone_size(-3);
	UNMUTE_ERROR_PRINTING;

	SIGNAL_CHECK_FALSE("profile_updated");
	CHECK(profile->get_group_size() == 1);
	CHECK(profile->get_bone_size() == 1);
	CHECK(profile->get_bone_name(0) == StringName("B0"));
	CHECK(profile->get_group_name(0) == StringName("G0"));

	SIGNAL_UNWATCH(profile.ptr(), "profile_updated");
}

TEST_CASE("[SkeletonProfile] Resizing keeps the leading entries and announces one update") {
	Ref<SkeletonProfile> profile = make_profile(3, 4);
	SIGNAL_WATCH(profile.ptr(), "profile_updated");

	profile->set_bone_size(2);
	SIGNAL_CHECK("profile_updated", { {} });
	profile->set_group_size(1);
	SIGNAL_CHECK("profile_updated", { {} });

	CHECK(profile->get_bone_size() == 2);
	CHECK(profile->get_bone_name(1) == StringName("B1"));
	CHECK(profile->get_group_size() == 1);
	CHECK(profile->get_group_name(0) == StringName("G0"));

	profile->set_bone_size(3);
	CHECK(profile->get_bone_name(2) == StringName());
	CHECK(profile->get_tail_direction(2) == SkeletonProfile::TAIL_DIRECTION_AVERAGE_CHILDREN);
	CHECK_FALSE(profile->is_required(2));

	SIGNAL_UNWATCH(profile.ptr(), "profile_updated");
}

TEST_CASE("[SkeletonProfile] Groups store a name and a texture") {
	Ref<SkeletonProfile> profile = make_profile(2, 0);
	Ref<ImageTexture> texture;
	texture.instantiate();
	SIGNAL_WATCH(profile.ptr(), "profile_updated");

	profile->set_texture(1, texture);
	SIGNAL_CHECK("profile_updated", { {} });
	profile->set_group_name(1, "Face");
	SIGNAL_CHECK("profile_updated", { {} });

	CHECK(profile->get_texture(1).ptr() == texture.ptr());
	CHECK(profile->get_texture(0).is_null());
	CHECK(profile->get_group_name(1) == StringName("Face"));

	SIGNAL_UNWATCH(profile.ptr(), "profile_updated");
}

TEST_CASE("[SkeletonProfile] The root and scale base bones are plain names") {
	Ref<SkeletonProfile> profile = make_profile(1, 2);

	profile->set_root_bone("B0");
	profile->set_scale_base_bone("B1");

	CHECK(profile->get_root_bone() == StringName("B0"));
	CHECK(profile->get_scale_base_bone() == StringName("B1"));
}

TEST_CASE("[SkeletonProfile] Bones are found by name") {
	Ref<SkeletonProfile> profile = make_profile(1, 3);

	CHECK(profile->find_bone("B2") == 2);
	CHECK(profile->find_bone("Missing") == -1);
	CHECK(profile->has_bone("B1"));
	CHECK_FALSE(profile->has_bone("Missing"));

	const PackedStringArray names = profile->get_bone_names();
	REQUIRE(names.size() == 3);
	CHECK(names[0] == "B0");
	CHECK(names[2] == "B2");

	SUBCASE("An empty name is never found by index, but an unnamed bone counts as present") {
		profile->set_bone_size(4);
		CHECK(profile->find_bone(StringName()) == -1);
		CHECK(profile->has_bone(StringName()));
	}
}

TEST_CASE("[SkeletonProfile] Properties are reached by path") {
	Ref<SkeletonProfile> profile = make_profile(2, 2);

	CHECK(set_is_valid(profile, "groups/1/group_name", "Face"));
	CHECK(set_is_valid(profile, "bones/1/bone_name", "Tip"));
	CHECK(set_is_valid(profile, "bones/1/bone_parent", "B0"));
	CHECK(set_is_valid(profile, "bones/1/tail_direction", (int)SkeletonProfile::TAIL_DIRECTION_SPECIFIC_CHILD));
	CHECK(set_is_valid(profile, "bones/1/bone_tail", "Nub"));
	CHECK(set_is_valid(profile, "bones/1/reference_pose", Transform3D(Basis(), Vector3(0, 2, 0))));
	CHECK(set_is_valid(profile, "bones/1/handle_offset", Vector2(0.5, 0.25)));
	CHECK(set_is_valid(profile, "bones/1/group", "G1"));
	CHECK(set_is_valid(profile, "bones/1/require", true));

	CHECK(get_valid(profile, "groups/1/group_name") == Variant(StringName("Face")));
	CHECK(get_valid(profile, "groups/0/texture").get_type() == Variant::OBJECT);
	CHECK(get_valid(profile, "groups/0/texture").operator Object *() == nullptr);
	CHECK(get_valid(profile, "bones/1/bone_name") == Variant(StringName("Tip")));
	CHECK(get_valid(profile, "bones/1/bone_parent") == Variant(StringName("B0")));
	CHECK(get_valid(profile, "bones/1/tail_direction") == Variant(1));
	CHECK(get_valid(profile, "bones/1/bone_tail") == Variant(StringName("Nub")));
	CHECK(get_valid(profile, "bones/1/reference_pose") == Variant(Transform3D(Basis(), Vector3(0, 2, 0))));
	CHECK(get_valid(profile, "bones/1/handle_offset") == Variant(Vector2(0.5, 0.25)));
	CHECK(get_valid(profile, "bones/1/group") == Variant(StringName("G1")));
	CHECK(get_valid(profile, "bones/1/require") == Variant(true));

	CHECK(profile->get_bone_name(1) == StringName("Tip"));
	CHECK(profile->get_group_name(1) == StringName("Face"));
	CHECK(profile->is_required(1));
}

TEST_CASE("[SkeletonProfile] Paths that name no property are refused") {
	Ref<SkeletonProfile> profile = make_profile(1, 1);

	CHECK_FALSE(set_is_valid(profile, "bones/0/unknown_field", 1));
	CHECK_FALSE(set_is_valid(profile, "groups/0/unknown_field", 1));
	CHECK_FALSE(set_is_valid(profile, "limbs/0/bone_name", "Tip"));

	bool valid = true;
	profile->get("bones/0/unknown_field", &valid);
	CHECK_FALSE(valid);

	MUTE_ERROR_PRINTING;
	CHECK_FALSE(set_is_valid(profile, "bones/7/bone_name", "Tip"));
	CHECK_FALSE(set_is_valid(profile, "groups/-1/group_name", "Tip"));
	valid = true;
	profile->get("bones/7/bone_name", &valid);
	CHECK_FALSE(valid);
	UNMUTE_ERROR_PRINTING;

	CHECK(profile->get_bone_name(0) == StringName("B0"));
}

TEST_CASE("[SkeletonProfile] The property list has one entry per group and bone field") {
	Ref<SkeletonProfile> profile = make_profile(2, 2);

	CHECK(count_properties_with_prefix(profile, "groups/") == 2 * 2);
	CHECK(count_properties_with_prefix(profile, "bones/") == 2 * 8);

	const PropertyInfo texture = find_property(profile, "groups/1/texture");
	CHECK(texture.type == Variant::OBJECT);
	CHECK(texture.hint == PROPERTY_HINT_RESOURCE_TYPE);
	CHECK(texture.hint_string == "Texture2D");

	const PropertyInfo direction = find_property(profile, "bones/0/tail_direction");
	CHECK(direction.hint == PROPERTY_HINT_ENUM);
	CHECK(direction.hint_string == "AverageChildren,SpecificChild,End");

	const PropertyInfo group = find_property(profile, "bones/1/group");
	CHECK(group.hint == PROPERTY_HINT_ENUM);
	CHECK(group.hint_string == "G0,G1");

	SUBCASE("The tail bone is only listed for the specific child direction") {
		CHECK(find_property(profile, "bones/0/bone_tail").usage == PROPERTY_USAGE_NONE);
		profile->set_tail_direction(0, SkeletonProfile::TAIL_DIRECTION_SPECIFIC_CHILD);
		CHECK(find_property(profile, "bones/0/bone_tail").usage == PROPERTY_USAGE_DEFAULT);
		CHECK(find_property(profile, "bones/1/bone_tail").usage == PROPERTY_USAGE_NONE);
	}

#ifdef TOOLS_ENABLED
	SUBCASE("The editor offers the bone names for the root and scale base bones") {
		Engine::get_singleton()->set_editor_hint(true);
		CHECK(find_property(profile, "root_bone").hint_string == "B0,B1");
		CHECK(find_property(profile, "scale_base_bone").hint_string == "B0,B1");
		Engine::get_singleton()->set_editor_hint(false);
	}
#endif // TOOLS_ENABLED
}

TEST_CASE("[SkeletonProfile] The humanoid profile is locked") {
	Ref<SkeletonProfileHumanoid> humanoid;
	humanoid.instantiate();
	SIGNAL_WATCH(humanoid.ptr(), "profile_updated");

	humanoid->set_bone_name(0, "Changed");
	humanoid->set_required(0, true);
	humanoid->set_group_name(0, "Changed");
	humanoid->set_root_bone("Hips");
	humanoid->set_scale_base_bone("Root");
	humanoid->set_bone_size(2);
	humanoid->set_group_size(2);
	bool valid = true;
	MUTE_ERROR_PRINTING;
	humanoid->set("bones/0/bone_name", "Changed", &valid);
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(valid);

	SIGNAL_CHECK_FALSE("profile_updated");
	CHECK(humanoid->get_bone_size() == 56);
	CHECK(humanoid->get_group_size() == 4);
	CHECK(humanoid->get_bone_name(0) == StringName("Root"));
	CHECK_FALSE(humanoid->is_required(0));
	CHECK(humanoid->get_group_name(0) == StringName("Body"));
	CHECK(humanoid->get_root_bone() == StringName("Root"));
	CHECK(humanoid->get_scale_base_bone() == StringName("Hips"));

	SUBCASE("It lists no group or bone properties") {
		CHECK(count_properties_with_prefix(humanoid, "groups/") == 0);
		CHECK(count_properties_with_prefix(humanoid, "bones/") == 0);
	}

#ifdef TOOLS_ENABLED
	SUBCASE("The editor hides its structure") {
		Engine::get_singleton()->set_editor_hint(true);
		for (const char *name : { "root_bone", "scale_base_bone", "group_size", "bone_size" }) {
			CHECK_MESSAGE(find_property(humanoid, name).usage == PROPERTY_USAGE_NO_EDITOR, name);
		}
		Engine::get_singleton()->set_editor_hint(false);
	}
#endif // TOOLS_ENABLED

	SIGNAL_UNWATCH(humanoid.ptr(), "profile_updated");
}

TEST_CASE("[SkeletonProfile] The humanoid bone table is consistent") {
	Ref<SkeletonProfileHumanoid> humanoid;
	humanoid.instantiate();

	const int bone_count = humanoid->get_bone_size();
	CHECK(bone_count == 56);
	CHECK(humanoid->get_group_size() == 4);
	CHECK(humanoid->get_group_name(0) == StringName("Body"));
	CHECK(humanoid->get_group_name(1) == StringName("Face"));
	CHECK(humanoid->get_group_name(2) == StringName("LeftHand"));
	CHECK(humanoid->get_group_name(3) == StringName("RightHand"));
	CHECK(humanoid->find_bone(humanoid->get_root_bone()) == 0);
	CHECK(humanoid->has_bone(humanoid->get_scale_base_bone()));

	int required_count = 0;
	int group_sizes[4] = { 0, 0, 0, 0 };
	for (int i = 0; i < bone_count; i++) {
		const StringName name = humanoid->get_bone_name(i);
		CHECK_MESSAGE(humanoid->find_bone(name) == i, "Bone names are unique: ", String(name));

		const StringName parent = humanoid->get_bone_parent(i);
		if (i == 0) {
			CHECK(parent == StringName());
		} else {
			CHECK_MESSAGE(humanoid->find_bone(parent) >= 0, "Parent exists: ", String(name));
			CHECK_MESSAGE(humanoid->find_bone(parent) < i, "Parent comes first: ", String(name));
		}

		bool group_found = false;
		for (int g = 0; g < 4; g++) {
			if (humanoid->get_group(i) == humanoid->get_group_name(g)) {
				group_sizes[g]++;
				group_found = true;
			}
		}
		CHECK_MESSAGE(group_found, "Group exists: ", String(name));

		const bool specific_tail = humanoid->get_tail_direction(i) == SkeletonProfile::TAIL_DIRECTION_SPECIFIC_CHILD;
		CHECK_MESSAGE(specific_tail == (humanoid->get_bone_tail(i) != StringName()), "Tail bone only for the specific child direction: ", String(name));
		if (specific_tail) {
			CHECK_MESSAGE(humanoid->has_bone(humanoid->get_bone_tail(i)), "Tail bone exists: ", String(name));
		}
		required_count += humanoid->is_required(i) ? 1 : 0;
	}

	CHECK(required_count == 17);
	CHECK(group_sizes[0] == 23);
	CHECK(group_sizes[1] == 3);
	CHECK(group_sizes[2] == 15);
	CHECK(group_sizes[3] == 15);
}

TEST_CASE("[SkeletonProfile] The humanoid keeps its standard rest poses and tails") {
	Ref<SkeletonProfileHumanoid> humanoid;
	humanoid.instantiate();

	const int hips = humanoid->find_bone("Hips");
	CHECK(humanoid->get_reference_pose(hips) == Transform3D(Basis(), Vector3(0, 0.75, 0)));
	CHECK(humanoid->get_handle_offset(hips) == Vector2(0.5, 0.5));
	CHECK(humanoid->get_tail_direction(hips) == SkeletonProfile::TAIL_DIRECTION_SPECIFIC_CHILD);
	CHECK(humanoid->get_bone_tail(hips) == StringName("Spine"));

	CHECK(humanoid->get_handle_offset(humanoid->find_bone("Root")) == Vector2(0.5, 0.91));
	CHECK(humanoid->get_tail_direction(humanoid->find_bone("Head")) == SkeletonProfile::TAIL_DIRECTION_END);
	CHECK(humanoid->get_bone_tail(humanoid->find_bone("LeftHand")) == StringName("LeftMiddleProximal"));
	CHECK(humanoid->get_bone_tail(humanoid->find_bone("RightHand")) == StringName("RightMiddleProximal"));
	CHECK(humanoid->get_bone_tail(humanoid->find_bone("Neck")) == StringName("Head"));
	CHECK(humanoid->get_group(humanoid->find_bone("LeftEye")) == StringName("Face"));
	CHECK(humanoid->get_group(humanoid->find_bone("RightRingDistal")) == StringName("RightHand"));
	CHECK(humanoid->get_bone_parent(humanoid->find_bone("RightToes")) == StringName("RightFoot"));
	CHECK_FALSE(humanoid->is_required(humanoid->find_bone("Neck")));
	CHECK(humanoid->is_required(humanoid->find_bone("LeftFoot")));
}

} // namespace TestSkeletonProfile
