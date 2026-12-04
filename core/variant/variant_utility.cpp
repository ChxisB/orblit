/**************************************************************************/
/*  variant_utility.cpp                                                   */

#include "variant_utility.h"

#include "core/containers/a_hash_map.h"
#include "core/containers/rid.h"
#include "core/containers/rid_owner.h"
#include "core/io/marshalls.h"
#include "core/object/ref_counted.h"
#include "core/os/os.h"
#include "core/script_api.h"
#include "core/variant/binder_common.h"
#include "core/variant/variant_parser.h"

// Math
double VariantUtilityFunctions::sin(double in_arg) {
	return Math::sin(in_arg);
}

double VariantUtilityFunctions::cos(double in_arg) {
	return Math::cos(in_arg);
}

double VariantUtilityFunctions::tan(double in_arg) {
	return Math::tan(in_arg);
}

double VariantUtilityFunctions::sinh(double in_arg) {
	return Math::sinh(in_arg);
}

double VariantUtilityFunctions::cosh(double in_arg) {
	return Math::cosh(in_arg);
}

double VariantUtilityFunctions::tanh(double in_arg) {
	return Math::tanh(in_arg);
}

double VariantUtilityFunctions::asin(double in_arg) {
	return Math::asin(in_arg);
}

double VariantUtilityFunctions::acos(double in_arg) {
	return Math::acos(in_arg);
}

double VariantUtilityFunctions::atan(double in_arg) {
	return Math::atan(in_arg);
}

double VariantUtilityFunctions::atan2(double in_y_arg, double in_x_arg) {
	return Math::atan2(in_y_arg, in_x_arg);
}

double VariantUtilityFunctions::asinh(double in_arg) {
	return Math::asinh(in_arg);
}

double VariantUtilityFunctions::acosh(double in_arg) {
	return Math::acosh(in_arg);
}

double VariantUtilityFunctions::atanh(double in_arg) {
	return Math::atanh(in_arg);
}

double VariantUtilityFunctions::sqrt(double in_x_arg) {
	return Math::sqrt(in_x_arg);
}

double VariantUtilityFunctions::fmod(double in_b_arg, double in_r_arg) {
	return Math::fmod(in_b_arg, in_r_arg);
}

double VariantUtilityFunctions::fposmod(double in_b_arg, double in_r_arg) {
	return Math::fposmod(in_b_arg, in_r_arg);
}

int64_t VariantUtilityFunctions::posmod(int64_t in_b_arg, int64_t in_r_arg) {
	return Math::posmod(in_b_arg, in_r_arg);
}

Variant VariantUtilityFunctions::floor(const Variant &in_x_arg, Callable::CallError &out_error_arg) {
	out_error_arg.error = Callable::CallError::CALL_OK;
	switch (in_x_arg.get_type()) {
		case Variant::INT: {
			return VariantInternalAccessor<int64_t>::get(&in_x_arg);
		} break;
		case Variant::FLOAT: {
			return Math::floor(VariantInternalAccessor<double>::get(&in_x_arg));
		} break;
		case Variant::VECTOR2: {
			return VariantInternalAccessor<Vector2>::get(&in_x_arg).floor();
		} break;
		case Variant::VECTOR2I: {
			return VariantInternalAccessor<Vector2i>::get(&in_x_arg);
		} break;
		case Variant::VECTOR3: {
			return VariantInternalAccessor<Vector3>::get(&in_x_arg).floor();
		} break;
		case Variant::VECTOR3I: {
			return VariantInternalAccessor<Vector3i>::get(&in_x_arg);
		} break;
		case Variant::VECTOR4: {
			return VariantInternalAccessor<Vector4>::get(&in_x_arg).floor();
		} break;
		case Variant::VECTOR4I: {
			return VariantInternalAccessor<Vector4i>::get(&in_x_arg);
		} break;
		default: {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::NIL;
			return R"(Argument "x" must be "int", "float", "Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", or "Vector4i".)";
		} break;
	}
}

double VariantUtilityFunctions::floorf(double in_x_arg) {
	return Math::floor(in_x_arg);
}

int64_t VariantUtilityFunctions::floori(double in_x_arg) {
	return int64_t(Math::floor(in_x_arg));
}

Variant VariantUtilityFunctions::ceil(const Variant &in_x_arg, Callable::CallError &out_error_arg) {
	out_error_arg.error = Callable::CallError::CALL_OK;
	switch (in_x_arg.get_type()) {
		case Variant::INT: {
			return VariantInternalAccessor<int64_t>::get(&in_x_arg);
		} break;
		case Variant::FLOAT: {
			return Math::ceil(VariantInternalAccessor<double>::get(&in_x_arg));
		} break;
		case Variant::VECTOR2: {
			return VariantInternalAccessor<Vector2>::get(&in_x_arg).ceil();
		} break;
		case Variant::VECTOR2I: {
			return VariantInternalAccessor<Vector2i>::get(&in_x_arg);
		} break;
		case Variant::VECTOR3: {
			return VariantInternalAccessor<Vector3>::get(&in_x_arg).ceil();
		} break;
		case Variant::VECTOR3I: {
			return VariantInternalAccessor<Vector3i>::get(&in_x_arg);
		} break;
		case Variant::VECTOR4: {
			return VariantInternalAccessor<Vector4>::get(&in_x_arg).ceil();
		} break;
		case Variant::VECTOR4I: {
			return VariantInternalAccessor<Vector4i>::get(&in_x_arg);
		} break;
		default: {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::NIL;
			return R"(Argument "x" must be "int", "float", "Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", or "Vector4i".)";
		} break;
	}
}

double VariantUtilityFunctions::ceilf(double in_x_arg) {
	return Math::ceil(in_x_arg);
}

int64_t VariantUtilityFunctions::ceili(double in_x_arg) {
	return int64_t(Math::ceil(in_x_arg));
}

Variant VariantUtilityFunctions::round(const Variant &in_x_arg, Callable::CallError &out_error_arg) {
	out_error_arg.error = Callable::CallError::CALL_OK;
	switch (in_x_arg.get_type()) {
		case Variant::INT: {
			return VariantInternalAccessor<int64_t>::get(&in_x_arg);
		} break;
		case Variant::FLOAT: {
			return Math::round(VariantInternalAccessor<double>::get(&in_x_arg));
		} break;
		case Variant::VECTOR2: {
			return VariantInternalAccessor<Vector2>::get(&in_x_arg).round();
		} break;
		case Variant::VECTOR2I: {
			return VariantInternalAccessor<Vector2i>::get(&in_x_arg);
		} break;
		case Variant::VECTOR3: {
			return VariantInternalAccessor<Vector3>::get(&in_x_arg).round();
		} break;
		case Variant::VECTOR3I: {
			return VariantInternalAccessor<Vector3i>::get(&in_x_arg);
		} break;
		case Variant::VECTOR4: {
			return VariantInternalAccessor<Vector4>::get(&in_x_arg).round();
		} break;
		case Variant::VECTOR4I: {
			return VariantInternalAccessor<Vector4i>::get(&in_x_arg);
		} break;
		default: {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::NIL;
			return R"(Argument "x" must be "int", "float", "Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", or "Vector4i".)";
		} break;
	}
}

double VariantUtilityFunctions::roundf(double in_x_arg) {
	return Math::round(in_x_arg);
}

int64_t VariantUtilityFunctions::roundi(double in_x_arg) {
	return int64_t(Math::round(in_x_arg));
}

Variant VariantUtilityFunctions::abs(const Variant &in_x_arg, Callable::CallError &out_error_arg) {
	out_error_arg.error = Callable::CallError::CALL_OK;
	switch (in_x_arg.get_type()) {
		case Variant::INT: {
			return Math::abs(VariantInternalAccessor<int64_t>::get(&in_x_arg));
		} break;
		case Variant::FLOAT: {
			return Math::abs(VariantInternalAccessor<double>::get(&in_x_arg));
		} break;
		case Variant::VECTOR2: {
			return VariantInternalAccessor<Vector2>::get(&in_x_arg).abs();
		} break;
		case Variant::VECTOR2I: {
			return VariantInternalAccessor<Vector2i>::get(&in_x_arg).abs();
		} break;
		case Variant::VECTOR3: {
			return VariantInternalAccessor<Vector3>::get(&in_x_arg).abs();
		} break;
		case Variant::VECTOR3I: {
			return VariantInternalAccessor<Vector3i>::get(&in_x_arg).abs();
		} break;
		case Variant::VECTOR4: {
			return VariantInternalAccessor<Vector4>::get(&in_x_arg).abs();
		} break;
		case Variant::VECTOR4I: {
			return VariantInternalAccessor<Vector4i>::get(&in_x_arg).abs();
		} break;
		default: {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::NIL;
			return R"(Argument "x" must be "int", "float", "Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", or "Vector4i".)";
		} break;
	}
}

double VariantUtilityFunctions::absf(double in_x_arg) {
	return Math::abs(in_x_arg);
}

int64_t VariantUtilityFunctions::absi(int64_t in_x_arg) {
	return Math::abs(in_x_arg);
}

Variant VariantUtilityFunctions::sign(const Variant &in_x_arg, Callable::CallError &out_error_arg) {
	out_error_arg.error = Callable::CallError::CALL_OK;
	switch (in_x_arg.get_type()) {
		case Variant::INT: {
			return SIGN(VariantInternalAccessor<int64_t>::get(&in_x_arg));
		} break;
		case Variant::FLOAT: {
			return SIGN(VariantInternalAccessor<double>::get(&in_x_arg));
		} break;
		case Variant::VECTOR2: {
			return VariantInternalAccessor<Vector2>::get(&in_x_arg).sign();
		} break;
		case Variant::VECTOR2I: {
			return VariantInternalAccessor<Vector2i>::get(&in_x_arg).sign();
		} break;
		case Variant::VECTOR3: {
			return VariantInternalAccessor<Vector3>::get(&in_x_arg).sign();
		} break;
		case Variant::VECTOR3I: {
			return VariantInternalAccessor<Vector3i>::get(&in_x_arg).sign();
		} break;
		case Variant::VECTOR4: {
			return VariantInternalAccessor<Vector4>::get(&in_x_arg).sign();
		} break;
		case Variant::VECTOR4I: {
			return VariantInternalAccessor<Vector4i>::get(&in_x_arg).sign();
		} break;
		default: {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::NIL;
			return R"(Argument "x" must be "int", "float", "Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", or "Vector4i".)";
		} break;
	}
}

double VariantUtilityFunctions::signf(double in_x_arg) {
	return SIGN(in_x_arg);
}

int64_t VariantUtilityFunctions::signi(int64_t in_x_arg) {
	return SIGN(in_x_arg);
}

double VariantUtilityFunctions::pow(double in_x_arg, double in_y_arg) {
	return Math::pow(in_x_arg, in_y_arg);
}

double VariantUtilityFunctions::log(double in_x_arg) {
	return Math::log(in_x_arg);
}

double VariantUtilityFunctions::exp(double in_x_arg) {
	return Math::exp(in_x_arg);
}

bool VariantUtilityFunctions::is_nan(double in_x_arg) {
	return Math::is_nan(in_x_arg);
}

bool VariantUtilityFunctions::is_inf(double in_x_arg) {
	return Math::is_inf(in_x_arg);
}

bool VariantUtilityFunctions::is_equal_approx(double in_x_arg, double in_y_arg) {
	return Math::is_equal_approx(in_x_arg, in_y_arg);
}

bool VariantUtilityFunctions::is_zero_approx(double in_x_arg) {
	return Math::is_zero_approx(in_x_arg);
}

bool VariantUtilityFunctions::is_finite(double in_x_arg) {
	return Math::is_finite(in_x_arg);
}

double VariantUtilityFunctions::ease(double in_x_arg, double in_curve) {
	return Math::ease(in_x_arg, in_curve);
}

int VariantUtilityFunctions::step_decimals(double in_step_arg) {
	return Math::step_decimals(in_step_arg);
}

Variant VariantUtilityFunctions::snapped(const Variant &in_x_arg, const Variant &in_step_arg, Callable::CallError &out_error_arg) {
	switch (in_x_arg.get_type()) {
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
		case Variant::VECTOR3:
		case Variant::VECTOR3I:
		case Variant::VECTOR4:
		case Variant::VECTOR4I:
			break;
		default:
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::NIL;
			return R"(Argument "x" must be "int", "float", "Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", or "Vector4i".)";
	}

	if (in_x_arg.get_type() != in_step_arg.get_type()) {
		if (in_x_arg.get_type() == Variant::INT || in_x_arg.get_type() == Variant::FLOAT) {
			if (in_step_arg.get_type() != Variant::INT && in_step_arg.get_type() != Variant::FLOAT) {
				out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
				out_error_arg.argument = 1;
				out_error_arg.expected = Variant::NIL;
				return R"(Argument "step" must be "int" or "float".)";
			}
		} else {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 1;
			out_error_arg.expected = in_x_arg.get_type();
			return Variant();
		}
	}

	out_error_arg.error = Callable::CallError::CALL_OK;
	switch (in_step_arg.get_type()) {
		case Variant::INT: {
			return snappedi(in_x_arg, VariantInternalAccessor<int64_t>::get(&in_step_arg));
		} break;
		case Variant::FLOAT: {
			return snappedf(in_x_arg, VariantInternalAccessor<double>::get(&in_step_arg));
		} break;
		case Variant::VECTOR2: {
			return VariantInternalAccessor<Vector2>::get(&in_x_arg).snapped(VariantInternalAccessor<Vector2>::get(&in_step_arg));
		} break;
		case Variant::VECTOR2I: {
			return VariantInternalAccessor<Vector2i>::get(&in_x_arg).snapped(VariantInternalAccessor<Vector2i>::get(&in_step_arg));
		} break;
		case Variant::VECTOR3: {
			return VariantInternalAccessor<Vector3>::get(&in_x_arg).snapped(VariantInternalAccessor<Vector3>::get(&in_step_arg));
		} break;
		case Variant::VECTOR3I: {
			return VariantInternalAccessor<Vector3i>::get(&in_x_arg).snapped(VariantInternalAccessor<Vector3i>::get(&in_step_arg));
		} break;
		case Variant::VECTOR4: {
			return VariantInternalAccessor<Vector4>::get(&in_x_arg).snapped(VariantInternalAccessor<Vector4>::get(&in_step_arg));
		} break;
		case Variant::VECTOR4I: {
			return VariantInternalAccessor<Vector4i>::get(&in_x_arg).snapped(VariantInternalAccessor<Vector4i>::get(&in_step_arg));
		} break;
		default: {
			return Variant(); // Already handled.
		} break;
	}
}

double VariantUtilityFunctions::snappedf(double in_x_arg, double in_step_arg) {
	return Math::snapped(in_x_arg, in_step_arg);
}

int64_t VariantUtilityFunctions::snappedi(double in_x_arg, int64_t in_step_arg) {
	return Math::snapped(in_x_arg, in_step_arg);
}

Variant VariantUtilityFunctions::lerp(const Variant &in_from, const Variant &in_to, double in_weight, Callable::CallError &out_error_arg) {
	switch (in_from.get_type()) {
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::VECTOR2:
		case Variant::VECTOR3:
		case Variant::VECTOR4:
		case Variant::QUATERNION:
		case Variant::BASIS:
		case Variant::COLOR:
		case Variant::TRANSFORM2D:
		case Variant::TRANSFORM3D:
			break;
		default:
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::NIL;
			return R"(Argument "from" must be "int", "float", "Vector2", "Vector3", "Vector4", "Color", "Quaternion", "Basis", "Transform2D", or "Transform3D".)";
	}

	if (in_from.get_type() != in_to.get_type()) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 1;
		out_error_arg.expected = in_from.get_type();
		return Variant();
	}

	out_error_arg.error = Callable::CallError::CALL_OK;
	switch (in_from.get_type()) {
		case Variant::INT: {
			return lerpf(VariantInternalAccessor<int64_t>::get(&in_from), in_to, in_weight);
		} break;
		case Variant::FLOAT: {
			return lerpf(VariantInternalAccessor<double>::get(&in_from), in_to, in_weight);
		} break;
		case Variant::VECTOR2: {
			return VariantInternalAccessor<Vector2>::get(&in_from).lerp(VariantInternalAccessor<Vector2>::get(&in_to), in_weight);
		} break;
		case Variant::VECTOR3: {
			return VariantInternalAccessor<Vector3>::get(&in_from).lerp(VariantInternalAccessor<Vector3>::get(&in_to), in_weight);
		} break;
		case Variant::VECTOR4: {
			return VariantInternalAccessor<Vector4>::get(&in_from).lerp(VariantInternalAccessor<Vector4>::get(&in_to), in_weight);
		} break;
		case Variant::QUATERNION: {
			return VariantInternalAccessor<Quaternion>::get(&in_from).slerp(VariantInternalAccessor<Quaternion>::get(&in_to), in_weight);
		} break;
		case Variant::BASIS: {
			return VariantInternalAccessor<Basis>::get(&in_from).slerp(VariantInternalAccessor<Basis>::get(&in_to), in_weight);
		} break;
		case Variant::TRANSFORM2D: {
			return VariantInternalAccessor<Transform2D>::get(&in_from).interpolate_with(VariantInternalAccessor<Transform2D>::get(&in_to), in_weight);
		} break;
		case Variant::TRANSFORM3D: {
			return VariantInternalAccessor<Transform3D>::get(&in_from).interpolate_with(VariantInternalAccessor<Transform3D>::get(&in_to), in_weight);
		} break;
		case Variant::COLOR: {
			return VariantInternalAccessor<Color>::get(&in_from).lerp(VariantInternalAccessor<Color>::get(&in_to), in_weight);
		} break;
		default: {
			return Variant(); // Already handled.
		} break;
	}
}

double VariantUtilityFunctions::lerpf(double in_from, double in_to, double in_weight) {
	return Math::lerp(in_from, in_to, in_weight);
}

double VariantUtilityFunctions::cubic_interpolate(double in_from, double in_to, double in_pre, double in_post, double in_weight) {
	return Math::cubic_interpolate(in_from, in_to, in_pre, in_post, in_weight);
}

double VariantUtilityFunctions::cubic_interpolate_angle(double in_from, double in_to, double in_pre, double in_post, double in_weight) {
	return Math::cubic_interpolate_angle(in_from, in_to, in_pre, in_post, in_weight);
}

double VariantUtilityFunctions::cubic_interpolate_in_time(double in_from, double in_to, double in_pre, double in_post, double in_weight,
		double in_to_t, double in_pre_t, double in_post_t) {
	return Math::cubic_interpolate_in_time(in_from, in_to, in_pre, in_post, in_weight, in_to_t, in_pre_t, in_post_t);
}

double VariantUtilityFunctions::cubic_interpolate_angle_in_time(double in_from, double in_to, double in_pre, double in_post, double in_weight,
		double in_to_t, double in_pre_t, double in_post_t) {
	return Math::cubic_interpolate_angle_in_time(in_from, in_to, in_pre, in_post, in_weight, in_to_t, in_pre_t, in_post_t);
}

double VariantUtilityFunctions::bezier_interpolate(double in_start, double in_control_1, double in_control_2, double in_end_arg, double in_t) {
	return Math::bezier_interpolate(in_start, in_control_1, in_control_2, in_end_arg, in_t);
}

double VariantUtilityFunctions::bezier_derivative(double in_start, double in_control_1, double in_control_2, double in_end_arg, double in_t) {
	return Math::bezier_derivative(in_start, in_control_1, in_control_2, in_end_arg, in_t);
}

double VariantUtilityFunctions::angle_difference(double in_from, double in_to) {
	return Math::angle_difference(in_from, in_to);
}

double VariantUtilityFunctions::lerp_angle(double in_from, double in_to, double in_weight) {
	return Math::lerp_angle(in_from, in_to, in_weight);
}

double VariantUtilityFunctions::inverse_lerp(double in_from, double in_to, double in_weight) {
	return Math::inverse_lerp(in_from, in_to, in_weight);
}

double VariantUtilityFunctions::remap(double in_value, double in_istart, double in_istop, double in_ostart, double in_ostop) {
	return Math::remap(in_value, in_istart, in_istop, in_ostart, in_ostop);
}

double VariantUtilityFunctions::smoothstep(double in_from, double in_to, double in_step_arg) {
	return Math::smoothstep(in_from, in_to, in_step_arg);
}

double VariantUtilityFunctions::move_toward(double in_from, double in_to, double in_delta_arg) {
	return Math::move_toward(in_from, in_to, in_delta_arg);
}

double VariantUtilityFunctions::rotate_toward(double in_from, double in_to, double in_delta_arg) {
	return Math::rotate_toward(in_from, in_to, in_delta_arg);
}

double VariantUtilityFunctions::deg_to_rad(double in_angle_deg) {
	return Math::deg_to_rad(in_angle_deg);
}

double VariantUtilityFunctions::rad_to_deg(double in_angle_rad) {
	return Math::rad_to_deg(in_angle_rad);
}

double VariantUtilityFunctions::linear_to_db(double in_linear) {
	return Math::linear_to_db(in_linear);
}

double VariantUtilityFunctions::db_to_linear(double in_db) {
	return Math::db_to_linear(in_db);
}

Variant VariantUtilityFunctions::wrap(const Variant &in_x_arg, const Variant &in_min, const Variant &in_max, Callable::CallError &out_error_arg) {
	Variant::Type x_type = in_x_arg.get_type();
	if (x_type != Variant::INT && x_type != Variant::FLOAT) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 0;
		out_error_arg.expected = Variant::FLOAT;
		return Variant();
	}

	Variant::Type min_type = in_min.get_type();
	if (min_type != Variant::INT && min_type != Variant::FLOAT) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 1;
		out_error_arg.expected = x_type;
		return Variant();
	}

	Variant::Type max_type = in_max.get_type();
	if (max_type != Variant::INT && max_type != Variant::FLOAT) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 2;
		out_error_arg.expected = x_type;
		return Variant();
	}

	Variant value;

	switch (x_type) {
		case Variant::INT: {
			if (x_type != min_type || x_type != max_type) {
				value = wrapf((double)in_x_arg, (double)in_min, (double)in_max);
			} else {
				value = wrapi((int)in_x_arg, (int)in_min, (int)in_max);
			}
		} break;
		case Variant::FLOAT: {
			value = wrapf((double)in_x_arg, (double)in_min, (double)in_max);
		} break;
		default:
			break;
	}

	out_error_arg.error = Callable::CallError::CALL_OK;
	return value;
}

int64_t VariantUtilityFunctions::wrapi(int64_t in_value, int64_t in_min, int64_t in_max) {
	return Math::wrapi(in_value, in_min, in_max);
}

double VariantUtilityFunctions::wrapf(double in_value, double in_min, double in_max) {
	return Math::wrapf(in_value, in_min, in_max);
}

double VariantUtilityFunctions::pingpong(double in_value, double in_length_arg) {
	return Math::pingpong(in_value, in_length_arg);
}

Variant VariantUtilityFunctions::max(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (in_argcount < 2) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 2;
		return Variant();
	}
	Variant base = *in_args[0];
	Variant ret;

	for (int i = 0; i < in_argcount; i++) {
		Variant::Type arg_type = in_args[i]->get_type();
		if (arg_type != Variant::INT && arg_type != Variant::FLOAT) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = i;
			out_error_arg.expected = Variant::FLOAT;
			return Variant();
		}
		if (i == 0) {
			continue;
		}
		bool valid;
		Variant::evaluate(Variant::OP_LESS, base, *in_args[i], ret, valid);
		if (!valid) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = i;
			out_error_arg.expected = base.get_type();
			return Variant();
		}
		if (ret.booleanize()) {
			base = *in_args[i];
		}
	}
	out_error_arg.error = Callable::CallError::CALL_OK;
	return base;
}

double VariantUtilityFunctions::maxf(double in_x_arg, double in_y_arg) {
	return MAX(in_x_arg, in_y_arg);
}

int64_t VariantUtilityFunctions::maxi(int64_t in_x_arg, int64_t in_y_arg) {
	return MAX(in_x_arg, in_y_arg);
}

Variant VariantUtilityFunctions::min(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (in_argcount < 2) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 2;
		return Variant();
	}
	Variant base = *in_args[0];
	Variant ret;

	for (int i = 0; i < in_argcount; i++) {
		Variant::Type arg_type = in_args[i]->get_type();
		if (arg_type != Variant::INT && arg_type != Variant::FLOAT) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = i;
			out_error_arg.expected = Variant::FLOAT;
			return Variant();
		}
		if (i == 0) {
			continue;
		}
		bool valid;
		Variant::evaluate(Variant::OP_GREATER, base, *in_args[i], ret, valid);
		if (!valid) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = i;
			out_error_arg.expected = base.get_type();
			return Variant();
		}
		if (ret.booleanize()) {
			base = *in_args[i];
		}
	}
	out_error_arg.error = Callable::CallError::CALL_OK;
	return base;
}

double VariantUtilityFunctions::minf(double in_x_arg, double in_y_arg) {
	return MIN(in_x_arg, in_y_arg);
}

int64_t VariantUtilityFunctions::mini(int64_t in_x_arg, int64_t in_y_arg) {
	return MIN(in_x_arg, in_y_arg);
}

Variant VariantUtilityFunctions::clamp(const Variant &in_x_arg, const Variant &in_min, const Variant &in_max, Callable::CallError &out_error_arg) {
	Variant value = in_x_arg;

	Variant ret;

	bool valid;
	Variant::evaluate(Variant::OP_LESS, value, in_min, ret, valid);
	if (!valid) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 1;
		out_error_arg.expected = value.get_type();
		return Variant();
	}
	if (ret.booleanize()) {
		value = in_min;
	}
	Variant::evaluate(Variant::OP_GREATER, value, in_max, ret, valid);
	if (!valid) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 2;
		out_error_arg.expected = value.get_type();
		return Variant();
	}
	if (ret.booleanize()) {
		value = in_max;
	}

	out_error_arg.error = Callable::CallError::CALL_OK;

	return value;
}

double VariantUtilityFunctions::clampf(double in_x_arg, double in_min, double in_max) {
	return CLAMP(in_x_arg, in_min, in_max);
}

int64_t VariantUtilityFunctions::clampi(int64_t in_x_arg, int64_t in_min, int64_t in_max) {
	return CLAMP(in_x_arg, in_min, in_max);
}

int64_t VariantUtilityFunctions::nearest_po2(int64_t in_x_arg) {
	return Math::nearest_power_of_2_templated(uint64_t(in_x_arg));
}

// Random

void VariantUtilityFunctions::randomize() {
	Math::randomize();
}

int64_t VariantUtilityFunctions::randi() {
	return Math::rand();
}

double VariantUtilityFunctions::randf() {
	return Math::randf();
}

double VariantUtilityFunctions::randfn(double in_mean, double in_deviation) {
	return Math::randfn(in_mean, in_deviation);
}

int64_t VariantUtilityFunctions::randi_range(int64_t in_from, int64_t in_to) {
	return Math::random((int32_t)in_from, (int32_t)in_to);
}

double VariantUtilityFunctions::randf_range(double in_from, double in_to) {
	return Math::random(in_from, in_to);
}

void VariantUtilityFunctions::seed(int64_t in_seed) {
	return Math::seed(in_seed);
}

PackedInt64Array VariantUtilityFunctions::rand_from_seed(int64_t in_seed) {
	uint64_t s = in_seed;
	PackedInt64Array arr;
	arr.resize(2);
	arr.write[0] = Math::rand_from_seed(&s);
	arr.write[1] = s;
	return arr;
}

// Utility

Variant VariantUtilityFunctions::weakref(const Variant &in_obj, Callable::CallError &out_error_arg) {
	if (in_obj.get_type() == Variant::OBJECT) {
		out_error_arg.error = Callable::CallError::CALL_OK;
		if (in_obj.is_ref_counted()) {
			Ref<ScriptApi::WeakRef> wref = heap_new(ScriptApi::WeakRef);
			Ref<RefCounted> r = in_obj;
			if (r.is_valid()) {
				wref->set_ref(r);
			}
			return wref;
		} else {
			Ref<ScriptApi::WeakRef> wref = heap_new(ScriptApi::WeakRef);
			Object *o = in_obj.get_validated_object();
			if (o) {
				wref->set_obj(o);
			}
			return wref;
		}
	} else if (in_obj.get_type() == Variant::NIL) {
		out_error_arg.error = Callable::CallError::CALL_OK;
		Ref<ScriptApi::WeakRef> wref = heap_new(ScriptApi::WeakRef);
		return wref;
	} else {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 0;
		out_error_arg.expected = Variant::OBJECT;
		return Variant();
	}
}

int64_t VariantUtilityFunctions::_typeof(const Variant &in_obj) {
	return in_obj.get_type();
}

Variant VariantUtilityFunctions::type_convert(const Variant &in_variant, const Variant::Type in_type_arg) {
	switch (in_type_arg) {
		case Variant::Type::NIL:
			return Variant();
		case Variant::Type::BOOL:
			return in_variant.operator bool();
		case Variant::Type::INT:
			return in_variant.operator int64_t();
		case Variant::Type::FLOAT:
			return in_variant.operator double();
		case Variant::Type::STRING:
			return in_variant.operator String();
		case Variant::Type::VECTOR2:
			return in_variant.operator Vector2();
		case Variant::Type::VECTOR2I:
			return in_variant.operator Vector2i();
		case Variant::Type::RECT2:
			return in_variant.operator Rect2();
		case Variant::Type::RECT2I:
			return in_variant.operator Rect2i();
		case Variant::Type::VECTOR3:
			return in_variant.operator Vector3();
		case Variant::Type::VECTOR3I:
			return in_variant.operator Vector3i();
		case Variant::Type::TRANSFORM2D:
			return in_variant.operator Transform2D();
		case Variant::Type::VECTOR4:
			return in_variant.operator Vector4();
		case Variant::Type::VECTOR4I:
			return in_variant.operator Vector4i();
		case Variant::Type::PLANE:
			return in_variant.operator Plane();
		case Variant::Type::QUATERNION:
			return in_variant.operator Quaternion();
		case Variant::Type::AABB:
			return in_variant.operator ::AABB();
		case Variant::Type::BASIS:
			return in_variant.operator Basis();
		case Variant::Type::TRANSFORM3D:
			return in_variant.operator Transform3D();
		case Variant::Type::PROJECTION:
			return in_variant.operator Projection();
		case Variant::Type::COLOR:
			return in_variant.operator Color();
		case Variant::Type::STRING_NAME:
			return in_variant.operator StringName();
		case Variant::Type::ENTITY_PATH:
			return in_variant.operator EntityPath();
		case Variant::Type::RID:
			return in_variant.operator ::RID();
		case Variant::Type::OBJECT:
			return in_variant.operator Object *();
		case Variant::Type::CALLABLE:
			return in_variant.operator Callable();
		case Variant::Type::SIGNAL:
			return in_variant.operator Signal();
		case Variant::Type::DICTIONARY:
			return in_variant.operator Dictionary();
		case Variant::Type::ARRAY:
			return in_variant.operator Array();
		case Variant::Type::PACKED_BYTE_ARRAY:
			return in_variant.operator PackedByteArray();
		case Variant::Type::PACKED_INT32_ARRAY:
			return in_variant.operator PackedInt32Array();
		case Variant::Type::PACKED_INT64_ARRAY:
			return in_variant.operator PackedInt64Array();
		case Variant::Type::PACKED_FLOAT32_ARRAY:
			return in_variant.operator PackedFloat32Array();
		case Variant::Type::PACKED_FLOAT64_ARRAY:
			return in_variant.operator PackedFloat64Array();
		case Variant::Type::PACKED_STRING_ARRAY:
			return in_variant.operator PackedStringArray();
		case Variant::Type::PACKED_VECTOR2_ARRAY:
			return in_variant.operator PackedVector2Array();
		case Variant::Type::PACKED_VECTOR3_ARRAY:
			return in_variant.operator PackedVector3Array();
		case Variant::Type::PACKED_COLOR_ARRAY:
			return in_variant.operator PackedColorArray();
		case Variant::Type::PACKED_VECTOR4_ARRAY:
			return in_variant.operator PackedVector4Array();
		case Variant::Type::VARIANT_MAX:
			PRINT_ERROR("Invalid type argument p_to type_convert(), use the TYPE_* constants. Returning the unconverted Variant.");
	}
	return in_variant;
}

String VariantUtilityFunctions::str(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) {
	if (in_arg_count < 1) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 1;
		return String();
	}

	out_error_arg.error = Callable::CallError::CALL_OK;

	return join_string(in_args, in_arg_count);
}

String VariantUtilityFunctions::error_string(Error in_error_arg) {
	if (in_error_arg < 0 || in_error_arg >= ERR_MAX) {
		return String("(invalid error code)");
	}

	return String(error_names[in_error_arg]);
}

String VariantUtilityFunctions::type_string(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX_MSG((int)in_type_arg, (int)Variant::VARIANT_MAX, "<invalid type>", "Invalid type argument p_to type_string(), use the TYPE_* constants.");
	return Variant::get_type_name(in_type_arg);
}

void VariantUtilityFunctions::print(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) {
	print_line(join_string(in_args, in_arg_count));
	out_error_arg.error = Callable::CallError::CALL_OK;
}

void VariantUtilityFunctions::print_rich(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) {
	print_line_rich(join_string(in_args, in_arg_count));
	out_error_arg.error = Callable::CallError::CALL_OK;
}

void VariantUtilityFunctions::_print_verbose(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) {
	if (OS::get_singleton()->is_stdout_verbose()) {
		// No need in_to use `print_verbose()` as this call already only happens
		// when verbose mode is enabled. This avoids performing string argument concatenation
		// when not needed.
		print_line(join_string(in_args, in_arg_count));
	}

	out_error_arg.error = Callable::CallError::CALL_OK;
}

void VariantUtilityFunctions::printerr(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) {
	print_error(join_string(in_args, in_arg_count));
	out_error_arg.error = Callable::CallError::CALL_OK;
}

void VariantUtilityFunctions::printt(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) {
	String s;
	for (int i = 0; i < in_arg_count; i++) {
		if (i) {
			s += "\t";
		}
		s += in_args[i]->operator String();
	}

	print_line(s);
	out_error_arg.error = Callable::CallError::CALL_OK;
}

void VariantUtilityFunctions::prints(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) {
	String s;
	for (int i = 0; i < in_arg_count; i++) {
		if (i) {
			s += " ";
		}
		s += in_args[i]->operator String();
	}

	print_line(s);
	out_error_arg.error = Callable::CallError::CALL_OK;
}

void VariantUtilityFunctions::printraw(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) {
	print_raw(join_string(in_args, in_arg_count));
	out_error_arg.error = Callable::CallError::CALL_OK;
}

void VariantUtilityFunctions::push_error(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) {
	if (in_arg_count < 1) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 1;
	}

	PRINT_ERROR(join_string(in_args, in_arg_count));
	out_error_arg.error = Callable::CallError::CALL_OK;
}

void VariantUtilityFunctions::push_warning(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) {
	if (in_arg_count < 1) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 1;
	}

	PRINT_WARNING(join_string(in_args, in_arg_count));
	out_error_arg.error = Callable::CallError::CALL_OK;
}

String VariantUtilityFunctions::var_to_str(const Variant &in_var_arg) {
	String vars;
	VariantWriter::write_to_string(in_var_arg, vars, false);
	return vars;
}

Variant VariantUtilityFunctions::str_to_var(const String &in_var_arg) {
	VariantParser::StreamString ss;
	ss.s = in_var_arg;

	String errs;
	int line;
	Variant ret;
	(void)VariantParser::parse(&ss, ret, errs, line);

	return ret;
}

PackedByteArray VariantUtilityFunctions::var_to_bytes(const Variant &in_var_arg) {
	int len;
	Error err = encode_variant(in_var_arg, nullptr, len, false);
	if (err != OK) {
		return PackedByteArray();
	}

	PackedByteArray barr;
	barr.resize(len);
	{
		uint8_t *w = barr.ptrw();
		err = encode_variant(in_var_arg, w, len, false);
		if (err != OK) {
			return PackedByteArray();
		}
	}

	return barr;
}

PackedByteArray VariantUtilityFunctions::var_to_bytes_with_objects(const Variant &in_var_arg) {
	int len;
	Error err = encode_variant(in_var_arg, nullptr, len, true);
	if (err != OK) {
		return PackedByteArray();
	}

	PackedByteArray barr;
	barr.resize(len);
	{
		uint8_t *w = barr.ptrw();
		err = encode_variant(in_var_arg, w, len, true);
		if (err != OK) {
			return PackedByteArray();
		}
	}

	return barr;
}

Variant VariantUtilityFunctions::bytes_to_var(const PackedByteArray &in_arr) {
	Variant ret;
	{
		const uint8_t *r = in_arr.ptr();
		Error err = decode_variant(ret, r, in_arr.size(), nullptr, false);
		if (err != OK) {
			return Variant();
		}
	}
	return ret;
}

Variant VariantUtilityFunctions::bytes_to_var_with_objects(const PackedByteArray &in_arr) {
	Variant ret;
	{
		const uint8_t *r = in_arr.ptr();
		Error err = decode_variant(ret, r, in_arr.size(), nullptr, true);
		if (err != OK) {
			return Variant();
		}
	}
	return ret;
}

int64_t VariantUtilityFunctions::hash(const Variant &in_arr) {
	return in_arr.hash();
}

Object *VariantUtilityFunctions::instance_from_id(int64_t in_id_arg) {
	ObjectID id = ObjectID((uint64_t)in_id_arg);
	Object *ret = ObjectRegistry::get_instance(id);
	return ret;
}

bool VariantUtilityFunctions::is_instance_id_valid(int64_t in_id_arg) {
	return ObjectRegistry::get_instance(ObjectID((uint64_t)in_id_arg)) != nullptr;
}

bool VariantUtilityFunctions::is_instance_valid(const Variant &in_instance) {
	if (in_instance.get_type() != Variant::OBJECT) {
		return false;
	}
	return in_instance.get_validated_object() != nullptr;
}

uint64_t VariantUtilityFunctions::rid_allocate_id() {
	return RID_AllocBase::_gen_id();
}

RID VariantUtilityFunctions::rid_from_int64(uint64_t in_base) {
	return RID::from_uint64(in_base);
}

bool VariantUtilityFunctions::is_same(const Variant &in_a_arg, const Variant &in_b_arg) {
	return in_a_arg.identity_compare(in_b_arg);
}

String VariantUtilityFunctions::join_string(const Variant **in_args, int in_arg_count) {
	String s;
	for (int i = 0; i < in_arg_count; i++) {
		String os = in_args[i]->operator String();
		s += os;
	}
	return s;
}

#ifdef DEBUG_ENABLED
#define VCALLR *out_ret = in_func_arg(VariantCasterAndValidate<P>::cast(in_args, Is, out_error_arg)...)
#define VCALL in_func_arg(VariantCasterAndValidate<P>::cast(in_args, Is, out_error_arg)...)
#else
#define VCALLR *out_ret = in_func_arg(VariantCaster<P>::cast(*in_args[Is])...)
#define VCALL in_func_arg(VariantCaster<P>::cast(*in_args[Is])...)
#endif // DEBUG_ENABLED

template <typename R, typename... P, size_t... Is>
static _FORCE_INLINE_ void call_helperpr(R (*in_func_arg)(P...), Variant *out_ret, const Variant **in_args, Callable::CallError &out_error_arg, IndexSequence<Is...>) {
	out_error_arg.error = Callable::CallError::CALL_OK;
	VCALLR;
	(void)in_args; // avoid gcc warning
	(void)out_error_arg;
}

template <typename R, typename... P, size_t... Is>
static _FORCE_INLINE_ void validated_call_helperpr(R (*in_func_arg)(P...), Variant *out_ret, const Variant **in_args, IndexSequence<Is...>) {
	*out_ret = in_func_arg(VariantCaster<P>::cast(*in_args[Is])...);
	(void)in_args;
}

template <typename R, typename... P, size_t... Is>
static _FORCE_INLINE_ void ptr_call_helperpr(R (*in_func_arg)(P...), void *out_ret, const void **in_args, IndexSequence<Is...>) {
	PtrToArg<R>::encode(in_func_arg(PtrToArg<P>::convert(in_args[Is])...), out_ret);
	(void)in_args;
}

template <typename R, typename... P>
static _FORCE_INLINE_ void call_helperr(R (*in_func_arg)(P...), Variant *out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
	call_helperpr(in_func_arg, out_ret, in_args, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename R, typename... P>
static _FORCE_INLINE_ void validated_call_helperr(R (*in_func_arg)(P...), Variant *out_ret, const Variant **in_args) {
	validated_call_helperpr(in_func_arg, out_ret, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename R, typename... P>
static _FORCE_INLINE_ void ptr_call_helperr(R (*in_func_arg)(P...), void *out_ret, const void **in_args) {
	ptr_call_helperpr(in_func_arg, out_ret, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename R, typename... P>
static _FORCE_INLINE_ int get_arg_count_helperr(R (*in_func_arg)(P...)) {
	return sizeof...(P);
}

template <typename R, typename... P>
static _FORCE_INLINE_ Variant::Type get_arg_type_helperr(R (*in_func_arg)(P...), int in_arg) {
	return call_get_argument_type<P...>(in_arg);
}

template <typename R, typename... P>
static _FORCE_INLINE_ Variant::Type get_ret_type_helperr(R (*in_func_arg)(P...)) {
	return GetTypeInfo<R>::VARIANT_TYPE;
}

// WITHOUT RET

template <typename... P, size_t... Is>
static _FORCE_INLINE_ void call_helperp(void (*in_func_arg)(P...), const Variant **in_args, Callable::CallError &out_error_arg, IndexSequence<Is...>) {
	out_error_arg.error = Callable::CallError::CALL_OK;
	VCALL;
	(void)in_args;
	(void)out_error_arg;
}

template <typename... P, size_t... Is>
static _FORCE_INLINE_ void validated_call_helperp(void (*in_func_arg)(P...), const Variant **in_args, IndexSequence<Is...>) {
	in_func_arg(VariantCaster<P>::cast(*in_args[Is])...);
	(void)in_args;
}

template <typename... P, size_t... Is>
static _FORCE_INLINE_ void ptr_call_helperp(void (*in_func_arg)(P...), const void **in_args, IndexSequence<Is...>) {
	in_func_arg(PtrToArg<P>::convert(in_args[Is])...);
	(void)in_args;
}

template <typename... P>
static _FORCE_INLINE_ void call_helper(void (*in_func_arg)(P...), const Variant **in_args, Callable::CallError &out_error_arg) {
	call_helperp(in_func_arg, in_args, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename... P>
static _FORCE_INLINE_ void validated_call_helper(void (*in_func_arg)(P...), const Variant **in_args) {
	validated_call_helperp(in_func_arg, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename... P>
static _FORCE_INLINE_ void ptr_call_helper(void (*in_func_arg)(P...), const void **in_args) {
	ptr_call_helperp(in_func_arg, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename... P>
static _FORCE_INLINE_ int get_arg_count_helper(void (*in_func_arg)(P...)) {
	return sizeof...(P);
}

template <typename... P>
static _FORCE_INLINE_ Variant::Type get_arg_type_helper(void (*in_func_arg)(P...), int in_arg) {
	return call_get_argument_type<P...>(in_arg);
}

template <typename... P>
static _FORCE_INLINE_ Variant::Type get_ret_type_helper(void (*in_func_arg)(P...)) {
	return Variant::NIL;
}

#define FUNCBINDR(m_func, m_args, m_category) \
	class Func_##m_func { \
	public: \
		static void call(Variant *out_ret, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) { \
			call_helperr(VariantUtilityFunctions::m_func, out_ret, in_args, out_error_arg); \
		} \
		static void validated_call(Variant *out_ret, const Variant **in_args, int in_argcount) { \
			validated_call_helperr(VariantUtilityFunctions::m_func, out_ret, in_args); \
		} \
		static void ptrcall(void *out_ret, const void **in_args, int in_argcount) { \
			ptr_call_helperr(VariantUtilityFunctions::m_func, out_ret, in_args); \
		} \
		static int get_argument_count() { \
			return get_arg_count_helperr(VariantUtilityFunctions::m_func); \
		} \
		static Variant::Type get_argument_type(int in_arg) { \
			return get_arg_type_helperr(VariantUtilityFunctions::m_func, in_arg); \
		} \
		static Variant::Type get_return_type() { \
			return get_ret_type_helperr(VariantUtilityFunctions::m_func); \
		} \
		static bool has_return_type() { \
			return true; \
		} \
		static bool is_vararg() { \
			return false; \
		} \
		static Variant::UtilityFunctionType get_type() { \
			return m_category; \
		} \
	}; \
	register_utility_function<Func_##m_func>(#m_func, m_args)

#define FUNCBINDVR(m_func, m_args, m_category) \
	class Func_##m_func { \
	public: \
		static void call(Variant *out_ret, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) { \
			out_error_arg.error = Callable::CallError::CALL_OK; \
			*out_ret = VariantUtilityFunctions::m_func(*in_args[0], out_error_arg); \
		} \
		static void validated_call(Variant *out_ret, const Variant **in_args, int in_argcount) { \
			Callable::CallError ce; \
			*out_ret = VariantUtilityFunctions::m_func(*in_args[0], ce); \
		} \
		static void ptrcall(void *out_ret, const void **in_args, int in_argcount) { \
			Callable::CallError ce; \
			PtrToArg<Variant>::encode(VariantUtilityFunctions::m_func(PtrToArg<Variant>::convert(in_args[0]), ce), out_ret); \
		} \
		static int get_argument_count() { \
			return 1; \
		} \
		static Variant::Type get_argument_type(int in_arg) { \
			return Variant::NIL; \
		} \
		static Variant::Type get_return_type() { \
			return Variant::NIL; \
		} \
		static bool has_return_type() { \
			return true; \
		} \
		static bool is_vararg() { \
			return false; \
		} \
		static Variant::UtilityFunctionType get_type() { \
			return m_category; \
		} \
	}; \
	register_utility_function<Func_##m_func>(#m_func, m_args)

#define FUNCBINDVR2(m_func, m_args, m_category) \
	class Func_##m_func { \
	public: \
		static void call(Variant *out_ret, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) { \
			out_error_arg.error = Callable::CallError::CALL_OK; \
			*out_ret = VariantUtilityFunctions::m_func(*in_args[0], *in_args[1], out_error_arg); \
		} \
		static void validated_call(Variant *out_ret, const Variant **in_args, int in_argcount) { \
			Callable::CallError ce; \
			*out_ret = VariantUtilityFunctions::m_func(*in_args[0], *in_args[1], ce); \
		} \
		static void ptrcall(void *out_ret, const void **in_args, int in_argcount) { \
			Callable::CallError ce; \
			Variant r; \
			r = VariantUtilityFunctions::m_func(PtrToArg<Variant>::convert(in_args[0]), PtrToArg<Variant>::convert(in_args[1]), ce); \
			PtrToArg<Variant>::encode(r, out_ret); \
		} \
		static int get_argument_count() { \
			return 2; \
		} \
		static Variant::Type get_argument_type(int in_arg) { \
			return Variant::NIL; \
		} \
		static Variant::Type get_return_type() { \
			return Variant::NIL; \
		} \
		static bool has_return_type() { \
			return true; \
		} \
		static bool is_vararg() { \
			return false; \
		} \
		static Variant::UtilityFunctionType get_type() { \
			return m_category; \
		} \
	}; \
	register_utility_function<Func_##m_func>(#m_func, m_args)

#define FUNCBINDVR3(m_func, m_args, m_category) \
	class Func_##m_func { \
	public: \
		static void call(Variant *out_ret, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) { \
			out_error_arg.error = Callable::CallError::CALL_OK; \
			*out_ret = VariantUtilityFunctions::m_func(*in_args[0], *in_args[1], *in_args[2], out_error_arg); \
		} \
		static void validated_call(Variant *out_ret, const Variant **in_args, int in_argcount) { \
			Callable::CallError ce; \
			*out_ret = VariantUtilityFunctions::m_func(*in_args[0], *in_args[1], *in_args[2], ce); \
		} \
		static void ptrcall(void *out_ret, const void **in_args, int in_argcount) { \
			Callable::CallError ce; \
			Variant r; \
			r = VariantUtilityFunctions::m_func(PtrToArg<Variant>::convert(in_args[0]), PtrToArg<Variant>::convert(in_args[1]), PtrToArg<Variant>::convert(in_args[2]), ce); \
			PtrToArg<Variant>::encode(r, out_ret); \
		} \
		static int get_argument_count() { \
			return 3; \
		} \
		static Variant::Type get_argument_type(int in_arg) { \
			return Variant::NIL; \
		} \
		static Variant::Type get_return_type() { \
			return Variant::NIL; \
		} \
		static bool has_return_type() { \
			return true; \
		} \
		static bool is_vararg() { \
			return false; \
		} \
		static Variant::UtilityFunctionType get_type() { \
			return m_category; \
		} \
	}; \
	register_utility_function<Func_##m_func>(#m_func, m_args)

#define FUNCBINDVARARG(m_func, m_args, m_category) \
	class Func_##m_func { \
	public: \
		static void call(Variant *out_ret, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) { \
			out_error_arg.error = Callable::CallError::CALL_OK; \
			*out_ret = VariantUtilityFunctions::m_func(in_args, in_argcount, out_error_arg); \
		} \
		static void validated_call(Variant *out_ret, const Variant **in_args, int in_argcount) { \
			Callable::CallError c; \
			*out_ret = VariantUtilityFunctions::m_func(in_args, in_argcount, c); \
		} \
		static void ptrcall(void *out_ret, const void **in_args, int in_argcount) { \
			Vector<Variant> args; \
			for (int i = 0; i < in_argcount; i++) { \
				args.push_back(PtrToArg<Variant>::convert(in_args[i])); \
			} \
			Vector<const Variant *> argsp; \
			for (int i = 0; i < in_argcount; i++) { \
				argsp.push_back(&args[i]); \
			} \
			Variant r; \
			validated_call(&r, (const Variant **)argsp.ptr(), in_argcount); \
			PtrToArg<Variant>::encode(r, out_ret); \
		} \
		static int get_argument_count() { \
			return 2; \
		} \
		static Variant::Type get_argument_type(int in_arg) { \
			return Variant::NIL; \
		} \
		static Variant::Type get_return_type() { \
			return Variant::NIL; \
		} \
		static bool has_return_type() { \
			return true; \
		} \
		static bool is_vararg() { \
			return true; \
		} \
		static Variant::UtilityFunctionType get_type() { \
			return m_category; \
		} \
	}; \
	register_utility_function<Func_##m_func>(#m_func, m_args)

#define FUNCBINDVARARGS(m_func, m_args, m_category) \
	class Func_##m_func { \
	public: \
		static void call(Variant *out_ret, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) { \
			out_error_arg.error = Callable::CallError::CALL_OK; \
			*out_ret = VariantUtilityFunctions::m_func(in_args, in_argcount, out_error_arg); \
		} \
		static void validated_call(Variant *out_ret, const Variant **in_args, int in_argcount) { \
			Callable::CallError c; \
			*out_ret = VariantUtilityFunctions::m_func(in_args, in_argcount, c); \
		} \
		static void ptrcall(void *out_ret, const void **in_args, int in_argcount) { \
			Vector<Variant> args; \
			for (int i = 0; i < in_argcount; i++) { \
				args.push_back(PtrToArg<Variant>::convert(in_args[i])); \
			} \
			Vector<const Variant *> argsp; \
			for (int i = 0; i < in_argcount; i++) { \
				argsp.push_back(&args[i]); \
			} \
			Variant r; \
			validated_call(&r, (const Variant **)argsp.ptr(), in_argcount); \
			PtrToArg<String>::encode(r.operator String(), out_ret); \
		} \
		static int get_argument_count() { \
			return 1; \
		} \
		static Variant::Type get_argument_type(int in_arg) { \
			return Variant::NIL; \
		} \
		static Variant::Type get_return_type() { \
			return Variant::STRING; \
		} \
		static bool has_return_type() { \
			return true; \
		} \
		static bool is_vararg() { \
			return true; \
		} \
		static Variant::UtilityFunctionType get_type() { \
			return m_category; \
		} \
	}; \
	register_utility_function<Func_##m_func>(#m_func, m_args)

#define FUNCBINDVARARGV_CNAME(m_func, m_func_cname, m_args, m_category) \
	class Func_##m_func { \
	public: \
		static void call(Variant *out_ret, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) { \
			out_error_arg.error = Callable::CallError::CALL_OK; \
			VariantUtilityFunctions::m_func_cname(in_args, in_argcount, out_error_arg); \
		} \
		static void validated_call(Variant *out_ret, const Variant **in_args, int in_argcount) { \
			Callable::CallError c; \
			VariantUtilityFunctions::m_func_cname(in_args, in_argcount, c); \
		} \
		static void ptrcall(void *out_ret, const void **in_args, int in_argcount) { \
			Vector<Variant> args; \
			for (int i = 0; i < in_argcount; i++) { \
				args.push_back(PtrToArg<Variant>::convert(in_args[i])); \
			} \
			Vector<const Variant *> argsp; \
			for (int i = 0; i < in_argcount; i++) { \
				argsp.push_back(&args[i]); \
			} \
			Variant r; \
			validated_call(&r, (const Variant **)argsp.ptr(), in_argcount); \
		} \
		static int get_argument_count() { \
			return 1; \
		} \
		static Variant::Type get_argument_type(int in_arg) { \
			return Variant::NIL; \
		} \
		static Variant::Type get_return_type() { \
			return Variant::NIL; \
		} \
		static bool has_return_type() { \
			return false; \
		} \
		static bool is_vararg() { \
			return true; \
		} \
		static Variant::UtilityFunctionType get_type() { \
			return m_category; \
		} \
	}; \
	register_utility_function<Func_##m_func>(#m_func, m_args)

#define FUNCBINDVARARGV(m_func, m_args, m_category) FUNCBINDVARARGV_CNAME(m_func, m_func, m_args, m_category)

#define FUNCBIND(m_func, m_args, m_category) \
	class Func_##m_func { \
	public: \
		static void call(Variant *out_ret, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) { \
			call_helper(VariantUtilityFunctions::m_func, in_args, out_error_arg); \
		} \
		static void validated_call(Variant *out_ret, const Variant **in_args, int in_argcount) { \
			validated_call_helper(VariantUtilityFunctions::m_func, in_args); \
		} \
		static void ptrcall(void *out_ret, const void **in_args, int in_argcount) { \
			ptr_call_helper(VariantUtilityFunctions::m_func, in_args); \
		} \
		static int get_argument_count() { \
			return get_arg_count_helper(VariantUtilityFunctions::m_func); \
		} \
		static Variant::Type get_argument_type(int in_arg) { \
			return get_arg_type_helper(VariantUtilityFunctions::m_func, in_arg); \
		} \
		static Variant::Type get_return_type() { \
			return get_ret_type_helper(VariantUtilityFunctions::m_func); \
		} \
		static bool has_return_type() { \
			return false; \
		} \
		static bool is_vararg() { \
			return false; \
		} \
		static Variant::UtilityFunctionType get_type() { \
			return m_category; \
		} \
	}; \
	register_utility_function<Func_##m_func>(#m_func, m_args)

struct VariantUtilityFunctionInfo {
	void (*call_utility)(Variant *out_ret, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) = nullptr;
	Variant::ValidatedUtilityFunction validated_call_utility = nullptr;
	Variant::PTRUtilityFunction ptr_call_utility = nullptr;
	Vector<String> argnames;
	bool is_vararg = false;
	bool returns_value = false;
	int argcount = 0;
	Variant::Type (*get_arg_type)(int) = nullptr;
	Variant::Type return_type;
	Variant::UtilityFunctionType type;
};

static AHashMap<StringName, VariantUtilityFunctionInfo> utility_function_table;
static List<StringName> utility_function_name_table;

template <typename T>
static void register_utility_function(const String &in_name_arg, const Vector<String> &in_argnames) {
	String name = in_name_arg;
	if (name.begins_with("_")) {
		name = name.substr(1);
	}
	StringName sname = name;
	RETURN_IF(utility_function_table.has(sname));

	VariantUtilityFunctionInfo bfi;
	bfi.call_utility = T::call;
	bfi.validated_call_utility = T::validated_call;
	bfi.ptr_call_utility = T::ptrcall;
	bfi.is_vararg = T::is_vararg();
	bfi.argnames = in_argnames;
	bfi.argcount = T::get_argument_count();
	if (!bfi.is_vararg) {
		RETURN_IF_MSG(in_argnames.size() != bfi.argcount, vformat("Wrong number of arguments binding utility function: '%s'.", name));
	}
	bfi.get_arg_type = T::get_argument_type;
	bfi.return_type = T::get_return_type();
	bfi.type = T::get_type();
	bfi.returns_value = T::has_return_type();

	utility_function_table.insert(sname, bfi);
	utility_function_name_table.push_back(sname);
}

void Variant::_register_variant_utility_functions() {
	// Math

	FUNCBINDR(sin, sarray("angle_rad"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(cos, sarray("angle_rad"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(tan, sarray("angle_rad"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDR(sinh, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(cosh, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(tanh, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDR(asin, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(acos, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(atan, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDR(atan2, sarray("y", "x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDR(asinh, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(acosh, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(atanh, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDR(sqrt, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(fmod, sarray("x", "y"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(fposmod, sarray("x", "y"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(posmod, sarray("x", "y"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDVR(floor, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(floorf, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(floori, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDVR(ceil, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(ceilf, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(ceili, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDVR(round, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(roundf, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(roundi, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDVR(abs, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(absf, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(absi, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDVR(sign, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(signf, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(signi, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDVR2(snapped, sarray("x", "step"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(snappedf, sarray("x", "step"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(snappedi, sarray("x", "step"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDR(pow, sarray("base", "exp"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(log, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(exp, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDR(is_nan, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(is_inf, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDR(is_equal_approx, sarray("a", "b"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(is_zero_approx, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(is_finite, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDR(ease, sarray("x", "curve"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(step_decimals, sarray("x"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDVR3(lerp, sarray("from", "to", "weight"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(lerpf, sarray("from", "to", "weight"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(cubic_interpolate, sarray("from", "to", "pre", "post", "weight"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(cubic_interpolate_angle, sarray("from", "to", "pre", "post", "weight"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(cubic_interpolate_in_time, sarray("from", "to", "pre", "post", "weight", "to_t", "pre_t", "post_t"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(cubic_interpolate_angle_in_time, sarray("from", "to", "pre", "post", "weight", "to_t", "pre_t", "post_t"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(bezier_interpolate, sarray("start", "control_1", "control_2", "end", "t"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(bezier_derivative, sarray("start", "control_1", "control_2", "end", "t"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(angle_difference, sarray("from", "to"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(lerp_angle, sarray("from", "to", "weight"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(inverse_lerp, sarray("from", "to", "weight"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(remap, sarray("value", "istart", "istop", "ostart", "ostop"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDR(smoothstep, sarray("from", "to", "x"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(move_toward, sarray("from", "to", "delta"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(rotate_toward, sarray("from", "to", "delta"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDR(deg_to_rad, sarray("deg"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(rad_to_deg, sarray("rad"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(linear_to_db, sarray("lin"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(db_to_linear, sarray("db"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDVR3(wrap, sarray("value", "min", "max"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(wrapi, sarray("value", "min", "max"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(wrapf, sarray("value", "min", "max"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDVARARG(max, sarray(), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(maxi, sarray("a", "b"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(maxf, sarray("a", "b"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDVARARG(min, sarray(), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(mini, sarray("a", "b"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(minf, sarray("a", "b"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDVR3(clamp, sarray("value", "min", "max"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(clampi, sarray("value", "min", "max"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(clampf, sarray("value", "min", "max"), Variant::UTILITY_FUNC_TYPE_MATH);

	FUNCBINDR(nearest_po2, sarray("value"), Variant::UTILITY_FUNC_TYPE_MATH);
	FUNCBINDR(pingpong, sarray("value", "length"), Variant::UTILITY_FUNC_TYPE_MATH);

	// Random

	FUNCBIND(randomize, sarray(), Variant::UTILITY_FUNC_TYPE_RANDOM);
	FUNCBINDR(randi, sarray(), Variant::UTILITY_FUNC_TYPE_RANDOM);
	FUNCBINDR(randf, sarray(), Variant::UTILITY_FUNC_TYPE_RANDOM);
	FUNCBINDR(randi_range, sarray("from", "to"), Variant::UTILITY_FUNC_TYPE_RANDOM);
	FUNCBINDR(randf_range, sarray("from", "to"), Variant::UTILITY_FUNC_TYPE_RANDOM);
	FUNCBINDR(randfn, sarray("mean", "deviation"), Variant::UTILITY_FUNC_TYPE_RANDOM);
	FUNCBIND(seed, sarray("base"), Variant::UTILITY_FUNC_TYPE_RANDOM);
	FUNCBINDR(rand_from_seed, sarray("seed"), Variant::UTILITY_FUNC_TYPE_RANDOM);

	// Utility

	FUNCBINDVR(weakref, sarray("obj"), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDR(_typeof, sarray("variable"), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDR(type_convert, sarray("variant", "type"), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDVARARGS(str, sarray(), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDR(error_string, sarray("error"), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDR(type_string, sarray("type"), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDVARARGV(print, sarray(), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDVARARGV(print_rich, sarray(), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDVARARGV(printerr, sarray(), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDVARARGV(printt, sarray(), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDVARARGV(prints, sarray(), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDVARARGV(printraw, sarray(), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDVARARGV_CNAME(print_verbose, _print_verbose, sarray(), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDVARARGV(push_error, sarray(), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDVARARGV(push_warning, sarray(), Variant::UTILITY_FUNC_TYPE_GENERAL);

	FUNCBINDR(var_to_str, sarray("variable"), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDR(str_to_var, sarray("string"), Variant::UTILITY_FUNC_TYPE_GENERAL);

	FUNCBINDR(var_to_bytes, sarray("variable"), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDR(bytes_to_var, sarray("bytes"), Variant::UTILITY_FUNC_TYPE_GENERAL);

	FUNCBINDR(var_to_bytes_with_objects, sarray("variable"), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDR(bytes_to_var_with_objects, sarray("bytes"), Variant::UTILITY_FUNC_TYPE_GENERAL);

	FUNCBINDR(hash, sarray("variable"), Variant::UTILITY_FUNC_TYPE_GENERAL);

	FUNCBINDR(instance_from_id, sarray("instance_id"), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDR(is_instance_id_valid, sarray("id"), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDR(is_instance_valid, sarray("instance"), Variant::UTILITY_FUNC_TYPE_GENERAL);

	FUNCBINDR(rid_allocate_id, Vector<String>(), Variant::UTILITY_FUNC_TYPE_GENERAL);
	FUNCBINDR(rid_from_int64, sarray("base"), Variant::UTILITY_FUNC_TYPE_GENERAL);

	FUNCBINDR(is_same, sarray("a", "b"), Variant::UTILITY_FUNC_TYPE_GENERAL);
}

void Variant::_unregister_variant_utility_functions() {
	utility_function_table.clear();
	utility_function_name_table.clear();
}

void Variant::call_utility_function(const StringName &in_name_arg, Variant *out_ret, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	const VariantUtilityFunctionInfo *bfi = utility_function_table.getptr(in_name_arg);
	if (!bfi) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
		out_error_arg.argument = 0;
		out_error_arg.expected = 0;
		return;
	}

	if (unlikely(!bfi->is_vararg && in_argcount < bfi->argcount)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = bfi->argcount;
		return;
	}

	if (unlikely(!bfi->is_vararg && in_argcount > bfi->argcount)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = bfi->argcount;
		return;
	}

	bfi->call_utility(out_ret, in_args, in_argcount, out_error_arg);
}

bool Variant::has_utility_function(const StringName &in_name_arg) {
	return utility_function_table.has(in_name_arg);
}

Variant::ValidatedUtilityFunction Variant::get_validated_utility_function(const StringName &in_name_arg) {
	const VariantUtilityFunctionInfo *bfi = utility_function_table.getptr(in_name_arg);
	if (!bfi) {
		return nullptr;
	}

	return bfi->validated_call_utility;
}

Variant::PTRUtilityFunction Variant::get_ptr_utility_function(const StringName &in_name_arg) {
	const VariantUtilityFunctionInfo *bfi = utility_function_table.getptr(in_name_arg);
	if (!bfi) {
		return nullptr;
	}

	return bfi->ptr_call_utility;
}

Variant::UtilityFunctionType Variant::get_utility_function_type(const StringName &in_name_arg) {
	const VariantUtilityFunctionInfo *bfi = utility_function_table.getptr(in_name_arg);
	if (!bfi) {
		return Variant::UTILITY_FUNC_TYPE_MATH;
	}

	return bfi->type;
}

MethodInfo Variant::get_utility_function_info(const StringName &in_name_arg) {
	MethodInfo info;
	const VariantUtilityFunctionInfo *bfi = utility_function_table.getptr(in_name_arg);
	if (bfi) {
		info.name = in_name_arg;
		if (bfi->returns_value && bfi->return_type == Variant::NIL) {
			info.return_val.usage |= PROPERTY_USAGE_NIL_IS_VARIANT;
		}
		info.return_val.type = bfi->return_type;
		if (bfi->is_vararg) {
			info.flags |= METHOD_FLAG_VARARG;
		}
		for (int i = 0; i < bfi->argnames.size(); ++i) {
			PropertyInfo in_arg;
			in_arg.type = bfi->get_arg_type(i);
			in_arg.name = bfi->argnames[i];
			info.arguments.push_back(in_arg);
		}
	}
	return info;
}

int Variant::get_utility_function_argument_count(const StringName &in_name_arg) {
	const VariantUtilityFunctionInfo *bfi = utility_function_table.getptr(in_name_arg);
	if (!bfi) {
		return 0;
	}

	return bfi->argcount;
}

Variant::Type Variant::get_utility_function_argument_type(const StringName &in_name_arg, int in_arg) {
	const VariantUtilityFunctionInfo *bfi = utility_function_table.getptr(in_name_arg);
	if (!bfi) {
		return Variant::NIL;
	}

	return bfi->get_arg_type(in_arg);
}

String Variant::get_utility_function_argument_name(const StringName &in_name_arg, int in_arg) {
	const VariantUtilityFunctionInfo *bfi = utility_function_table.getptr(in_name_arg);
	if (!bfi) {
		return String();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_arg, bfi->argnames.size(), String());
	RETURN_VALUE_IF(bfi->is_vararg, String());
	return bfi->argnames[in_arg];
}

bool Variant::has_utility_function_return_value(const StringName &in_name_arg) {
	const VariantUtilityFunctionInfo *bfi = utility_function_table.getptr(in_name_arg);
	if (!bfi) {
		return false;
	}
	return bfi->returns_value;
}

Variant::Type Variant::get_utility_function_return_type(const StringName &in_name_arg) {
	const VariantUtilityFunctionInfo *bfi = utility_function_table.getptr(in_name_arg);
	if (!bfi) {
		return Variant::NIL;
	}

	return bfi->return_type;
}

bool Variant::is_utility_function_vararg(const StringName &in_name_arg) {
	const VariantUtilityFunctionInfo *bfi = utility_function_table.getptr(in_name_arg);
	if (!bfi) {
		return false;
	}

	return bfi->is_vararg;
}

uint32_t Variant::get_utility_function_hash(const StringName &in_name_arg) {
	const VariantUtilityFunctionInfo *bfi = utility_function_table.getptr(in_name_arg);
	RETURN_VALUE_IF_NULL(bfi, 0);

	uint32_t hash = hash_murmur3_one_32(bfi->is_vararg);
	hash = hash_murmur3_one_32(bfi->returns_value, hash);
	if (bfi->returns_value) {
		hash = hash_murmur3_one_32(bfi->return_type, hash);
	}
	hash = hash_murmur3_one_32(bfi->argcount, hash);
	for (int i = 0; i < bfi->argcount; i++) {
		hash = hash_murmur3_one_32(bfi->get_arg_type(i), hash);
	}

	return hash_fmix32(hash);
}

void Variant::get_utility_function_list(List<StringName> *out_functions) {
	for (const StringName &E : utility_function_name_table) {
		out_functions->push_back(E);
	}
}

int Variant::get_utility_function_count() {
	return utility_function_name_table.size();
}
