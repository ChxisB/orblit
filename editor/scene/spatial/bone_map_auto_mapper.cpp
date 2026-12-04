/**************************************************************************/
/*  bone_map_auto_mapper.cpp                                              */

#include "bone_map_auto_mapper.h"

#include "scene/resources/bone_map.h"
#include "scene/spatial/skeleton_spatial.h"

const BoneMapAutoMapper::Finger BoneMapAutoMapper::FINGERS[5] = {
	{ "thumb|pollex", { "ThumbMetacarpal", "ThumbProximal", "ThumbDistal" } },
	{ "index|fore", { "IndexProximal", "IndexIntermediate", "IndexDistal" } },
	{ "middle", { "MiddleProximal", "MiddleIntermediate", "MiddleDistal" } },
	{ "ring", { "RingProximal", "RingIntermediate", "RingDistal" } },
	{ "little|pinkie|pinky", { "LittleProximal", "LittleIntermediate", "LittleDistal" } },
};

BoneMapAutoMapper::BoneMapAutoMapper(const Skeleton3D &in_skeleton, BoneMap &in_bone_map) :
		skeleton(in_skeleton), bone_map(in_bone_map) {
	// Left and right alternate. Whole words are tried before single letters.
	static const char *const PATTERNS[4] = { "(?<![a-zA-Z])left", "(?<![a-zA-Z])right", "(?<![a-zA-Z0-9])l(?![a-zA-Z0-9])", "(?<![a-zA-Z0-9])r(?![a-zA-Z0-9])" };
	for (int i = 0; i < 4; i++) {
		side_words[i] = RegEx::create_from_string(PATTERNS[i]);
	}
}

BoneMapAutoMapper::BodySide BoneMapAutoMapper::_side_of(const String &in_name) const {
	const String words = in_name.to_snake_case();
	for (int i = 0; i < 4; i++) {
		if (side_words[i]->search(words).is_valid()) {
			return i % 2 == 0 ? BodySide::LEFT : BodySide::RIGHT;
		}
	}
	return BodySide::CENTER;
}

bool BoneMapAutoMapper::_is_named(const Ref<RegEx> &in_word, int in_bone, BodySide in_side) const {
	const String name = skeleton.get_bone_name(in_bone);
	return in_word->search(name.to_lower()).is_valid() && _side_of(name) == in_side;
}

int BoneMapAutoMapper::_name_length(int in_bone) const {
	return skeleton.get_bone_name(in_bone).length();
}

// Breadth first. Helper bones often repeat a name with a suffix, so the
// shortest match wins.
int BoneMapAutoMapper::_find_below(Words in_words, const Search &in_search) const {
	for (const char *word : in_words) {
		const Ref<RegEx> pattern = RegEx::create_from_string(word);
		Vector<int> queue = in_search.under == -1 ? skeleton.get_parentless_bones() : skeleton.get_bone_children(in_search.under);
		int best = -1;
		for (int head = 0; head < queue.size(); head++) {
			const int bone = queue[head];
			const Vector<int> children = skeleton.get_bone_children(bone);
			queue.append_array(children);
			const bool wrong_shape = in_search.min_children == 0 ? !children.is_empty() : children.size() < in_search.min_children;
			if (!wrong_shape && _is_named(pattern, bone, in_search.side) && (best == -1 || _name_length(bone) < _name_length(best))) {
				best = bone;
			}
		}
		if (best != -1) {
			return best;
		}
	}
	return -1;
}

// Walks up from the descendant. Ties go to the bone nearest the ancestor.
int BoneMapAutoMapper::_find_between(Words in_words, BodySide in_side, int in_ancestor, int in_descendant) const {
	for (const char *word : in_words) {
		const Ref<RegEx> pattern = RegEx::create_from_string(word);
		int best = -1;
		for (int bone = skeleton.get_bone_parent(in_descendant); bone != in_ancestor && bone >= 0; bone = skeleton.get_bone_parent(bone)) {
			if (_is_named(pattern, bone, in_side) && (best == -1 || _name_length(bone) <= _name_length(best))) {
				best = bone;
			}
		}
		if (best != -1) {
			return best;
		}
	}
	return -1;
}

int BoneMapAutoMapper::_only_child(int in_bone) const {
	const Vector<int> children = skeleton.get_bone_children(in_bone);
	return children.size() == 1 ? children[0] : -1;
}

// Lists a bone and its ancestors, stopping before in_end.
Vector<int> BoneMapAutoMapper::_chain_up(int in_bone, int in_end) const {
	Vector<int> chain;
	for (int bone = in_bone; bone != in_end && bone >= 0; bone = skeleton.get_bone_parent(bone)) {
		chain.push_back(bone);
	}
	return chain;
}

// The hips end the search, so nothing at or below them counts.
bool BoneMapAutoMapper::_is_above(int in_bone, int in_descendant) const {
	for (int bone = skeleton.get_bone_parent(in_descendant); bone != hips && bone >= 0; bone = skeleton.get_bone_parent(bone)) {
		if (bone == in_bone) {
			return true;
		}
	}
	return false;
}

void BoneMapAutoMapper::_assign(const String &in_part, int in_bone) {
	if (in_bone == -1) {
		PRINT_WARNING(vformat("Auto Mapping couldn't guess %s.", in_part));
		return;
	}
	bone_map._set_skeleton_bone_name(in_part, skeleton.get_bone_name(in_bone));
}

void BoneMapAutoMapper::run() {
	PRINT_WARNING("Run auto mapping.");

	// Every later search starts from the hips.
	hips = _find_below({ "hip", "pelvis", "waist", "torso", "spine" }, {});
	if (hips == -1) {
		PRINT_WARNING("Auto Mapping couldn't guess Hips. Abort auto mapping.");
		return;
	}
	_assign("Hips", hips);
	_map_root();
	_map_legs();
	_map_hands();
	for (const Limb &limb : limbs) {
		_map_fingers(limb);
	}
	_map_arms();

	const int neck_or_head = _map_neck_and_head();
	if (neck_or_head == -1) {
		return;
	}
	_map_face(neck_or_head);
	if (_map_torso(neck_or_head)) {
		PRINT_WARNING("Finish auto mapping.");
	}
}

// Among the ancestors of the hips, a name wins, then a bone at the origin,
// then the topmost one.
void BoneMapAutoMapper::_map_root() {
	const Vector<int> above = _chain_up(skeleton.get_bone_parent(hips), -1);
	int root = above.is_empty() ? -1 : above[above.size() - 1];
	const auto first = [&above](auto in_fits) {
		for (const int bone : above) {
			if (in_fits(bone)) {
				return bone;
			}
		}
		return -1;
	};
	if (above.size() > 1) {
		int better = first([this](int in_bone) { return skeleton.get_bone_name(in_bone).to_lower().contains("root"); });
		if (better == -1) {
			better = first([this](int in_bone) { return skeleton.get_bone_global_rest(in_bone).origin.is_zero_approx(); });
		}
		root = better == -1 ? root : better;
	}
	_assign("Root", root);
}

void BoneMapAutoMapper::_map_legs() {
	for (Limb &limb : limbs) {
		limb.foot = _find_below({ "foot", "ankle" }, { limb.side, hips });
		_assign(limb.part("Foot"), limb.foot);
	}
	for (Limb &limb : limbs) {
		if (limb.foot != -1) {
			limb.lower_leg = _find_between({ "(low|under).*leg", "knee", "shin", "calf", "leg" }, limb.side, hips, limb.foot);
		}
		_assign(limb.part("LowerLeg"), limb.lower_leg);
	}
	for (const Limb &limb : limbs) {
		const int upper_leg = limb.lower_leg == -1 ? -1 : _find_between({ "up.*leg", "thigh", "leg" }, limb.side, hips, limb.lower_leg);
		_assign(limb.part("UpperLeg"), upper_leg);
	}
	for (const Limb &limb : limbs) {
		_assign(limb.part("Toes"), _find_toes(limb));
	}
}

int BoneMapAutoMapper::_find_toes(const Limb &in_limb) const {
	if (in_limb.foot == -1) {
		return -1;
	}
	const int named = _find_below({ "toe", "ball" }, { in_limb.side, in_limb.foot });
	// A foot with a single child usually has its toes there.
	return named != -1 ? named : _only_child(in_limb.foot);
}

void BoneMapAutoMapper::_map_hands() {
	const Words words = { "hand", "wrist", "palm", "fingers" };
	for (Limb &limb : limbs) {
		limb.hand_or_palm = _find_below(words, { limb.side, hips, 5 });
		if (limb.hand_or_palm == -1) {
			// Some models have fewer than five fingers.
			limb.hand_or_palm = _find_below(words, { limb.side, hips });
		}
		// A bone with five children may be a palm, with the wrist above it.
		int hand = limb.hand_or_palm;
		while (hand != -1) {
			const int wrist = _find_between(words, limb.side, hips, hand);
			if (wrist == -1) {
				break;
			}
			hand = wrist;
		}
		_assign(limb.part("Hand"), hand);
	}
}

void BoneMapAutoMapper::_map_fingers(const Limb &in_limb) {
	if (in_limb.hand_or_palm == -1) {
		return;
	}
	if (!_map_named_fingers(in_limb)) {
		_map_numbered_fingers(in_limb);
	}
}

// Returns the index of the last end marker counted from the fingertip, which
// is in_previous when no name in the chain says.
int BoneMapAutoMapper::_tips_by_name(const Vector<int> &in_chain, int in_previous) const {
	int tips_index = in_previous;
	// Everything past a distal bone is a marker.
	for (int i = in_chain.size() - 1; i >= 0; i--) {
		if (skeleton.get_bone_name(in_chain[i]).to_lower().contains("distal")) {
			tips_index = i - 1;
			break;
		}
	}
	for (int i = 0; tips_index < 0 && i < in_chain.size(); i++) {
		const String name = skeleton.get_bone_name(in_chain[i]).to_lower();
		if (name.contains("tip") || name.contains("leaf")) {
			tips_index = i;
		}
	}
	return tips_index;
}

bool BoneMapAutoMapper::_map_named_fingers(const Limb &in_limb) {
	bool mapped = false;
	bool thumb_has_tip = false;
	int tips_index = -1; // Carries over from one finger to the next.
	for (int i = 0; i < 5; i++) {
		const int leaf = _find_below({ FINGERS[i].word }, { in_limb.side, in_limb.hand_or_palm, 0 });
		if (leaf == -1) {
			continue;
		}
		const Vector<int> chain = _chain_up(leaf, in_limb.hand_or_palm);
		tips_index = _tips_by_name(chain, tips_index);
		if (tips_index < 0) {
			// A thumb longer than three bones shows that the fingers end in a marker.
			if (i == 0) {
				thumb_has_tip = chain.size() > 3;
			}
			tips_index = int(thumb_has_tip) - 1;
		}
		mapped = _assign_finger(in_limb, FINGERS[i], chain, tips_index) || mapped;
	}
	return mapped;
}

// For rigs that call their fingers finger1, finger2 and so on.
void BoneMapAutoMapper::_map_numbered_fingers(const Limb &in_limb) {
	Vector<String> names;
	for (const int child : skeleton.get_bone_children(in_limb.hand_or_palm)) {
		const String name = skeleton.get_bone_name(child);
		if (name.to_lower().contains("finger")) {
			names.push_back(name);
		}
	}
	// The thumb has the lowest number.
	names.sort();

	bool thumb_has_tip = false;
	for (int i = 0; i < names.size() && i < 5; i++) {
		const int base = skeleton.find_bone(names[i]);
		const int leaf = _find_below({ "finger" }, { in_limb.side, base, 0 });
		Vector<int> chain = leaf == -1 ? Vector<int>() : _chain_up(leaf, base);
		chain.push_back(base);
		if (i == 0) {
			thumb_has_tip = chain.size() > 3;
		}
		_assign_finger(in_limb, FINGERS[i], chain, int(thumb_has_tip) - 1);
	}
}

// The chain runs from the fingertip to the hand. Returns whether any part was set.
bool BoneMapAutoMapper::_assign_finger(const Limb &in_limb, const Finger &in_finger, Vector<int> in_chain, int in_tips_index) {
	for (int i = in_tips_index; i >= 0; i--) {
		in_chain.remove_at(0);
	}
	in_chain.reverse();
	if (in_chain.size() > 3) {
		// Extra bones near the hand belong to the palm.
		in_chain = in_chain.slice(-3);
	}
	for (int i = 0; i < in_chain.size(); i++) {
		_assign(in_limb.part(in_finger.parts[i]), in_chain[i]);
	}
	return !in_chain.is_empty();
}

void BoneMapAutoMapper::_map_arms() {
	for (Limb &limb : limbs) {
		limb.shoulder = _find_below({ "shoulder", "clavicle", "collar" }, { limb.side, hips });
		_assign(limb.part("Shoulder"), limb.shoulder);
	}
	for (Limb &limb : limbs) {
		if (limb.shoulder != -1 && limb.hand_or_palm != -1) {
			limb.lower_arm = _find_between({ "(low|fore).*arm", "elbow", "arm" }, limb.side, limb.shoulder, limb.hand_or_palm);
		}
		_assign(limb.part("LowerArm"), limb.lower_arm);
	}
	for (const Limb &limb : limbs) {
		const bool bounded = limb.shoulder != -1 && limb.lower_arm != -1;
		_assign(limb.part("UpperArm"), bounded ? _find_between({ "up.*arm", "arm" }, limb.side, limb.shoulder, limb.lower_arm) : -1);
	}
}

// Walks both arms up in step until they meet. A spine child of the meeting
// bone is the neck. Other children there may be breasts or wings.
int BoneMapAutoMapper::_find_spine_between_arms() const {
	int left = limbs[0].shoulder != -1 ? limbs[0].shoulder : limbs[0].hand_or_palm;
	int right = limbs[1].shoulder != -1 ? limbs[1].shoulder : limbs[1].hand_or_palm;
	if (left == -1 || right == -1) {
		return -1;
	}
	while (left != hips && left >= 0 && right != hips && right >= 0) {
		left = skeleton.get_bone_parent(left);
		right = skeleton.get_bone_parent(right);
		if (left != right) {
			continue;
		}
		for (const int child : skeleton.get_bone_children(left)) {
			if (skeleton.get_bone_name(child).to_lower().contains("spine")) {
				return child;
			}
		}
		break;
	}
	return -1;
}

// Returns the neck, the head when there is no neck, or -1 without either.
int BoneMapAutoMapper::_map_neck_and_head() {
	// Models without a neck match on the head.
	int neck = _find_below({ "neck", "head", "face" }, { BodySide::CENTER, hips });
	if (neck == -1) {
		neck = _find_spine_between_arms();
	}
	int head = _find_below({ "head", "face" }, { BodySide::CENTER, neck });
	if (head == -1 && neck != -1) {
		head = _only_child(neck);
	}
	if (head != -1) {
		bone_map._set_skeleton_bone_name("Neck", skeleton.get_bone_name(neck));
		bone_map._set_skeleton_bone_name("Head", skeleton.get_bone_name(head));
	} else if (neck != -1) {
		// Head animation has more movement than neck animation, so the only
		// bone plays the head.
		_assign("Head", neck);
	} else {
		PRINT_WARNING("Auto Mapping couldn't guess Neck or Head.");
	}
	return neck != -1 ? neck : head;
}

void BoneMapAutoMapper::_map_face(int in_neck_or_head) {
	const Words eye = { "eye(?!.*(brow|lash|lid))" };
	_assign("LeftEye", _find_below(eye, { BodySide::LEFT, in_neck_or_head }));
	_assign("RightEye", _find_below(eye, { BodySide::RIGHT, in_neck_or_head }));
	_assign("Jaw", _find_below({ "jaw" }, { BodySide::CENTER, in_neck_or_head }));
}

// Maps the chest and the spine below it. Returns false without a chest.
bool BoneMapAutoMapper::_map_torso(int in_neck_or_head) {
	int chest = skeleton.get_bone_parent(in_neck_or_head);
	const int left = limbs[0].shoulder;
	const int right = limbs[1].shoulder;
	// The chest must carry both shoulders. Else their shared parent is the chest.
	if ((left != -1 && !_is_above(chest, left)) || (right != -1 && !_is_above(chest, right))) {
		chest = skeleton.get_bone_parent(left) == skeleton.get_bone_parent(right) ? skeleton.get_bone_parent(left) : -1;
	}
	if (chest == -1) {
		PRINT_WARNING("Auto Mapping couldn't guess Chest or UpperChest. Abort auto mapping.");
		return false;
	}

	Vector<int> spine = _chain_up(skeleton.get_bone_parent(chest), hips);
	spine.reverse();
	// A model with no bone between hips and chest has one spine part.
	_assign("Spine", spine.is_empty() ? chest : spine[0]);
	if (spine.size() == 1) {
		_assign("Chest", chest);
	} else if (spine.size() > 1) {
		_assign("Chest", spine[spine.size() - 1]);
		_assign("UpperChest", chest);
	}
	return true;
}
