/**************************************************************************/
/*  animation_track_editor_plugins.h                                      */

#pragma once

#include "editor/animation/animation_track_editor.h"

class AnimationTrackEditBool : public AnimationTrackEdit {
	ORBLIT_CLASS(AnimationTrackEditBool, AnimationTrackEdit);

public:
	virtual int get_key_height() const override;
	virtual Rect2 get_key_rect(int in_index, float in_pixels_sec) override;
	virtual bool is_key_selectable_by_distance() const override;
	virtual void draw_key(int in_index, float in_pixels_sec, int in_x_arg, bool in_selected, int in_clip_left, int in_clip_right) override;
};

class AnimationTrackEditColor : public AnimationTrackEdit {
	ORBLIT_CLASS(AnimationTrackEditColor, AnimationTrackEdit);

public:
	virtual int get_key_height() const override;
	virtual Rect2 get_key_rect(int in_index, float in_pixels_sec) override;
	virtual bool is_key_selectable_by_distance() const override;
	virtual void draw_key(int in_index, float in_pixels_sec, int in_x_arg, bool in_selected, int in_clip_left, int in_clip_right) override;
	virtual void draw_key_link(int in_index_from, int in_index_to, float in_pixels_sec, int in_x_arg, int in_next_x, int in_clip_left, int in_clip_right) override;
};

class AnimationTrackEditAudio : public AnimationTrackEdit {
	ORBLIT_CLASS(AnimationTrackEditAudio, AnimationTrackEdit);

	ObjectID id;

	void _preview_changed(ObjectID in_which);

public:
	virtual int get_key_height() const override;
	virtual Rect2 get_key_rect(int in_index, float in_pixels_sec) override;
	virtual bool is_key_selectable_by_distance() const override;
	virtual void draw_key(int in_index, float in_pixels_sec, int in_x_arg, bool in_selected, int in_clip_left, int in_clip_right) override;

	void set_node(Object *in_object);

	AnimationTrackEditAudio();
};

class AnimationTrackEditSpriteFrame : public AnimationTrackEdit {
	ORBLIT_CLASS(AnimationTrackEditSpriteFrame, AnimationTrackEdit);

	ObjectID id;
	bool is_coords = false;

public:
	virtual int get_key_height() const override;
	virtual Rect2 get_key_rect(int in_index, float in_pixels_sec) override;
	virtual bool is_key_selectable_by_distance() const override;
	virtual void draw_key(int in_index, float in_pixels_sec, int in_x_arg, bool in_selected, int in_clip_left, int in_clip_right) override;

	void set_node(Object *in_object);
	void set_as_coords();
};

class AnimationTrackEditSubAnim : public AnimationTrackEdit {
	ORBLIT_CLASS(AnimationTrackEditSubAnim, AnimationTrackEdit);

	ObjectID id;

public:
	virtual int get_key_height() const override;
	virtual Rect2 get_key_rect(int in_index, float in_pixels_sec) override;
	virtual bool is_key_selectable_by_distance() const override;
	virtual void draw_key(int in_index, float in_pixels_sec, int in_x_arg, bool in_selected, int in_clip_left, int in_clip_right) override;

	void set_node(Object *in_object);
};

class AnimationTrackEditTypeAudio : public AnimationTrackEdit {
	ORBLIT_CLASS(AnimationTrackEditTypeAudio, AnimationTrackEdit);

	void _preview_changed(ObjectID in_which);

	bool len_resizing = false;
	bool len_resizing_start = false;
	int len_resizing_index = 0;
	float len_resizing_from_px = 0.0f;
	float len_resizing_rel = 0.0f;
	bool over_drag_position = false;

public:
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;

	virtual int get_key_height() const override;
	virtual Rect2 get_key_rect(int in_index, float in_pixels_sec) override;
	virtual bool is_key_selectable_by_distance() const override;
	virtual void draw_key(int in_index, float in_pixels_sec, int in_x_arg, bool in_selected, int in_clip_left, int in_clip_right) override;

	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg) const override;

	AnimationTrackEditTypeAudio();
};

class AnimationTrackEditTypeAnimation : public AnimationTrackEdit {
	ORBLIT_CLASS(AnimationTrackEditTypeAnimation, AnimationTrackEdit);

	ObjectID id;

public:
	virtual int get_key_height() const override;
	virtual Rect2 get_key_rect(int in_index, float in_pixels_sec) override;
	virtual bool is_key_selectable_by_distance() const override;
	virtual void draw_key(int in_index, float in_pixels_sec, int in_x_arg, bool in_selected, int in_clip_left, int in_clip_right) override;

	void set_node(Object *in_object);
};

class AnimationTrackEditVolumeDB : public AnimationTrackEdit {
	ORBLIT_CLASS(AnimationTrackEditVolumeDB, AnimationTrackEdit);

public:
	virtual void draw_bg(int in_clip_left, int in_clip_right) override;
	virtual void draw_fg(int in_clip_left, int in_clip_right) override;
	virtual int get_key_height() const override;
	virtual void draw_key_link(int in_index_from, int in_index_to, float in_pixels_sec, int in_x_arg, int in_next_x, int in_clip_left, int in_clip_right) override;
};

class AnimationTrackEditDefaultPlugin : public AnimationTrackEditPlugin {
	ORBLIT_CLASS(AnimationTrackEditDefaultPlugin, AnimationTrackEditPlugin);

public:
	virtual AnimationTrackEdit *create_value_track_edit(Object *in_object, Variant::Type in_type_arg, const String &in_property, PropertyHint in_hint, const String &in_hint_string, int in_usage) override;
	virtual AnimationTrackEdit *create_audio_track_edit() override;
	virtual AnimationTrackEdit *create_animation_track_edit(Object *in_object) override;
};
