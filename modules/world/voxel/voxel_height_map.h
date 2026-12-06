/**************************************************************************/
/*  voxel_height_map.h                                                    */

#pragma once

#include "core/containers/vector.h"
#include "core/io/image.h"
#include "core/math/vector2.h"

// Ground heights from a picture, for the generator to use in place of noise. The picture is a
// float image where each pixel holds a height in meters and NaN holds no height. Pixel (0, 0)
// sits at `origin` on the ground plane and each pixel step is `meters_per_pixel` along x and z.
// A copy of the pixels is kept, so a later change to the image does not move the ground.
class VoxelHeightMap {
public:
	// A side of 4096 pixels is 64 MiB of heights. A larger picture is refused.
	static constexpr int MAX_SIDE = 4096;

private:
	Vector<float> heights;
	int width = 0;
	int height = 0;
	Vector2 origin;
	float pixel_meters = 1.0f;

	float at(int in_x_arg, int in_y_arg) const { return heights[in_y_arg * width + in_x_arg]; }

public:
	// Empty, so every sample is NaN.
	VoxelHeightMap() = default;
	// Empty too when the image is missing, is not a float image, has a side under 2 or over
	// `MAX_SIDE`, or the origin or the pixel size is not a finite number above zero.
	VoxelHeightMap(const Ref<Image> &in_image_arg, const Vector2 &in_origin, float in_meters_per_pixel);

	static bool is_usable(const Ref<Image> &in_image_arg, const Vector2 &in_origin, float in_meters_per_pixel);

	bool is_empty() const { return heights.is_empty(); }
	// The height in meters at a ground point in meters, blended from the four pixels around it.
	// NaN outside the picture and where any of the four pixels is NaN.
	float sample(float in_x_arg, float in_z) const;
	uint64_t get_byte_count() const { return uint64_t(heights.size()) * sizeof(float); }
};
