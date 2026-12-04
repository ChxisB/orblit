/**************************************************************************/
/*  noise.h                                                               */

#pragma once

#include "core/io/image.h"
#include "core/variant/typed_array.h"

class Noise : public Resource {
	ORBLIT_CLASS(Noise, Resource);

	// Helper struct for get_seamless_image(). See comments in .cpp for usage.
	template <typename T>
	struct img_buff {
		T *img = nullptr;
		int width; // Array dimensions & default modulo for image.
		int height;
		int offset_x; // Offset index location on image (wrapped by specified modulo).
		int offset_y;
		int alt_width; // Alternate module for image.
		int alt_height;

		enum ALT_MODULO {
			DEFAULT = 0,
			ALT_X,
			ALT_Y,
			ALT_XY
		};

		// Multi-dimensional array indexer (e.g. img[x][y]) that supports multiple modulos.
		T &operator()(int x, int y, ALT_MODULO mode = DEFAULT) {
			switch (mode) {
				case ALT_XY:
					return img[(x + offset_x) % alt_width + ((y + offset_y) % alt_height) * width];
				case ALT_X:
					return img[(x + offset_x) % alt_width + ((y + offset_y) % height) * width];
				case ALT_Y:
					return img[(x + offset_x) % width + ((y + offset_y) % alt_height) * width];
				default:
					return img[(x + offset_x) % width + ((y + offset_y) % height) * width];
			}
		}
	};

	union l2c {
		uint32_t l;
		uint8_t c[4];
		struct {
			uint8_t r;
			uint8_t g;
			uint8_t b;
			uint8_t a;
		};
	};

	template <typename T>
	Vector<Ref<Image>> _generate_seamless_image(Vector<Ref<Image>> in_src, int in_width_arg, int in_height_arg, int in_depth, bool in_invert, real_t in_blend_skirt) const {
		/*
		To make a seamless image, we swap the quadrants so the edges are perfect matches.
		We initially get a 10% larger image so we have an overlap we can use to blend over the seams.

		Noise::img_buff::operator() acts as a multi-dimensional array indexer.
		It does the array math, translates between the flipped and non-flipped quadrants, and manages offsets and modulos.

		Here is how the larger source image and final output image map to each other:

		Output size = in_width_arg*in_height_arg	Source w/ extra 10% skirt `s` size = src_width*src_height
		Q1   Q2							Q4	Q3 s1
		Q3   Q4							Q2	Q1 s2
										s5	s4 s3

		All of the loops use output coordinates, so Output:Q1 == Source:Q1
		Ex: Output(half_width, half_height) [the midpoint, corner of Q1/Q4] =>
		on Source it's translated to
		corner of Q1/s3 unless the ALT_XY modulo moves it to Q4
		*/
		RETURN_VALUE_IF(in_blend_skirt < 0, Vector<Ref<Image>>());

		int skirt_width = MAX(1, in_width_arg * in_blend_skirt);
		int skirt_height = MAX(1, in_height_arg * in_blend_skirt);
		int src_width = in_width_arg + skirt_width;
		int src_height = in_height_arg + skirt_height;
		int half_width = in_width_arg * 0.5;
		int half_height = in_height_arg * 0.5;
		int skirt_edge_x = half_width + skirt_width;
		int skirt_edge_y = half_height + skirt_height;

		Image::Format format = in_src[0]->get_format();
		int pixel_size = Image::get_format_pixel_size(format);

		Vector<Ref<Image>> images;
		images.resize(in_src.size());

		// First blend across x and y for all slices.
		for (int d = 0; d < images.size(); d++) {
			Vector<uint8_t> dest;
			dest.resize(in_width_arg * in_height_arg * pixel_size);

			img_buff<T> rd_src = {
				(T *)in_src[d]->get_data().ptr(),
				src_width, src_height,
				half_width, half_height,
				in_width_arg, in_height_arg
			};

			// `wr` is setup for straight x/y coordinate array access.
			img_buff<T> wr = {
				(T *)dest.ptrw(),
				in_width_arg, in_height_arg,
				0, 0, 0, 0
			};
			// `rd_dest` is a readable pointer to `wr`, i.e. what has already been written to the output buffer.
			img_buff<T> rd_dest = {
				(T *)dest.ptr(),
				in_width_arg, in_height_arg,
				0, 0, 0, 0
			};

			// Swap the quadrants to make edges seamless.
			for (int y = 0; y < in_height_arg; y++) {
				for (int x = 0; x < in_width_arg; x++) {
					// rd_src has a half offset and the shorter modulo ignores the skirt.
					// It reads and writes in Q1-4 order (see map above), skipping the skirt.
					wr(x, y) = rd_src(x, y, img_buff<T>::ALT_XY);
				}
			}

			// Blend the vertical skirt over the middle seam.
			for (int x = half_width; x < skirt_edge_x; x++) {
				int alpha = 255 * (1 - Math::smoothstep(0.1f, 0.9f, float(x - half_width) / float(skirt_width)));
				for (int y = 0; y < in_height_arg; y++) {
					// Skip the center square
					if (y == half_height) {
						y = skirt_edge_y - 1;
					} else {
						// Starts reading at s2, ALT_Y skips s3, and continues with s1.
						wr(x, y) = _alpha_blend<T>(rd_dest(x, y), rd_src(x, y, img_buff<T>::ALT_Y), alpha);
					}
				}
			}

			// Blend the horizontal skirt over the middle seam.
			for (int y = half_height; y < skirt_edge_y; y++) {
				int alpha = 255 * (1 - Math::smoothstep(0.1f, 0.9f, float(y - half_height) / float(skirt_height)));
				for (int x = 0; x < in_width_arg; x++) {
					// Skip the center square
					if (x == half_width) {
						x = skirt_edge_x - 1;
					} else {
						// Starts reading at s4, skips s3, continues with s5.
						wr(x, y) = _alpha_blend<T>(rd_dest(x, y), rd_src(x, y, img_buff<T>::ALT_X), alpha);
					}
				}
			}

			// Fill in the center square. Wr starts at the top left of Q4, which is the equivalent of the top left of s3, unless a modulo is used.
			for (int y = half_height; y < skirt_edge_y; y++) {
				for (int x = half_width; x < skirt_edge_x; x++) {
					int xpos = 255 * (1 - Math::smoothstep(0.1f, 0.9f, float(x - half_width) / float(skirt_width)));
					int ypos = 255 * (1 - Math::smoothstep(0.1f, 0.9f, float(y - half_height) / float(skirt_height)));

					// Blend s3(Q1) onto s5(Q2) for the top half.
					T top_blend = _alpha_blend<T>(rd_src(x, y, img_buff<T>::ALT_X), rd_src(x, y, img_buff<T>::DEFAULT), xpos);
					// Blend s1(Q3) onto Q4 for the bottom half.
					T bottom_blend = _alpha_blend<T>(rd_src(x, y, img_buff<T>::ALT_XY), rd_src(x, y, img_buff<T>::ALT_Y), xpos);
					// Blend the top half onto the bottom half.
					wr(x, y) = _alpha_blend<T>(bottom_blend, top_blend, ypos);
				}
			}
			Ref<Image> image = heap_new(Image(in_width_arg, in_height_arg, false, format, dest));
			in_src.write[d].unref();
			images.write[d] = image;
		}

		// Now blend across z.
		if (in_depth > 1) {
			int skirt_depth = MAX(1, in_depth * in_blend_skirt);
			int half_depth = in_depth * 0.5;
			int skirt_edge_z = half_depth + skirt_depth;

			// Swap halves on depth.
			for (int i = 0; i < half_depth; i++) {
				Ref<Image> img = images[i];
				images.write[i] = images[i + half_depth];
				images.write[i + half_depth] = img;
			}

			Vector<Ref<Image>> new_images = images;
			new_images.resize(in_depth);

			// Scale seamless generation to third dimension.
			for (int z = half_depth; z < skirt_edge_z; z++) {
				int alpha = 255 * (1 - Math::smoothstep(0.1f, 0.9f, float(z - half_depth) / float(skirt_depth)));

				Vector<uint8_t> img = images[z % in_depth]->get_data();
				Vector<uint8_t> skirt = images[(z - half_depth) + in_depth]->get_data();

				Vector<uint8_t> dest;
				dest.resize(images[0]->get_width() * images[0]->get_height() * Image::get_format_pixel_size(images[0]->get_format()));

				for (int i = 0; i < img.size(); i++) {
					uint8_t fg, bg, out;

					fg = skirt[i];
					bg = img[i];

					uint16_t a = alpha + 1;
					uint16_t inv_a = 256 - alpha;

					out = (uint8_t)((a * fg + inv_a * bg) >> 8);

					dest.write[i] = out;
				}

				Ref<Image> new_image = heap_new(Image(images[0]->get_width(), images[0]->get_height(), false, images[0]->get_format(), dest));
				new_images.write[z % in_depth] = new_image;
			}
			return new_images;
		}
		return images;
	}

	template <typename T>
	T _alpha_blend(T in_bg, T in_fg, int in_alpha) const {
		l2c fg, bg, out;

		fg.l = in_fg;
		bg.l = in_bg;

		uint16_t alpha;
		uint16_t inv_alpha;

		// If no alpha argument specified, use the alpha channel in the color
		if (in_alpha == -1) {
			alpha = fg.c[3] + 1;
			inv_alpha = 256 - fg.c[3];
		} else {
			alpha = in_alpha + 1;
			inv_alpha = 256 - in_alpha;
		}

		out.c[0] = (uint8_t)((alpha * fg.c[0] + inv_alpha * bg.c[0]) >> 8);
		out.c[1] = (uint8_t)((alpha * fg.c[1] + inv_alpha * bg.c[1]) >> 8);
		out.c[2] = (uint8_t)((alpha * fg.c[2] + inv_alpha * bg.c[2]) >> 8);
		out.c[3] = 0xFF;

		return out.l;
	}

protected:
	static void register_members();

public:
	// Virtual destructor so we can delete any Noise derived object when referenced as a Noise*.
	virtual ~Noise() {}

	virtual real_t get_noise_1d(real_t in_x_arg) const = 0;

	virtual real_t get_noise_2dv(Vector2 in_v_arg) const = 0;
	virtual real_t get_noise_2d(real_t in_x_arg, real_t in_y_arg) const = 0;

	virtual real_t get_noise_3dv(Vector3 in_v_arg) const = 0;
	virtual real_t get_noise_3d(real_t in_x_arg, real_t in_y_arg, real_t in_z) const = 0;

	Vector<Ref<Image>> _get_image(int in_width_arg, int in_height_arg, int in_depth, bool in_invert = false, bool in_in_3d_space = false, bool in_normalize = true) const;
	virtual Ref<Image> get_image(int in_width_arg, int in_height_arg, bool in_invert = false, bool in_in_3d_space = false, bool in_normalize = true) const;
	virtual TypedArray<Image> get_image_3d(int in_width_arg, int in_height_arg, int in_depth, bool in_invert = false, bool in_normalize = true) const;

	Vector<Ref<Image>> _get_seamless_image(int in_width_arg, int in_height_arg, int in_depth, bool in_invert = false, bool in_in_3d_space = false, real_t in_blend_skirt = 0.1, bool in_normalize = true) const;
	virtual Ref<Image> get_seamless_image(int in_width_arg, int in_height_arg, bool in_invert = false, bool in_in_3d_space = false, real_t in_blend_skirt = 0.1, bool in_normalize = true) const;
	virtual TypedArray<Image> get_seamless_image_3d(int in_width_arg, int in_height_arg, int in_depth, bool in_invert = false, real_t in_blend_skirt = 0.1, bool in_normalize = true) const;
};
