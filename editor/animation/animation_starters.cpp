/**************************************************************************/
/*  animation_starters.cpp                                                */
/**************************************************************************/

#include "animation_starters.h"

#include "scene/scene_string_names.h"
#include "scene/stage/entity.h"

namespace {

// The key's value is the node's present value times the scale, plus the offset.
struct StarterKey {
	double time;
	float scale;
	float offset;
};

struct StarterShape {
	const char *title;
	const char *animation_name;
	bool loops;
};

// In the order of AnimationStarter.
const StarterShape starter_shapes[AnimationStarters::COUNT] = {
	{ TTRC("Flicker"), "flicker", true },
	{ TTRC("Fade in"), "fade_in", false },
	{ TTRC("Swing"), "swing", true },
	{ TTRC("Bounce"), "bounce", true },
};

const StarterKey flicker_keys[] = { { 0.0, 1, 0 }, { 0.2, 0.35, 0 }, { 0.35, 0.9, 0 }, { 0.6, 0.2, 0 }, { 0.8, 1, 0 }, { 1.2, 0.6, 0 }, { 2.0, 1, 0 } };
const StarterKey fade_keys[] = { { 0.0, 0, 0 }, { 1.0, 1, 0 } };
// Transparency runs the other way: one is invisible.
const StarterKey clear_keys[] = { { 0.0, 0, 1 }, { 1.0, 1, 0 } };
const StarterKey swing_keys[] = { { 0.0, 1, 0 }, { 0.5, 1, 0.3 }, { 1.5, 1, -0.3 }, { 2.0, 1, 0 } };
const StarterKey bounce_keys[] = { { 0.0, 1, 0 }, { 0.4, 1, 0.5 }, { 0.8, 1, 0 } };
// Screen space counts downward, in pixels.
const StarterKey hop_keys[] = { { 0.0, 1, 0 }, { 0.4, 1, -40 }, { 0.8, 1, 0 } };

struct StarterMove {
	AnimationStarter starter;
	const char *node_class;
	const char *property;
	const StarterKey *keys;
	int key_count;
};

template <int N>
constexpr StarterMove move(AnimationStarter in_starter, const char *in_class, const char *in_property, const StarterKey (&in_keys)[N]) {
	return { in_starter, in_class, in_property, in_keys, N };
}

// The first row whose class fits the node wins.
const StarterMove starter_moves[] = {
	move(AnimationStarter::FLICKER, "Light3D", "light_energy", flicker_keys),
	move(AnimationStarter::FLICKER, "Light2D", "energy", flicker_keys),
	move(AnimationStarter::FLICKER, "CanvasItem", "modulate:a", flicker_keys),
	move(AnimationStarter::FADE_IN, "Light3D", "light_energy", fade_keys),
	move(AnimationStarter::FADE_IN, "Light2D", "energy", fade_keys),
	move(AnimationStarter::FADE_IN, "GeometryInstance3D", "transparency", clear_keys),
	move(AnimationStarter::FADE_IN, "CanvasItem", "modulate:a", fade_keys),
	move(AnimationStarter::SWING, "Entity3D", "rotation:z", swing_keys),
	move(AnimationStarter::SWING, "Entity2D", "rotation", swing_keys),
	move(AnimationStarter::SWING, "Control", "rotation", swing_keys),
	move(AnimationStarter::BOUNCE, "Entity3D", "position:y", bounce_keys),
	move(AnimationStarter::BOUNCE, "Entity2D", "position:y", hop_keys),
	move(AnimationStarter::BOUNCE, "Control", "position:y", hop_keys),
};

const StarterMove *find_move(const Entity *in_node, AnimationStarter in_starter) {
	// Nothing selected is a normal state, so no error macro.
	if (!in_node) {
		return nullptr;
	}
	for (const StarterMove &candidate : starter_moves) {
		if (candidate.starter == in_starter && in_node->is_class(candidate.node_class)) {
			return &candidate;
		}
	}
	return nullptr;
}

} // namespace

namespace AnimationStarters {

const char *get_title(AnimationStarter in_starter) {
	return starter_shapes[int(in_starter)].title;
}

const char *get_animation_name(AnimationStarter in_starter) {
	return starter_shapes[int(in_starter)].animation_name;
}

bool can_take(const Entity *in_node, AnimationStarter in_starter) {
	return find_move(in_node, in_starter) != nullptr;
}

Ref<Animation> make(const Entity *in_node, const String &in_path, AnimationStarter in_starter) {
	const StarterMove *found = find_move(in_node, in_starter);
	if (!found) {
		return Ref<Animation>();
	}
	const float present = in_node->get_indexed(EntityPath(found->property).get_as_property_path().get_subnames());

	Ref<Animation> anim;
	anim.instantiate();
	anim->set_name(get_animation_name(in_starter));
	anim->set_loop_mode(starter_shapes[int(in_starter)].loops ? Animation::LOOP_LINEAR : Animation::LOOP_NONE);
	anim->set_length(found->keys[found->key_count - 1].time);
	const int track = anim->add_track(Animation::TYPE_VALUE);
	anim->track_set_path(track, EntityPath(in_path + ":" + found->property));
	for (int i = 0; i < found->key_count; i++) {
		const StarterKey &point = found->keys[i];
		anim->track_insert_key(track, point.time, present * point.scale + point.offset);
	}
	return anim;
}

Ref<Animation> make_reset(const Entity *in_node, const Ref<Animation> &in_anim) {
	RETURN_VALUE_IF_NULL(in_node, Ref<Animation>());
	RETURN_VALUE_IF(in_anim.is_null() || in_anim->get_track_count() == 0, Ref<Animation>());
	const EntityPath path = in_anim->track_get_path(0);

	Ref<Animation> reset;
	reset.instantiate();
	reset->set_name(SCENE_NAME(RESET));
	reset->set_length(0.001);
	const int track = reset->add_track(Animation::TYPE_VALUE);
	reset->track_set_path(track, path);
	reset->track_insert_key(track, 0.0, in_node->get_indexed(path.get_subnames()));
	return reset;
}

Ref<Animation> merge_reset(const Ref<Animation> &in_reset, const Ref<Animation> &in_added) {
	Ref<Animation> merged = in_reset->duplicate();
	for (int i = 0; i < in_added->get_track_count(); i++) {
		if (merged->find_track(in_added->track_get_path(i), in_added->track_get_type(i)) == -1) {
			in_added->copy_track(i, merged);
		}
	}
	return merged;
}

} // namespace AnimationStarters
