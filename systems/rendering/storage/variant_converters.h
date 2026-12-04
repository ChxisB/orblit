/**************************************************************************/
/*  variant_converters.h                                                  */

#pragma once

#include "core/error/error_macros.h"
#include "core/variant/array.h"
#include "core/variant/variant.h"

#include <initializer_list>
#include <type_traits>

template <typename T>
struct VariantConverterStd140 {
	// Generic base template for all Vector2/3/4(i) classes.
	static constexpr int Elements = T::AXIS_COUNT;

	template <typename P>
	static void convert(const T &in_v_arg, P *in_write, bool in_compact) {
		for (int i = 0; i < Elements; i++) {
			in_write[i] = in_v_arg[i];
		}
	}
};

template <>
struct VariantConverterStd140<float> {
	static constexpr int Elements = 1;

	template <typename P>
	static void convert(float in_v_arg, P *in_write, bool in_compact) {
		in_write[0] = in_v_arg;
	}
};

template <>
struct VariantConverterStd140<int32_t> {
	static constexpr int Elements = 1;

	template <typename P>
	static void convert(int32_t in_v_arg, P *in_write, bool in_compact) {
		in_write[0] = in_v_arg;
	}
};

template <>
struct VariantConverterStd140<uint32_t> {
	static constexpr int Elements = 1;

	template <typename P>
	static void convert(uint32_t in_v_arg, P *in_write, bool in_compact) {
		in_write[0] = in_v_arg;
	}
};

template <>
struct VariantConverterStd140<Basis> {
	static constexpr int Elements = 9;

	template <typename P>
	static void convert(const Basis &in_v_arg, P *in_write, bool in_compact) {
		// Basis can have compact 9 floats or std140 layout 12 floats.
		int i = 0;

		in_write[i++] = in_v_arg.rows[0][0];
		in_write[i++] = in_v_arg.rows[1][0];
		in_write[i++] = in_v_arg.rows[2][0];
		if (!in_compact) {
			in_write[i++] = 0;
		}

		in_write[i++] = in_v_arg.rows[0][1];
		in_write[i++] = in_v_arg.rows[1][1];
		in_write[i++] = in_v_arg.rows[2][1];
		if (!in_compact) {
			in_write[i++] = 0;
		}

		in_write[i++] = in_v_arg.rows[0][2];
		in_write[i++] = in_v_arg.rows[1][2];
		in_write[i++] = in_v_arg.rows[2][2];
		if (!in_compact) {
			in_write[i++] = 0;
		}
	}
};

template <>
struct VariantConverterStd140<Transform2D> {
	static constexpr int Elements = 12;

	template <typename P>
	static void convert(const Transform2D &in_v_arg, P *in_write, bool in_compact) {
		in_write[0] = in_v_arg.columns[0][0];
		in_write[1] = in_v_arg.columns[0][1];
		in_write[2] = 0;
		in_write[3] = 0;

		in_write[4] = in_v_arg.columns[1][0];
		in_write[5] = in_v_arg.columns[1][1];
		in_write[6] = 0;
		in_write[7] = 0;

		in_write[8] = in_v_arg.columns[2][0];
		in_write[9] = in_v_arg.columns[2][1];
		in_write[10] = 1;
		in_write[11] = 0;
	}
};

template <>
struct VariantConverterStd140<Transform3D> {
	static constexpr int Elements = 16;

	template <typename P>
	static void convert(const Transform3D &in_v_arg, P *in_write, bool in_compact) {
		in_write[0] = in_v_arg.basis.rows[0][0];
		in_write[1] = in_v_arg.basis.rows[1][0];
		in_write[2] = in_v_arg.basis.rows[2][0];
		in_write[3] = 0;

		in_write[4] = in_v_arg.basis.rows[0][1];
		in_write[5] = in_v_arg.basis.rows[1][1];
		in_write[6] = in_v_arg.basis.rows[2][1];
		in_write[7] = 0;

		in_write[8] = in_v_arg.basis.rows[0][2];
		in_write[9] = in_v_arg.basis.rows[1][2];
		in_write[10] = in_v_arg.basis.rows[2][2];
		in_write[11] = 0;

		in_write[12] = in_v_arg.origin.x;
		in_write[13] = in_v_arg.origin.y;
		in_write[14] = in_v_arg.origin.z;
		in_write[15] = 1;
	}
};

template <>
struct VariantConverterStd140<Projection> {
	static constexpr int Elements = 16;

	template <typename P>
	static void convert(const Projection &in_v_arg, P *in_write, bool in_compact) {
		for (int i = 0; i < 4; i++) {
			for (int j = 0; j < 4; j++) {
				in_write[i * 4 + j] = in_v_arg.columns[i][j];
			}
		}
	}
};

template <typename T, typename P>
T construct_vector(const std::initializer_list<P> &values) {
	T vector{};
	int index = 0;
	for (P v : values) {
		vector[index++] = v;
		if (index >= T::AXIS_COUNT) {
			break;
		}
	}
	return vector;
}

// Compatibility converter, tries to convert certain Variant types into a Vector2/3/4(i).

template <typename T>
T convert_to_vector(const Variant &in_variant, bool in_linear_color = false) {
	const Variant::Type type = in_variant.get_type();

	if (type == Variant::QUATERNION) {
		Quaternion quat = in_variant;
		return construct_vector<T>({ quat.x, quat.y, quat.z, quat.w });
	} else if (type == Variant::PLANE) {
		Plane p = in_variant;
		return construct_vector<T>({ p.normal.x, p.normal.y, p.normal.z, p.d });
	} else if (type == Variant::RECT2 || type == Variant::RECT2I) {
		Rect2 r = in_variant;
		return construct_vector<T>({ r.position.x, r.position.y, r.size.x, r.size.y });
	} else if (type == Variant::COLOR) {
		Color c = in_variant;
		if (in_linear_color) {
			c = c.srgb_to_linear();
		}
		return construct_vector<T>({ c.r, c.g, c.b, c.a });
	} else if (in_variant.is_array()) {
		const Array &array = in_variant;
		const int size = MIN(array.size(), T::AXIS_COUNT);
		T vector{};
		for (int i = 0; i < size; i++) {
			vector[i] = array.get(i);
		}
		return vector;
	}

	return in_variant; // Default Variant conversion, covers all Vector2/3/4(i) types.
}

inline bool is_number_array(const Array &in_array) {
	const int size = in_array.size();
	for (int i = 0; i < size; i++) {
		if (!in_array.get(i).is_num()) {
			return false;
		}
	}
	return true;
}

inline bool is_convertible_array(Variant::Type type) {
	return type == Variant::ARRAY ||
			type == Variant::PACKED_VECTOR2_ARRAY ||
			type == Variant::PACKED_VECTOR3_ARRAY ||
			type == Variant::PACKED_COLOR_ARRAY ||
			type == Variant::PACKED_VECTOR4_ARRAY;
}

template <typename, typename = void>
inline constexpr bool is_vector_type_v = false;

template <typename T>
inline constexpr bool is_vector_type_v<T, std::void_t<decltype(T::AXIS_COUNT)>> = true;

template <typename T, typename P>
void convert_item_std140(const T &in_item, P *in_write, bool in_compact = false) {
	VariantConverterStd140<T>::template convert<P>(in_item, in_write, in_compact);
}

template <typename T, typename P>
Vector<P> convert_array_std140(const Variant &in_variant, [[maybe_unused]] bool in_linear_color = false) {
	if (is_convertible_array(in_variant.get_type())) {
		// Slow path, convert Variant arrays and some packed arrays manually into primitive types.
		const Array &array = in_variant;
		if (is_number_array(array)) {
			// Already flattened and converted (or empty) array, usually coming from saved resources.
			return in_variant;
		}

		const int items = array.size();
		constexpr int elements = VariantConverterStd140<T>::Elements;

		Vector<P> result;
		result.resize(items * elements);
		P *write = result.ptrw();

		for (int i = 0; i < items; i++) {
			const Variant &item = array.get(i);
			P *offset = write + (i * elements);

			if constexpr (is_vector_type_v<T>) {
				const T &vec = convert_to_vector<T>(item, in_linear_color);
				convert_item_std140<T, P>(vec, offset, true);
			} else {
				convert_item_std140<T, P>(item.operator T(), offset, true);
			}
		}
		return result;

	} else if (in_variant.is_array()) {
		// Fast path, return the packed array directly.
		return in_variant;
	}

	// Not an array type. Usually happens with uninitialized null shader resource parameters.
	// Just return an empty array, uniforms will be default initialized later.

	return Vector<P>();
}

template <typename T, typename From, typename To>
void write_array_std140(const Vector<From> &in_values_arg, To *in_write, int in_array_size, int in_stride_arg) {
	constexpr int elements = VariantConverterStd140<T>::Elements;
	const int src_count = in_values_arg.size();
	const int dst_count = elements * in_array_size;
	const int stride_count = in_stride_arg * in_array_size;
	const From *read = in_values_arg.ptr();
	const T default_value{};

	memset(in_write, 0, sizeof(To) * stride_count);

	for (int i = 0, j = 0; i < dst_count; i += elements, j += in_stride_arg) {
		if (i + elements - 1 < src_count) {
			// Only copy full items with all elements, no partial or missing data.
			for (int e = 0; e < elements; e++) {
				ASSERT_IN_DEV_BUILD(j + e < stride_count && i + e < src_count);
				in_write[j + e] = read[i + e];
			}
		} else {
			// If not enough source data was passed in, write default values.
			convert_item_std140(default_value, in_write + j);
		}
	}
}
