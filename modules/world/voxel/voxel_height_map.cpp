/**************************************************************************/
/*  voxel_height_map.cpp                                                  */

#include "voxel_height_map.h"

bool VoxelHeightMap::is_usable(const Ref<Image> &in_image_arg, const Vector2 &in_origin, float in_meters_per_pixel) {
	if (in_image_arg.is_null() || in_image_arg->get_format() != Image::FORMAT_RF) {
		return false;
	}
	const int w = in_image_arg->get_width();
	const int h = in_image_arg->get_height();
	return w >= 2 && h >= 2 && w <= MAX_SIDE && h <= MAX_SIDE && Math::is_finite(in_origin.x) && Math::is_finite(in_origin.y) && Math::is_finite(in_meters_per_pixel) && in_meters_per_pixel > 0.0f;
}

VoxelHeightMap::VoxelHeightMap(const Ref<Image> &in_image_arg, const Vector2 &in_origin, float in_meters_per_pixel) {
	if (!is_usable(in_image_arg, in_origin, in_meters_per_pixel)) {
		return;
	}
	width = in_image_arg->get_width();
	height = in_image_arg->get_height();
	origin = in_origin;
	pixel_meters = in_meters_per_pixel;
	const Vector<uint8_t> bytes = in_image_arg->get_data();
	heights.resize(width * height);
	memcpy(heights.ptrw(), bytes.ptr(), size_t(width) * height * sizeof(float));
}

float VoxelHeightMap::sample(float in_x_arg, float in_z) const {
	if (heights.is_empty()) {
		return Math::NaN;
	}
	const float fx = (in_x_arg - origin.x) / pixel_meters;
	const float fz = (in_z - origin.y) / pixel_meters;
	// The negated test also turns away a coordinate that is not a number.
	if (!(fx >= 0.0f && fz >= 0.0f && fx <= width - 1 && fz <= height - 1)) {
		return Math::NaN;
	}
	const int x = MIN(int(fx), width - 2);
	const int z = MIN(int(fz), height - 2);
	const float tx = fx - x;
	const float tz = fz - z;
	const float row_a = Math::lerp(at(x, z), at(x + 1, z), tx);
	const float row_b = Math::lerp(at(x, z + 1), at(x + 1, z + 1), tx);
	return Math::lerp(row_a, row_b, tz);
}
