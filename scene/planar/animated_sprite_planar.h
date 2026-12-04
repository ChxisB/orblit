/**************************************************************************/
/*  animated_sprite_planar.h                                                  */

#pragma once

#include "scene/planar/entity_planar.h"
#include "scene/resources/sprite_frames.h"

class AnimatedSprite2D : public Entity2D {
	ORBLIT_CLASS(AnimatedSprite2D, Entity2D);

	Ref<SpriteFrames> frames;
	String autoplay;

	bool playing = false;
	StringName animation = SCENE_NAME(default_);
	int frame = 0;
	float speed_scale = 1.0;
	float custom_speed_scale = 1.0;

	bool centered = true;
	Point2 offset;

	real_t frame_speed_scale = 1.0;
	real_t frame_progress = 0.0;

	bool hflip = false;
	bool vflip = false;

	void _res_changed();

	double _get_frame_duration();
	void _calc_frame_speed_scale();
	void _stop_internal(bool in_reset);

	Rect2 _get_rect() const;

protected:
	static void register_members();
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;

public:
#ifdef DEBUG_ENABLED
	virtual Dictionary _edit_get_state() const override;
	virtual void _edit_set_state(const Dictionary &in_state_arg) override;

	virtual void _edit_set_pivot(const Point2 &in_pivot) override;
	virtual Point2 _edit_get_pivot() const override;
	virtual bool _edit_use_pivot() const override;

	virtual Rect2 _edit_get_rect() const override;
	virtual bool _edit_use_rect() const override;
#endif // DEBUG_ENABLED

	virtual Rect2 get_anchorable_rect() const override;

	void set_sprite_frames(const Ref<SpriteFrames> &in_frames);
	Ref<SpriteFrames> get_sprite_frames() const;

	void play(const StringName &in_name_arg = StringName(), float in_custom_scale = 1.0, bool in_from_end = false);
	void play_backwards(const StringName &in_name_arg = StringName());
	void pause();
	void stop();

	bool is_playing() const;

	void set_animation(const StringName &in_name_arg);
	StringName get_animation() const;

	void set_autoplay(const String &in_name_arg);
	String get_autoplay() const;

	void set_frame(int in_frame_arg);
	int get_frame() const;

	void set_frame_progress(real_t in_progress_arg);
	real_t get_frame_progress() const;

	void set_frame_and_progress(int in_frame_arg, real_t in_progress_arg);

	void set_speed_scale(float in_speed_scale);
	float get_speed_scale() const;
	float get_playing_speed() const;

	void set_centered(bool in_center);
	bool is_centered() const;

	void set_offset(const Point2 &in_offset_arg);
	Point2 get_offset() const;

	void set_flip_h(bool in_flip);
	bool is_flipped_h() const;

	void set_flip_v(bool in_flip);
	bool is_flipped_v() const;

	PackedStringArray get_configuration_warnings() const override;

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif // TOOLS_ENABLED

	AnimatedSprite2D();
};
