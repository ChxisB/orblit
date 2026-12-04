/**************************************************************************/
/*  mobile_vr_interface.cpp                                               */

#include "mobile_vr_interface.h"

#include "core/input/input.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system_types.h"

StringName MobileVRInterface::get_name() const {
	return "Native mobile";
}

uint32_t MobileVRInterface::get_capabilities() const {
	return XRInterface::XR_STEREO;
}

Vector3 MobileVRInterface::scale_magneto(const Vector3 &in_magnetometer) {
	// Our magnetometer doesn't give us nice clean data.
	// Well it may on macOS because we're getting a calibrated value in the current implementation but Android we're getting raw data.
	// This is a fairly simple adjustment we can do to correct for the magnetometer data being elliptical

	Vector3 mag_raw = in_magnetometer;
	Vector3 mag_scaled = in_magnetometer;

	// update our variables every x frames
	if (mag_count > 20) {
		mag_current_min = mag_next_min;
		mag_current_max = mag_next_max;
		mag_count = 0;
	} else {
		mag_count++;
	};

	// adjust our min and max
	if (mag_raw.x > mag_next_max.x) {
		mag_next_max.x = mag_raw.x;
	}
	if (mag_raw.y > mag_next_max.y) {
		mag_next_max.y = mag_raw.y;
	}
	if (mag_raw.z > mag_next_max.z) {
		mag_next_max.z = mag_raw.z;
	}

	if (mag_raw.x < mag_next_min.x) {
		mag_next_min.x = mag_raw.x;
	}
	if (mag_raw.y < mag_next_min.y) {
		mag_next_min.y = mag_raw.y;
	}
	if (mag_raw.z < mag_next_min.z) {
		mag_next_min.z = mag_raw.z;
	}

	// scale our x, y and z
	if (!(mag_current_max.x - mag_current_min.x)) {
		mag_raw.x -= (mag_current_min.x + mag_current_max.x) / 2.0;
		mag_scaled.x = (mag_raw.x - mag_current_min.x) / ((mag_current_max.x - mag_current_min.x) * 2.0 - 1.0);
	};

	if (!(mag_current_max.y - mag_current_min.y)) {
		mag_raw.y -= (mag_current_min.y + mag_current_max.y) / 2.0;
		mag_scaled.y = (mag_raw.y - mag_current_min.y) / ((mag_current_max.y - mag_current_min.y) * 2.0 - 1.0);
	};

	if (!(mag_current_max.z - mag_current_min.z)) {
		mag_raw.z -= (mag_current_min.z + mag_current_max.z) / 2.0;
		mag_scaled.z = (mag_raw.z - mag_current_min.z) / ((mag_current_max.z - mag_current_min.z) * 2.0 - 1.0);
	};

	return mag_scaled;
}

Basis MobileVRInterface::combine_acc_mag(const Vector3 &in_grav, const Vector3 &in_magneto) {
	// yup, stock standard cross product solution...
	Vector3 up = -in_grav.normalized();

	Vector3 magneto_east = up.cross(in_magneto.normalized()); // or is this west?, but should be horizon aligned now
	magneto_east.normalize();

	Vector3 magneto = up.cross(magneto_east); // and now we have a horizon aligned north
	magneto.normalize();

	// We use our gravity and magnetometer vectors to construct our matrix
	Basis acc_mag_m3;
	acc_mag_m3.rows[0] = -magneto_east;
	acc_mag_m3.rows[1] = up;
	acc_mag_m3.rows[2] = magneto;

	return acc_mag_m3;
}

void MobileVRInterface::set_position_from_sensors() {
	_THREAD_SAFE_METHOD_

	// this is a helper function that attempts to adjust our transform using our 9dof sensors
	// 9dof is a misleading marketing term coming from 3 accelerometer axis + 3 gyro axis + 3 magnetometer axis = 9 axis
	// but in reality this only offers 3 dof (yaw, pitch, roll) orientation

	Basis orientation = head_transform.basis;

	uint64_t ticks = OS::get_singleton()->get_ticks_usec();
	uint64_t ticks_elapsed = ticks - last_ticks;
	float delta_time = (double)ticks_elapsed / 1000000.0;

	// few things we need
	Input *input = Input::get_singleton();
	Vector3 down(0.0, -1.0, 0.0); // Down is Y negative

	// make copies of our inputs
	bool has_grav = false;
	Vector3 acc = input->get_accelerometer();
	Vector3 gyro = input->get_gyroscope();
	Vector3 grav = input->get_gravity();
	Vector3 magneto = scale_magneto(input->get_magnetometer()); // this may be overkill on iOS because we're already getting a calibrated magnetometer reading

	if (sensor_first) {
		sensor_first = false;
	} else {
		acc = scrub(acc, last_accerometer_data, 2, 0.2f);
		magneto = scrub(magneto, last_magnetometer_data, 3, 0.3f);
	};

	last_accerometer_data = acc;
	last_magnetometer_data = magneto;

	if (grav.length() < 0.1f) {
		// not ideal but use our accelerometer, this will contain shaky user behavior
		// maybe look into some math but I'm guessing that if this isn't available, it's because we lack the gyro sensor to actually work out
		// what a stable gravity vector is
		grav = acc;
		if (grav.length() > 0.1f) {
			has_grav = true;
		};
	} else {
		has_grav = true;
	};

	bool has_magneto = magneto.length() > 0.1f;
	if (gyro.length() > 0.1f) {
		/* this can return to 0.0 if the user doesn't move the phone, so once on, it's on */
		has_gyro = true;
	};

	if (has_gyro) {
		// start with applying our gyro (do NOT smooth our gyro!)
		Basis rotate;
		rotate.rotate(orientation.get_column(0), gyro.x * delta_time);
		rotate.rotate(orientation.get_column(1), gyro.y * delta_time);
		rotate.rotate(orientation.get_column(2), gyro.z * delta_time);
		orientation = rotate * orientation;

		tracking_state = XRInterface::XR_NORMAL_TRACKING;
		tracking_confidence = XRPose::XR_TRACKING_CONFIDENCE_HIGH;
	};

	///@TODO improve this, the magnetometer is very fidgety sometimes flipping the axis for no apparent reason (probably a bug on my part)
	// if you have a gyro + accelerometer that combo tends to be better than combining all three but without a gyro you need the magnetometer..
	if (has_magneto && has_grav && !has_gyro) {
		// convert to quaternions, easier to smooth those out
		Quaternion transform_quat(orientation);
		Quaternion acc_mag_quat(combine_acc_mag(grav, magneto));
		transform_quat = transform_quat.slerp(acc_mag_quat, 0.1);
		orientation = Basis(transform_quat);

		tracking_state = XRInterface::XR_NORMAL_TRACKING;
		tracking_confidence = XRPose::XR_TRACKING_CONFIDENCE_HIGH;
	} else if (has_grav) {
		// use gravity vector to make sure down is down...
		// transform gravity into our world space
		grav.normalize();
		Vector3 grav_adj = orientation.xform(grav);
		float dot = grav_adj.dot(down);
		if ((dot > -1.0) && (dot < 1.0)) {
			// axis around which we have this rotation
			Vector3 axis = grav_adj.cross(down);
			axis.normalize();

			Basis drift_compensation(axis, std::acos(dot) * delta_time * 10);
			orientation = drift_compensation * orientation;
		};
	};

	// and copy to our head transform
	head_transform.basis = orientation.orthonormalized();

	last_ticks = ticks;
}

void MobileVRInterface::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_eye_height", "eye_height"), &MobileVRInterface::set_eye_height);
	ClassRegistry::bind_method(D_METHOD("get_eye_height"), &MobileVRInterface::get_eye_height);

	ClassRegistry::bind_method(D_METHOD("set_iod", "iod"), &MobileVRInterface::set_iod);
	ClassRegistry::bind_method(D_METHOD("get_iod"), &MobileVRInterface::get_iod);

	ClassRegistry::bind_method(D_METHOD("set_display_width", "display_width"), &MobileVRInterface::set_display_width);
	ClassRegistry::bind_method(D_METHOD("get_display_width"), &MobileVRInterface::get_display_width);

	ClassRegistry::bind_method(D_METHOD("set_display_to_lens", "display_to_lens"), &MobileVRInterface::set_display_to_lens);
	ClassRegistry::bind_method(D_METHOD("get_display_to_lens"), &MobileVRInterface::get_display_to_lens);

	ClassRegistry::bind_method(D_METHOD("set_offset_rect", "offset_rect"), &MobileVRInterface::set_offset_rect);
	ClassRegistry::bind_method(D_METHOD("get_offset_rect"), &MobileVRInterface::get_offset_rect);

	ClassRegistry::bind_method(D_METHOD("set_oversample", "oversample"), &MobileVRInterface::set_oversample);
	ClassRegistry::bind_method(D_METHOD("get_oversample"), &MobileVRInterface::get_oversample);

	ClassRegistry::bind_method(D_METHOD("set_k1", "k"), &MobileVRInterface::set_k1);
	ClassRegistry::bind_method(D_METHOD("get_k1"), &MobileVRInterface::get_k1);

	ClassRegistry::bind_method(D_METHOD("set_k2", "k"), &MobileVRInterface::set_k2);
	ClassRegistry::bind_method(D_METHOD("get_k2"), &MobileVRInterface::get_k2);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "eye_height", PROPERTY_HINT_RANGE, "0.0,3.0,0.1"), "set_eye_height", "get_eye_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "iod", PROPERTY_HINT_RANGE, "4.0,10.0,0.1"), "set_iod", "get_iod");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "display_width", PROPERTY_HINT_RANGE, "5.0,25.0,0.1"), "set_display_width", "get_display_width");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "display_to_lens", PROPERTY_HINT_RANGE, "5.0,25.0,0.1"), "set_display_to_lens", "get_display_to_lens");
	ADD_PROPERTY(PropertyInfo(Variant::RECT2, "offset_rect"), "set_offset_rect", "get_offset_rect");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "oversample", PROPERTY_HINT_RANGE, "1.0,2.0,0.1"), "set_oversample", "get_oversample");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "k1", PROPERTY_HINT_RANGE, "0.1,10.0,0.0001"), "set_k1", "get_k1");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "k2", PROPERTY_HINT_RANGE, "0.1,10.0,0.0001"), "set_k2", "get_k2");

	ClassRegistry::bind_method(D_METHOD("get_vrs_min_radius"), &MobileVRInterface::get_vrs_min_radius);
	ClassRegistry::bind_method(D_METHOD("set_vrs_min_radius", "radius"), &MobileVRInterface::set_vrs_min_radius);

	ClassRegistry::bind_method(D_METHOD("get_vrs_strength"), &MobileVRInterface::get_vrs_strength);
	ClassRegistry::bind_method(D_METHOD("set_vrs_strength", "strength"), &MobileVRInterface::set_vrs_strength);

	ADD_GROUP("Vulkan VRS", "vrs_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "vrs_min_radius", PROPERTY_HINT_RANGE, "1.0,100.0,1.0"), "set_vrs_min_radius", "get_vrs_min_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "vrs_strength", PROPERTY_HINT_RANGE, "0.1,10.0,0.1"), "set_vrs_strength", "get_vrs_strength");
}

void MobileVRInterface::set_eye_height(const double in_eye_height) {
	eye_height = in_eye_height;
}

double MobileVRInterface::get_eye_height() const {
	return eye_height;
}

void MobileVRInterface::set_offset_rect(const Rect2 &in_offset_rect) {
	offset_rect = in_offset_rect;
}

Rect2 MobileVRInterface::get_offset_rect() const {
	return offset_rect;
}

void MobileVRInterface::set_iod(const double in_iod) {
	if (intraocular_dist != in_iod) {
		intraocular_dist = in_iod;

		// Clear our cached values, we'll need to recalculate.
		camera_projections.clear();
		camera_offsets.clear();
	}
}

double MobileVRInterface::get_iod() const {
	return intraocular_dist;
}

void MobileVRInterface::set_display_width(const double in_display_width) {
	if (display_width != in_display_width) {
		display_width = in_display_width;

		// Clear our cached view projections, we'll need to recalculate.
		camera_projections.clear();
	}
}

double MobileVRInterface::get_display_width() const {
	return display_width;
}

void MobileVRInterface::set_display_to_lens(const double in_display_to_lens) {
	if (display_to_lens != in_display_to_lens) {
		display_to_lens = in_display_to_lens;

		// Clear our cached view projections, we'll need to recalculate.
		camera_projections.clear();
	}
}

double MobileVRInterface::get_display_to_lens() const {
	return display_to_lens;
}

void MobileVRInterface::set_oversample(const double in_oversample) {
	if (oversample != in_oversample) {
		oversample = in_oversample;

		// Clear our cached view projections, we'll need to recalculate.
		camera_projections.clear();
	}
}

double MobileVRInterface::get_oversample() const {
	return oversample;
}

void MobileVRInterface::set_k1(const double in_k1) {
	k1 = in_k1;
}

double MobileVRInterface::get_k1() const {
	return k1;
}

void MobileVRInterface::set_k2(const double in_k2) {
	k2 = in_k2;
}

double MobileVRInterface::get_k2() const {
	return k2;
}

float MobileVRInterface::get_vrs_min_radius() const {
	return xr_vrs.get_vrs_min_radius();
}

void MobileVRInterface::set_vrs_min_radius(float in_vrs_min_radius) {
	xr_vrs.set_vrs_min_radius(in_vrs_min_radius);
}

float MobileVRInterface::get_vrs_strength() const {
	return xr_vrs.get_vrs_strength();
}

void MobileVRInterface::set_vrs_strength(float in_vrs_strength) {
	xr_vrs.set_vrs_strength(in_vrs_strength);
}

uint32_t MobileVRInterface::get_view_count() {
	// needs stereo...
	return 2;
}

XRInterface::TrackingStatus MobileVRInterface::get_tracking_status() const {
	return tracking_state;
}

bool MobileVRInterface::is_initialized() const {
	return (initialized);
}

bool MobileVRInterface::initialize() {
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, false);

	if (!initialized) {
		// reset our sensor data
		mag_count = 0;
		has_gyro = false;
		sensor_first = true;
		mag_next_min = Vector3(10000, 10000, 10000);
		mag_next_max = Vector3(-10000, -10000, -10000);
		mag_current_min = Vector3(0, 0, 0);
		mag_current_max = Vector3(0, 0, 0);
		head_transform.basis = Basis();
		head_transform.origin = Vector3(0.0, eye_height, 0.0);

		// we must create a tracker for our head
		head.instantiate();
		head->set_tracker_type(XRSystem::TRACKER_CAMERA);
		head->set_tracker_name(XR_TRACKER_HEAD);
		head->set_tracker_desc("Players head");
		xr_system->add_tracker(head);

		// make this our primary interface
		xr_system->set_primary_interface(this);

		last_ticks = OS::get_singleton()->get_ticks_usec();

		initialized = true;
	};

	return true;
}

void MobileVRInterface::uninitialize() {
	if (initialized) {
		// do any cleanup here...
		XRSystem *xr_system = XRSystem::get_singleton();
		if (xr_system != nullptr) {
			if (head.is_valid()) {
				xr_system->remove_tracker(head);

				head.unref();
			}

			if (xr_system->get_primary_interface() == this) {
				// no longer our primary interface
				xr_system->set_primary_interface(nullptr);
			}
		}

		// Clear our cached data
		camera_projections.clear();
		camera_offsets.clear();

		// And we're no longer initialized.
		initialized = false;
	};
}

Dictionary MobileVRInterface::get_system_info() {
	Dictionary dict;

	dict[CACHED_NAME("XRRuntimeName")] = String("Orblit mobile VR interface");
	dict[CACHED_NAME("XRRuntimeVersion")] = String("");

	return dict;
}

bool MobileVRInterface::supports_play_area_mode(XRInterface::PlayAreaMode in_mode) {
	// This interface has no positional tracking so fix this to 3DOF
	return in_mode == XR_PLAY_AREA_3DOF;
}

XRInterface::PlayAreaMode MobileVRInterface::get_play_area_mode() const {
	return XR_PLAY_AREA_3DOF;
}

bool MobileVRInterface::set_play_area_mode(XRInterface::PlayAreaMode in_mode) {
	return in_mode == XR_PLAY_AREA_3DOF;
}

Size2 MobileVRInterface::get_render_target_size() {
	_THREAD_SAFE_METHOD_

	// we use half our window size
	Size2 target_size = DisplaySystem::get_singleton()->window_get_size();

	target_size.x *= 0.5 * oversample;
	target_size.y *= oversample;

	return target_size;
}

Transform3D MobileVRInterface::get_camera_transform() {
	_THREAD_SAFE_METHOD_

	Transform3D transform_for_eye;

	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, transform_for_eye);

	if (initialized) {
		float world_scale = xr_system->get_world_scale();

		// just scale our origin point of our transform
		Transform3D _head_transform = head_transform;
		_head_transform.origin *= world_scale;

		transform_for_eye = (xr_system->get_reference_frame()) * _head_transform;
	}

	return transform_for_eye;
}

TypedArray<Projection> MobileVRInterface::get_camera_projections(const StringName &in_tracker_name, double in_aspect, double in_z_near, double in_z_far) {
	_THREAD_SAFE_METHOD_

	if (in_tracker_name != XR_TRACKER_HEAD) {
		return TypedArray<Projection>();
	}

	if (aspect != in_aspect || z_near != in_z_near || z_far != in_z_far) {
		camera_projections.clear();
		aspect = in_aspect;
		z_near = in_z_near;
		z_far = in_z_far;
	}

	if (!camera_projections.is_empty()) {
		// Return our cached values.
		return camera_projections;
	}

	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, camera_projections);

	if (initialized) {
		for (int v = 1; v < 3; v++) {
			Projection projection;

			projection.set_for_hmd(v, aspect, intraocular_dist, display_width, display_to_lens, oversample, z_near, z_far);

			camera_projections.push_back(projection);
		}
	}

	return camera_projections;
}

TypedArray<Transform3D> MobileVRInterface::get_camera_offsets(const StringName &in_tracker_name) {
	_THREAD_SAFE_METHOD_

	if (in_tracker_name != XR_TRACKER_HEAD) {
		return TypedArray<Transform3D>();
	}

	if (!camera_offsets.is_empty()) {
		// Return our cached values.
		return camera_offsets;
	}

	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, camera_offsets);

	if (initialized) {
		float world_scale = xr_system->get_world_scale();

		for (int v = 0; v < 2; v++) {
			Transform3D offset;

			// We don't need to check for the existence of our HMD, doesn't affect our values...
			// note * 0.01 to convert cm to m and * 0.5 as we're moving half in each direction...
			offset.origin.x = intraocular_dist * 0.01 * world_scale * (v == 0 ? -0.5 : 0.5);

			camera_offsets.push_back(offset);
		}
	}

	return camera_offsets;
}

Vector<RenderingSystemTypes::BlitToScreen> MobileVRInterface::post_draw_viewport(RID in_render_target, const Rect2 &in_screen_rect) {
	_THREAD_SAFE_METHOD_

	Vector<RenderingSystemTypes::BlitToScreen> blit_to_screen;

	// We must have a valid render target.
	RETURN_VALUE_IF(!in_render_target.is_valid(), blit_to_screen);

	// We will only output to screen if this is our main viewport.
	if (in_screen_rect == Rect2()) {
		// Warn the developer once, it's up to the developer to output to screen.
		PRINT_WARNING_ONCE("SubViewport used with MobileVRInterface, no output to screen");

		return blit_to_screen;
	}

	Rect2 modified_screen_rect = Rect2(in_screen_rect.position + offset_rect.position * in_screen_rect.size, in_screen_rect.size * offset_rect.size);

	// and add our blits
	RenderingSystemTypes::BlitToScreen blit;
	blit.render_target = in_render_target;
	blit.multi_view.use_layer = true;
	blit.lens_distortion.apply = true;
	blit.lens_distortion.k1 = k1;
	blit.lens_distortion.k2 = k2;
	blit.lens_distortion.upscale = oversample;
	blit.lens_distortion.aspect_ratio = aspect;

	// left eye
	blit.dst_rect = modified_screen_rect;
	blit.dst_rect.size.width *= 0.5;
	blit.multi_view.layer = 0;
	blit.lens_distortion.eye_center.x = ((-intraocular_dist / 2.0) + (display_width / 4.0)) / (display_width / 2.0);
	blit_to_screen.push_back(blit);

	// right eye
	blit.dst_rect = modified_screen_rect;
	blit.dst_rect.size.width *= 0.5;
	blit.dst_rect.position.x += blit.dst_rect.size.width;
	blit.multi_view.layer = 1;
	blit.lens_distortion.eye_center.x = ((intraocular_dist / 2.0) - (display_width / 4.0)) / (display_width / 2.0);
	blit_to_screen.push_back(blit);

	return blit_to_screen;
}

void MobileVRInterface::process() {
	_THREAD_SAFE_METHOD_

	if (initialized) {
		// update our head transform orientation
		set_position_from_sensors();

		// update our head transform position (should be constant)
		head_transform.origin = Vector3(0.0, eye_height, 0.0);

		if (head.is_valid()) {
			// Set our head position, note in real space, reference frame and world scale is applied later
			head->set_pose("default", head_transform, Vector3(), Vector3(), tracking_confidence);
		}
	};
}

RID MobileVRInterface::get_vrs_texture() {
	PackedVector2Array eye_foci;

	Size2 target_size = get_render_target_size();
	real_t aspect_ratio = target_size.x / target_size.y;
	uint32_t view_count = get_view_count();

	TypedArray<Projection> cms = get_camera_projections(XR_TRACKER_HEAD, aspect_ratio, 0.1, 1000.0);
	RETURN_VALUE_IF(((uint32_t)cms.size()) < view_count, RID());
	for (uint32_t v = 0; v < view_count; v++) {
		Vector3 center = ((Projection)cms[v]).xform(Vector3(0.0, 0.0, 999.0));
		eye_foci.push_back(Vector2(center.x, center.y));
	}

	return xr_vrs.make_vrs_texture(target_size, eye_foci);
}

MobileVRInterface::MobileVRInterface() {}

MobileVRInterface::~MobileVRInterface() {
	// and make sure we cleanup if we haven't already
	if (is_initialized()) {
		uninitialize();
	};
}
