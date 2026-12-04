/**************************************************************************/
/*  bone_map_auto_mapper.h                                                */

#pragma once

#include "core/containers/vector.h"
#include "core/string/regex.h"

#include <initializer_list>

class BoneMap;
class Skeleton3D;

// Guesses which skeleton bone plays each part of the humanoid profile. Bone
// names come first. The shape of the hierarchy decides where names fail.
class BoneMapAutoMapper final {
public:
	BoneMapAutoMapper(const Skeleton3D &in_skeleton, BoneMap &in_bone_map);

	// Writes the guesses without signals. Every part that stays unknown warns.
	void run();

private:
	enum class BodySide { CENTER,
		LEFT,
		RIGHT };
	// Name patterns in order of preference.
	using Words = std::initializer_list<const char *>;

	struct Search {
		BodySide side = BodySide::CENTER;
		int under = -1; // Only bones below this one. -1 searches every bone.
		int min_children = -1; // 0 keeps leaf bones only.
	};

	// What is found on one side. Later steps search between these bones.
	struct Limb {
		BodySide side;
		const char *prefix;
		int foot = -1;
		int lower_leg = -1;
		int shoulder = -1;
		int lower_arm = -1;
		int hand_or_palm = -1;

		[[nodiscard]] String part(const char *in_name) const { return String(prefix) + in_name; }
	};

	struct Finger {
		const char *word;
		const char *parts[3];
	};
	static const Finger FINGERS[5];

	const Skeleton3D &skeleton;
	BoneMap &bone_map;
	Ref<RegEx> side_words[4];
	Limb limbs[2] = { { BodySide::LEFT, "Left" }, { BodySide::RIGHT, "Right" } };
	int hips = -1;

	[[nodiscard]] BodySide _side_of(const String &in_name) const;
	[[nodiscard]] bool _is_named(const Ref<RegEx> &in_word, int in_bone, BodySide in_side) const;
	[[nodiscard]] int _name_length(int in_bone) const;
	[[nodiscard]] int _find_below(Words in_words, const Search &in_search) const;
	[[nodiscard]] int _find_between(Words in_words, BodySide in_side, int in_ancestor, int in_descendant) const;
	[[nodiscard]] int _only_child(int in_bone) const;
	[[nodiscard]] Vector<int> _chain_up(int in_bone, int in_end) const;
	[[nodiscard]] bool _is_above(int in_bone, int in_descendant) const;
	[[nodiscard]] int _tips_by_name(const Vector<int> &in_chain, int in_previous) const;
	void _assign(const String &in_part, int in_bone);

	void _map_root();
	void _map_legs();
	[[nodiscard]] int _find_toes(const Limb &in_limb) const;
	void _map_hands();
	void _map_fingers(const Limb &in_limb);
	bool _map_named_fingers(const Limb &in_limb);
	void _map_numbered_fingers(const Limb &in_limb);
	bool _assign_finger(const Limb &in_limb, const Finger &in_finger, Vector<int> in_chain, int in_tips_index);
	void _map_arms();
	int _map_neck_and_head();
	[[nodiscard]] int _find_spine_between_arms() const;
	void _map_face(int in_neck_or_head);
	bool _map_torso(int in_neck_or_head);
};
