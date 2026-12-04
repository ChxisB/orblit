/**************************************************************************/
/*  sprite_frames.h                                                       */

#pragma once

#include "scene/resources/texture.h"

static const float SPRITE_FRAME_MINIMUM_DURATION = 0.01;

class SpriteFrames : public Resource {
	ORBLIT_CLASS(SpriteFrames, Resource);

public:
	enum LoopMode {
		LOOP_NONE,
		LOOP_LINEAR,
		LOOP_PINGPONG,
	};

private:
	struct Frame {
		Ref<Texture2D> texture;
		float duration = 1.0;
	};

	struct Anim {
		double speed = 5.0;
		LoopMode loop = LoopMode::LOOP_LINEAR;
		Vector<Frame> frames;
	};

	HashMap<StringName, Anim> animations;

	Array _get_animations() const;
	void _set_animations(const Array &in_animations);

protected:
	static void register_members();

public:
	void add_animation(const StringName &in_anim);
	bool has_animation(const StringName &in_anim) const;
	void duplicate_animation(const StringName &in_from, const StringName &in_to);
	void remove_animation(const StringName &in_anim);
	void rename_animation(const StringName &in_prev, const StringName &in_next);

	void get_animation_list(List<StringName> *out_animations) const;
	Vector<String> get_animation_names() const;

	void set_animation_speed(const StringName &in_anim, double in_fps);
	double get_animation_speed(const StringName &in_anim) const;

	void set_animation_loop_mode(const StringName &in_anim, LoopMode in_loop_mode);
	LoopMode get_animation_loop_mode(const StringName &in_anim) const;

	void add_frame(const StringName &in_anim, const Ref<Texture2D> &in_texture, float in_duration = 1.0, int in_at_pos = -1);
	void set_frame(const StringName &in_anim, int in_idx_arg, const Ref<Texture2D> &in_texture, float in_duration = 1.0);
	void remove_frame(const StringName &in_anim, int in_idx_arg);

	int get_frame_count(const StringName &in_anim) const;

	_FORCE_INLINE_ Ref<Texture2D> get_frame_texture(const StringName &in_anim, int in_idx_arg) const {
		HashMap<StringName, Anim>::ConstIterator E = animations.find(in_anim);
		RETURN_VALUE_IF_MSG(!E, Ref<Texture2D>(), "Animation '" + String(in_anim) + "' doesn't exist.");
		RETURN_VALUE_IF(in_idx_arg < 0, Ref<Texture2D>());
		if (in_idx_arg >= E->value.frames.size()) {
			return Ref<Texture2D>();
		}

		return E->value.frames[in_idx_arg].texture;
	}

	_FORCE_INLINE_ float get_frame_duration(const StringName &in_anim, int in_idx_arg) const {
		HashMap<StringName, Anim>::ConstIterator E = animations.find(in_anim);
		RETURN_VALUE_IF_MSG(!E, 1.0, "Animation '" + String(in_anim) + "' doesn't exist.");
		RETURN_VALUE_IF(in_idx_arg < 0, 1.0);
		if (in_idx_arg >= E->value.frames.size()) {
			return 1.0;
		}

		return E->value.frames[in_idx_arg].duration;
	}

	void clear(const StringName &in_anim);
	void clear_all();

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	SpriteFrames();
};

DECLARE_VARIANT_ENUM(SpriteFrames::LoopMode);
