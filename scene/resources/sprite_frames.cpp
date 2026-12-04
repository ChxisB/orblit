/**************************************************************************/
/*  sprite_frames.cpp                                                     */

#include "sprite_frames.h"

#include "core/object/class_registry.h"
#include "scene/scene_string_names.h"

void SpriteFrames::add_frame(const StringName &in_anim, const Ref<Texture2D> &in_texture, float in_duration, int in_at_pos) {
	HashMap<StringName, Anim>::Iterator E = animations.find(in_anim);
	RETURN_IF_MSG(!E, "Animation '" + String(in_anim) + "' doesn't exist.");

	in_duration = MAX(SPRITE_FRAME_MINIMUM_DURATION, in_duration);

	Frame frame = { in_texture, in_duration };

	if (in_at_pos >= 0 && in_at_pos < E->value.frames.size()) {
		E->value.frames.insert(in_at_pos, frame);
	} else {
		E->value.frames.push_back(frame);
	}

	emit_changed();
}

void SpriteFrames::set_frame(const StringName &in_anim, int in_idx_arg, const Ref<Texture2D> &in_texture, float in_duration) {
	HashMap<StringName, Anim>::Iterator E = animations.find(in_anim);
	RETURN_IF_MSG(!E, "Animation '" + String(in_anim) + "' doesn't exist.");
	RETURN_IF(in_idx_arg < 0);
	if (in_idx_arg >= E->value.frames.size()) {
		return;
	}

	in_duration = MAX(SPRITE_FRAME_MINIMUM_DURATION, in_duration);

	Frame frame = { in_texture, in_duration };

	E->value.frames.write[in_idx_arg] = frame;

	emit_changed();
}

int SpriteFrames::get_frame_count(const StringName &in_anim) const {
	HashMap<StringName, Anim>::ConstIterator E = animations.find(in_anim);
	RETURN_VALUE_IF_MSG(!E, 0, "Animation '" + String(in_anim) + "' doesn't exist.");

	return E->value.frames.size();
}

void SpriteFrames::remove_frame(const StringName &in_anim, int in_idx_arg) {
	HashMap<StringName, Anim>::Iterator E = animations.find(in_anim);
	RETURN_IF_MSG(!E, "Animation '" + String(in_anim) + "' doesn't exist.");

	E->value.frames.remove_at(in_idx_arg);

	emit_changed();
}

void SpriteFrames::clear(const StringName &in_anim) {
	HashMap<StringName, Anim>::Iterator E = animations.find(in_anim);
	RETURN_IF_MSG(!E, "Animation '" + String(in_anim) + "' doesn't exist.");

	E->value.frames.clear();

	emit_changed();
}

void SpriteFrames::clear_all() {
	animations.clear();
	add_animation(SCENE_NAME(default_));
}

void SpriteFrames::add_animation(const StringName &in_anim) {
	RETURN_IF_MSG(animations.has(in_anim), "SpriteFrames already has animation '" + in_anim + "'.");

	animations[in_anim] = Anim();
}

bool SpriteFrames::has_animation(const StringName &in_anim) const {
	return animations.has(in_anim);
}

void SpriteFrames::duplicate_animation(const StringName &in_from, const StringName &in_to) {
	RETURN_IF_MSG(!animations.has(in_from), vformat("SpriteFrames doesn't have animation '%s'.", in_from));
	RETURN_IF_MSG(animations.has(in_to), vformat("Animation '%s' already exists.", in_to));
	animations[in_to] = animations[in_from];
}

void SpriteFrames::remove_animation(const StringName &in_anim) {
	animations.erase(in_anim);
}

void SpriteFrames::rename_animation(const StringName &in_prev, const StringName &in_next) {
	RETURN_IF_MSG(!animations.has(in_prev), "SpriteFrames doesn't have animation '" + String(in_prev) + "'.");
	RETURN_IF_MSG(animations.has(in_next), "Animation '" + String(in_next) + "' already exists.");

	Anim anim = animations[in_prev];
	animations.erase(in_prev);
	animations[in_next] = anim;
}

void SpriteFrames::get_animation_list(List<StringName> *out_animations) const {
	for (const KeyValue<StringName, Anim> &E : animations) {
		out_animations->push_back(E.key);
	}
}

Vector<String> SpriteFrames::get_animation_names() const {
	Vector<String> names;
	for (const KeyValue<StringName, Anim> &E : animations) {
		names.push_back(E.key);
	}
	names.sort();
	return names;
}

void SpriteFrames::set_animation_speed(const StringName &in_anim, double in_fps) {
	RETURN_IF_MSG(in_fps < 0, "Animation speed cannot be negative (" + itos(in_fps) + ").");
	HashMap<StringName, Anim>::Iterator E = animations.find(in_anim);
	RETURN_IF_MSG(!E, "Animation '" + String(in_anim) + "' doesn't exist.");
	E->value.speed = in_fps;
}

double SpriteFrames::get_animation_speed(const StringName &in_anim) const {
	HashMap<StringName, Anim>::ConstIterator E = animations.find(in_anim);
	RETURN_VALUE_IF_MSG(!E, 0, "Animation '" + String(in_anim) + "' doesn't exist.");
	return E->value.speed;
}

void SpriteFrames::set_animation_loop_mode(const StringName &in_anim, LoopMode in_loop_mode) {
	HashMap<StringName, Anim>::Iterator E = animations.find(in_anim);
	RETURN_IF_MSG(!E, "Animation '" + String(in_anim) + "' doesn't exist.");
	E->value.loop = in_loop_mode;
}

SpriteFrames::LoopMode SpriteFrames::get_animation_loop_mode(const StringName &in_anim) const {
	HashMap<StringName, Anim>::ConstIterator E = animations.find(in_anim);
	RETURN_VALUE_IF_MSG(!E, LoopMode::LOOP_NONE, "Animation '" + String(in_anim) + "' doesn't exist.");
	return E->value.loop;
}

Array SpriteFrames::_get_animations() const {
	Array anims;

	List<StringName> sorted_names;
	get_animation_list(&sorted_names);
	sorted_names.sort_custom<StringName::AlphCompare>();

	for (const StringName &anim_name : sorted_names) {
		const Anim &anim = animations[anim_name];
		Dictionary d;
		d["name"] = anim_name;
		d["speed"] = anim.speed;
		d["loop"] = anim.loop;
		Array frames;
		for (int i = 0; i < anim.frames.size(); i++) {
			Dictionary f;
			f["texture"] = anim.frames[i].texture;
			f["duration"] = anim.frames[i].duration;
			frames.push_back(f);
		}
		d["frames"] = frames;
		anims.push_back(d);
	}

	return anims;
}

void SpriteFrames::_set_animations(const Array &in_animations) {
	animations.clear();
	for (int i = 0; i < in_animations.size(); i++) {
		Dictionary d = in_animations[i];

		CONTINUE_IF(!d.has("name"));
		CONTINUE_IF(!d.has("speed"));
		CONTINUE_IF(!d.has("loop"));
		CONTINUE_IF(!d.has("frames"));

		Anim anim;
		anim.speed = d["speed"];
		Array frames = d["frames"];
		Variant loop = d["loop"];
		anim.loop = static_cast<LoopMode>((int)loop);

		for (int j = 0; j < frames.size(); j++) {
			Dictionary f = frames[j];

			CONTINUE_IF(!f.has("texture"));
			CONTINUE_IF(!f.has("duration"));

			Frame frame = { f["texture"], MAX(SPRITE_FRAME_MINIMUM_DURATION, (float)f["duration"]) };
			anim.frames.push_back(frame);
		}

		animations[d["name"]] = anim;
	}
}

#ifdef TOOLS_ENABLED
void SpriteFrames::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0) {
		if (pf == "has_animation" || pf == "remove_animation" || pf == "rename_animation" ||
				pf == "set_animation_speed" || pf == "get_animation_speed" ||
				pf == "set_animation_loop" || pf == "get_animation_loop" ||
				pf == "add_frame" || pf == "set_frame" || pf == "remove_frame" ||
				pf == "get_frame_count" || pf == "get_frame_texture" || pf == "get_frame_duration" ||
				pf == "clear") {
			for (const String &E : get_animation_names()) {
				out_options->push_back(E.quote());
			}
		}
	}
	Resource::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

void SpriteFrames::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_animation", "anim"), &SpriteFrames::add_animation);
	ClassRegistry::bind_method(D_METHOD("has_animation", "anim"), &SpriteFrames::has_animation);
	ClassRegistry::bind_method(D_METHOD("duplicate_animation", "anim_from", "anim_to"), &SpriteFrames::duplicate_animation);
	ClassRegistry::bind_method(D_METHOD("remove_animation", "anim"), &SpriteFrames::remove_animation);
	ClassRegistry::bind_method(D_METHOD("rename_animation", "anim", "newname"), &SpriteFrames::rename_animation);

	ClassRegistry::bind_method(D_METHOD("get_animation_names"), &SpriteFrames::get_animation_names);

	ClassRegistry::bind_method(D_METHOD("set_animation_speed", "anim", "fps"), &SpriteFrames::set_animation_speed);
	ClassRegistry::bind_method(D_METHOD("get_animation_speed", "anim"), &SpriteFrames::get_animation_speed);

	ClassRegistry::bind_method(D_METHOD("set_animation_loop_mode", "anim", "loop_mode"), &SpriteFrames::set_animation_loop_mode);
	ClassRegistry::bind_method(D_METHOD("get_animation_loop_mode", "anim"), &SpriteFrames::get_animation_loop_mode);

	ClassRegistry::bind_method(D_METHOD("add_frame", "anim", "texture", "duration", "at_position"), &SpriteFrames::add_frame, DEFVAL(1.0), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("set_frame", "anim", "idx", "texture", "duration"), &SpriteFrames::set_frame, DEFVAL(1.0));
	ClassRegistry::bind_method(D_METHOD("remove_frame", "anim", "idx"), &SpriteFrames::remove_frame);

	ClassRegistry::bind_method(D_METHOD("get_frame_count", "anim"), &SpriteFrames::get_frame_count);
	ClassRegistry::bind_method(D_METHOD("get_frame_texture", "anim", "idx"), &SpriteFrames::get_frame_texture);
	ClassRegistry::bind_method(D_METHOD("get_frame_duration", "anim", "idx"), &SpriteFrames::get_frame_duration);

	ClassRegistry::bind_method(D_METHOD("clear", "anim"), &SpriteFrames::clear);
	ClassRegistry::bind_method(D_METHOD("clear_all"), &SpriteFrames::clear_all);

	// `animations` property is for serialization.

	ClassRegistry::bind_method(D_METHOD("_set_animations", "animations"), &SpriteFrames::_set_animations);
	ClassRegistry::bind_method(D_METHOD("_get_animations"), &SpriteFrames::_get_animations);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "animations", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_animations", "_get_animations");
	BIND_ENUM_VALUE(LoopMode::LOOP_NONE);
	BIND_ENUM_VALUE(LoopMode::LOOP_LINEAR);
	BIND_ENUM_VALUE(LoopMode::LOOP_PINGPONG);
}

SpriteFrames::SpriteFrames() {
	add_animation(SCENE_NAME(default_));
}
