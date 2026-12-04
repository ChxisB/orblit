/**************************************************************************/
/*  animated_sprite_planar.cpp                                                */

#include "animated_sprite_planar.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/viewport.h"
#include "systems/display/accessibility_system.h"

#ifdef DEBUG_ENABLED
Dictionary AnimatedSprite2D::_edit_get_state() const {
	Dictionary state = Entity2D::_edit_get_state();
	state["offset"] = offset;
	return state;
}

void AnimatedSprite2D::_edit_set_state(const Dictionary &in_state_arg) {
	Entity2D::_edit_set_state(in_state_arg);
	set_offset(in_state_arg["offset"]);
}

void AnimatedSprite2D::_edit_set_pivot(const Point2 &in_pivot) {
	set_offset(get_offset() - in_pivot);
	set_position(get_transform().xform(in_pivot));
}

Point2 AnimatedSprite2D::_edit_get_pivot() const {
	return Vector2();
}

bool AnimatedSprite2D::_edit_use_pivot() const {
	return true;
}

Rect2 AnimatedSprite2D::_edit_get_rect() const {
	return _get_rect();
}

bool AnimatedSprite2D::_edit_use_rect() const {
	if (frames.is_null() || !frames->has_animation(animation)) {
		return false;
	}
	if (frame < 0 || frame >= frames->get_frame_count(animation)) {
		return false;
	}

	Ref<Texture2D> t;
	if (animation) {
		t = frames->get_frame_texture(animation, frame);
	}
	return t.is_valid();
}
#endif // DEBUG_ENABLED

Rect2 AnimatedSprite2D::get_anchorable_rect() const {
	return _get_rect();
}

Rect2 AnimatedSprite2D::_get_rect() const {
	if (frames.is_null() || !frames->has_animation(animation)) {
		return Rect2();
	}
	if (frame < 0 || frame >= frames->get_frame_count(animation)) {
		return Rect2();
	}

	Ref<Texture2D> t;
	if (animation) {
		t = frames->get_frame_texture(animation, frame);
	}
	if (t.is_null()) {
		return Rect2();
	}
	Size2 s = t->get_size();

	Point2 ofs = offset;
	if (centered) {
		ofs -= s / 2;
	}

	if (s == Size2(0, 0)) {
		s = Size2(1, 1);
	}

	return Rect2(ofs, s);
}

void AnimatedSprite2D::_validate_property(PropertyInfo &in_property) const {
	if (frames.is_null()) {
		return;
	}
	if (!Engine::get_singleton()->is_editor_hint()) {
		if (in_property.name == "frame") {
			if (playing) {
				in_property.usage = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY;
			}
			return;
		}
	}
	if (in_property.name == "animation") {
		List<StringName> names;
		frames->get_animation_list(&names);
		names.sort_custom<StringName::AlphCompare>();

		bool current_found = false;
		bool is_first_element = true;

		for (const StringName &E : names) {
			if (!is_first_element) {
				in_property.hint_string += ",";
			} else {
				is_first_element = false;
			}

			in_property.hint_string += String(E);
			if (animation == E) {
				current_found = true;
			}
		}

		if (!current_found) {
			if (in_property.hint_string.is_empty()) {
				in_property.hint_string = String(animation);
			} else {
				in_property.hint_string = String(animation) + "," + in_property.hint_string;
			}
		}
		return;
	}

	if (in_property.name == "frame") {
		if (playing) {
			in_property.usage = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY;
			return;
		}

		in_property.hint = PROPERTY_HINT_RANGE;
		if (frames->has_animation(animation) && frames->get_frame_count(animation) > 0) {
			in_property.hint_string = "0," + itos(frames->get_frame_count(animation) - 1) + ",1";
		} else {
			// Avoid an error, `hint_string` is required for `PROPERTY_HINT_RANGE`.
			in_property.hint_string = "0,0,1";
		}
		in_property.usage |= PROPERTY_USAGE_KEYING_INCREMENTS;
	}
}

void AnimatedSprite2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			Rect2 dst_rect = _get_rect();

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_IMAGE);
			AccessibilitySystem::get_singleton()->update_set_transform(ae, get_transform());
			AccessibilitySystem::get_singleton()->update_set_bounds(ae, dst_rect);
		} break;

		case NOTIFICATION_START: {
			if (!Engine::get_singleton()->is_editor_hint() && frames.is_valid() && frames->has_animation(autoplay)) {
				play(autoplay);
			}
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			if (frames.is_null() || !frames->has_animation(animation)) {
				return;
			}

			double remaining = get_frame_delta();
			int i = 0;
			const auto get_speed = [&]() {
				return frames->get_animation_speed(animation) * speed_scale * custom_speed_scale * frame_speed_scale;
			};
			while (remaining) {
				// Animation speed may be changed by animation_finished or frame_changed signals.
				double speed = get_speed();
				double abs_speed = Math::abs(speed);

				if (speed == 0) {
					return; // Do nothing.
				}

				// Frame count may be changed by animation_finished or frame_changed signals.
				int fc = frames->get_frame_count(animation);

				int last_frame = fc - 1;
				if (!std::signbit(speed)) {
					// Forwards.
					if (frame_progress >= 1.0) {
						if (frame >= last_frame) {
							SpriteFrames::LoopMode loop = frames->get_animation_loop_mode(animation);
							if (loop == SpriteFrames::LOOP_NONE) {
								frame = last_frame;
								pause();
								emit_signal(SCENE_NAME(animation_finished));
								return;
							}

							if (loop == SpriteFrames::LOOP_PINGPONG) {
								frame = last_frame;
								custom_speed_scale *= -1;
							} else {
								frame = 0;
							}
							emit_signal("animation_looped");

						} else {
							frame++;
						}
						_calc_frame_speed_scale();
						frame_progress = 0.0;
						queue_redraw();
						emit_signal(SCENE_NAME(frame_changed));
					}
					// A new frame has its own length, so the speed is read again.
					abs_speed = Math::abs(get_speed());
					double to_process = MIN((1.0 - frame_progress) / abs_speed, remaining);
					frame_progress += to_process * abs_speed;
					remaining -= to_process;
				} else {
					// Backwards.
					if (frame_progress <= 0) {
						if (frame <= 0) {
							SpriteFrames::LoopMode loop = frames->get_animation_loop_mode(animation);
							if (loop == SpriteFrames::LOOP_NONE) {
								frame = 0;
								pause();
								emit_signal(SCENE_NAME(animation_finished));
								return;
							}

							if (loop == SpriteFrames::LOOP_PINGPONG) {
								frame = 0;
								custom_speed_scale *= -1;
							} else {
								frame = last_frame;
							}
							emit_signal("animation_looped");

						} else {
							frame--;
						}
						_calc_frame_speed_scale();
						frame_progress = 1.0;
						queue_redraw();
						emit_signal(SCENE_NAME(frame_changed));
					}
					abs_speed = Math::abs(get_speed());
					double to_process = MIN(frame_progress / abs_speed, remaining);
					frame_progress -= to_process * abs_speed;
					remaining -= to_process;
				}

				i++;
				if (i > fc) {
					return; // Prevents freezing if to_process is each time much less than remaining.
				}
			}
		} break;

		case NOTIFICATION_DRAW: {
			if (frames.is_null() || !frames->has_animation(animation)) {
				return;
			}

			Ref<Texture2D> texture = frames->get_frame_texture(animation, frame);
			if (texture.is_null()) {
				return;
			}

			RID ci = get_canvas_item();

			Size2 s = texture->get_size();
			Point2 ofs = offset;
			if (centered) {
				ofs -= s / 2;
			}

			if (get_viewport() && get_viewport()->is_snap_2d_transforms_to_pixel_enabled()) {
				ofs = (ofs + Point2(0.5, 0.5)).floor();
			}

			Rect2 dst_rect(ofs, s);

			if (hflip) {
				dst_rect.size.x = -dst_rect.size.x;
			}
			if (vflip) {
				dst_rect.size.y = -dst_rect.size.y;
			}

			texture->draw_rect_region(ci, dst_rect, Rect2(Vector2(), texture->get_size()), Color(1, 1, 1), false);
		} break;
	}
}

void AnimatedSprite2D::set_sprite_frames(const Ref<SpriteFrames> &in_frames) {
	if (frames == in_frames) {
		return;
	}

	if (frames.is_valid()) {
		frames->disconnect(CoreStringName(changed), member_callable(this, &AnimatedSprite2D::_res_changed));
	}
	frames = in_frames;
	if (frames.is_valid()) {
		frames->connect(CoreStringName(changed), member_callable(this, &AnimatedSprite2D::_res_changed));

		List<StringName> al;
		frames->get_animation_list(&al);
		if (al.is_empty()) {
			set_animation(StringName());
			autoplay = String();
		} else {
			if (!frames->has_animation(animation)) {
				set_animation(al.front()->get());
			}
			if (!frames->has_animation(autoplay)) {
				autoplay = String();
			}
		}
	}
	stop();

	notify_property_list_changed();
	queue_redraw();
	update_configuration_warnings();
	emit_signal("sprite_frames_changed");
}

Ref<SpriteFrames> AnimatedSprite2D::get_sprite_frames() const {
	return frames;
}

void AnimatedSprite2D::set_frame(int in_frame_arg) {
	set_frame_and_progress(in_frame_arg, std::signbit(get_playing_speed()) ? 1.0 : 0.0);
}

int AnimatedSprite2D::get_frame() const {
	return frame;
}

void AnimatedSprite2D::set_frame_progress(real_t in_progress_arg) {
	frame_progress = in_progress_arg;
}

real_t AnimatedSprite2D::get_frame_progress() const {
	return frame_progress;
}

void AnimatedSprite2D::set_frame_and_progress(int in_frame_arg, real_t in_progress_arg) {
	if (frames.is_null()) {
		return;
	}

	bool has_animation = frames->has_animation(animation);
	int end_frame = has_animation ? MAX(0, frames->get_frame_count(animation) - 1) : 0;
	bool is_changed = frame != in_frame_arg;

	if (in_frame_arg < 0) {
		frame = 0;
	} else if (has_animation && in_frame_arg > end_frame) {
		frame = end_frame;
	} else {
		frame = in_frame_arg;
	}

	_calc_frame_speed_scale();
	frame_progress = in_progress_arg;

	if (!is_changed) {
		return; // No change, don't redraw.
	}
	queue_redraw();
	emit_signal(SCENE_NAME(frame_changed));
}

void AnimatedSprite2D::set_speed_scale(float in_speed_scale) {
	speed_scale = in_speed_scale;
}

float AnimatedSprite2D::get_speed_scale() const {
	return speed_scale;
}

float AnimatedSprite2D::get_playing_speed() const {
	if (!playing) {
		return 0;
	}
	return speed_scale * custom_speed_scale;
}

void AnimatedSprite2D::set_centered(bool in_center) {
	if (centered == in_center) {
		return;
	}

	centered = in_center;
	queue_redraw();
	item_rect_changed();
}

bool AnimatedSprite2D::is_centered() const {
	return centered;
}

void AnimatedSprite2D::set_offset(const Point2 &in_offset_arg) {
	if (offset == in_offset_arg) {
		return;
	}

	offset = in_offset_arg;
	queue_redraw();
	item_rect_changed();
}

Point2 AnimatedSprite2D::get_offset() const {
	return offset;
}

void AnimatedSprite2D::set_flip_h(bool in_flip) {
	if (hflip == in_flip) {
		return;
	}

	hflip = in_flip;
	queue_redraw();
}

bool AnimatedSprite2D::is_flipped_h() const {
	return hflip;
}

void AnimatedSprite2D::set_flip_v(bool in_flip) {
	if (vflip == in_flip) {
		return;
	}

	vflip = in_flip;
	queue_redraw();
}

bool AnimatedSprite2D::is_flipped_v() const {
	return vflip;
}

void AnimatedSprite2D::_res_changed() {
	set_frame_and_progress(frame, frame_progress);
	queue_redraw();
	notify_property_list_changed();
}

bool AnimatedSprite2D::is_playing() const {
	return playing;
}

void AnimatedSprite2D::set_autoplay(const String &in_name_arg) {
	if (is_inside_stage() && !Engine::get_singleton()->is_editor_hint()) {
		PRINT_WARNING("Setting autoplay after the node has been added to the scene has no effect.");
	}

	autoplay = in_name_arg;
}

String AnimatedSprite2D::get_autoplay() const {
	return autoplay;
}

void AnimatedSprite2D::play(const StringName &in_name_arg, float in_custom_scale, bool in_from_end) {
	StringName name = in_name_arg;

	if (name == StringName()) {
		name = animation;
	}

	RETURN_IF_MSG(frames.is_null(), vformat("There is no animation with name '%s'.", name));
	RETURN_IF_MSG(!frames->get_animation_names().has(name), vformat("There is no animation with name '%s'.", name));

	if (frames->get_frame_count(name) == 0) {
		return;
	}

	playing = true;
	custom_speed_scale = in_custom_scale;

	if (name != animation) {
		animation = name;
		int end_frame = MAX(0, frames->get_frame_count(animation) - 1);

		if (in_from_end) {
			set_frame_and_progress(end_frame, 1.0);
		} else {
			set_frame_and_progress(0, 0.0);
		}
		emit_signal(SCENE_NAME(animation_changed));
	} else {
		int end_frame = MAX(0, frames->get_frame_count(animation) - 1);
		bool is_backward = std::signbit(speed_scale * custom_speed_scale);

		if (in_from_end && is_backward && frame == 0 && frame_progress <= 0.0) {
			set_frame_and_progress(end_frame, 1.0);
		} else if (!in_from_end && !is_backward && frame == end_frame && frame_progress >= 1.0) {
			set_frame_and_progress(0, 0.0);
		}
	}

	set_internal_frame_enabled(true);
	notify_property_list_changed();
	queue_redraw();
}

void AnimatedSprite2D::play_backwards(const StringName &in_name_arg) {
	play(in_name_arg, -1, true);
}

void AnimatedSprite2D::_stop_internal(bool in_reset) {
	playing = false;
	if (in_reset) {
		custom_speed_scale = 1.0;
		set_frame_and_progress(0, 0.0);
	}
	notify_property_list_changed();
	set_internal_frame_enabled(false);
}

void AnimatedSprite2D::pause() {
	_stop_internal(false);
}

void AnimatedSprite2D::stop() {
	_stop_internal(true);
}

double AnimatedSprite2D::_get_frame_duration() {
	if (frames.is_valid() && frames->has_animation(animation)) {
		return frames->get_frame_duration(animation, frame);
	}
	return 1.0;
}

void AnimatedSprite2D::_calc_frame_speed_scale() {
	frame_speed_scale = 1.0 / _get_frame_duration();
}

void AnimatedSprite2D::set_animation(const StringName &in_name_arg) {
	if (animation == in_name_arg) {
		return;
	}

	animation = in_name_arg;

	emit_signal(SCENE_NAME(animation_changed));

	if (frames.is_null()) {
		animation = StringName();
		stop();
		RETURN_AFTER_ERROR_MSG(vformat("There is no animation with name '%s'.", in_name_arg));
	}

	if (animation == StringName() || frames->get_frame_count(animation) == 0) {
		stop();
		return;
	} else if (!frames->get_animation_names().has(animation)) {
		animation = StringName();
		stop();
		RETURN_AFTER_ERROR_MSG(vformat("There is no animation with name '%s'.", in_name_arg));
	}

	if (std::signbit(get_playing_speed())) {
		set_frame_and_progress(frames->get_frame_count(animation) - 1, 1.0);
	} else {
		set_frame_and_progress(0, 0.0);
	}

	notify_property_list_changed();
	queue_redraw();
}

StringName AnimatedSprite2D::get_animation() const {
	return animation;
}

PackedStringArray AnimatedSprite2D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity2D::get_configuration_warnings();
	if (frames.is_null()) {
		warnings.push_back(RTR("A SpriteFrames resource must be created or set in the \"Sprite Frames\" property in order for AnimatedSprite2D to display frames."));
	}
	return warnings;
}

#ifdef TOOLS_ENABLED
void AnimatedSprite2D::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0 && frames.is_valid()) {
		if (pf == "play" || pf == "play_backwards" || pf == "set_animation" || pf == "set_autoplay") {
			List<StringName> al;
			frames->get_animation_list(&al);
			for (const StringName &name : al) {
				out_options->push_back(String(name).quote());
			}
		}
	}
	Entity2D::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif // TOOLS_ENABLED

void AnimatedSprite2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_sprite_frames", "sprite_frames"), &AnimatedSprite2D::set_sprite_frames);
	ClassRegistry::bind_method(D_METHOD("get_sprite_frames"), &AnimatedSprite2D::get_sprite_frames);

	ClassRegistry::bind_method(D_METHOD("set_animation", "name"), &AnimatedSprite2D::set_animation);
	ClassRegistry::bind_method(D_METHOD("get_animation"), &AnimatedSprite2D::get_animation);

	ClassRegistry::bind_method(D_METHOD("set_autoplay", "name"), &AnimatedSprite2D::set_autoplay);
	ClassRegistry::bind_method(D_METHOD("get_autoplay"), &AnimatedSprite2D::get_autoplay);

	ClassRegistry::bind_method(D_METHOD("is_playing"), &AnimatedSprite2D::is_playing);

	ClassRegistry::bind_method(D_METHOD("play", "name", "custom_speed", "from_end"), &AnimatedSprite2D::play, DEFVAL(StringName()), DEFVAL(1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("play_backwards", "name"), &AnimatedSprite2D::play_backwards, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("pause"), &AnimatedSprite2D::pause);
	ClassRegistry::bind_method(D_METHOD("stop"), &AnimatedSprite2D::stop);

	ClassRegistry::bind_method(D_METHOD("set_centered", "centered"), &AnimatedSprite2D::set_centered);
	ClassRegistry::bind_method(D_METHOD("is_centered"), &AnimatedSprite2D::is_centered);

	ClassRegistry::bind_method(D_METHOD("set_offset", "offset"), &AnimatedSprite2D::set_offset);
	ClassRegistry::bind_method(D_METHOD("get_offset"), &AnimatedSprite2D::get_offset);

	ClassRegistry::bind_method(D_METHOD("set_flip_h", "flip_h"), &AnimatedSprite2D::set_flip_h);
	ClassRegistry::bind_method(D_METHOD("is_flipped_h"), &AnimatedSprite2D::is_flipped_h);

	ClassRegistry::bind_method(D_METHOD("set_flip_v", "flip_v"), &AnimatedSprite2D::set_flip_v);
	ClassRegistry::bind_method(D_METHOD("is_flipped_v"), &AnimatedSprite2D::is_flipped_v);

	ClassRegistry::bind_method(D_METHOD("set_frame", "frame"), &AnimatedSprite2D::set_frame);
	ClassRegistry::bind_method(D_METHOD("get_frame"), &AnimatedSprite2D::get_frame);

	ClassRegistry::bind_method(D_METHOD("set_frame_progress", "progress"), &AnimatedSprite2D::set_frame_progress);
	ClassRegistry::bind_method(D_METHOD("get_frame_progress"), &AnimatedSprite2D::get_frame_progress);

	ClassRegistry::bind_method(D_METHOD("set_frame_and_progress", "frame", "progress"), &AnimatedSprite2D::set_frame_and_progress);

	ClassRegistry::bind_method(D_METHOD("set_speed_scale", "speed_scale"), &AnimatedSprite2D::set_speed_scale);
	ClassRegistry::bind_method(D_METHOD("get_speed_scale"), &AnimatedSprite2D::get_speed_scale);
	ClassRegistry::bind_method(D_METHOD("get_playing_speed"), &AnimatedSprite2D::get_playing_speed);

	ADD_SIGNAL(MethodInfo("sprite_frames_changed"));
	ADD_SIGNAL(MethodInfo("animation_changed"));
	ADD_SIGNAL(MethodInfo("frame_changed"));
	ADD_SIGNAL(MethodInfo("animation_looped"));
	ADD_SIGNAL(MethodInfo("animation_finished"));

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "sprite_frames", PROPERTY_HINT_RESOURCE_TYPE, SpriteFrames::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT), "set_sprite_frames", "get_sprite_frames");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "animation", PROPERTY_HINT_ENUM, ""), "set_animation", "get_animation");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "autoplay", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_autoplay", "get_autoplay");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "frame"), "set_frame", "get_frame");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "frame_progress", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_frame_progress", "get_frame_progress");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed_scale"), "set_speed_scale", "get_speed_scale");
	ADD_GROUP("Offset", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "centered"), "set_centered", "is_centered");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset", PROPERTY_HINT_NONE, "suffix:px"), "set_offset", "get_offset");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_h"), "set_flip_h", "is_flipped_h");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_v"), "set_flip_v", "is_flipped_v");
}

AnimatedSprite2D::AnimatedSprite2D() {
}
