/**************************************************************************/
/*  input_joy_sensors.cpp                                                 */

// Joypad motion sensors and touchpads.
#include "core/input/input.h"
#include "core/os/os.h"

#include <plugins/gamepadmotionhelpers/GamepadMotion.hpp>

#define STANDARD_GRAVITY 9.80665f

static const GamepadMotionHelpers::CalibrationMode CALIBRATION_MODE_AUTO = GamepadMotionHelpers::CalibrationMode::Stillness | GamepadMotionHelpers::CalibrationMode::SensorFusion;
static const GamepadMotionHelpers::CalibrationMode CALIBRATION_MODE_MANUAL = GamepadMotionHelpers::CalibrationMode::Manual;

// Reads one of the sensor library's three axis values.
static Vector3 _read_axes(GamepadMotion &in_motion, void (GamepadMotion::*in_read)(float &, float &, float &)) {
	float x = 0;
	float y = 0;
	float z = 0;
	(in_motion.*in_read)(x, y, z);
	return Vector3(x, y, z);
}

void Input::_reset_motion_sensors(int in_device) {
	MotionInfo &motion = joy_motion[in_device];
	if (motion.gamepad_motion) {
		motion.gamepad_motion->Reset();
	} else {
		motion.gamepad_motion = heap_new(GamepadMotion);
	}
	motion.gamepad_motion->SetCalibrationMode(motion.auto_calibration_enabled ? CALIBRATION_MODE_AUTO : CALIBRATION_MODE_MANUAL);
	motion.last_timestamp = OS::get_singleton()->get_ticks_msec();
}

void Input::_drop_motion_sensors(int in_device) {
	const MotionInfo *motion = joy_motion.getptr(in_device);
	if (motion && motion->gamepad_motion) {
		heap_delete(motion->gamepad_motion);
	}
	joy_motion.erase(in_device);
}

GamepadMotion *Input::_readable_motion(int in_device) const {
	if (_should_ignore_joypad_events()) {
		return nullptr;
	}
	const MotionInfo *motion = joy_motion.getptr(in_device);
	return motion ? motion->gamepad_motion : nullptr;
}

void Input::joy_motion_sensors(int in_device_arg, const Vector3 &in_accelerometer, const Vector3 &in_gyroscope) {
	_THREAD_SAFE_METHOD_
	if (_should_ignore_joypad_events()) {
		return;
	}
	MotionInfo *motion = joy_motion.getptr(in_device_arg);
	if (motion == nullptr) {
		return;
	}
	// The library wants degrees, and acceleration in g with the other sign.
	const Vector3 gyro_degrees = in_gyroscope * 180.0 / M_PI;
	const Vector3 accel_g = -in_accelerometer / STANDARD_GRAVITY;
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	const float delta_time = (now - motion->last_timestamp) / 1000.0f;
	motion->last_timestamp = now;
	motion->gamepad_motion->ProcessMotion(gyro_degrees.x, gyro_degrees.y, gyro_degrees.z, accel_g.x, accel_g.y, accel_g.z, delta_time);

	if (motion->auto_calibration_enabled && motion->gamepad_motion->GetAutoCalibrationConfidence() > 0.0f) {
		motion->calibrated = true;
	}
}

Vector3 Input::get_joy_accelerometer(int in_device_arg) const {
	_THREAD_SAFE_METHOD_
	GamepadMotion *motion = _readable_motion(in_device_arg);
	if (!motion) {
		return Vector3();
	}
	const Vector3 acceleration = _read_axes(*motion, &GamepadMotion::GetProcessedAcceleration);
	const Vector3 pull = _read_axes(*motion, &GamepadMotion::GetGravity);
	return (-acceleration + pull) * STANDARD_GRAVITY;
}

Vector3 Input::get_joy_gravity(int in_device_arg) const {
	_THREAD_SAFE_METHOD_
	GamepadMotion *motion = _readable_motion(in_device_arg);
	return motion ? _read_axes(*motion, &GamepadMotion::GetGravity).normalized() * STANDARD_GRAVITY : Vector3();
}

Vector3 Input::get_joy_gyroscope(int in_device_arg) const {
	_THREAD_SAFE_METHOD_
	GamepadMotion *motion = _readable_motion(in_device_arg);
	return motion ? _read_axes(*motion, &GamepadMotion::GetCalibratedGyro) * M_PI / 180.0 : Vector3();
}

void Input::set_joy_motion_sensors_enabled(int in_device_arg, bool in_enable) {
	_THREAD_SAFE_METHOD_
	const Joypad *joypad = joy_names.getptr(in_device_arg);
	MotionInfo *motion = joy_motion.getptr(in_device_arg);
	if (!joypad || joypad->features == nullptr || !motion) {
		return;
	}
	joypad->features->set_joy_motion_sensors_enabled(in_enable);
	motion->sensors_enabled = in_enable;
}

bool Input::is_joy_motion_sensors_enabled(int in_device_arg) const {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(in_device_arg);
	return motion != nullptr && motion->sensors_enabled;
}

bool Input::has_joy_motion_sensors(int in_device_arg) const {
	_THREAD_SAFE_METHOD_
	return joy_motion.has(in_device_arg);
}

float Input::get_joy_motion_sensors_rate(int in_device_arg) const {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(in_device_arg);
	return motion ? motion->sensor_data_rate : 0.0f;
}

void Input::set_joy_motion_sensors_rate(int in_device_arg, float in_rate) {
	_THREAD_SAFE_METHOD_
	MotionInfo *motion = joy_motion.getptr(in_device_arg);
	if (motion) {
		motion->sensor_data_rate = in_rate;
	}
}

void Input::start_joy_motion_sensors_calibration(int in_device_arg) {
	_THREAD_SAFE_METHOD_
	MotionInfo *motion = joy_motion.getptr(in_device_arg);
	if (motion == nullptr) {
		return;
	}
	RETURN_IF_MSG(!motion->sensors_enabled, "Motion sensors are not enabled on the joypad.");
	RETURN_IF_MSG(motion->calibrating, "Calibration already in progress.");

	motion->gamepad_motion->ResetContinuousCalibration();
	motion->gamepad_motion->StartContinuousCalibration();
	motion->calibrating = true;
	motion->calibrated = false;
}

void Input::stop_joy_motion_sensors_calibration(int in_device_arg) {
	_THREAD_SAFE_METHOD_
	MotionInfo *motion = joy_motion.getptr(in_device_arg);
	if (motion == nullptr) {
		return;
	}
	RETURN_IF_MSG(!motion->sensors_enabled, "Motion sensors are not enabled on the joypad.");
	RETURN_IF_MSG(!motion->calibrating, "Calibration hasn't been started.");

	motion->gamepad_motion->PauseContinuousCalibration();
	motion->calibrating = false;
	motion->calibrated = true;
}

// Calibration may be running. It carries on from nothing.
void Input::clear_joy_motion_sensors_calibration(int in_device_arg) {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(in_device_arg);
	if (motion) {
		motion->gamepad_motion->ResetContinuousCalibration();
	}
}

Dictionary Input::get_joy_motion_sensors_calibration(int in_device_arg) const {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(in_device_arg);
	if (motion == nullptr || !motion->calibrated) {
		return Dictionary();
	}
	Dictionary result;
	result["gyroscope_offset"] = _read_axes(*motion->gamepad_motion, &GamepadMotion::GetCalibrationOffset) * M_PI / 180.0;
	return result;
}

void Input::set_joy_motion_sensors_calibration(int in_device_arg, const Dictionary &in_calibration_info) {
	_THREAD_SAFE_METHOD_
	MotionInfo *motion = joy_motion.getptr(in_device_arg);
	if (motion == nullptr) {
		return;
	}
	RETURN_IF_MSG(motion->calibrating, "Calibration is currently in progress.");

	const Vector3 offset = in_calibration_info.get("gyroscope_offset", Vector3()).operator Vector3() * 180.0 / M_PI;
	motion->gamepad_motion->SetCalibrationOffset(offset.x, offset.y, offset.z, 1);
	motion->calibrating = false;
	motion->calibrated = true;
}

bool Input::is_joy_motion_sensors_calibrating(int in_device_arg) const {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(in_device_arg);
	return motion != nullptr && motion->calibrating;
}

bool Input::is_joy_motion_sensors_calibrated(int in_device_arg) const {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(in_device_arg);
	return motion != nullptr && motion->calibrated;
}

void Input::set_joy_motion_sensors_auto_calibration_enabled(int in_device_arg, bool in_enable) {
	_THREAD_SAFE_METHOD_
	MotionInfo *motion = joy_motion.getptr(in_device_arg);
	if (motion == nullptr) {
		return;
	}
	motion->auto_calibration_enabled = in_enable;
	motion->gamepad_motion->SetCalibrationMode(in_enable ? CALIBRATION_MODE_AUTO : CALIBRATION_MODE_MANUAL);
}

bool Input::is_joy_motion_sensors_auto_calibration_enabled(int in_device_arg) const {
	_THREAD_SAFE_METHOD_
	const MotionInfo *motion = joy_motion.getptr(in_device_arg);
	return motion != nullptr && motion->auto_calibration_enabled;
}

void Input::joy_touchpad(int in_device_arg, int in_touchpad, int in_finger, const Vector2 &in_position, float in_pressure, bool in_pressed) {
	_THREAD_SAFE_METHOD_
	if (_should_ignore_joypad_events()) {
		return;
	}
	TouchpadInfo &touch = joy_touch[in_device_arg];
	const uint16_t key = TouchpadInfo::finger_key(in_finger, in_touchpad);
	if (in_pressed) {
		touch.finger_info[key] = TouchpadFingerInfo{ in_position, in_pressure };
	} else {
		touch.finger_info.erase(key);
	}
}

const Input::TouchpadFingerInfo *Input::_find_finger(int in_device, int in_finger, int in_touchpad) const {
	const TouchpadInfo *touch = joy_touch.getptr(in_device);
	return touch ? touch->finger_info.getptr(TouchpadInfo::finger_key(in_finger, in_touchpad)) : nullptr;
}

Vector2 Input::get_joy_touchpad_finger_position(int in_device_arg, int in_finger, int in_touchpad) const {
	_THREAD_SAFE_METHOD_
	const TouchpadFingerInfo *finger = _find_finger(in_device_arg, in_finger, in_touchpad);
	return finger ? finger->position : Vector2(-1, -1);
}

float Input::get_joy_touchpad_finger_pressure(int in_device_arg, int in_finger, int in_touchpad) const {
	_THREAD_SAFE_METHOD_
	const TouchpadFingerInfo *finger = _find_finger(in_device_arg, in_finger, in_touchpad);
	return finger ? finger->pressure : -1.0f;
}

PackedInt32Array Input::get_joy_touchpad_fingers(int in_device_arg, int in_touchpad) const {
	_THREAD_SAFE_METHOD_
	PackedInt32Array fingers;
	const TouchpadInfo *touch = joy_touch.getptr(in_device_arg);
	if (touch == nullptr) {
		return fingers;
	}
	for (const KeyValue<uint16_t, TouchpadFingerInfo> &finger : touch->finger_info) {
		if ((finger.key >> 8) == in_touchpad) {
			fingers.append(finger.key & 0xFF);
		}
	}
	return fingers;
}

int Input::get_joy_num_touchpads(int in_device_arg) const {
	_THREAD_SAFE_METHOD_
	const TouchpadInfo *touch = joy_touch.getptr(in_device_arg);
	return touch ? touch->num_touchpads : 0;
}
