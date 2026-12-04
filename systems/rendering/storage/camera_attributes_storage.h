/**************************************************************************/
/*  camera_attributes_storage.h                                           */

#pragma once

#include "core/containers/rid_owner.h"
#include "systems/rendering/rendering_system_enums.h"

class RendererCameraAttributes {
private:
	static RendererCameraAttributes *singleton;

	struct CameraAttributes {
		float exposure_multiplier = 1.0;
		float exposure_normalization = 1.0;
		float exposure_sensitivity = 100.0; // In ISO.

		bool use_auto_exposure = false;
		float auto_exposure_min_sensitivity = 50.0;
		float auto_exposure_max_sensitivity = 800.0;
		float auto_exposure_adjust_speed = 1.0;
		float auto_exposure_scale = 1.0;
		uint64_t auto_exposure_version = 0;

		bool dof_blur_far_enabled = false;
		float dof_blur_far_distance = 10;
		float dof_blur_far_transition = 5;
		bool dof_blur_near_enabled = false;
		float dof_blur_near_distance = 2;
		float dof_blur_near_transition = 1;
		float dof_blur_amount = 0.1;
	};

	RenderingSystemEnums::DOFBlurQuality dof_blur_quality = RenderingSystemEnums::DOF_BLUR_QUALITY_MEDIUM;
	RenderingSystemEnums::DOFBokehShape dof_blur_bokeh_shape = RenderingSystemEnums::DOF_BOKEH_HEXAGON;
	bool dof_blur_use_jitter = false;
	static uint64_t auto_exposure_counter;

	mutable RID_Owner<CameraAttributes, true> camera_attributes_owner;

public:
	static RendererCameraAttributes *get_singleton() { return singleton; }

	RendererCameraAttributes();
	~RendererCameraAttributes();

	CameraAttributes *get_camera_attributes(RID in_rid) { return camera_attributes_owner.get_or_null(in_rid); }
	bool owns_camera_attributes(RID in_rid) { return camera_attributes_owner.owns(in_rid); }

	RID camera_attributes_allocate();
	void camera_attributes_initialize(RID in_rid);
	void camera_attributes_free(RID in_rid);

	void camera_attributes_set_dof_blur_quality(RenderingSystemEnums::DOFBlurQuality in_quality, bool in_use_jitter);
	void camera_attributes_set_dof_blur_bokeh_shape(RenderingSystemEnums::DOFBokehShape in_shape);

	void camera_attributes_set_dof_blur(RID in_camera_attributes, bool in_far_enable, float in_far_distance, float in_far_transition, bool in_near_enable, float in_near_distance, float in_near_transition, float in_amount);
	bool camera_attributes_get_dof_far_enabled(RID in_camera_attributes);
	float camera_attributes_get_dof_far_distance(RID in_camera_attributes);
	float camera_attributes_get_dof_far_transition(RID in_camera_attributes);
	bool camera_attributes_get_dof_near_enabled(RID in_camera_attributes);
	float camera_attributes_get_dof_near_distance(RID in_camera_attributes);
	float camera_attributes_get_dof_near_transition(RID in_camera_attributes);
	float camera_attributes_get_dof_blur_amount(RID in_camera_attributes);

	_FORCE_INLINE_ bool camera_attributes_uses_dof(RID in_camera_attributes) {
		CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);

		return cam_attributes && (cam_attributes->dof_blur_near_enabled || cam_attributes->dof_blur_far_enabled) && cam_attributes->dof_blur_amount > 0.0;
	}

	void camera_attributes_set_exposure(RID in_camera_attributes, float in_multiplier, float in_exposure_normalization);
	float camera_attributes_get_exposure_normalization_factor(RID in_camera_attributes);

	void camera_attributes_set_auto_exposure(RID in_camera_attributes, bool in_enable, float in_min_sensitivity, float in_max_sensitivity, float in_speed, float in_scale);
	float camera_attributes_get_auto_exposure_min_sensitivity(RID in_camera_attributes);
	float camera_attributes_get_auto_exposure_max_sensitivity(RID in_camera_attributes);
	float camera_attributes_get_auto_exposure_adjust_speed(RID in_camera_attributes);
	float camera_attributes_get_auto_exposure_scale(RID in_camera_attributes);
	uint64_t camera_attributes_get_auto_exposure_version(RID in_camera_attributes);

	_FORCE_INLINE_ bool camera_attributes_uses_auto_exposure(RID in_camera_attributes) {
		CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);

		return cam_attributes && cam_attributes->use_auto_exposure;
	}

	_FORCE_INLINE_ RenderingSystemEnums::DOFBlurQuality camera_attributes_get_dof_blur_quality() {
		return dof_blur_quality;
	}

	_FORCE_INLINE_ RenderingSystemEnums::DOFBokehShape camera_attributes_get_dof_blur_bokeh_shape() {
		return dof_blur_bokeh_shape;
	}

	_FORCE_INLINE_ bool camera_attributes_get_dof_blur_use_jitter() {
		return dof_blur_use_jitter;
	}
};
