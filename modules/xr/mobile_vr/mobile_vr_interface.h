/**************************************************************************/
/*  mobile_vr_interface.h                                                 */

#pragma once

#include "systems/xr/xr_interface.h"
#include "systems/xr/xr_positional_tracker.h"
#include "systems/xr/xr_vrs.h"

/**
	The mobile interface is a native VR interface that can be used on Android and iOS phones.
	It contains a basic implementation supporting 3DOF tracking if a gyroscope and accelerometer are
	present and sets up the proper projection matrices based on the values provided.

	We're planning to eventually do separate interfaces towards mobile SDKs that have far more capabilities and
	do not rely on the user providing most of these settings (though enhancing this with auto detection features
	based on the device we're running on would be cool). I'm mostly adding this as an example or base plate for
	more advanced interfaces.
*/

class MobileVRInterface : public XRInterface {
	ORBLIT_CLASS(MobileVRInterface, XRInterface);

private:
	bool initialized = false;
	XRInterface::TrackingStatus tracking_state;
	XRPose::TrackingConfidence tracking_confidence = XRPose::XR_TRACKING_CONFIDENCE_NONE;

	// Just set some defaults for these. At some point we need to look at adding a lookup table for common device + headset combos and/or support reading cardboard QR codes
	double eye_height = 1.85;
	uint64_t last_ticks = 0;

	double intraocular_dist = 6.0;
	double display_width = 14.5;
	double display_to_lens = 4.0;
	double oversample = 1.5;

	Rect2 offset_rect = Rect2(0, 0, 1, 1); // Full screen rect.

	double k1 = 0.215;
	double k2 = 0.215;
	double aspect = 1.0;
	double z_near = 0.01;
	double z_far = 4096.0;

	// At a minimum we need a tracker for our head.
	Ref<XRPositionalTracker> head;
	Transform3D head_transform;
	TypedArray<Projection> camera_projections;
	TypedArray<Transform3D> camera_offsets;

	XRVRS xr_vrs;

	/*
		logic for processing our sensor data, this was originally in our positional tracker logic but I think
		that doesn't make sense in hindsight. It only makes marginally more sense to park it here for now,
		this probably deserves an object of its own
	*/
	Vector3 scale_magneto(const Vector3 &in_magnetometer);
	Basis combine_acc_mag(const Vector3 &in_grav, const Vector3 &in_magneto);

	int mag_count = 0;
	bool has_gyro = false;
	bool sensor_first = false;
	Vector3 last_accerometer_data;
	Vector3 last_magnetometer_data;
	Vector3 mag_current_min;
	Vector3 mag_current_max;
	Vector3 mag_next_min;
	Vector3 mag_next_max;

	///@TODO a few support functions for trackers, most are math related and should likely be moved elsewhere
	float floor_decimals(const float in_value, const float in_decimals_arg) {
		float power_of_10 = std::pow(10.0f, in_decimals_arg);
		return std::floor(in_value * power_of_10) / power_of_10;
	}

	Vector3 floor_decimals(const Vector3 &in_vector, const float in_decimals_arg) {
		return Vector3(floor_decimals(in_vector.x, in_decimals_arg), floor_decimals(in_vector.y, in_decimals_arg), floor_decimals(in_vector.z, in_decimals_arg));
	}

	Vector3 low_pass(const Vector3 &in_vector, const Vector3 &in_last_vector, const float in_factor) {
		return in_vector + (in_factor * (in_last_vector - in_vector));
	}

	Vector3 scrub(const Vector3 &in_vector, const Vector3 &in_last_vector, const float in_decimals_arg, const float in_factor) {
		return low_pass(floor_decimals(in_vector, in_decimals_arg), in_last_vector, in_factor);
	}

	void set_position_from_sensors();

protected:
	static void register_members();

public:
	void set_eye_height(const double in_eye_height);
	double get_eye_height() const;

	void set_iod(const double in_iod);
	double get_iod() const;

	void set_display_width(const double in_display_width);
	double get_display_width() const;

	void set_offset_rect(const Rect2 &in_offset_rect);
	Rect2 get_offset_rect() const;

	void set_display_to_lens(const double in_display_to_lens);
	double get_display_to_lens() const;

	void set_oversample(const double in_oversample);
	double get_oversample() const;

	void set_k1(const double in_k1);
	double get_k1() const;

	void set_k2(const double in_k2);
	double get_k2() const;

	float get_vrs_min_radius() const;
	void set_vrs_min_radius(float in_vrs_min_radius);

	float get_vrs_strength() const;
	void set_vrs_strength(float in_vrs_strength);

	virtual StringName get_name() const override;
	virtual uint32_t get_capabilities() const override;

	virtual TrackingStatus get_tracking_status() const override;

	virtual bool is_initialized() const override;
	virtual bool initialize() override;
	virtual void uninitialize() override;
	virtual Dictionary get_system_info() override;

	virtual bool supports_play_area_mode(XRInterface::PlayAreaMode in_mode) override;
	virtual XRInterface::PlayAreaMode get_play_area_mode() const override;
	virtual bool set_play_area_mode(XRInterface::PlayAreaMode in_mode) override;

	virtual Size2 get_render_target_size() override;
	virtual uint32_t get_view_count() override;
	virtual Transform3D get_camera_transform() override;
	virtual TypedArray<Projection> get_camera_projections(const StringName &in_tracker_name, double in_aspect, double in_z_near, double in_z_far) override;
	virtual TypedArray<Transform3D> get_camera_offsets(const StringName &in_tracker_name) override;
	virtual Vector<RenderingSystemTypes::BlitToScreen> post_draw_viewport(RID in_render_target, const Rect2 &in_screen_rect) override;

	virtual void process() override;

	virtual RID get_vrs_texture() override;

	MobileVRInterface();
	~MobileVRInterface();
};
