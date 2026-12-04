/**************************************************************************/
/*  render_scene_buffers.h                                                */

#pragma once

#include "core/object/ref_counted.h"
#include "systems/rendering/rendering_system_enums.h"

class RenderSceneBuffersConfiguration : public RefCounted {
	ORBLIT_CLASS(RenderSceneBuffersConfiguration, RefCounted);

private:
	RID render_target;

	Size2i internal_size;
	Size2i target_size;
	uint32_t view_count = 1;

	RenderingSystemEnums::ViewportScaling3DMode scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_OFF;
	RenderingSystemEnums::ViewportMSAA msaa_3d = RenderingSystemEnums::VIEWPORT_MSAA_DISABLED;
	RenderingSystemEnums::ViewportScreenSpaceAA screen_space_aa = RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_DISABLED;
	RenderingSystemEnums::ViewportAnisotropicFiltering anisotropic_filtering_level = RenderingSystemEnums::VIEWPORT_ANISOTROPY_4X;

	float fsr_sharpness = 0.0;
	float texture_mipmap_bias = 0.0;
	bool use_taa = false;
	bool use_debanding = false;

protected:
	static void register_members();

public:
	RID get_render_target() const { return render_target; }
	void set_render_target(RID in_render_target) { render_target = in_render_target; }

	Size2i get_internal_size() const { return internal_size; }
	void set_internal_size(Size2i in_internal_size) { internal_size = in_internal_size; }

	Size2i get_target_size() const { return target_size; }
	void set_target_size(Size2i in_target_size) { target_size = in_target_size; }

	uint32_t get_view_count() const { return view_count; }
	void set_view_count(uint32_t in_view_count) { view_count = in_view_count; }

	RenderingSystemEnums::ViewportScaling3DMode get_scaling_3d_mode() const { return scaling_3d_mode; }
	void set_scaling_3d_mode(RenderingSystemEnums::ViewportScaling3DMode in_scaling_3d_mode) { scaling_3d_mode = in_scaling_3d_mode; }

	RenderingSystemEnums::ViewportMSAA get_msaa_3d() const { return msaa_3d; }
	void set_msaa_3d(RenderingSystemEnums::ViewportMSAA in_msaa_3d) { msaa_3d = in_msaa_3d; }

	RenderingSystemEnums::ViewportScreenSpaceAA get_screen_space_aa() const { return screen_space_aa; }
	void set_screen_space_aa(RenderingSystemEnums::ViewportScreenSpaceAA in_screen_space_aa) { screen_space_aa = in_screen_space_aa; }

	float get_fsr_sharpness() const { return fsr_sharpness; }
	void set_fsr_sharpness(float in_fsr_sharpness) { fsr_sharpness = in_fsr_sharpness; }

	float get_texture_mipmap_bias() const { return texture_mipmap_bias; }
	void set_texture_mipmap_bias(float in_texture_mipmap_bias) { texture_mipmap_bias = in_texture_mipmap_bias; }

	RenderingSystemEnums::ViewportAnisotropicFiltering get_anisotropic_filtering_level() const { return anisotropic_filtering_level; }
	void set_anisotropic_filtering_level(RenderingSystemEnums::ViewportAnisotropicFiltering in_anisotropic_filtering_level) { anisotropic_filtering_level = in_anisotropic_filtering_level; }

	bool get_use_taa() const { return use_taa; }
	void set_use_taa(bool in_use_taa) { use_taa = in_use_taa; }

	bool get_use_debanding() const { return use_debanding; }
	void set_use_debanding(bool in_use_debanding) { use_debanding = in_use_debanding; }

	RenderSceneBuffersConfiguration() {}
	virtual ~RenderSceneBuffersConfiguration() {}
};

class RenderSceneBuffers : public RefCounted {
	ORBLIT_CLASS(RenderSceneBuffers, RefCounted);

protected:
	static void register_members();

public:
	RenderSceneBuffers() {}
	virtual ~RenderSceneBuffers() {}

	virtual void configure(const RenderSceneBuffersConfiguration *in_config) = 0;

	// for those settings that are unlikely to require buffers to be recreated, we'll add setters
	virtual void set_fsr_sharpness(float in_fsr_sharpness) = 0;
	virtual void set_texture_mipmap_bias(float in_texture_mipmap_bias) = 0;
	virtual void set_anisotropic_filtering_level(RenderingSystemEnums::ViewportAnisotropicFiltering in_anisotropic_filtering_level) = 0;
	virtual void set_use_debanding(bool in_use_debanding) = 0;
};
