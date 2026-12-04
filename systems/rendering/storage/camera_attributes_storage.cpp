/**************************************************************************/
/*  camera_attributes_storage.cpp                                         */

#include "camera_attributes_storage.h"

#ifdef DEBUG_ENABLED
#include "core/os/os.h"
#endif

RendererCameraAttributes *RendererCameraAttributes::singleton = nullptr;
uint64_t RendererCameraAttributes::auto_exposure_counter = 2;

RendererCameraAttributes::RendererCameraAttributes() {
	singleton = this;
}

RendererCameraAttributes::~RendererCameraAttributes() {
	singleton = nullptr;
}

RID RendererCameraAttributes::camera_attributes_allocate() {
	return camera_attributes_owner.allocate_rid();
}

void RendererCameraAttributes::camera_attributes_initialize(RID in_rid) {
	camera_attributes_owner.initialize_rid(in_rid, CameraAttributes());
}

void RendererCameraAttributes::camera_attributes_free(RID in_rid) {
	camera_attributes_owner.free(in_rid);
}

void RendererCameraAttributes::camera_attributes_set_dof_blur_quality(RenderingSystemEnums::DOFBlurQuality in_quality, bool in_use_jitter) {
	dof_blur_quality = in_quality;
	dof_blur_use_jitter = in_use_jitter;
}

void RendererCameraAttributes::camera_attributes_set_dof_blur_bokeh_shape(RenderingSystemEnums::DOFBokehShape in_shape) {
	dof_blur_bokeh_shape = in_shape;
}

void RendererCameraAttributes::camera_attributes_set_dof_blur(RID in_camera_attributes, bool in_far_enable, float in_far_distance, float in_far_transition, bool in_near_enable, float in_near_distance, float in_near_transition, float in_amount) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_IF_NULL(cam_attributes);
#ifdef DEBUG_ENABLED
	if (OS::get_singleton()->get_current_rendering_method() == "gl_compatibility" && (in_far_enable || in_near_enable)) {
		PRINT_EDITOR_WARNING_ONCE("Depth of field blur is only available when using the Forward+ or Mobile renderer.");
	}
#endif
	cam_attributes->dof_blur_far_enabled = in_far_enable;
	cam_attributes->dof_blur_far_distance = in_far_distance;
	cam_attributes->dof_blur_far_transition = in_far_transition;

	cam_attributes->dof_blur_near_enabled = in_near_enable;
	cam_attributes->dof_blur_near_distance = in_near_distance;
	cam_attributes->dof_blur_near_transition = in_near_transition;

	cam_attributes->dof_blur_amount = in_amount;
}

bool RendererCameraAttributes::camera_attributes_get_dof_far_enabled(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, false);
	return cam_attributes->dof_blur_far_enabled;
}

float RendererCameraAttributes::camera_attributes_get_dof_far_distance(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, 0.0);
	return cam_attributes->dof_blur_far_distance;
}

float RendererCameraAttributes::camera_attributes_get_dof_far_transition(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, 0.0);
	return cam_attributes->dof_blur_far_transition;
}

bool RendererCameraAttributes::camera_attributes_get_dof_near_enabled(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, false);
	return cam_attributes->dof_blur_near_enabled;
}

float RendererCameraAttributes::camera_attributes_get_dof_near_distance(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, 0.0);
	return cam_attributes->dof_blur_near_distance;
}

float RendererCameraAttributes::camera_attributes_get_dof_near_transition(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, 0.0);
	return cam_attributes->dof_blur_near_transition;
}

float RendererCameraAttributes::camera_attributes_get_dof_blur_amount(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, 0.0);
	return cam_attributes->dof_blur_amount;
}

void RendererCameraAttributes::camera_attributes_set_exposure(RID in_camera_attributes, float in_multiplier, float in_exposure_normalization) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_IF_NULL(cam_attributes);
	cam_attributes->exposure_multiplier = in_multiplier;
	cam_attributes->exposure_normalization = in_exposure_normalization;
}

float RendererCameraAttributes::camera_attributes_get_exposure_normalization_factor(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, 1.0);

	return cam_attributes->exposure_multiplier * cam_attributes->exposure_normalization;
}

void RendererCameraAttributes::camera_attributes_set_auto_exposure(RID in_camera_attributes, bool in_enable, float in_min_sensitivity, float in_max_sensitivity, float in_speed, float in_scale) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_IF_NULL(cam_attributes);
	if (!cam_attributes->use_auto_exposure && in_enable) {
		cam_attributes->auto_exposure_version = ++auto_exposure_counter;
	}
#ifdef DEBUG_ENABLED
	if ((OS::get_singleton()->get_current_rendering_method() == "gl_compatibility" || OS::get_singleton()->get_current_rendering_method() == "mobile") && in_enable) {
		PRINT_EDITOR_WARNING_ONCE("Auto-exposure is only available when using the Forward+ renderer.");
	}
#endif
	cam_attributes->use_auto_exposure = in_enable;
	cam_attributes->auto_exposure_min_sensitivity = in_min_sensitivity;
	cam_attributes->auto_exposure_max_sensitivity = in_max_sensitivity;
	cam_attributes->auto_exposure_adjust_speed = in_speed;
	cam_attributes->auto_exposure_scale = in_scale;
}

float RendererCameraAttributes::camera_attributes_get_auto_exposure_min_sensitivity(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, 0.0);
	return cam_attributes->auto_exposure_min_sensitivity;
}

float RendererCameraAttributes::camera_attributes_get_auto_exposure_max_sensitivity(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, 0.0);
	return cam_attributes->auto_exposure_max_sensitivity;
}

float RendererCameraAttributes::camera_attributes_get_auto_exposure_adjust_speed(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, 0.0);
	return cam_attributes->auto_exposure_adjust_speed;
}

float RendererCameraAttributes::camera_attributes_get_auto_exposure_scale(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, 0.0);
	return cam_attributes->auto_exposure_scale;
}

uint64_t RendererCameraAttributes::camera_attributes_get_auto_exposure_version(RID in_camera_attributes) {
	CameraAttributes *cam_attributes = camera_attributes_owner.get_or_null(in_camera_attributes);
	RETURN_VALUE_IF_NULL(cam_attributes, 0);
	return cam_attributes->auto_exposure_version;
}
