/**************************************************************************/
/*  resource_importer_layered_texture.cpp                                 */

#include "resource_importer_layered_texture.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/io/image_loader.h"
#include "core/object/ref_counted.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/import/resource_importer_texture.h"
#include "editor/import/resource_importer_texture_settings.h"
#include "scene/resources/compressed_texture.h"

String ResourceImporterLayeredTexture::get_importer_name() const {
	switch (mode) {
		case MODE_CUBEMAP: {
			return "cubemap_texture";
		} break;
		case MODE_2D_ARRAY: {
			return "2d_array_texture";
		} break;
		case MODE_CUBEMAP_ARRAY: {
			return "cubemap_array_texture";
		} break;
		case MODE_3D: {
			return "3d_texture";
		} break;
	}

	RETURN_VALUE_AFTER_ERROR("");
}

String ResourceImporterLayeredTexture::get_visible_name() const {
	switch (mode) {
		case MODE_CUBEMAP: {
			return "Cubemap";
		} break;
		case MODE_2D_ARRAY: {
			return "Texture2DArray";
		} break;
		case MODE_CUBEMAP_ARRAY: {
			return "CubemapArray";
		} break;
		case MODE_3D: {
			return "Texture3D";
		} break;
	}

	RETURN_VALUE_AFTER_ERROR("");
}

void ResourceImporterLayeredTexture::get_recognized_extensions(List<String> *in_extensions) const {
	ImageLoader::get_recognized_extensions(in_extensions);
}

String ResourceImporterLayeredTexture::get_save_extension() const {
	switch (mode) {
		case MODE_CUBEMAP: {
			return "ccube";
		} break;
		case MODE_2D_ARRAY: {
			return "ctexarray";
		} break;
		case MODE_CUBEMAP_ARRAY: {
			return "ccubearray";
		} break;
		case MODE_3D: {
			return "ctex3d";
		} break;
	}

	RETURN_VALUE_AFTER_ERROR(String());
}

String ResourceImporterLayeredTexture::get_resource_type() const {
	switch (mode) {
		case MODE_CUBEMAP: {
			return "CompressedCubemap";
		} break;
		case MODE_2D_ARRAY: {
			return "CompressedTexture2DArray";
		} break;
		case MODE_CUBEMAP_ARRAY: {
			return "CompressedCubemapArray";
		} break;
		case MODE_3D: {
			return "CompressedTexture3D";
		} break;
	}
	RETURN_VALUE_AFTER_ERROR(String());
}

bool ResourceImporterLayeredTexture::get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	if (in_option == "compress/high_quality_mode") {
		int compress_mode = int(in_options["compress/mode"]);
		return compress_mode == COMPRESS_VRAM_COMPRESSED && bool(in_options["compress/high_quality"]);
	}
	if (in_option == "compress/lossy_quality" && in_options.has("compress/mode")) {
		return int(in_options["compress/mode"]) == COMPRESS_LOSSY;
	}
	if ((in_option == "compress/high_quality" || in_option == "compress/hdr_compression") && in_options.has("compress/mode")) {
		return int(in_options["compress/mode"]) == COMPRESS_VRAM_COMPRESSED;
	}
	if (in_option == "compress/uastc_level" || in_option == "compress/rdo_quality_loss") {
		return int(in_options["compress/mode"]) == COMPRESS_BASIS_UNIVERSAL;
	}

	return true;
}

int ResourceImporterLayeredTexture::get_preset_count() const {
	return 0;
}

String ResourceImporterLayeredTexture::get_preset_name(int in_idx_arg) const {
	return "";
}

void ResourceImporterLayeredTexture::get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset) const {
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compress/mode", PROPERTY_HINT_ENUM, "Lossless,Lossy,VRAM Compressed,VRAM Uncompressed,Basis Universal", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), 1));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "compress/high_quality", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compress/high_quality_mode", PROPERTY_HINT_ENUM, "Automatic,Max Quality,Compressed,Max Compression"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "compress/lossy_quality", PROPERTY_HINT_RANGE, "0,1,0.01"), 0.7));

	Image::BasisUniversalPackerParams basisu_params;
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compress/uastc_level", PROPERTY_HINT_ENUM, "Fastest,Faster,Medium,Slower,Slowest"), basisu_params.uastc_level));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "compress/rdo_quality_loss", PROPERTY_HINT_RANGE, "0,10,0.001,or_greater"), basisu_params.rdo_quality_loss));

	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compress/hdr_compression", PROPERTY_HINT_ENUM, "Disabled,Opaque Only,Always"), 1));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compress/channel_pack", PROPERTY_HINT_ENUM, "sRGB Friendly,Optimized,Normal Map (RG Channels)"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "mipmaps/generate"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "mipmaps/limit", PROPERTY_HINT_RANGE, "-1,256"), -1));

	if (mode == MODE_2D_ARRAY || mode == MODE_3D) {
		out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "slices/horizontal", PROPERTY_HINT_RANGE, "1,256,1"), 8));
		out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "slices/vertical", PROPERTY_HINT_RANGE, "1,256,1"), 8));
	}
	if (mode == MODE_CUBEMAP || mode == MODE_CUBEMAP_ARRAY) {
		out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "slices/arrangement", PROPERTY_HINT_ENUM, "1x6,2x3,3x2,6x1"), 1));
		if (mode == MODE_CUBEMAP_ARRAY) {
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "slices/layout", PROPERTY_HINT_ENUM, "Horizontal,Vertical"), 1));
			out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "slices/amount", PROPERTY_HINT_RANGE, "1,1024,1,or_greater"), 1));
		}
	}
}

void ResourceImporterLayeredTexture::_save_tex(Vector<Ref<Image>> in_images, const String &in_to_path, int in_compress_mode, float in_lossy, const Image::BasisUniversalPackerParams &in_basisu_params, Image::CompressMode in_vram_compression, Image::CompressProfile in_vram_compression_profile, Image::CompressSource in_csource, Image::UsedChannels used_channels, bool in_mipmaps, Image::BPTCFormat in_bptc_format) {
	Vector<Ref<Image>> mipmap_images; //for 3D

	if (mode == MODE_3D) {
		//3D saves in its own way

		for (int i = 0; i < in_images.size(); i++) {
			if (in_images.write[i]->has_mipmaps()) {
				in_images.write[i]->clear_mipmaps();
			}
		}

		if (in_mipmaps) {
			Vector<Ref<Image>> parent_images = in_images;
			//create 3D mipmaps, this is horrible, though not used very often
			int w = in_images[0]->get_width();
			int h = in_images[0]->get_height();
			int d = in_images.size();

			while (w > 1 || h > 1 || d > 1) {
				Vector<Ref<Image>> mipmaps;
				int mm_w = MAX(1, w >> 1);
				int mm_h = MAX(1, h >> 1);
				int mm_d = MAX(1, d >> 1);

				for (int i = 0; i < mm_d; i++) {
					Ref<Image> mm = Image::create_empty(mm_w, mm_h, false, in_images[0]->get_format());
					Vector3 pos;
					pos.z = float(i) * float(d) / float(mm_d) + 0.5;
					for (int x = 0; x < mm_w; x++) {
						for (int y = 0; y < mm_h; y++) {
							pos.x = float(x) * float(w) / float(mm_w) + 0.5;
							pos.y = float(y) * float(h) / float(mm_h) + 0.5;

							Vector3i posi = Vector3i(pos);
							Vector3 fract = pos - Vector3(posi);
							Vector3i posi_n = posi;
							if (posi_n.x < w - 1) {
								posi_n.x++;
							}
							if (posi_n.y < h - 1) {
								posi_n.y++;
							}
							if (posi_n.z < d - 1) {
								posi_n.z++;
							}

							Color c000 = parent_images[posi.z]->get_pixel(posi.x, posi.y);
							Color c100 = parent_images[posi.z]->get_pixel(posi_n.x, posi.y);
							Color c010 = parent_images[posi.z]->get_pixel(posi.x, posi_n.y);
							Color c110 = parent_images[posi.z]->get_pixel(posi_n.x, posi_n.y);
							Color c001 = parent_images[posi_n.z]->get_pixel(posi.x, posi.y);
							Color c101 = parent_images[posi_n.z]->get_pixel(posi_n.x, posi.y);
							Color c011 = parent_images[posi_n.z]->get_pixel(posi.x, posi_n.y);
							Color c111 = parent_images[posi_n.z]->get_pixel(posi_n.x, posi_n.y);

							Color cx00 = c000.lerp(c100, fract.x);
							Color cx01 = c001.lerp(c101, fract.x);
							Color cx10 = c010.lerp(c110, fract.x);
							Color cx11 = c011.lerp(c111, fract.x);

							Color cy0 = cx00.lerp(cx10, fract.y);
							Color cy1 = cx01.lerp(cx11, fract.y);

							Color cz = cy0.lerp(cy1, fract.z);

							mm->set_pixel(x, y, cz);
						}
					}

					mipmaps.push_back(mm);
				}

				w = mm_w;
				h = mm_h;
				d = mm_d;

				mipmap_images.append_array(mipmaps);
				parent_images = mipmaps;
			}
		}
	} else {
		for (int i = 0; i < in_images.size(); i++) {
			if (in_mipmaps) {
				in_images.write[i]->generate_mipmaps(in_csource == Image::COMPRESS_SOURCE_NORMAL);
			} else {
				in_images.write[i]->clear_mipmaps();
			}
		}
	}

	Ref<FileAccess> f = FileAccess::open(in_to_path, FileAccess::WRITE);
	f->store_8('G');
	f->store_8('S');
	f->store_8('T');
	f->store_8('L');

	f->store_32(CompressedTextureLayered::FORMAT_VERSION);
	f->store_32(in_images.size()); // For 2d layers or 3d depth.
	f->store_32(mode);
	f->store_32(0);

	f->store_32(0);
	f->store_32(mipmap_images.size()); // Adjust the amount of mipmaps.
	f->store_32(0);
	f->store_32(0);

	if ((in_compress_mode == COMPRESS_LOSSLESS || in_compress_mode == COMPRESS_LOSSY) && in_images[0]->get_format() >= Image::FORMAT_RF) {
		in_compress_mode = COMPRESS_VRAM_UNCOMPRESSED; // These can't go as lossy.
	}

	for (int i = 0; i < in_images.size(); i++) {
		ResourceImporterTexture::save_to_ctex_format(f, in_images[i], ResourceImporterTexture::CompressMode(in_compress_mode), used_channels, in_vram_compression, in_vram_compression_profile, in_lossy, in_basisu_params, in_bptc_format);
	}

	for (int i = 0; i < mipmap_images.size(); i++) {
		ResourceImporterTexture::save_to_ctex_format(f, mipmap_images[i], ResourceImporterTexture::CompressMode(in_compress_mode), used_channels, in_vram_compression, in_vram_compression_profile, in_lossy, in_basisu_params, in_bptc_format);
	}
}

Error ResourceImporterLayeredTexture::import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata) {
	int compress_mode = in_options["compress/mode"];
	float lossy = in_options["compress/lossy_quality"];
	bool high_quality = in_options["compress/high_quality"];
	int high_quality_mode = in_options["compress/high_quality_mode"];
	int hdr_compression = in_options["compress/hdr_compression"];
	bool mipmaps = in_options["mipmaps/generate"];

	int channel_pack = in_options["compress/channel_pack"];
	int hslices = (in_options.has("slices/horizontal")) ? int(in_options["slices/horizontal"]) : 0;
	int vslices = (in_options.has("slices/vertical")) ? int(in_options["slices/vertical"]) : 0;
	int arrangement = (in_options.has("slices/arrangement")) ? int(in_options["slices/arrangement"]) : 0;
	int layout = (in_options.has("slices/layout")) ? int(in_options["slices/layout"]) : 0;
	int amount = (in_options.has("slices/amount")) ? int(in_options["slices/amount"]) : 0;

	if (mode == MODE_CUBEMAP || mode == MODE_CUBEMAP_ARRAY) {
		switch (arrangement) {
			case CUBEMAP_FORMAT_1X6: {
				hslices = 1;
				vslices = 6;
			} break;
			case CUBEMAP_FORMAT_2X3: {
				hslices = 2;
				vslices = 3;
			} break;
			case CUBEMAP_FORMAT_3X2: {
				hslices = 3;
				vslices = 2;
			} break;
			case CUBEMAP_FORMAT_6X1: {
				hslices = 6;
				vslices = 1;
			} break;
		}

		if (mode == MODE_CUBEMAP_ARRAY) {
			if (layout == 0) {
				hslices *= amount;
			} else {
				vslices *= amount;
			}
		}
	}

	Ref<Image> image;
	image.instantiate();
	RETURN_IF_ERROR(ImageLoader::load_image(in_source_file, image));

	if (compress_mode == COMPRESS_VRAM_COMPRESSED) {
		//if using video ram, optimize
		if (channel_pack == 0) {
			//remove alpha if not needed, so compression is more efficient
			if (image->get_format() == Image::FORMAT_RGBA8 && image->detect_alpha() == Image::ALPHA_NONE) {
				image->convert(Image::FORMAT_RGB8);
			}
		} else if (image->get_format() < Image::FORMAT_RGBA8) {
			image->optimize_channels();
		}
	}

	Image::CompressSource csource = Image::COMPRESS_SOURCE_GENERIC;
	if (channel_pack == 0) {
		csource = Image::COMPRESS_SOURCE_SRGB;
	} else if (channel_pack == 2) {
		// force normal
		csource = Image::COMPRESS_SOURCE_NORMAL;
	}

	Image::UsedChannels used_channels = image->detect_used_channels(csource);

	Vector<Ref<Image>> slices;

	int slice_w = image->get_width() / hslices;
	int slice_h = image->get_height() / vslices;

	for (int i = 0; i < vslices; i++) {
		for (int j = 0; j < hslices; j++) {
			int x = slice_w * j;
			int y = slice_h * i;
			Ref<Image> slice = image->get_region(Rect2i(x, y, slice_w, slice_h));
			CONTINUE_IF(slice.is_null() || slice->is_empty());
			if (slice->get_width() != slice_w || slice->get_height() != slice_h) {
				slice->resize(slice_w, slice_h);
			}
			slices.push_back(slice);
		}
	}

	const Image::BasisUniversalPackerParams basisu_params = {
		in_options["compress/uastc_level"],
		in_options["compress/rdo_quality_loss"],
	};

	Array formats_imported;
	Ref<LayeredTextureImport> texture_import;
	texture_import.instantiate();
	texture_import->csource = &csource;
	texture_import->save_path = in_save_path;
	texture_import->options = in_options;
	texture_import->platform_variants = out_platform_variants;
	texture_import->image = image;
	texture_import->formats_imported = formats_imported;
	texture_import->slices = &slices;
	texture_import->compress_mode = compress_mode;
	texture_import->lossy = lossy;
	texture_import->hdr_compression = hdr_compression;
	texture_import->mipmaps = mipmaps;
	texture_import->used_channels = used_channels;
	texture_import->high_quality = high_quality;
	texture_import->compression_profile = (Image::CompressProfile)(high_quality_mode);

	texture_import->basisu_params = basisu_params;

	_check_compress_ctex(in_source_file, texture_import);
	if (out_metadata) {
		Dictionary meta;
		meta["vram_texture"] = compress_mode == COMPRESS_VRAM_COMPRESSED;
		if (formats_imported.size()) {
			meta["imported_formats"] = formats_imported;
		}
		*out_metadata = meta;
	}

	return OK;
}

const char *ResourceImporterLayeredTexture::compression_formats[] = {
	"s3tc_bptc",
	"etc2_astc",
	nullptr
};

String ResourceImporterLayeredTexture::get_import_settings_string() const {
	String s;

	int index = 0;
	while (compression_formats[index]) {
		String setting_path = "rendering/textures/vram_compression/import_" + String(compression_formats[index]);
		bool test = GET_PROJECT_SETTING(setting_path);
		if (test) {
			s += String(compression_formats[index]);
		}
		index++;
	}

	return s;
}

bool ResourceImporterLayeredTexture::are_import_settings_valid(const String &in_path, const Dictionary &in_meta) const {
	//will become invalid if formats are missing to import
	if (!in_meta.has("vram_texture")) {
		return false;
	}

	bool vram = in_meta["vram_texture"];
	if (!vram) {
		return true; //do not care about non vram
	}

	Vector<String> formats_imported;
	if (in_meta.has("imported_formats")) {
		formats_imported = in_meta["imported_formats"];
	}

	int index = 0;
	bool valid = true;
	while (compression_formats[index]) {
		String setting_path = "rendering/textures/vram_compression/import_" + String(compression_formats[index]);
		if (ProjectSettings::get_singleton()->has_setting(setting_path)) {
			bool test = GET_PROJECT_SETTING(setting_path);
			if (test) {
				if (!formats_imported.has(compression_formats[index])) {
					valid = false;
					break;
				}
			}
		} else {
			PRINT_WARNING("Setting for imported format not found: " + setting_path);
		}
		index++;
	}

	return valid;
}

ResourceImporterLayeredTexture *ResourceImporterLayeredTexture::singleton = nullptr;

ResourceImporterLayeredTexture::ResourceImporterLayeredTexture(bool in_singleton) {
	// This should only be set through the EditorNode.
	if (in_singleton) {
		singleton = this;
	}

	mode = MODE_CUBEMAP;
}

ResourceImporterLayeredTexture::~ResourceImporterLayeredTexture() {
	if (singleton == this) {
		singleton = nullptr;
	}
}

void ResourceImporterLayeredTexture::_check_compress_ctex(const String &in_source_file, Ref<LayeredTextureImport> out_texture_import) {
	String extension = get_save_extension();
	RETURN_IF_NULL(out_texture_import->csource);
	if (out_texture_import->compress_mode != COMPRESS_VRAM_COMPRESSED) {
		// Import normally.
		_save_tex(*out_texture_import->slices, out_texture_import->save_path + "." + extension, out_texture_import->compress_mode, out_texture_import->lossy, out_texture_import->basisu_params,
				Image::COMPRESS_S3TC /* IGNORED */, Image::COMPRESS_PROFILE_AUTOMATIC /* IGNORED */, *out_texture_import->csource, out_texture_import->used_channels, out_texture_import->mipmaps, Image::BPTC_DETECT);
		return;
	}
	// Must import in all formats, in order of priority (so platform chooses the best supported one. IE, etc2 over etc).
	// Android, GLES 2.x

	const bool can_s3tc_bptc = ResourceImporterTextureSettings::should_import_s3tc_bptc();
	const bool can_etc2_astc = ResourceImporterTextureSettings::should_import_etc2_astc();

	// Add list of formats imported
	if (can_s3tc_bptc) {
		out_texture_import->formats_imported.push_back("s3tc_bptc");
	}
	if (can_etc2_astc) {
		out_texture_import->formats_imported.push_back("etc2_astc");
	}

	bool can_compress_hdr = out_texture_import->hdr_compression > 0;
	RETURN_IF(out_texture_import->image.is_null());
	bool is_hdr = (out_texture_import->image->get_format() >= Image::FORMAT_RF && out_texture_import->image->get_format() <= Image::FORMAT_RGBE9995);
	RETURN_IF_NULL(out_texture_import->slices);
	// Can compress hdr, but hdr with alpha is not compressible.
	bool use_uncompressed = false;

	if (is_hdr) {
		if (out_texture_import->used_channels == Image::USED_CHANNELS_LA || out_texture_import->used_channels == Image::USED_CHANNELS_RGBA) {
			if (out_texture_import->hdr_compression == 2) {
				// The user selected to compress hdr anyway, so force an alpha-less format.
				if (out_texture_import->image->get_format() == Image::FORMAT_RGBAF) {
					for (int i = 0; i < out_texture_import->slices->size(); i++) {
						out_texture_import->slices->write[i]->convert(Image::FORMAT_RGBF);
					}

				} else if (out_texture_import->image->get_format() == Image::FORMAT_RGBAH) {
					for (int i = 0; i < out_texture_import->slices->size(); i++) {
						out_texture_import->slices->write[i]->convert(Image::FORMAT_RGBH);
					}
				}
			} else {
				can_compress_hdr = false;
			}
		}

		if (!can_compress_hdr) {
			//default to rgbe
			if (out_texture_import->image->get_format() != Image::FORMAT_RGBE9995) {
				for (int i = 0; i < out_texture_import->slices->size(); i++) {
					out_texture_import->slices->write[i]->convert(Image::FORMAT_RGBE9995);
				}
			}
			use_uncompressed = true;
		}
	}

	if (use_uncompressed) {
		_save_tex(*out_texture_import->slices, out_texture_import->save_path + "." + extension, COMPRESS_VRAM_UNCOMPRESSED, out_texture_import->lossy, out_texture_import->basisu_params,
				Image::COMPRESS_S3TC /* IGNORED */, Image::COMPRESS_PROFILE_AUTOMATIC /* IGNORED */, *out_texture_import->csource, out_texture_import->used_channels, out_texture_import->mipmaps, Image::BPTC_DETECT);
	} else {
		if (can_s3tc_bptc) {
			Image::CompressMode image_compress_mode;
			Image::BPTCFormat image_bptc_format = Image::BPTC_DETECT;
			String image_compress_format;
			if (out_texture_import->high_quality || is_hdr) {
				image_compress_mode = Image::COMPRESS_BPTC;
				image_bptc_format = out_texture_import->image->detect_signed() ? Image::BPTC_FORCE_SIGNED : Image::BPTC_FORCE_UNSIGNED;
				image_compress_format = "bptc";
			} else {
				image_compress_mode = Image::COMPRESS_S3TC;
				image_compress_format = "s3tc";
			}
			_save_tex(*out_texture_import->slices, out_texture_import->save_path + "." + image_compress_format + "." + extension, out_texture_import->compress_mode, out_texture_import->lossy, out_texture_import->basisu_params, image_compress_mode, out_texture_import->compression_profile, *out_texture_import->csource, out_texture_import->used_channels, out_texture_import->mipmaps, image_bptc_format);
			out_texture_import->platform_variants->push_back(image_compress_format);
		}

		if (can_etc2_astc) {
			Image::CompressMode image_compress_mode;
			String image_compress_format;
			if (out_texture_import->high_quality || is_hdr) {
				image_compress_mode = Image::COMPRESS_ASTC;
				image_compress_format = "astc";
			} else {
				image_compress_mode = Image::COMPRESS_ETC2;
				image_compress_format = "etc2";
			}
			_save_tex(*out_texture_import->slices, out_texture_import->save_path + "." + image_compress_format + "." + extension, out_texture_import->compress_mode, out_texture_import->lossy, out_texture_import->basisu_params, image_compress_mode, out_texture_import->compression_profile, *out_texture_import->csource, out_texture_import->used_channels, out_texture_import->mipmaps, Image::BPTC_DETECT);
			out_texture_import->platform_variants->push_back(image_compress_format);
		}
	}
}
