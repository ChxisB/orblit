/**************************************************************************/
/*  noise.cpp                                                             */

#include "noise.h"

#include "core/object/class_registry.h"

#include <cfloat> // FLT_MAX

Vector<Ref<Image>> Noise::_get_seamless_image(int in_width_arg, int in_height_arg, int in_depth, bool in_invert, bool in_in_3d_space, real_t in_blend_skirt, bool in_normalize) const {
	RETURN_VALUE_IF(in_width_arg <= 0 || in_height_arg <= 0 || in_depth <= 0, Vector<Ref<Image>>());

	int skirt_width = MAX(1, in_width_arg * in_blend_skirt);
	int skirt_height = MAX(1, in_height_arg * in_blend_skirt);
	int skirt_depth = MAX(1, in_depth * in_blend_skirt);
	int src_width = in_width_arg + skirt_width;
	int src_height = in_height_arg + skirt_height;
	int src_depth = in_depth + skirt_depth;

	Vector<Ref<Image>> src = _get_image(src_width, src_height, src_depth, in_invert, in_in_3d_space, in_normalize);
	bool grayscale = (src[0]->get_format() == Image::FORMAT_L8);

	if (grayscale) {
		return _generate_seamless_image<uint8_t>(src, in_width_arg, in_height_arg, in_depth, in_invert, in_blend_skirt);
	} else {
		return _generate_seamless_image<uint32_t>(src, in_width_arg, in_height_arg, in_depth, in_invert, in_blend_skirt);
	}
}

Ref<Image> Noise::get_seamless_image(int in_width_arg, int in_height_arg, bool in_invert, bool in_in_3d_space, real_t in_blend_skirt, bool in_normalize) const {
	Vector<Ref<Image>> images = _get_seamless_image(in_width_arg, in_height_arg, 1, in_invert, in_in_3d_space, in_blend_skirt, in_normalize);
	if (images.is_empty()) {
		return Ref<Image>();
	}
	return images[0];
}

TypedArray<Image> Noise::get_seamless_image_3d(int in_width_arg, int in_height_arg, int in_depth, bool in_invert, real_t in_blend_skirt, bool in_normalize) const {
	Vector<Ref<Image>> images = _get_seamless_image(in_width_arg, in_height_arg, in_depth, in_invert, true, in_blend_skirt, in_normalize);

	TypedArray<Image> ret;
	ret.resize(images.size());
	for (int i = 0; i < images.size(); i++) {
		ret[i] = images[i];
	}
	return ret;
}

// Template specialization for faster grayscale blending.
template <>
uint8_t Noise::_alpha_blend<uint8_t>(uint8_t in_bg, uint8_t in_fg, int in_alpha) const {
	uint16_t alpha = in_alpha + 1;
	uint16_t inv_alpha = 256 - in_alpha;

	return (uint8_t)((alpha * in_fg + inv_alpha * in_bg) >> 8);
}

Vector<Ref<Image>> Noise::_get_image(int in_width_arg, int in_height_arg, int in_depth, bool in_invert, bool in_in_3d_space, bool in_normalize) const {
	RETURN_VALUE_IF(in_width_arg <= 0 || in_height_arg <= 0 || in_depth <= 0, Vector<Ref<Image>>());

	Vector<Ref<Image>> images;
	images.resize(in_depth);

	if (in_normalize) {
		// Get all values and identify min/max values.
		LocalVector<real_t> values;
		values.resize(in_width_arg * in_height_arg * in_depth);

		real_t min_val = FLT_MAX;
		real_t max_val = -FLT_MAX;
		int idx = 0;
		for (int d = 0; d < in_depth; d++) {
			for (int y = 0; y < in_height_arg; y++) {
				for (int x = 0; x < in_width_arg; x++) {
					values[idx] = in_in_3d_space ? get_noise_3d(x, y, d) : get_noise_2d(x, y);
					if (values[idx] > max_val) {
						max_val = values[idx];
					}
					if (values[idx] < min_val) {
						min_val = values[idx];
					}
					idx++;
				}
			}
		}
		idx = 0;
		// Normalize values and write to texture.
		for (int d = 0; d < in_depth; d++) {
			Vector<uint8_t> data;
			data.resize(in_width_arg * in_height_arg);

			uint8_t *wd8 = data.ptrw();
			uint8_t ivalue;

			for (int y = 0; y < in_height_arg; y++) {
				for (int x = 0; x < in_width_arg; x++) {
					if (max_val == min_val) {
						ivalue = 0;
					} else {
						ivalue = static_cast<uint8_t>(CLAMP((values[idx] - min_val) / (max_val - min_val) * 255.f, 0, 255));
					}

					if (in_invert) {
						ivalue = 255 - ivalue;
					}

					wd8[x + y * in_width_arg] = ivalue;
					idx++;
				}
			}
			Ref<Image> img = heap_new(Image(in_width_arg, in_height_arg, false, Image::FORMAT_L8, data));
			images.write[d] = img;
		}
	} else {
		// Without normalization, the expected range of the noise function is [-1, 1].

		for (int d = 0; d < in_depth; d++) {
			Vector<uint8_t> data;
			data.resize(in_width_arg * in_height_arg);

			uint8_t *wd8 = data.ptrw();

			uint8_t ivalue;
			int idx = 0;
			for (int y = 0; y < in_height_arg; y++) {
				for (int x = 0; x < in_width_arg; x++) {
					float value = (in_in_3d_space ? get_noise_3d(x, y, d) : get_noise_2d(x, y));
					ivalue = static_cast<uint8_t>(CLAMP(value * 127.5f + 127.5f, 0.0f, 255.0f));
					wd8[idx] = in_invert ? (255 - ivalue) : ivalue;
					idx++;
				}
			}

			Ref<Image> img = heap_new(Image(in_width_arg, in_height_arg, false, Image::FORMAT_L8, data));
			images.write[d] = img;
		}
	}

	return images;
}

Ref<Image> Noise::get_image(int in_width_arg, int in_height_arg, bool in_invert, bool in_in_3d_space, bool in_normalize) const {
	Vector<Ref<Image>> images = _get_image(in_width_arg, in_height_arg, 1, in_invert, in_in_3d_space, in_normalize);
	if (images.is_empty()) {
		return Ref<Image>();
	}
	return images[0];
}

TypedArray<Image> Noise::get_image_3d(int in_width_arg, int in_height_arg, int in_depth, bool in_invert, bool in_normalize) const {
	Vector<Ref<Image>> images = _get_image(in_width_arg, in_height_arg, in_depth, in_invert, true, in_normalize);

	TypedArray<Image> ret;
	ret.resize(images.size());
	for (int i = 0; i < images.size(); i++) {
		ret[i] = images[i];
	}
	return ret;
}

void Noise::register_members() {
	// Noise functions.
	ClassRegistry::bind_method(D_METHOD("get_noise_1d", "x"), &Noise::get_noise_1d);
	ClassRegistry::bind_method(D_METHOD("get_noise_2d", "x", "y"), &Noise::get_noise_2d);
	ClassRegistry::bind_method(D_METHOD("get_noise_2dv", "v"), &Noise::get_noise_2dv);
	ClassRegistry::bind_method(D_METHOD("get_noise_3d", "x", "y", "z"), &Noise::get_noise_3d);
	ClassRegistry::bind_method(D_METHOD("get_noise_3dv", "v"), &Noise::get_noise_3dv);

	// Textures.
	ClassRegistry::bind_method(D_METHOD("get_image", "width", "height", "invert", "in_3d_space", "normalize"), &Noise::get_image, DEFVAL(false), DEFVAL(false), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("get_seamless_image", "width", "height", "invert", "in_3d_space", "skirt", "normalize"), &Noise::get_seamless_image, DEFVAL(false), DEFVAL(false), DEFVAL(0.1), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("get_image_3d", "width", "height", "depth", "invert", "normalize"), &Noise::get_image_3d, DEFVAL(false), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("get_seamless_image_3d", "width", "height", "depth", "invert", "skirt", "normalize"), &Noise::get_seamless_image_3d, DEFVAL(false), DEFVAL(0.1), DEFVAL(true));
}
