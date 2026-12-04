/**************************************************************************/
/*  noise_texture_planar.h                                                    */

#pragma once

#include "noise.h"

#include "core/object/ref_counted.h"
#include "core/object/worker_thread_pool.h"
#include "scene/resources/gradient.h"
#include "scene/resources/texture.h"

class NoiseTexture2D : public Texture2D {
	ORBLIT_CLASS(NoiseTexture2D, Texture2D);

private:
	Ref<Image> image;

	WorkerThreadPool::TaskID current_task_id = WorkerThreadPool::INVALID_TASK_ID;

	bool first_time = true;
	bool update_queued = false;
	bool regen_queued = false;

	mutable RID texture;
	uint32_t flags = 0;

	Size2i size = Size2i(512, 512);
	bool invert = false;
	bool in_3d_space = false;
	bool generate_mipmaps = true;
	bool seamless = false;
	real_t seamless_blend_skirt = 0.1;
	bool as_normal_map = false;
	float bump_strength = 8.0;
	bool normalize = true;

	Ref<Gradient> color_ramp;
	Ref<Noise> noise;

	void _thread_done(const Ref<Image> &in_image_arg);
	void _thread_function();

	void _queue_update();
	Ref<Image> _generate_texture();
	void _update_texture();
	void _set_texture_image(const Ref<Image> &in_image_arg);

	Ref<Image> _modulate_with_gradient(Ref<Image> in_image_arg, Ref<Gradient> in_gradient);

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

public:
	void set_noise(Ref<Noise> in_noise);
	Ref<Noise> get_noise();

	void set_width(int in_width_arg);
	void set_height(int in_height_arg);

	void set_invert(bool in_invert);
	bool get_invert() const;

	void set_in_3d_space(bool in_enable);
	bool is_in_3d_space() const;

	void set_generate_mipmaps(bool in_enable);
	bool is_generating_mipmaps() const;

	void set_seamless(bool in_seamless);
	bool get_seamless();

	void set_seamless_blend_skirt(real_t in_blend_skirt);
	real_t get_seamless_blend_skirt();

	void set_as_normal_map(bool in_as_normal_map);
	bool is_normal_map();

	void set_bump_strength(float in_bump_strength);
	float get_bump_strength();

	void set_normalize(bool in_normalize);
	bool is_normalized() const;

	void set_color_ramp(const Ref<Gradient> &in_gradient);
	Ref<Gradient> get_color_ramp() const;

	int get_width() const override;
	int get_height() const override;

	virtual RID get_rid() const override;
	virtual bool has_alpha() const override { return false; }

	virtual Ref<Image> get_image() const override;

	NoiseTexture2D();
	virtual ~NoiseTexture2D();
};
