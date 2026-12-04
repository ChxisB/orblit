/**************************************************************************/
/*  fbx_math.cpp                                                          */

#include "fbx_math.h"

#include "core/math/color.h"

namespace FBXMath {

Vector3 pack_vertex_index(uint32_t in_index) {
	// Two 16 bit halves, each exact in a float.
	return Vector3(real_t(in_index & 0xffff), real_t(in_index >> 16), 0.0f);
}

uint32_t unpack_vertex_index(const Vector3 &in_position) {
	const uint32_t low = uint32_t(in_position.x);
	const uint32_t high = uint32_t(in_position.y);
	return low | (high << 16);
}

void flip_uvs(Vector<Vector2> &r_uvs) {
	Vector2 *uvs = r_uvs.ptrw();
	for (int i = 0; i < r_uvs.size(); i++) {
		uvs[i].y = 1.0 - uvs[i].y;
	}
}

static void write_uv_half(float *r_floats, int in_stride, const Vector<Vector2> &in_uvs, int in_vertex_count) {
	const int count = MIN(int(in_uvs.size()), in_vertex_count);
	for (int i = 0; i < count; i++) {
		r_floats[i * in_stride] = in_uvs[i].x;
		r_floats[i * in_stride + 1] = in_uvs[i].y;
	}
}

Vector<float> pack_uv_pair(const Vector<Vector2> &in_first, const Vector<Vector2> &in_second, int in_vertex_count) {
	const int stride = in_second.is_empty() ? 2 : 4;
	Vector<float> floats;
	floats.resize(in_vertex_count * stride);
	floats.fill(0.0f);
	write_uv_half(floats.ptrw(), stride, in_first, in_vertex_count);
	if (stride == 4) {
		write_uv_half(floats.ptrw() + 2, stride, in_second, in_vertex_count);
	}
	return floats;
}

void normalize_weights(float *r_weights, int32_t *r_bones, int32_t in_used, int32_t in_slots) {
	float total = 0.0f;
	for (int32_t i = 0; i < in_used; i++) {
		total += r_weights[i];
	}
	// All zero weights stay zero.
	if (total > 0.0f) {
		for (int32_t i = 0; i < in_used; i++) {
			r_weights[i] /= total;
		}
	}
	for (int32_t i = in_used; i < in_slots; i++) {
		r_bones[i] = 0;
		r_weights[i] = 0.0f;
	}
}

void multiply_alpha(const Ref<Image> &in_image, const Ref<Image> &in_opacity, const Size2i &in_size) {
	// Pixels are read in pairs, so both images need the size of the albedo.
	in_image->convert(Image::FORMAT_RGBA8);
	in_opacity->resize(in_size.x, in_size.y, Image::INTERPOLATE_LANCZOS);
	for (int y = 0; y < in_image->get_height(); y++) {
		for (int x = 0; x < in_image->get_width(); x++) {
			Color pixel = in_image->get_pixel(x, y);
			pixel.a *= in_opacity->get_pixel(x, y).r;
			in_image->set_pixel(x, y, pixel);
		}
	}
	// The old mipmaps still hold the alpha from before.
	in_image->clear_mipmaps();
	in_image->generate_mipmaps();
}

float bitangent_sign(const Vector3 &in_normal, const Vector3 &in_tangent, const Vector3 &in_bitangent) {
	return in_normal.cross(in_tangent).dot(in_bitangent) < 0.0f ? -1.0f : 1.0f;
}

static real_t relative_distance(const Vector3 &in_first, const Vector3 &in_other) {
	return in_first.distance_to(in_other) / MAX(in_first.length(), in_other.length());
}

real_t rest_pose_difference(const Transform3D &in_first, const Transform3D &in_other) {
	real_t difference = relative_distance(in_first.origin, in_other.origin);
	for (int row = 0; row < 3; row++) {
		difference += relative_distance(in_first.basis.rows[row], in_other.basis.rows[row]);
	}
	return difference;
}

float spot_attenuation(float in_inner_angle, float in_outer_angle) {
	// A line of best fit through guessed points, plotted at
	// https://www.desmos.com/calculator/biiflubp8b. Only the point where the two
	// angles match, with infinite falloff, is exact.
	const float ratio = in_inner_angle / in_outer_angle;
	return 0.2 / (1 - ratio) - 0.1;
}

} // namespace FBXMath
