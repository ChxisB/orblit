/**************************************************************************/
/*  texture_loader_dds.cpp                                                */

#include "texture_loader_dds.h"

#include "dds_enums.h"

#include "core/io/file_access.h"
#include "core/io/file_access_memory.h"
#include "core/object/class_registry.h"
#include "scene/resources/image_texture.h"

DDSFormat _dxgi_to_dds_format(uint32_t in_dxgi_format) {
	switch (in_dxgi_format) {
		case DXGI_R32G32B32A32_FLOAT: {
			return DDS_RGBA32F;
		}
		case DXGI_R32G32B32_FLOAT: {
			return DDS_RGB32F;
		}
		case DXGI_R16G16B16A16_FLOAT: {
			return DDS_RGBA16F;
		}
		case DXGI_R16G16B16A16_UNORM: {
			return DDS_RGBA16;
		}
		case DXGI_R16G16B16A16_UINT: {
			return DDS_RGBA16I;
		}
		case DXGI_R32G32_FLOAT: {
			return DDS_RG32F;
		}
		case DXGI_R10G10B10A2_UNORM: {
			return DDS_RGB10A2;
		}
		case DXGI_R8G8B8A8_UNORM:
		case DXGI_R8G8B8A8_UNORM_SRGB: {
			return DDS_RGBA8;
		}
		case DXGI_R16G16_FLOAT: {
			return DDS_RG16F;
		}
		case DXGI_R16G16_UNORM: {
			return DDS_RG16;
		}
		case DXGI_R16G16_UINT: {
			return DDS_RG16I;
		}
		case DXGI_R32_FLOAT: {
			return DDS_R32F;
		}
		case DXGI_R8_UNORM: {
			return DDS_R8;
		}
		case DXGI_A8_UNORM: {
			return DDS_LUMINANCE;
		}
		case DXGI_R16_FLOAT: {
			return DDS_R16F;
		}
		case DXGI_R16_UNORM: {
			return DDS_R16;
		}
		case DXGI_R16_UINT: {
			return DDS_R16I;
		}
		case DXGI_R8G8_UNORM: {
			return DDS_RG8;
		}
		case DXGI_R9G9B9E5: {
			return DDS_RGB9E5;
		}
		case DXGI_BC1_UNORM:
		case DXGI_BC1_UNORM_SRGB: {
			return DDS_DXT1;
		}
		case DXGI_BC2_UNORM:
		case DXGI_BC2_UNORM_SRGB: {
			return DDS_DXT3;
		}
		case DXGI_BC3_UNORM:
		case DXGI_BC3_UNORM_SRGB: {
			return DDS_DXT5;
		}
		case DXGI_BC4_UNORM: {
			return DDS_ATI1;
		}
		case DXGI_BC5_UNORM: {
			return DDS_ATI2;
		}
		case DXGI_B5G6R5_UNORM: {
			return DDS_BGR565;
		}
		case DXGI_B5G5R5A1_UNORM: {
			return DDS_BGR5A1;
		}
		case DXGI_B8G8R8A8_UNORM: {
			return DDS_BGRA8;
		}
		case DXGI_BC6H_UF16: {
			return DDS_BC6U;
		}
		case DXGI_BC6H_SF16: {
			return DDS_BC6S;
		}
		case DXGI_BC7_UNORM:
		case DXGI_BC7_UNORM_SRGB: {
			return DDS_BC7;
		}
		case DXGI_B4G4R4A4_UNORM: {
			return DDS_BGRA4;
		}

		default: {
			return DDS_MAX;
		}
	}
}

static Ref<Image> _dds_load_layer(Ref<FileAccess> in_file, DDSFormat in_dds_format, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_mipmaps, uint32_t in_pitch, uint32_t in_flags_arg, Vector<uint8_t> &out_src_data, bool in_is_3d) {
	const DDSFormatInfo &info = dds_format_info[in_dds_format];

	uint32_t w = in_width_arg;
	uint32_t h = in_height_arg;

	if (info.compressed) {
		// BC compressed.
		w += w % info.divisor;
		h += h % info.divisor;

		uint32_t size = MAX(1u, (w + 3) / 4) * MAX(1u, (h + 3) / 4) * info.block_size;

		if (!in_is_3d) {
			if (w != in_width_arg) {
				PRINT_WARNING(vformat("%s: DDS width '%d' is not divisible by %d. This is not allowed as per the DDS specification, attempting to load anyway.", in_file->get_path(), in_width_arg, info.divisor));
			}
			if (h != in_height_arg) {
				PRINT_WARNING(vformat("%s: DDS height '%d' is not divisible by %d. This is not allowed as per the DDS specification, attempting to load anyway.", in_file->get_path(), in_height_arg, info.divisor));
			}

			if (in_flags_arg & DDSD_LINEARSIZE) {
				RETURN_VALUE_IF_MSG(size != in_pitch, Ref<Resource>(), "DDS header flags specify that a linear size of the top-level image is present, but the specified size does not match the expected value.");
			} else {
				RETURN_VALUE_IF_MSG(in_pitch != 0, Ref<Resource>(), "DDS header flags specify that no linear size will given for the top-level image, but a non-zero linear size value is present in the header.");
			}
		}

		for (uint32_t i = 1; i < in_mipmaps; i++) {
			w = MAX(1u, w >> 1);
			h = MAX(1u, h >> 1);

			uint32_t bsize = MAX(1u, (w + 3) / 4) * MAX(1u, (h + 3) / 4) * info.block_size;
			size += bsize;
		}

		out_src_data.resize(size);
		uint8_t *wb = out_src_data.ptrw();
		in_file->get_buffer(wb, size);

	} else {
		// Generic uncompressed.
		uint32_t size = in_width_arg * in_height_arg * info.block_size;

		for (uint32_t i = 1; i < in_mipmaps; i++) {
			w = MAX(1u, w >> 1);
			h = MAX(1u, h >> 1);
			size += w * h * info.block_size;
		}

		// Calculate the space these formats will take up after decoding.
		switch (in_dds_format) {
			case DDS_BGR5A1:
			case DDS_B2GR3A8:
			case DDS_LUMINANCE_ALPHA_4:
				size = size * 2;
				break;

			case DDS_B2GR3:
				size = size * 3;
				break;

			default:
				break;
		}

		out_src_data.resize(size);
		uint8_t *wb = out_src_data.ptrw();
		in_file->get_buffer(wb, size);

		switch (in_dds_format) {
			case DDS_BGR5A1: {
				// To RGBA8.
				int colcount = size / 4;

				for (int i = colcount - 1; i >= 0; i--) {
					int src_ofs = i * 2;
					int dst_ofs = i * 4;

					uint8_t a = wb[src_ofs + 1] & 0x80;
					uint8_t b = wb[src_ofs] & 0x1F;
					uint8_t g = (wb[src_ofs] >> 5) | ((wb[src_ofs + 1] & 0x3) << 3);
					uint8_t r = (wb[src_ofs + 1] >> 2) & 0x1F;

					wb[dst_ofs + 0] = r << 3;
					wb[dst_ofs + 1] = g << 3;
					wb[dst_ofs + 2] = b << 3;
					wb[dst_ofs + 3] = a ? 255 : 0;
				}

			} break;
			case DDS_BGRA4: {
				// To RGBA4.
				for (uint32_t i = 0; i < size; i += 2) {
					uint8_t ar = wb[i + 0];
					uint8_t gb = wb[i + 1];

					wb[i + 0] = ((ar & 0x0F) << 4) | ((gb & 0xF0) >> 4);
					wb[i + 1] = ((ar & 0xF0) >> 4) | ((gb & 0x0F) << 4);
				}

			} break;
			case DDS_B2GR3: {
				// To RGB8.
				int colcount = size / 3;

				for (int i = colcount - 1; i >= 0; i--) {
					int src_ofs = i;
					int dst_ofs = i * 3;

					uint8_t b = (wb[src_ofs] & 0x3) << 6;
					uint8_t g = (wb[src_ofs] & 0x1C) << 3;
					uint8_t r = (wb[src_ofs] & 0xE0);

					wb[dst_ofs] = r;
					wb[dst_ofs + 1] = g;
					wb[dst_ofs + 2] = b;
				}

			} break;
			case DDS_B2GR3A8: {
				// To RGBA8.
				int colcount = size / 4;

				for (int i = colcount - 1; i >= 0; i--) {
					int src_ofs = i * 2;
					int dst_ofs = i * 4;

					uint8_t b = (wb[src_ofs] & 0x3) << 6;
					uint8_t g = (wb[src_ofs] & 0x1C) << 3;
					uint8_t r = (wb[src_ofs] & 0xE0);
					uint8_t a = wb[src_ofs + 1];

					wb[dst_ofs] = r;
					wb[dst_ofs + 1] = g;
					wb[dst_ofs + 2] = b;
					wb[dst_ofs + 3] = a;
				}

			} break;
			case DDS_RGB10A2: {
				// To RGBA8.
				int colcount = size / 4;

				for (int i = 0; i < colcount; i++) {
					int ofs = i * 4;

					uint32_t w32 = uint32_t(wb[ofs + 0]) | (uint32_t(wb[ofs + 1]) << 8) | (uint32_t(wb[ofs + 2]) << 16) | (uint32_t(wb[ofs + 3]) << 24);

					// This method follows the 'standard' way of decoding 10-bit dds files,
					// which means the ones created with DirectXTex will be loaded incorrectly.
					uint8_t a = (w32 & 0xc0000000) >> 24;
					uint8_t r = (w32 & 0x3ff) >> 2;
					uint8_t g = (w32 & 0xffc00) >> 12;
					uint8_t b = (w32 & 0x3ff00000) >> 22;

					wb[ofs + 0] = r;
					wb[ofs + 1] = g;
					wb[ofs + 2] = b;
					wb[ofs + 3] = a == 0xc0 ? 255 : a; // 0xc0 should be opaque.
				}

			} break;
			case DDS_BGR10A2: {
				// To RGBA8.
				int colcount = size / 4;

				for (int i = 0; i < colcount; i++) {
					int ofs = i * 4;

					uint32_t w32 = uint32_t(wb[ofs + 0]) | (uint32_t(wb[ofs + 1]) << 8) | (uint32_t(wb[ofs + 2]) << 16) | (uint32_t(wb[ofs + 3]) << 24);

					// This method follows the 'standard' way of decoding 10-bit dds files,
					// which means the ones created with DirectXTex will be loaded incorrectly.
					uint8_t a = (w32 & 0xc0000000) >> 24;
					uint8_t r = (w32 & 0x3ff00000) >> 22;
					uint8_t g = (w32 & 0xffc00) >> 12;
					uint8_t b = (w32 & 0x3ff) >> 2;

					wb[ofs + 0] = r;
					wb[ofs + 1] = g;
					wb[ofs + 2] = b;
					wb[ofs + 3] = a == 0xc0 ? 255 : a; // 0xc0 should be opaque.
				}

			} break;

			// Channel-swapped.
			case DDS_BGRA8: {
				// To RGBA8.
				int colcount = size / 4;

				for (int i = 0; i < colcount; i++) {
					SWAP(wb[i * 4 + 0], wb[i * 4 + 2]);
				}

			} break;
			case DDS_BGR8: {
				// To RGB8.
				int colcount = size / 3;

				for (int i = 0; i < colcount; i++) {
					SWAP(wb[i * 3 + 0], wb[i * 3 + 2]);
				}

			} break;

			case DDS_RGBX8: {
				// To RGB8.
				int colcount = size / 4;

				for (int i = 0; i < colcount; i++) {
					int src_ofs = i * 4;
					int dst_ofs = i * 3;

					wb[dst_ofs + 0] = wb[src_ofs + 0];
					wb[dst_ofs + 1] = wb[src_ofs + 1];
					wb[dst_ofs + 2] = wb[src_ofs + 2];
				}

				out_src_data.resize(size * 3 / 4);

			} break;
			case DDS_BGRX8: {
				// To RGB8.
				int colcount = size / 4;

				for (int i = 0; i < colcount; i++) {
					int src_ofs = i * 4;
					int dst_ofs = i * 3;

					wb[dst_ofs + 0] = wb[src_ofs + 2];
					wb[dst_ofs + 1] = wb[src_ofs + 1];
					wb[dst_ofs + 2] = wb[src_ofs + 0];
				}

				out_src_data.resize(size * 3 / 4);

			} break;

			// Grayscale.
			case DDS_LUMINANCE_ALPHA_4: {
				// To LA8.
				int colcount = size / 2;

				for (int i = colcount - 1; i >= 0; i--) {
					int src_ofs = i;
					int dst_ofs = i * 2;

					uint8_t l = wb[src_ofs] & 0x0F;
					uint8_t a = wb[src_ofs] & 0xF0;

					wb[dst_ofs] = (l << 4) | l;
					wb[dst_ofs + 1] = a | (a >> 4);
				}

			} break;

			default: {
			}
		}
	}

	return heap_new(Image(in_width_arg, in_height_arg, in_mipmaps > 1, info.format, out_src_data));
}

static Vector<Ref<Image>> _dds_load_images(Ref<FileAccess> in_f, DDSFormat in_dds_format, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_mipmaps, uint32_t in_pitch, uint32_t in_flags_arg, uint32_t in_layer_count, bool in_is_3d) {
	Vector<uint8_t> src_data;
	Vector<Ref<Image>> images;

	if (in_is_3d) {
		uint32_t width = in_width_arg;
		uint32_t height = in_height_arg;
		uint32_t depth = in_layer_count;

		for (uint32_t mip = 0; mip < in_mipmaps; mip++) {
			for (uint32_t i = 0; i < depth; i++) {
				Ref<Image> slice = _dds_load_layer(in_f, in_dds_format, width, height, 1, in_pitch, in_flags_arg, src_data, true);
				RETURN_VALUE_IF(slice.is_null(), Vector<Ref<Image>>());
				images.push_back(slice);
			}

			width = MAX(1u, width >> 1);
			height = MAX(1u, height >> 1);
			depth = MAX(1u, depth >> 1);
		}
	} else {
		images.resize(in_layer_count);

		for (uint32_t i = 0; i < in_layer_count; i++) {
			images.write[i] = _dds_load_layer(in_f, in_dds_format, in_width_arg, in_height_arg, in_mipmaps, in_pitch, in_flags_arg, src_data, false);
			RETURN_VALUE_IF(images.write[i].is_null(), Vector<Ref<Image>>());
		}
	}

	return images;
}

static Ref<Resource> _dds_create_texture(const Vector<Ref<Image>> &in_images, uint32_t in_dds_type, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_layer_count, uint32_t in_mipmaps, Error *out_error_arg) {
	RETURN_VALUE_IF(in_images.is_empty(), Ref<Resource>());

	if ((in_dds_type & DDST_TYPE_MASK) == DDST_2D) {
		if (in_dds_type & DDST_ARRAY) {
			Ref<Texture2DArray> texture;
			texture.instantiate();
			texture->create_from_images(in_images);

			if (out_error_arg) {
				*out_error_arg = OK;
			}

			return texture;

		} else {
			if (out_error_arg) {
				*out_error_arg = OK;
			}

			return ImageTexture::create_from_image(in_images[0]);
		}

	} else if ((in_dds_type & DDST_TYPE_MASK) == DDST_CUBEMAP) {
		RETURN_VALUE_IF(in_layer_count % 6 != 0, Ref<Resource>());

		if (in_dds_type & DDST_ARRAY) {
			Ref<CubemapArray> texture;
			texture.instantiate();
			texture->create_from_images(in_images);

			if (out_error_arg) {
				*out_error_arg = OK;
			}

			return texture;

		} else {
			Ref<Cubemap> texture;
			texture.instantiate();
			texture->create_from_images(in_images);

			if (out_error_arg) {
				*out_error_arg = OK;
			}

			return texture;
		}

	} else if ((in_dds_type & DDST_TYPE_MASK) == DDST_3D) {
		Ref<ImageTexture3D> texture;
		texture.instantiate();
		texture->create(in_images[0]->get_format(), in_width_arg, in_height_arg, in_layer_count, in_mipmaps > 1, in_images);

		if (out_error_arg) {
			*out_error_arg = OK;
		}

		return texture;
	}

	return Ref<Resource>();
}

static Ref<Resource> _dds_create_texture_from_images(const Vector<Ref<Image>> &in_images, DDSFormat in_dds_format, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_mipmaps, uint32_t in_pitch, uint32_t in_flags_arg, uint32_t in_layer_count, uint32_t in_dds_type, Error *out_error_arg) {
	return _dds_create_texture(in_images, in_dds_type, in_width_arg, in_height_arg, in_layer_count, in_mipmaps, out_error_arg);
}

static Vector<Ref<Image>> _dds_load_images_from_buffer(Ref<FileAccess> in_f, DDSFormat &out_dds_format, uint32_t &out_width_arg, uint32_t &out_height_arg, uint32_t &out_mipmaps, uint32_t &out_pitch, uint32_t &out_flags_arg, uint32_t &out_layer_count, uint32_t &out_dds_type, const String &in_path = "") {
	RETURN_VALUE_IF_MSG(in_f.is_null(), Vector<Ref<Image>>(), vformat("Empty DDS texture file."));
	RETURN_VALUE_IF_MSG(!in_f->get_length(), Vector<Ref<Image>>(), vformat("Empty DDS texture file."));

	uint32_t magic = in_f->get_32();
	uint32_t hsize = in_f->get_32();
	out_flags_arg = in_f->get_32();
	out_height_arg = in_f->get_32();
	out_width_arg = in_f->get_32();
	out_pitch = in_f->get_32();
	uint32_t depth = in_f->get_32();
	out_mipmaps = in_f->get_32();

	// Skip reserved.
	for (int i = 0; i < 11; i++) {
		in_f->get_32();
	}

	// Validate.
	// We don't check DDSD_CAPS or DDSD_PIXELFORMAT, as they're mandatory when writing,
	// but non-mandatory when reading (as some writers don't set them).
	if (magic != DDS_MAGIC || hsize != 124) {
		RETURN_VALUE_AFTER_ERROR_MSG(Vector<Ref<Image>>(), vformat("Invalid or unsupported DDS texture file '%s'.", in_path));
	}

	/* uint32_t format_size = */ in_f->get_32();
	uint32_t format_flags = in_f->get_32();
	uint32_t format_fourcc = in_f->get_32();
	uint32_t format_rgb_bits = in_f->get_32();
	uint32_t format_red_mask = in_f->get_32();
	uint32_t format_green_mask = in_f->get_32();
	uint32_t format_blue_mask = in_f->get_32();
	uint32_t format_alpha_mask = in_f->get_32();

	/* uint32_t caps_1 = */ in_f->get_32();
	uint32_t caps_2 = in_f->get_32();
	/* uint32_t caps_3 = */ in_f->get_32();
	/* uint32_t caps_4 = */ in_f->get_32();

	// Skip reserved.
	in_f->get_32();

	if (in_f->get_position() < 128) {
		in_f->seek(128);
	}

	out_layer_count = 1;
	out_dds_type = DDST_2D;

	if (caps_2 & DDSC2_CUBEMAP) {
		out_dds_type = DDST_CUBEMAP;
		out_layer_count *= 6;

	} else if (caps_2 & DDSC2_VOLUME) {
		out_dds_type = DDST_3D;
		out_layer_count = depth;
	}

	out_dds_format = DDS_MAX;

	if (format_flags & DDPF_FOURCC) {
		// FourCC formats.
		switch (format_fourcc) {
			case DDFCC_DXT1: {
				out_dds_format = DDS_DXT1;
			} break;
			case DDFCC_DXT2:
			case DDFCC_DXT3: {
				out_dds_format = DDS_DXT3;
			} break;
			case DDFCC_DXT4:
			case DDFCC_DXT5: {
				out_dds_format = DDS_DXT5;
			} break;
			case DDFCC_ATI1:
			case DDFCC_BC4U: {
				out_dds_format = DDS_ATI1;
			} break;
			case DDFCC_ATI2:
			case DDFCC_BC5U:
			case DDFCC_A2XY: {
				out_dds_format = DDS_ATI2;
			} break;
			case DDFCC_RGBA16: {
				out_dds_format = DDS_RGBA16;
			} break;
			case DDFCC_R16F: {
				out_dds_format = DDS_R16F;
			} break;
			case DDFCC_RG16F: {
				out_dds_format = DDS_RG16F;
			} break;
			case DDFCC_RGBA16F: {
				out_dds_format = DDS_RGBA16F;
			} break;
			case DDFCC_R32F: {
				out_dds_format = DDS_R32F;
			} break;
			case DDFCC_RG32F: {
				out_dds_format = DDS_RG32F;
			} break;
			case DDFCC_RGBA32F: {
				out_dds_format = DDS_RGBA32F;
			} break;
			case DDFCC_DX10: {
				uint32_t dxgi_format = in_f->get_32();
				uint32_t dimension = in_f->get_32();
				/* uint32_t misc_flags_1 = */ in_f->get_32();
				uint32_t array_size = in_f->get_32();
				/* uint32_t misc_flags_2 = */ in_f->get_32();

				if (dimension == DX10D_3D) {
					out_dds_type = DDST_3D;
					out_layer_count = depth;
				}

				if (array_size > 1) {
					out_layer_count *= array_size;
					out_dds_type |= DDST_ARRAY;
				}

				out_dds_format = _dxgi_to_dds_format(dxgi_format);
			} break;

			default: {
				RETURN_VALUE_AFTER_ERROR_MSG(Vector<Ref<Image>>(), vformat("Unrecognized or unsupported FourCC in DDS '%s'.", in_path));
			}
		}

	} else if (format_flags & DDPF_RGB) {
		// Channel-bitmasked formats.
		if (format_flags & DDPF_ALPHAPIXELS) {
			// With alpha.
			if (format_rgb_bits == 32 && format_red_mask == 0xff0000 && format_green_mask == 0xff00 && format_blue_mask == 0xff && format_alpha_mask == 0xff000000) {
				out_dds_format = DDS_BGRA8;
			} else if (format_rgb_bits == 32 && format_red_mask == 0xff && format_green_mask == 0xff00 && format_blue_mask == 0xff0000 && format_alpha_mask == 0xff000000) {
				out_dds_format = DDS_RGBA8;
			} else if (format_rgb_bits == 16 && format_red_mask == 0x00007c00 && format_green_mask == 0x000003e0 && format_blue_mask == 0x0000001f && format_alpha_mask == 0x00008000) {
				out_dds_format = DDS_BGR5A1;
			} else if (format_rgb_bits == 32 && format_red_mask == 0x3ff00000 && format_green_mask == 0xffc00 && format_blue_mask == 0x3ff && format_alpha_mask == 0xc0000000) {
				out_dds_format = DDS_BGR10A2;
			} else if (format_rgb_bits == 32 && format_red_mask == 0x3ff && format_green_mask == 0xffc00 && format_blue_mask == 0x3ff00000 && format_alpha_mask == 0xc0000000) {
				out_dds_format = DDS_RGB10A2;
			} else if (format_rgb_bits == 16 && format_red_mask == 0xf00 && format_green_mask == 0xf0 && format_blue_mask == 0xf && format_alpha_mask == 0xf000) {
				out_dds_format = DDS_BGRA4;
			} else if (format_rgb_bits == 16 && format_red_mask == 0xe0 && format_green_mask == 0x1c && format_blue_mask == 0x3 && format_alpha_mask == 0xff00) {
				out_dds_format = DDS_B2GR3A8;
			}

		} else {
			// Without alpha.
			if (format_rgb_bits == 24 && format_red_mask == 0xff0000 && format_green_mask == 0xff00 && format_blue_mask == 0xff) {
				out_dds_format = DDS_BGR8;
			} else if (format_rgb_bits == 24 && format_red_mask == 0xff && format_green_mask == 0xff00 && format_blue_mask == 0xff0000) {
				out_dds_format = DDS_RGB8;
			} else if (format_rgb_bits == 16 && format_red_mask == 0x0000f800 && format_green_mask == 0x000007e0 && format_blue_mask == 0x0000001f) {
				out_dds_format = DDS_BGR565;
			} else if (format_rgb_bits == 8 && format_red_mask == 0xe0 && format_green_mask == 0x1c && format_blue_mask == 0x3) {
				out_dds_format = DDS_B2GR3;
			} else if (format_rgb_bits == 32 && format_red_mask == 0xff0000 && format_green_mask == 0xff00 && format_blue_mask == 0xff) {
				out_dds_format = DDS_BGRX8;
			} else if (format_rgb_bits == 32 && format_red_mask == 0xff && format_green_mask == 0xff00 && format_blue_mask == 0xff0000) {
				out_dds_format = DDS_RGBX8;
			} else if (format_rgb_bits == 8 && format_red_mask == 0xff && format_green_mask == 0 && format_blue_mask == 0) {
				out_dds_format = DDS_R8;
			} else if (format_rgb_bits == 16 && format_red_mask == 0xff && format_green_mask == 0xff00 && format_blue_mask == 0) {
				out_dds_format = DDS_RG8;
			}
		}

		if (format_rgb_bits == 32 && format_red_mask == 0xffff && format_green_mask == 0xffff0000) {
			out_dds_format = DDS_RG16;
		}

	} else {
		// Other formats.
		if (format_flags & DDPF_ALPHAONLY && format_rgb_bits == 8 && format_alpha_mask == 0xff) {
			// Alpha only.
			out_dds_format = DDS_LUMINANCE;
		}
	}

	// Depending on the writer, luminance formats may or may not have the DDPF_RGB or DDPF_LUMINANCE flags defined,
	// so we check for these formats after everything else failed.
	if (out_dds_format == DDS_MAX) {
		if (format_flags & DDPF_ALPHAPIXELS) {
			// With alpha.
			if (format_rgb_bits == 16 && format_red_mask == 0xff && format_alpha_mask == 0xff00) {
				out_dds_format = DDS_LUMINANCE_ALPHA;
			} else if (format_rgb_bits == 8 && format_red_mask == 0xf && format_alpha_mask == 0xf0) {
				out_dds_format = DDS_LUMINANCE_ALPHA_4;
			}

		} else {
			// Without alpha.
			if (format_rgb_bits == 8 && format_red_mask == 0xff) {
				out_dds_format = DDS_LUMINANCE;
			} else if (format_rgb_bits == 16 && format_red_mask == 0xffff) {
				out_dds_format = DDS_R16;
			}
		}
	}

	// No format detected, error.
	if (out_dds_format == DDS_MAX) {
		RETURN_VALUE_AFTER_ERROR_MSG(Vector<Ref<Image>>(), vformat("Unrecognized or unsupported color layout in DDS '%s'.", in_path));
	}

	if (!(out_flags_arg & DDSD_MIPMAPCOUNT)) {
		out_mipmaps = 1;
	}

	return _dds_load_images(in_f, out_dds_format, out_width_arg, out_height_arg, out_mipmaps, out_pitch, out_flags_arg, out_layer_count, (out_dds_type & DDST_TYPE_MASK) == DDST_3D);
}

static Ref<Resource> _dds_load_from_buffer(Ref<FileAccess> in_f, Error *out_error_arg, const String &in_path = "") {
	if (out_error_arg) {
		*out_error_arg = ERR_FILE_CORRUPT;
	}

	DDSFormat dds_format;
	uint32_t width = 0, height = 0, mipmaps = 0, pitch = 0, flags = 0, layer_count = 0, dds_type = 0;

	Vector<Ref<Image>> images = _dds_load_images_from_buffer(in_f, dds_format, width, height, mipmaps, pitch, flags, layer_count, dds_type, in_path);
	return _dds_create_texture_from_images(images, dds_format, width, height, mipmaps, pitch, flags, layer_count, dds_type, out_error_arg);
}

static Ref<Resource> _dds_load_from_file(const String &in_path, Error *out_error_arg) {
	if (out_error_arg) {
		*out_error_arg = ERR_CANT_OPEN;
	}

	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ, &err);
	if (f.is_null()) {
		return Ref<Resource>();
	}

	return _dds_load_from_buffer(f, out_error_arg, in_path);
}

Ref<Resource> ResourceFormatDDS::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	return _dds_load_from_file(in_path, out_error_arg);
}

void ResourceFormatDDS::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("dds");
}

bool ResourceFormatDDS::handles_type(const String &in_type_arg) const {
	return ClassRegistry::is_parent_class(in_type_arg, "Texture");
}

String ResourceFormatDDS::get_resource_type(const String &in_path) const {
	if (in_path.has_extension("dds")) {
		return "Texture";
	}
	return "";
}

Ref<Image> load_mem_dds(const uint8_t *in_dds, int in_size_arg) {
	RETURN_VALUE_IF_NULL(in_dds, Ref<Image>());
	RETURN_VALUE_IF(!in_size_arg, Ref<Image>());
	Ref<FileAccessMemory> memfile;
	memfile.instantiate();
	Error open_memfile_error = memfile->open_custom(in_dds, in_size_arg);
	RETURN_VALUE_IF_MSG(open_memfile_error, Ref<Image>(), "Could not create memfile for DDS image buffer.");

	DDSFormat dds_format;
	uint32_t width, height, mipmaps, pitch, flags, layer_count, dds_type;

	Vector<Ref<Image>> images = _dds_load_images_from_buffer(memfile, dds_format, width, height, mipmaps, pitch, flags, layer_count, dds_type);
	RETURN_VALUE_IF_MSG(images.is_empty(), Ref<Image>(), "Failed to load DDS image.");

	return images[0];
}

ResourceFormatDDS::ResourceFormatDDS() {
	Image::_dds_mem_loader_func = load_mem_dds;
}
