/**************************************************************************/
/*  voxel_height_map.cpp                                                  */

#include "voxel_height_map.h"

bool VoxelHeightMap::is_usable(const Ref<Image> &p_image, const Vector2 &p_origin, float p_meters_per_pixel) {
	if (p_image.is_null() || p_image->get_format() != Image::FORMAT_RF) {
		return false;
	}
	const int w = p_image->get_width();
	const int h = p_image->get_height();
	return w >= 2 && h >= 2 && w <= MAX_SIDE && h <= MAX_SIDE && Math::is_finite(p_origin.x) && Math::is_finite(p_origin.y) && Math::is_finite(p_meters_per_pixel) && p_meters_per_pixel > 0.0f;
}

VoxelHeightMap::VoxelHeightMap(const Ref<Image> &p_image, const Vector2 &p_origin, float p_meters_per_pixel) {
	if (!is_usable(p_image, p_origin, p_meters_per_pixel)) {
		return;
	}
	width = p_image->get_width();
	height = p_image->get_height();
	origin = p_origin;
	pixel_meters = p_meters_per_pixel;
	const Vector<uint8_t> bytes = p_image->get_data();
	heights.resize(width * height);
	memcpy(heights.ptrw(), bytes.ptr(), size_t(width) * height * sizeof(float));
}

float VoxelHeightMap::sample(float p_x, float p_z) const {
	if (heights.is_empty()) {
		return Math::NaN;
	}
	const float fx = (p_x - origin.x) / pixel_meters;
	const float fz = (p_z - origin.y) / pixel_meters;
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
