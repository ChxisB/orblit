/**************************************************************************/
/*  sprite_spatial.h                                                      */

#pragma once

#include "scene/resources/material.h"
#include "scene/resources/sprite_frames.h"
#include "scene/spatial/visual_instance_spatial.h"

class SpriteBase3D : public GeometryInstance3D {
	ORBLIT_CLASS(SpriteBase3D, GeometryInstance3D);

	// Built on request and dropped at the next redraw.
	mutable Ref<TriangleMesh> triangle_mesh;

public:
	enum DrawFlags {
		FLAG_TRANSPARENT,
		FLAG_SHADED,
		FLAG_DOUBLE_SIDED,
		FLAG_DISABLE_DEPTH_TEST,
		FLAG_FIXED_SIZE,
		FLAG_MAX

	};

	enum AlphaCutMode {
		ALPHA_CUT_DISABLED,
		ALPHA_CUT_DISCARD,
		ALPHA_CUT_OPAQUE_PREPASS,
		ALPHA_CUT_HASH,
		ALPHA_CUT_MAX
	};

private:
	bool color_dirty = true;
	Color color_accum;

	SpriteBase3D *parent_sprite = nullptr;
	List<SpriteBase3D *> children;
	List<SpriteBase3D *>::Element *parent_link = nullptr;

	bool centered = true;
	Point2 offset;

	bool hflip = false;
	bool vflip = false;

	Color modulate = Color(1, 1, 1, 1);
	int render_priority = 0;

	Vector3::Axis axis = Vector3::AXIS_Z;
	real_t pixel_size = 0.01;
	AABB aabb;

	RID mesh;
	RID material;

	RID last_shader;
	RID last_texture;

	bool flags[FLAG_MAX] = {};
	AlphaCutMode alpha_cut = ALPHA_CUT_DISABLED;
	float alpha_scissor_threshold = 0.5;
	float alpha_hash_scale = 1.0;
	StandardMaterial3D::AlphaAntiAliasing alpha_antialiasing_mode = StandardMaterial3D::ALPHA_ANTIALIASING_OFF;
	float alpha_antialiasing_edge = 0.0f;
	StandardMaterial3D::BillboardMode billboard_mode = StandardMaterial3D::BILLBOARD_DISABLED;
	StandardMaterial3D::TextureFilter texture_filter = StandardMaterial3D::TEXTURE_FILTER_LINEAR_WITH_MIPMAPS;
	bool redraw_needed = false;
	bool pending_update = false;
	void _im_update();

	void _propagate_color_changed();

	void _get_uvs(const Rect2 &in_src_rect, const Vector2 &in_texture_size, Vector2 (&out_uvs)[4]) const;
	void _write_quad(const Vector3 (&in_corners)[4], const Vector2 (&in_uvs)[4]);
	void _widen_for_billboard(AABB &io_bounds, const Rect2 &in_rect) const;
	BaseMaterial3D::Transparency _get_transparency() const;
	void _update_material(const Ref<Texture2D> &in_texture, bool in_repeats);

protected:
	Color _get_color_accum();
	void _notification(int in_what);
	static void register_members();
	virtual void _draw() = 0;
	void draw_texture_rect(Ref<Texture2D> in_texture, Rect2 in_dst_rect, Rect2 in_src_rect);
	_FORCE_INLINE_ void set_aabb(const AABB &in_aabb_arg) { aabb = in_aabb_arg; }
	_FORCE_INLINE_ RID &get_mesh() { return mesh; }
	_FORCE_INLINE_ RID &get_material() { return material; }

	uint32_t mesh_surface_offsets[RenderingSystemEnums::ARRAY_MAX];
	PackedByteArray vertex_buffer;
	PackedByteArray attribute_buffer;
	uint32_t vertex_stride = 0;
	uint32_t normal_tangent_stride = 0;
	uint32_t attrib_stride = 0;
	uint32_t skin_stride = 0;
	uint32_t mesh_surface_format = 0;

	void _queue_redraw();

	// Stores a setting the mesh depends on, and redraws if that changed it.
	template <typename T>
	void _set_and_redraw(T &r_setting, const T &in_value) {
		if (r_setting != in_value) {
			r_setting = in_value;
			_queue_redraw();
		}
	}

	// Where a frame of this size starts, given the offset and centering.
	Point2 _get_origin(const Size2 &in_size) const;

public:
	void set_centered(bool in_center);
	bool is_centered() const;

	void set_offset(const Point2 &in_offset_arg);
	Point2 get_offset() const;

	void set_flip_h(bool in_flip);
	bool is_flipped_h() const;

	void set_flip_v(bool in_flip);
	bool is_flipped_v() const;

	void set_render_priority(int in_priority);
	int get_render_priority() const;

	void set_modulate(const Color &in_color);
	Color get_modulate() const;

	void set_pixel_size(real_t in_amount);
	real_t get_pixel_size() const;

	void set_axis(Vector3::Axis in_axis);
	Vector3::Axis get_axis() const;

	void set_draw_flag(DrawFlags p_flag, bool in_enable);
	bool get_draw_flag(DrawFlags p_flag) const;

	void set_alpha_cut_mode(AlphaCutMode in_mode);
	AlphaCutMode get_alpha_cut_mode() const;

	void set_alpha_scissor_threshold(float in_threshold);
	float get_alpha_scissor_threshold() const;

	void set_alpha_hash_scale(float in_hash_scale);
	float get_alpha_hash_scale() const;

	void set_alpha_antialiasing(BaseMaterial3D::AlphaAntiAliasing in_alpha_aa);
	BaseMaterial3D::AlphaAntiAliasing get_alpha_antialiasing() const;

	void set_alpha_antialiasing_edge(float in_edge);
	float get_alpha_antialiasing_edge() const;

	void set_billboard_mode(StandardMaterial3D::BillboardMode in_mode);
	StandardMaterial3D::BillboardMode get_billboard_mode() const;

	void set_texture_filter(StandardMaterial3D::TextureFilter in_filter);
	StandardMaterial3D::TextureFilter get_texture_filter() const;

	virtual Rect2 get_item_rect() const = 0;

	virtual AABB get_aabb() const override;

	virtual Ref<TriangleMesh> generate_triangle_mesh() const override;

	SpriteBase3D();
	~SpriteBase3D();
};

class Sprite3D : public SpriteBase3D {
	ORBLIT_CLASS(Sprite3D, SpriteBase3D);
	Ref<Texture2D> texture;

	bool region = false;
	Rect2 region_rect;

	int frame = 0;

	int vframes = 1;
	int hframes = 1;

	void _reset_frame_outside_sheet();

protected:
	virtual void _draw() override;
	static void register_members();

	void _validate_property(PropertyInfo &in_property) const;

public:
	void set_texture(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_texture() const;

	void set_region_enabled(bool in_region_arg);
	bool is_region_enabled() const;

	void set_region_rect(const Rect2 &in_region_rect);
	Rect2 get_region_rect() const;

	void set_frame(int in_frame_arg);
	int get_frame() const;

	void set_frame_coords(const Vector2i &in_coord);
	Vector2i get_frame_coords() const;

	void set_vframes(int in_amount);
	int get_vframes() const;

	void set_hframes(int in_amount);
	int get_hframes() const;

	virtual Rect2 get_item_rect() const override;

	Sprite3D();
};

class AnimatedSprite3D : public SpriteBase3D {
	ORBLIT_CLASS(AnimatedSprite3D, SpriteBase3D);

	Ref<SpriteFrames> frames;
	String autoplay;

	bool playing = false;
	StringName animation = SCENE_NAME(default_);
	int frame = 0;
	float speed_scale = 1.0;
	float custom_speed_scale = 1.0;

	real_t frame_speed_scale = 1.0;
	real_t frame_progress = 0.0;

	void _res_changed();

	bool _has_animation() const;
	double _get_frame_duration() const;
	double _get_current_speed() const;
	void _calc_frame_speed_scale();
	void _stop_internal(bool in_reset);
	void _advance(double in_delta);
	bool _try_step_frame(bool in_forwards, int in_last_frame);
	void _rewind_if_finished(bool in_from_end, int in_end_frame);
	void _keep_known_names();
	void _fill_animation_hint(PropertyInfo &r_property) const;

protected:
	virtual void _draw() override;
	static void register_members();
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;

public:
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

	virtual Rect2 get_item_rect() const override;

	virtual PackedStringArray get_configuration_warnings() const override;

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	AnimatedSprite3D();
};

DECLARE_VARIANT_ENUM(SpriteBase3D::DrawFlags);
DECLARE_VARIANT_ENUM(SpriteBase3D::AlphaCutMode);
