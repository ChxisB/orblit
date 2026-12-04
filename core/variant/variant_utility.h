/**************************************************************************/
/*  variant_utility.h                                                     */

#pragma once

#include "core/variant/variant.h"

struct VariantUtilityFunctions {
	// Math
	static double sin(double in_arg);
	static double cos(double in_arg);
	static double tan(double in_arg);
	static double sinh(double in_arg);
	static double cosh(double in_arg);
	static double tanh(double in_arg);
	static double asin(double in_arg);
	static double acos(double in_arg);
	static double atan(double in_arg);
	static double atan2(double in_y_arg, double in_x_arg);
	static double asinh(double in_arg);
	static double acosh(double in_arg);
	static double atanh(double in_arg);
	static double sqrt(double in_x_arg);
	static double fmod(double in_b_arg, double in_r_arg);
	static double fposmod(double in_b_arg, double in_r_arg);
	static int64_t posmod(int64_t in_b_arg, int64_t in_r_arg);
	static Variant floor(const Variant &in_x_arg, Callable::CallError &out_error_arg);
	static double floorf(double in_x_arg);
	static int64_t floori(double in_x_arg);
	static Variant ceil(const Variant &in_x_arg, Callable::CallError &out_error_arg);
	static double ceilf(double in_x_arg);
	static int64_t ceili(double in_x_arg);
	static Variant round(const Variant &in_x_arg, Callable::CallError &out_error_arg);
	static double roundf(double in_x_arg);
	static int64_t roundi(double in_x_arg);
	static Variant abs(const Variant &in_x_arg, Callable::CallError &out_error_arg);
	static double absf(double in_x_arg);
	static int64_t absi(int64_t in_x_arg);
	static Variant sign(const Variant &in_x_arg, Callable::CallError &out_error_arg);
	static double signf(double in_x_arg);
	static int64_t signi(int64_t in_x_arg);
	static double pow(double in_x_arg, double in_y_arg);
	static double log(double in_x_arg);
	static double exp(double in_x_arg);
	static bool is_nan(double in_x_arg);
	static bool is_inf(double in_x_arg);
	static bool is_equal_approx(double in_x_arg, double in_y_arg);
	static bool is_zero_approx(double in_x_arg);
	static bool is_finite(double in_x_arg);
	static double ease(double in_x_arg, double in_curve);
	static int step_decimals(double in_step_arg);
	static Variant snapped(const Variant &in_x_arg, const Variant &in_step_arg, Callable::CallError &out_error_arg);
	static double snappedf(double in_x_arg, double in_step_arg);
	static int64_t snappedi(double in_x_arg, int64_t in_step_arg);
	static Variant lerp(const Variant &in_from, const Variant &in_to, double in_weight, Callable::CallError &out_error_arg);
	static double lerpf(double in_from, double in_to, double in_weight);
	static double cubic_interpolate(double in_from, double in_to, double in_pre, double in_post, double in_weight);
	static double cubic_interpolate_angle(double in_from, double in_to, double in_pre, double in_post, double in_weight);
	static double cubic_interpolate_in_time(double in_from, double in_to, double in_pre, double in_post, double in_weight,
			double in_to_t, double in_pre_t, double in_post_t);
	static double cubic_interpolate_angle_in_time(double in_from, double in_to, double in_pre, double in_post, double in_weight,
			double in_to_t, double in_pre_t, double in_post_t);
	static double bezier_interpolate(double in_start, double in_control_1, double in_control_2, double in_end_arg, double in_t);
	static double bezier_derivative(double in_start, double in_control_1, double in_control_2, double in_end_arg, double in_t);
	static double angle_difference(double in_from, double in_to);
	static double lerp_angle(double in_from, double in_to, double in_weight);
	static double inverse_lerp(double in_from, double in_to, double in_weight);
	static double remap(double in_value, double in_istart, double in_istop, double in_ostart, double in_ostop);
	static double smoothstep(double in_from, double in_to, double in_val);
	static double move_toward(double in_from, double in_to, double in_delta_arg);
	static double rotate_toward(double in_from, double in_to, double in_delta_arg);
	static double deg_to_rad(double in_angle_deg);
	static double rad_to_deg(double in_angle_rad);
	static double linear_to_db(double in_linear);
	static double db_to_linear(double in_db);
	static Variant wrap(const Variant &in_x_arg, const Variant &in_min, const Variant &in_max, Callable::CallError &out_error_arg);
	static int64_t wrapi(int64_t in_value, int64_t in_min, int64_t in_max);
	static double wrapf(double in_value, double in_min, double in_max);
	static double pingpong(double in_value, double in_length_arg);
	static Variant max(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);
	static double maxf(double in_x_arg, double in_y_arg);
	static int64_t maxi(int64_t in_x_arg, int64_t in_y_arg);
	static Variant min(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);
	static double minf(double in_x_arg, double in_y_arg);
	static int64_t mini(int64_t in_x_arg, int64_t in_y_arg);
	static Variant clamp(const Variant &in_x_arg, const Variant &in_min, const Variant &in_max, Callable::CallError &out_error_arg);
	static double clampf(double in_x_arg, double in_min, double in_max);
	static int64_t clampi(int64_t in_x_arg, int64_t in_min, int64_t in_max);
	static int64_t nearest_po2(int64_t in_x_arg);
	// Random
	static void randomize();
	static int64_t randi();
	static double randf();
	static double randfn(double in_mean, double in_deviation);
	static int64_t randi_range(int64_t in_from, int64_t in_to);
	static double randf_range(double in_from, double in_to);
	static void seed(int64_t in_seed);
	static PackedInt64Array rand_from_seed(int64_t in_seed);
	// Utility
	static Variant weakref(const Variant &in_obj, Callable::CallError &out_error_arg);
	static int64_t _typeof(const Variant &in_obj);
	static Variant type_convert(const Variant &in_variant, const Variant::Type in_type_arg);
	static String str(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg);
	static String error_string(Error in_error_arg);
	static String type_string(Variant::Type in_type_arg);
	static void print(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg);
	static void print_rich(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg);
	static void _print_verbose(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg);
	static void printerr(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg);
	static void printt(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg);
	static void prints(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg);
	static void printraw(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg);
	static void push_error(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg);
	static void push_warning(const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg);
	static String var_to_str(const Variant &in_var_arg);
	static Variant str_to_var(const String &in_var_arg);
	static PackedByteArray var_to_bytes(const Variant &in_var_arg);
	static PackedByteArray var_to_bytes_with_objects(const Variant &in_var_arg);
	static Variant bytes_to_var(const PackedByteArray &in_arr);
	static Variant bytes_to_var_with_objects(const PackedByteArray &in_arr);
	static int64_t hash(const Variant &in_arr);
	static Object *instance_from_id(int64_t in_id_arg);
	static bool is_instance_id_valid(int64_t in_id_arg);
	static bool is_instance_valid(const Variant &in_instance);
	static uint64_t rid_allocate_id();
	static RID rid_from_int64(uint64_t in_base);
	static bool is_same(const Variant &in_a_arg, const Variant &in_b_arg);
	static String join_string(const Variant **in_args, int in_arg_count);
};
