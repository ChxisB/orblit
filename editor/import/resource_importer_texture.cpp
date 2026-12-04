/**************************************************************************/
/*  resource_importer_texture.cpp                                         */

#include "resource_importer_texture.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/image_loader.h"
#include "core/os/os.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/import/resource_importer_texture_settings.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/compressed_texture.h"

void ResourceImporterTexture::_texture_reimport_roughness(const Ref<CompressedTexture2D> &in_tex, const String &in_normal_path, RenderingSystemEnums::TextureDetectRoughnessChannel in_channel) {
	RETURN_IF(in_tex.is_null());

	MutexLock lock(singleton->mutex);
	StringName path = in_tex->get_path();

	if (!singleton->make_flags.has(path)) {
		singleton->make_flags[path] = MakeInfo();
	}

	singleton->make_flags[path].flags |= MAKE_ROUGHNESS_FLAG;
	singleton->make_flags[path].channel_for_roughness = in_channel;
	singleton->make_flags[path].normal_path_for_roughness = in_normal_path;
}

void ResourceImporterTexture::_texture_reimport_3d(const Ref<CompressedTexture2D> &in_tex) {
	RETURN_IF(in_tex.is_null());

	MutexLock lock(singleton->mutex);
	StringName path = in_tex->get_path();

	if (!singleton->make_flags.has(path)) {
		singleton->make_flags[path] = MakeInfo();
	}

	singleton->make_flags[path].flags |= MAKE_3D_FLAG;
}

void ResourceImporterTexture::_texture_reimport_normal(const Ref<CompressedTexture2D> &in_tex) {
	RETURN_IF(in_tex.is_null());

	MutexLock lock(singleton->mutex);
	StringName path = in_tex->get_path();

	if (!singleton->make_flags.has(path)) {
		singleton->make_flags[path] = MakeInfo();
	}

	singleton->make_flags[path].flags |= MAKE_NORMAL_FLAG;
}

void ResourceImporterTexture::update_imports() {
	if (EditorFileSystem::get_singleton()->is_scanning() || EditorFileSystem::get_singleton()->is_importing()) {
		return; // Don't update when EditorFileSystem is doing something else.
	}

	MutexLock lock(mutex);
	Vector<String> to_reimport;

	if (make_flags.is_empty()) {
		return;
	}

	for (const KeyValue<StringName, MakeInfo> &E : make_flags) {
		Ref<ConfigFile> cf;
		cf.instantiate();
		String src_path = String(E.key) + ".import";

		Error err = cf->load(src_path);
		CONTINUE_IF(err != OK);

		bool changed = false;

		if (E.value.flags & MAKE_NORMAL_FLAG && int(cf->get_value("params", "compress/normal_map")) == 0) {
			print_line(
					vformat(TTR("%s: Texture detected as used as a normal map in 3D. Enabling red-green texture compression to reduce memory usage (blue channel is discarded)."),
							String(E.key)));

			cf->set_value("params", "compress/normal_map", 1);
			changed = true;
		}

		if (E.value.flags & MAKE_ROUGHNESS_FLAG && int(cf->get_value("params", "roughness/mode")) == 0) {
			print_line(
					vformat(TTR("%s: Texture detected as used as a roughness map in 3D. Enabling roughness limiter based on the detected associated normal map at %s."),
							String(E.key), E.value.normal_path_for_roughness));

			cf->set_value("params", "roughness/mode", E.value.channel_for_roughness + 2);
			cf->set_value("params", "roughness/src_normal", E.value.normal_path_for_roughness);
			changed = true;
		}

		if (E.value.flags & MAKE_3D_FLAG && bool(cf->get_value("params", "detect_3d/compress_to"))) {
			const int compress_to = cf->get_value("params", "detect_3d/compress_to");

			// 3D detected, disable the callback.
			cf->set_value("params", "detect_3d/compress_to", 0);

			String compress_string;
			if (compress_to == 1) {
				// In practice, either (or both) of these values will always be `true`,
				// since every platform has a preferred texture format.
				const bool import_s3tc_bptc = GET_PROJECT_SETTING("rendering/textures/vram_compression/import_s3tc_bptc") || OS::get_singleton()->get_preferred_texture_format() == OS::PREFERRED_TEXTURE_FORMAT_S3TC_BPTC;
				const bool import_etc2_astc = GET_PROJECT_SETTING("rendering/textures/vram_compression/import_etc2_astc") || OS::get_singleton()->get_preferred_texture_format() == OS::PREFERRED_TEXTURE_FORMAT_ETC2_ASTC;

				compress_string = "VRAM Compressed";
				if (bool(cf->get_value("params", "compress/high_quality"))) {
					if (import_s3tc_bptc && import_etc2_astc) {
						compress_string += " (BPTC/ASTC)";
					} else if (import_s3tc_bptc) {
						compress_string += " (BPTC)";
					} else if (import_etc2_astc) {
						compress_string += " (ASTC)";
					}
				} else {
					if (import_s3tc_bptc && import_etc2_astc) {
						compress_string += " (S3TC/ETC2)";
					} else if (import_s3tc_bptc) {
						compress_string += " (S3TC)";
					} else if (import_etc2_astc) {
						compress_string += " (ETC2)";
					}
				}

				cf->set_value("params", "compress/mode", COMPRESS_VRAM_COMPRESSED);

			} else if (compress_to == 2) {
				cf->set_value("params", "compress/mode", COMPRESS_BASIS_UNIVERSAL);
				compress_string = "Basis Universal";
			}

			print_line(
					vformat(TTR("%s: Texture detected as used in 3D. Enabling mipmap generation and setting the texture compression mode to %s."),
							String(E.key), compress_string));

			cf->set_value("params", "mipmaps/generate", true);
			changed = true;
		}

		if (changed) {
			cf->save(src_path);
			to_reimport.push_back(E.key);
		}
	}

	make_flags.clear();

	if (!to_reimport.is_empty()) {
		EditorFileSystem::get_singleton()->reimport_files(to_reimport);
	}
}

String ResourceImporterTexture::get_importer_name() const {
	return "texture";
}

String ResourceImporterTexture::get_visible_name() const {
	return "Texture2D";
}

void ResourceImporterTexture::get_recognized_extensions(List<String> *in_extensions) const {
	ImageLoader::get_recognized_extensions(in_extensions);
}

String ResourceImporterTexture::get_save_extension() const {
	return "ctex";
}

String ResourceImporterTexture::get_resource_type() const {
	return "CompressedTexture2D";
}

bool ResourceImporterTexture::get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	if (in_option == "compress/high_quality_mode") {
		int compress_mode = int(in_options["compress/mode"]);
		return compress_mode == COMPRESS_VRAM_COMPRESSED && bool(in_options["compress/high_quality"]);

	} else if (in_option == "compress/high_quality" || in_option == "compress/hdr_compression") {
		int compress_mode = int(in_options["compress/mode"]);
		if (compress_mode != COMPRESS_VRAM_COMPRESSED) {
			return false;
		}

	} else if (in_option == "compress/lossy_quality") {
		int compress_mode = int(in_options["compress/mode"]);
		if (compress_mode != COMPRESS_LOSSY) {
			return false;
		}

	} else if (in_option == "compress/hdr_mode") {
		int compress_mode = int(in_options["compress/mode"]);
		if (compress_mode < COMPRESS_VRAM_COMPRESSED) {
			return false;
		}

	} else if (in_option == "compress/normal_map") {
		int compress_mode = int(in_options["compress/mode"]);
		if (compress_mode == COMPRESS_LOSSLESS) {
			return false;
		}

	} else if (in_option == "mipmaps/limit") {
		return in_options["mipmaps/generate"];

	} else if (in_option == "compress/uastc_level" || in_option == "compress/rdo_quality_loss") {
		return int(in_options["compress/mode"]) == COMPRESS_BASIS_UNIVERSAL;

	} else if (in_option == "mipmaps/preserve_alpha_test_coverage") {
		return in_options["mipmaps/generate"];

	} else if (in_option == "mipmaps/alpha_test_threshold") {
		return in_options["mipmaps/generate"] && in_options["mipmaps/preserve_alpha_test_coverage"];
	}

	return true;
}

int ResourceImporterTexture::get_preset_count() const {
	return 3;
}

String ResourceImporterTexture::get_preset_name(int in_idx_arg) const {
	static const char *preset_names[] = {
		TTRC("2D/3D (Auto-Detect)"),
		TTRC("2D"),
		TTRC("3D"),
	};

	return TTR(preset_names[in_idx_arg]);
}

void ResourceImporterTexture::get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset) const {
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compress/mode", PROPERTY_HINT_ENUM, "Lossless,Lossy,VRAM Compressed,VRAM Uncompressed,Basis Universal", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), in_preset == PRESET_3D ? 2 : 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "compress/high_quality", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compress/high_quality_mode", PROPERTY_HINT_ENUM, "Automatic,Max Quality,Compressed,Max Compression"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "compress/lossy_quality", PROPERTY_HINT_RANGE, "0,1,0.01"), 0.7));

	Image::BasisUniversalPackerParams basisu_params;
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compress/uastc_level", PROPERTY_HINT_ENUM, "Fastest,Faster,Medium,Slower,Slowest"), basisu_params.uastc_level));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "compress/rdo_quality_loss", PROPERTY_HINT_RANGE, "0,10,0.001,or_greater"), basisu_params.rdo_quality_loss));

	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compress/hdr_compression", PROPERTY_HINT_ENUM, "Disabled,Opaque Only,Always"), 1));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compress/normal_map", PROPERTY_HINT_ENUM, "Detect,Enable,Disabled"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "compress/channel_pack", PROPERTY_HINT_ENUM, "sRGB Friendly,Optimized"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "mipmaps/generate", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), (in_preset == PRESET_3D ? true : false)));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "mipmaps/limit", PROPERTY_HINT_RANGE, "-1,256"), -1));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "mipmaps/preserve_alpha_test_coverage", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "mipmaps/alpha_test_threshold", PROPERTY_HINT_RANGE, "0.01,0.99,0.01"), 0.5));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "roughness/mode", PROPERTY_HINT_ENUM, "Detect,Disabled,Red,Green,Blue,Alpha,Gray"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::STRING, "roughness/src_normal", PROPERTY_HINT_FILE, "*.bmp,*.dds,*.exr,*.jpeg,*.jpg,*.hdr,*.png,*.svg,*.tga,*.webp"), ""));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "process/channel_remap/red", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Inverted Red,Inverted Green,Inverted Blue,Inverted Alpha,Unused,Zero,One"), 0));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "process/channel_remap/green", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Inverted Red,Inverted Green,Inverted Blue,Inverted Alpha,Unused,Zero,One"), 1));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "process/channel_remap/blue", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Inverted Red,Inverted Green,Inverted Blue,Inverted Alpha,Unused,Zero,One"), 2));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "process/channel_remap/alpha", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Inverted Red,Inverted Green,Inverted Blue,Inverted Alpha,Unused,Zero,One"), 3));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "process/fix_alpha_border"), in_preset != PRESET_3D));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "process/premult_alpha"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "process/hdr_as_srgb"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "process/hdr_clamp_exposure"), false));

	// Maximum bound is the highest allowed value for lossy compression (the lowest common denominator).
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "process/size_limit", PROPERTY_HINT_RANGE, "0,16383,1"), 0));

	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "detect_3d/compress_to", PROPERTY_HINT_ENUM, "Disabled,VRAM Compressed,Basis Universal"), (in_preset == PRESET_DETECT) ? 1 : 0));

	// Do path based customization only if a path was passed.
	if (in_path.is_empty() || in_path.get_extension() == "svg") {
		out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "svg/scale", PROPERTY_HINT_RANGE, "0.001,100,0.001"), 1.0));

		// Editor use only, applies to SVG.
		out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "editor/scale_with_editor_scale"), false));
		out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "editor/convert_colors_with_editor_theme"), false));
	}
}

void ResourceImporterTexture::save_to_ctex_format(Ref<FileAccess> f, const Ref<Image> &in_image_arg, CompressMode in_compress_mode, Image::UsedChannels in_channels_arg, Image::CompressMode in_compress_format, Image::CompressProfile in_compress_profile, float in_lossy_quality, const Image::BasisUniversalPackerParams &in_basisu_params, Image::BPTCFormat in_bptc_format) {
	switch (in_compress_mode) {
		case COMPRESS_LOSSLESS: {
			bool lossless_force_png = GET_PROJECT_SETTING("rendering/textures/lossless_compression/force_png") || !Image::_webp_mem_loader_func; // WebP module disabled or png is forced.
			bool use_webp = !lossless_force_png && in_image_arg->get_width() <= 16383 && in_image_arg->get_height() <= 16383; // WebP has a size limit.

			f->store_32(use_webp ? CompressedTexture2D::DATA_FORMAT_WEBP : CompressedTexture2D::DATA_FORMAT_PNG);
			f->store_16(in_image_arg->get_width());
			f->store_16(in_image_arg->get_height());
			f->store_32(in_image_arg->get_mipmap_count());
			f->store_32(in_image_arg->get_format());

			for (int i = 0; i < in_image_arg->get_mipmap_count() + 1; i++) {
				Vector<uint8_t> data;
				if (use_webp) {
					data = Image::webp_lossless_packer(i ? in_image_arg->get_image_from_mipmap(i) : in_image_arg);
				} else {
					data = Image::png_packer(i ? in_image_arg->get_image_from_mipmap(i) : in_image_arg);
				}

				const uint64_t data_size = data.size();

				f->store_32(data_size);
				f->store_buffer(data.ptr(), data_size);
			}

		} break;
		case COMPRESS_LOSSY: {
			f->store_32(CompressedTexture2D::DATA_FORMAT_WEBP);
			f->store_16(in_image_arg->get_width());
			f->store_16(in_image_arg->get_height());
			f->store_32(in_image_arg->get_mipmap_count());
			f->store_32(in_image_arg->get_format());

			for (int i = 0; i < in_image_arg->get_mipmap_count() + 1; i++) {
				Vector<uint8_t> data = Image::webp_lossy_packer(i ? in_image_arg->get_image_from_mipmap(i) : in_image_arg, in_lossy_quality);
				const uint64_t data_size = data.size();

				f->store_32(data_size);
				f->store_buffer(data.ptr(), data_size);
			}

		} break;
		case COMPRESS_VRAM_COMPRESSED: {
			Ref<Image> image = in_image_arg->duplicate();
			image->_compress_from_channels(in_compress_format, in_channels_arg, in_compress_profile, in_bptc_format);

			f->store_32(CompressedTexture2D::DATA_FORMAT_IMAGE);
			f->store_16(image->get_width());
			f->store_16(image->get_height());
			f->store_32(image->get_mipmap_count());
			f->store_32(image->get_format());
			f->store_buffer(image->get_data());

		} break;
		case COMPRESS_VRAM_UNCOMPRESSED: {
			f->store_32(CompressedTexture2D::DATA_FORMAT_IMAGE);
			f->store_16(in_image_arg->get_width());
			f->store_16(in_image_arg->get_height());
			f->store_32(in_image_arg->get_mipmap_count());
			f->store_32(in_image_arg->get_format());
			f->store_buffer(in_image_arg->get_data());

		} break;
		case COMPRESS_BASIS_UNIVERSAL: {
			f->store_32(CompressedTexture2D::DATA_FORMAT_BASIS_UNIVERSAL);
			f->store_16(in_image_arg->get_width());
			f->store_16(in_image_arg->get_height());
			f->store_32(in_image_arg->get_mipmap_count());
			f->store_32(in_image_arg->get_format());

			Vector<uint8_t> data = Image::basis_universal_packer(in_image_arg, in_channels_arg, in_basisu_params);
			const uint64_t data_size = data.size();

			f->store_32(data_size);
			f->store_buffer(data.ptr(), data_size);
		} break;
	}
}

void ResourceImporterTexture::_save_ctex(const Ref<Image> &in_image_arg, const String &in_to_path, CompressMode in_compress_mode, float in_lossy_quality, const Image::BasisUniversalPackerParams &in_basisu_params, Image::CompressMode in_vram_compression, Image::CompressProfile in_vram_compression_profile, bool in_mipmaps, bool in_detect_3d, bool in_detect_roughness, bool in_detect_normal, bool in_force_normal, bool in_srgb_friendly, uint32_t in_limit_mipmap, const Ref<Image> &in_normal, Image::RoughnessChannel in_roughness_channel, bool in_preserve_alpha_test_coverage, float in_alpha_test_coverage) {
	Ref<FileAccess> f = FileAccess::open(in_to_path, FileAccess::WRITE);
	RETURN_IF(f.is_null());

	// Orblit Streamable Texture 2D.
	f->store_8('G');
	f->store_8('S');
	f->store_8('T');
	f->store_8('2');

	// Current format version.
	f->store_32(CompressedTexture2D::FORMAT_VERSION);

	// Texture may be resized later, so original size must be saved first.
	f->store_32(in_image_arg->get_width());
	f->store_32(in_image_arg->get_height());

	uint32_t flags = 0;
	if (in_mipmaps) {
		flags |= CompressedTexture2D::FORMAT_BIT_HAS_MIPMAPS;
	}
	if (in_detect_3d) {
		flags |= CompressedTexture2D::FORMAT_BIT_DETECT_3D;
	}
	if (in_detect_roughness) {
		flags |= CompressedTexture2D::FORMAT_BIT_DETECT_ROUGNESS;
	}
	if (in_detect_normal) {
		flags |= CompressedTexture2D::FORMAT_BIT_DETECT_NORMAL;
	}

	f->store_32(flags);
	f->store_32(in_limit_mipmap);

	// Reserved.
	f->store_32(0);
	f->store_32(0);
	f->store_32(0);

	if ((in_compress_mode == COMPRESS_LOSSLESS || in_compress_mode == COMPRESS_LOSSY) && in_image_arg->get_format() >= Image::FORMAT_RF) {
		in_compress_mode = COMPRESS_VRAM_UNCOMPRESSED; //these can't go as lossy
	}

	Ref<Image> image = in_image_arg->duplicate();

	if (in_mipmaps) {
		if (!image->has_mipmaps() || in_force_normal) {
			image->generate_mipmaps(in_force_normal, in_preserve_alpha_test_coverage, in_alpha_test_coverage);
		}

	} else {
		image->clear_mipmaps();
	}

	// Generate roughness mipmaps from normal texture.
	if (image->has_mipmaps() && in_normal.is_valid()) {
		image->generate_mipmap_roughness(in_roughness_channel, in_normal);
	}

	// Optimization: Only check for color channels when compressing as BasisU or VRAM.
	Image::UsedChannels used_channels = Image::USED_CHANNELS_RGBA;

	if (in_compress_mode == COMPRESS_BASIS_UNIVERSAL || in_compress_mode == COMPRESS_VRAM_COMPRESSED) {
		Image::CompressSource comp_source = Image::COMPRESS_SOURCE_GENERIC;
		if (in_force_normal) {
			comp_source = Image::COMPRESS_SOURCE_NORMAL;
		} else if (in_srgb_friendly) {
			comp_source = Image::COMPRESS_SOURCE_SRGB;
		}

		used_channels = image->detect_used_channels(comp_source);
	}

	save_to_ctex_format(f, image, in_compress_mode, used_channels, in_vram_compression, in_vram_compression_profile, in_lossy_quality, in_basisu_params, Image::BPTC_DETECT);
}

void ResourceImporterTexture::_save_editor_meta(const Dictionary &in_metadata, const String &in_to_path) {
	Ref<FileAccess> f = FileAccess::open(in_to_path, FileAccess::WRITE);
	RETURN_IF(f.is_null());

	f->store_var(in_metadata);
}

Dictionary ResourceImporterTexture::_load_editor_meta(const String &in_path) const {
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(f.is_null(), Dictionary(), vformat("Missing required editor-specific import metadata for a texture (please reimport it using the 'Import' tab): '%s'", in_path));

	return f->get_var();
}

void ResourceImporterTexture::_remap_channels(Ref<Image> &out_image_arg, ChannelRemap in_options[4]) {
	RETURN_IF(out_image_arg->is_compressed());

	// Currently HDR inverted remapping is not allowed.
	bool attempted_hdr_inverted = false;
	if (out_image_arg->get_format() >= Image::FORMAT_RF && out_image_arg->get_format() <= Image::FORMAT_RGBE9995) {
		// Formats which can hold HDR data cannot be inverted the same way as unsigned normalized ones (1.0 - channel).
		for (int i = 0; i < 4; i++) {
			switch (in_options[i]) {
				case REMAP_INV_R:
					attempted_hdr_inverted = true;
					in_options[i] = REMAP_R;
					break;
				case REMAP_INV_G:
					attempted_hdr_inverted = true;
					in_options[i] = REMAP_G;
					break;
				case REMAP_INV_B:
					attempted_hdr_inverted = true;
					in_options[i] = REMAP_B;
					break;
				case REMAP_INV_A:
					attempted_hdr_inverted = true;
					in_options[i] = REMAP_A;
					break;
				default:
					break;
			}
		}
	}

	if (attempted_hdr_inverted) {
		PRINT_WARNING("Attempted to use an inverted channel remap on an HDR image. The remap has been changed to its uninverted equivalent.");
	}

	// Optimization: Set the remap from 'unused' to either 0 or 1 to avoid repeated checks in the conversion loop.
	for (int i = 0; i < 4; i++) {
		if (in_options[i] == REMAP_UNUSED) {
			in_options[i] = i == 3 ? REMAP_1 : REMAP_0;
		}
	}

	// Expand the image's channel count in the event that the current set of channels doesn't allow for the desired remap.
	const Image::Format original_format = out_image_arg->get_format();
	const uint32_t channel_mask = Image::get_format_component_mask(original_format);

	// Whether a channel is supported by the format itself.
	const bool has_channel_r = channel_mask & 0x1;
	const bool has_channel_g = channel_mask & 0x2;
	const bool has_channel_b = channel_mask & 0x4;
	const bool has_channel_a = channel_mask & 0x8;

	// Whether a certain channel needs to be remapped.
	const bool remap_r = in_options[0] != REMAP_R ? !(!has_channel_r && in_options[0] == REMAP_0) : false;
	const bool remap_g = in_options[1] != REMAP_G ? !(!has_channel_g && in_options[1] == REMAP_0) : false;
	const bool remap_b = in_options[2] != REMAP_B ? !(!has_channel_b && in_options[2] == REMAP_0) : false;
	const bool remap_a = in_options[3] != REMAP_A ? !(!has_channel_a && in_options[3] == REMAP_1) : false;

	if (!(remap_r || remap_g || remap_b || remap_a)) {
		// Default color map, do nothing.
		return;
	}

	// Whether a certain channel set is needed, either from the source or the remap.
	const bool needs_rg = remap_g || has_channel_g;
	const bool needs_rgb = remap_b || has_channel_b;
	const bool needs_rgba = remap_a || has_channel_a;

	bool could_not_expand = false;
	switch (original_format) {
		case Image::FORMAT_R8:
		case Image::FORMAT_RG8:
		case Image::FORMAT_RGB8: {
			// Convert to either RGBA8, RGB8 or RG8.
			if (needs_rgba) {
				out_image_arg->convert(Image::FORMAT_RGBA8);
			} else if (needs_rgb) {
				out_image_arg->convert(Image::FORMAT_RGB8);
			} else if (needs_rg) {
				out_image_arg->convert(Image::FORMAT_RG8);
			}
		} break;
		case Image::FORMAT_RH:
		case Image::FORMAT_RGH:
		case Image::FORMAT_RGBH: {
			// Convert to either RGBAH, RGBH or RGH.
			if (needs_rgba) {
				out_image_arg->convert(Image::FORMAT_RGBAH);
			} else if (needs_rgb) {
				out_image_arg->convert(Image::FORMAT_RGBH);
			} else if (needs_rg) {
				out_image_arg->convert(Image::FORMAT_RGH);
			}
		} break;
		case Image::FORMAT_RF:
		case Image::FORMAT_RGF:
		case Image::FORMAT_RGBF: {
			// Convert to either RGBAF, RGBF or RGF.
			if (needs_rgba) {
				out_image_arg->convert(Image::FORMAT_RGBAF);
			} else if (needs_rgb) {
				out_image_arg->convert(Image::FORMAT_RGBF);
			} else if (needs_rg) {
				out_image_arg->convert(Image::FORMAT_RGF);
			}
		} break;
		case Image::FORMAT_L8: {
			const bool uniform_rgb = (in_options[0] == in_options[1] && in_options[1] == in_options[2]) || !(remap_r || remap_g || remap_b);
			if (uniform_rgb) {
				// Uniform RGB.
				if (needs_rgba) {
					out_image_arg->convert(Image::FORMAT_LA8);
				}
			} else {
				// Non-uniform RGB.
				if (needs_rgba) {
					out_image_arg->convert(Image::FORMAT_RGBA8);
				} else {
					out_image_arg->convert(Image::FORMAT_RGB8);
				}
				could_not_expand = true;
			}
		} break;
		case Image::FORMAT_LA8: {
			const bool uniform_rgb = (in_options[0] == in_options[1] && in_options[1] == in_options[2]) || !(remap_r || remap_g || remap_b);
			if (!uniform_rgb) {
				// Non-uniform RGB.
				out_image_arg->convert(Image::FORMAT_RGBA8);
				could_not_expand = true;
			}
		} break;
		case Image::FORMAT_RGB565: {
			if (needs_rgba) {
				// RGB565 doesn't have an alpha expansion, convert to RGBA8.
				out_image_arg->convert(Image::FORMAT_RGBA8);
				could_not_expand = true;
			}
		} break;
		case Image::FORMAT_RGBE9995: {
			if (needs_rgba) {
				// RGB9995 doesn't have an alpha expansion, convert to RGBAH.
				out_image_arg->convert(Image::FORMAT_RGBAH);
				could_not_expand = true;
			}
		} break;

		default: {
		} break;
	}

	if (could_not_expand) {
		PRINT_WARNING(vformat("Unable to expand image format %s's channels (the target format does not exist), converting to %s as a fallback.",
				Image::get_format_name(original_format), Image::get_format_name(out_image_arg->get_format())));
	}

	// Remap the channels.
	for (int x = 0; x < out_image_arg->get_width(); x++) {
		for (int y = 0; y < out_image_arg->get_height(); y++) {
			Color src = out_image_arg->get_pixel(x, y);
			Color dst;

			for (int i = 0; i < 4; i++) {
				switch (in_options[i]) {
					case REMAP_R:
						dst[i] = src.r;
						break;
					case REMAP_G:
						dst[i] = src.g;
						break;
					case REMAP_B:
						dst[i] = src.b;
						break;
					case REMAP_A:
						dst[i] = src.a;
						break;

					case REMAP_INV_R:
						dst[i] = 1.0f - src.r;
						break;
					case REMAP_INV_G:
						dst[i] = 1.0f - src.g;
						break;
					case REMAP_INV_B:
						dst[i] = 1.0f - src.b;
						break;
					case REMAP_INV_A:
						dst[i] = 1.0f - src.a;
						break;

					case REMAP_0:
						dst[i] = 0.0f;
						break;
					case REMAP_1:
						dst[i] = 1.0f;
						break;

					default:
						break;
				}
			}

			out_image_arg->set_pixel(x, y, dst);
		}
	}
}

void ResourceImporterTexture::_clamp_hdr_exposure(Ref<Image> &out_image_arg) {
	// Clamp HDR exposure following Filament's tonemapping formula.
	// This can be used to reduce fireflies in environment maps or reduce the influence
	// of the sun from an HDRI panorama on environment lighting (when a DirectionalLight3D is used instead).
	const int height = out_image_arg->get_height();
	const int width = out_image_arg->get_width();

	// These values are chosen arbitrarily and seem to produce good results with 4,096 samples.
	const float linear = 4096.0;
	const float compressed = 16384.0;

	for (int i = 0; i < width; i++) {
		for (int j = 0; j < height; j++) {
			const Color color = out_image_arg->get_pixel(i, j);
			const float luma = color.get_luminance();

			Color clamped_color;
			if (luma <= linear) {
				clamped_color = color;
			} else {
				clamped_color = (color / luma) * ((linear * linear - compressed * luma) / (2 * linear - compressed - luma));
			}

			out_image_arg->set_pixel(i, j, clamped_color);
		}
	}
}

Error ResourceImporterTexture::import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata) {
	// Parse import options.
	int32_t loader_flags = ImageFormatLoader::FLAG_NONE;

	// Compression.
	CompressMode compress_mode = CompressMode(int(in_options["compress/mode"]));
	const float lossy = in_options["compress/lossy_quality"];
	const int pack_channels = in_options["compress/channel_pack"];
	const int normal = in_options["compress/normal_map"];
	const int hdr_compression = in_options["compress/hdr_compression"];
	const int high_quality = in_options["compress/high_quality"];
	const int high_quality_mode = in_options["compress/high_quality_mode"];

	// Mipmaps.
	const bool mipmaps = in_options["mipmaps/generate"];
	const uint32_t mipmap_limit = mipmaps ? uint32_t(in_options["mipmaps/limit"]) : uint32_t(-1);
	const bool mipmaps_preserve_alpha_test_coverage = in_options["mipmaps/preserve_alpha_test_coverage"];
	const float mipmaps_alpha_test_threshold = in_options["mipmaps/alpha_test_threshold"];

	// Roughness.
	const int roughness = in_options["roughness/mode"];
	const String normal_map = in_options["roughness/src_normal"];

	// Processing.
	const int remap_r = in_options["process/channel_remap/red"];
	const int remap_g = in_options["process/channel_remap/green"];
	const int remap_b = in_options["process/channel_remap/blue"];
	const int remap_a = in_options["process/channel_remap/alpha"];
	const bool fix_alpha_border = in_options["process/fix_alpha_border"];
	const bool premult_alpha = in_options["process/premult_alpha"];

	const bool hdr_as_srgb = in_options["process/hdr_as_srgb"];
	const bool hdr_clamp_exposure = in_options["process/hdr_clamp_exposure"];
	int size_limit = in_options["process/size_limit"];

	const Image::BasisUniversalPackerParams basisu_params = {
		in_options["compress/uastc_level"],
		in_options["compress/rdo_quality_loss"],
	};

	bool using_fallback_size_limit = false;
	if (size_limit == 0) {
		using_fallback_size_limit = true;
		// If no size limit is defined, use a fallback size limit to prevent textures from looking incorrect or failing to import.
		switch (compress_mode) {
			case COMPRESS_LOSSY:
				// Maximum WebP size on either axis.
				size_limit = 16383;
				break;
			case COMPRESS_BASIS_UNIVERSAL:
				// Maximum Basis Universal size on either axis.
				size_limit = 16384;
				break;
			default:
				// As of June 2024, no GPU can correctly display a texture larger than 32768 pixels on either axis.
				size_limit = 32768;
				break;
		}
	}

	// SVG-specific options.
	float scale = in_options.has("svg/scale") ? float(in_options["svg/scale"]) : 1.0f;

	// Editor-specific options.
	bool use_editor_scale = in_options.has("editor/scale_with_editor_scale") && in_options["editor/scale_with_editor_scale"];
	bool convert_editor_colors = in_options.has("editor/convert_colors_with_editor_theme") && in_options["editor/convert_colors_with_editor_theme"];

	if (hdr_as_srgb) {
		loader_flags |= ImageFormatLoader::FLAG_FORCE_LINEAR;
	}

	// Start importing images.
	LocalVector<Ref<Image>> images_imported;

	// Load the normal image.
	Ref<Image> normal_image;
	Image::RoughnessChannel roughness_channel = Image::ROUGHNESS_CHANNEL_R;

	if (mipmaps && roughness > 1 && FileAccess::exists(normal_map)) {
		normal_image.instantiate();
		if (ImageLoader::load_image(normal_map, normal_image) == OK) {
			roughness_channel = Image::RoughnessChannel(roughness - 2);
		}
	}

	// Load the main image.
	Ref<Image> image;
	image.instantiate();
	RETURN_IF_ERROR(ImageLoader::load_image(in_source_file, image, nullptr, loader_flags, scale));
	images_imported.push_back(image);

	// Load the editor-only image.
	Ref<Image> editor_image;

	if (use_editor_scale || convert_editor_colors) {
		float editor_scale = use_editor_scale ? scale * EDSCALE : scale;

		int32_t editor_loader_flags = loader_flags;
		if (convert_editor_colors) {
			editor_loader_flags |= ImageFormatLoader::FLAG_CONVERT_COLORS;
		}

		editor_image.instantiate();
		Error err = ImageLoader::load_image(in_source_file, editor_image, nullptr, editor_loader_flags, editor_scale);

		if (err != OK) {
			PRINT_WARNING(vformat("Failed to import an image resource for editor use from '%s'.", in_source_file));
		} else {
			if (convert_editor_colors) {
				float image_saturation = GET_EDITOR_SETTING("interface/theme/icon_saturation");
				editor_image->adjust_bcs(1.0, 1.0, image_saturation);
			}

			images_imported.push_back(editor_image);
		}
	}

	for (Ref<Image> &target_image : images_imported) {
		// Apply the size limit.
		if (size_limit > 0 && (target_image->get_width() > size_limit || target_image->get_height() > size_limit)) {
			if (target_image->get_width() >= target_image->get_height()) {
				int new_width = size_limit;
				int new_height = target_image->get_height() * new_width / target_image->get_width();

				if (using_fallback_size_limit) {
					// Only warn if downsizing occurred when the user did not explicitly request it.
					PRINT_WARNING(vformat("%s: Texture was downsized on import as its width (%d pixels) exceeded the importable size limit (%d pixels).", in_source_file, target_image->get_width(), size_limit));
				}
				target_image->resize(new_width, new_height, Image::INTERPOLATE_CUBIC);
			} else {
				int new_height = size_limit;
				int new_width = target_image->get_width() * new_height / target_image->get_height();

				if (using_fallback_size_limit) {
					// Only warn if downsizing occurred when the user did not explicitly request it.
					PRINT_WARNING(vformat("%s: Texture was downsized on import as its height (%d pixels) exceeded the importable size limit (%d pixels).", in_source_file, target_image->get_height(), size_limit));
				}
				target_image->resize(new_width, new_height, Image::INTERPOLATE_CUBIC);
			}

			if (normal == 1) {
				target_image->normalize();
			}
		}

		{
			ChannelRemap remaps[4] = {
				(ChannelRemap)remap_r,
				(ChannelRemap)remap_g,
				(ChannelRemap)remap_b,
				(ChannelRemap)remap_a,
			};

			_remap_channels(target_image, remaps);
		}

		// Fix alpha border.
		if (fix_alpha_border) {
			target_image->fix_alpha_edges();
		}

		// Premultiply the alpha.
		if (premult_alpha) {
			target_image->premultiply_alpha();
		}

		// Clamp HDR exposure.
		if (hdr_clamp_exposure) {
			_clamp_hdr_exposure(target_image);
		}
	}

	bool detect_3d = int(in_options["detect_3d/compress_to"]) > 0;
	bool detect_roughness = roughness == 0;
	bool detect_normal = normal == 0;
	bool force_normal = normal == 1;
	bool srgb_friendly_pack = pack_channels == 0;

	Array formats_imported;

	if (compress_mode == COMPRESS_VRAM_COMPRESSED) {
		// Must import in desktop and mobile formats in order of priority, so platform chooses the best supported one (e.g. s3tc over etc2 on desktop).
		const bool is_hdr = (image->get_format() >= Image::FORMAT_RF && image->get_format() <= Image::FORMAT_RGBE9995);
		const bool can_s3tc_bptc = ResourceImporterTextureSettings::should_import_s3tc_bptc();
		const bool can_etc2_astc = ResourceImporterTextureSettings::should_import_etc2_astc();

		// Add list of formats imported.
		if (can_s3tc_bptc) {
			formats_imported.push_back("s3tc_bptc");
		}
		if (can_etc2_astc) {
			formats_imported.push_back("etc2_astc");
		}

		bool can_compress_hdr = hdr_compression > 0;
		bool has_alpha = image->detect_alpha() != Image::ALPHA_NONE;
		bool force_uncompressed = false;

		if (is_hdr) {
			if (has_alpha) {
				// Can compress HDR, but HDR with alpha is not compressible.
				if (hdr_compression == 2) {
					// But user selected to compress HDR anyway, so force an alpha-less format.
					if (image->get_format() == Image::FORMAT_RGBAF) {
						image->convert(Image::FORMAT_RGBF);
					} else if (image->get_format() == Image::FORMAT_RGBAH) {
						image->convert(Image::FORMAT_RGBH);
					}
				} else {
					can_compress_hdr = false;
				}
			}

			// Fall back to RGBE99995.
			if (!can_compress_hdr && image->get_format() != Image::FORMAT_RGBE9995) {
				image->convert(Image::FORMAT_RGBE9995);
				force_uncompressed = true;
			}
		}

		if (force_uncompressed) {
			_save_ctex(image, in_save_path + ".ctex", COMPRESS_VRAM_UNCOMPRESSED, lossy, basisu_params, Image::COMPRESS_S3TC /* This is ignored. */, Image::COMPRESS_PROFILE_AUTOMATIC /* This is ignored. */,
					mipmaps, detect_3d, detect_roughness, detect_normal, force_normal, srgb_friendly_pack, mipmap_limit, normal_image, roughness_channel, mipmaps_preserve_alpha_test_coverage, mipmaps_alpha_test_threshold);
		} else {
			if (can_s3tc_bptc) {
				Image::CompressMode image_compress_mode;
				String image_compress_format;
				Image::CompressProfile image_compress_profile = (Image::CompressProfile)(high_quality_mode);
				if (high_quality || is_hdr) {
					image_compress_mode = Image::COMPRESS_BPTC;
					image_compress_format = "bptc";
				} else {
					image_compress_mode = Image::COMPRESS_S3TC;
					image_compress_format = "s3tc";
				}

				_save_ctex(image, in_save_path + "." + image_compress_format + ".ctex", compress_mode, lossy, basisu_params, image_compress_mode, image_compress_profile, mipmaps,
						detect_3d, detect_roughness, detect_normal, force_normal, srgb_friendly_pack, mipmap_limit, normal_image, roughness_channel, mipmaps_preserve_alpha_test_coverage, mipmaps_alpha_test_threshold);
				out_platform_variants->push_back(image_compress_format);
			}

			if (can_etc2_astc) {
				Image::CompressMode image_compress_mode;
				String image_compress_format;
				Image::CompressProfile image_compress_profile = (Image::CompressProfile)(high_quality_mode);
				if (high_quality || is_hdr) {
					image_compress_mode = Image::COMPRESS_ASTC;
					image_compress_format = "astc";
				} else {
					image_compress_mode = Image::COMPRESS_ETC2;
					image_compress_format = "etc2";
				}

				_save_ctex(image, in_save_path + "." + image_compress_format + ".ctex", compress_mode, lossy, basisu_params, image_compress_mode, image_compress_profile, mipmaps, detect_3d,
						detect_roughness, detect_normal, force_normal, srgb_friendly_pack, mipmap_limit, normal_image, roughness_channel, mipmaps_preserve_alpha_test_coverage, mipmaps_alpha_test_threshold);
				out_platform_variants->push_back(image_compress_format);
			}
		}
	} else {
		// Import normally.
		_save_ctex(image, in_save_path + ".ctex", compress_mode, lossy, basisu_params, Image::COMPRESS_S3TC /* This is ignored. */, Image::COMPRESS_PROFILE_AUTOMATIC /* This is ignored. */,
				mipmaps, detect_3d, detect_roughness, detect_normal, force_normal, srgb_friendly_pack, mipmap_limit, normal_image, roughness_channel, mipmaps_preserve_alpha_test_coverage, mipmaps_alpha_test_threshold);
	}

	if (editor_image.is_valid()) {
		_save_ctex(editor_image, in_save_path + ".editor.ctex", compress_mode, lossy, basisu_params, Image::COMPRESS_S3TC /* This is ignored. */, Image::COMPRESS_PROFILE_AUTOMATIC /* This is ignored. */,
				mipmaps, detect_3d, detect_roughness, detect_normal, force_normal, srgb_friendly_pack, mipmap_limit, normal_image, roughness_channel, mipmaps_preserve_alpha_test_coverage, mipmaps_alpha_test_threshold);

		// Generate and save editor-specific metadata, which we cannot save to the .import file.
		Dictionary editor_meta;

		if (use_editor_scale) {
			editor_meta["editor_scale"] = EDSCALE;
		}

		if (convert_editor_colors) {
			editor_meta["editor_dark_theme"] = EditorThemeManager::is_dark_theme();
		}

		_save_editor_meta(editor_meta, in_save_path + ".editor.meta");
	}

	if (out_metadata) {
		Dictionary meta;
		meta["vram_texture"] = compress_mode == COMPRESS_VRAM_COMPRESSED;

		if (formats_imported.size()) {
			meta["imported_formats"] = formats_imported;
		}

		if (editor_image.is_valid()) {
			meta["has_editor_variant"] = true;
		}

		*out_metadata = meta;
	}

	return OK;
}

const char *ResourceImporterTexture::compression_formats[] = {
	"s3tc_bptc",
	"etc2_astc",
	nullptr
};

String ResourceImporterTexture::get_import_settings_string() const {
	String s;

	int index = 0;
	while (compression_formats[index]) {
		const String setting_path = "rendering/textures/vram_compression/import_" + String(compression_formats[index]);
		if (bool(GET_PROJECT_SETTING(setting_path))) {
			s += String(compression_formats[index]);
		}

		index++;
	}

	return s;
}

bool ResourceImporterTexture::are_import_settings_valid(const String &in_path, const Dictionary &in_meta) const {
	if (in_meta.has("has_editor_variant")) {
		String imported_path = ResourceFormatImporter::get_singleton()->get_internal_resource_path(in_path);
		if (!FileAccess::exists(imported_path)) {
			return false;
		}

		String editor_meta_path = imported_path.replace(".editor.ctex", ".editor.meta");
		Dictionary editor_meta = _load_editor_meta(editor_meta_path);

		if (editor_meta.has("editor_scale") && (float)editor_meta["editor_scale"] != EDSCALE) {
			return false;
		}

		if (editor_meta.has("editor_dark_theme") && (bool)editor_meta["editor_dark_theme"] != EditorThemeManager::is_dark_theme()) {
			return false;
		}
	}

	if (!in_meta.has("vram_texture")) {
		return false;
	}

	if (!bool(in_meta["vram_texture"])) {
		return true; // Do not care about non-VRAM.
	}

	// Will become invalid if formats are missing to import.
	Vector<String> formats_imported;
	if (in_meta.has("imported_formats")) {
		formats_imported = in_meta["imported_formats"];
	}

	int index = 0;
	bool valid = true;
	while (compression_formats[index]) {
		const String setting_path = "rendering/textures/vram_compression/import_" + String(compression_formats[index]);
		if (ProjectSettings::get_singleton()->has_setting(setting_path)) {
			if (bool(GET_PROJECT_SETTING(setting_path)) && !formats_imported.has(compression_formats[index])) {
				valid = false;
				break;
			}
		} else {
			PRINT_WARNING("Setting for imported format not found: " + setting_path);
		}

		index++;
	}

	return valid;
}

ResourceImporterTexture *ResourceImporterTexture::singleton = nullptr;

ResourceImporterTexture::ResourceImporterTexture(bool in_singleton) {
	// This should only be set through the EditorNode.
	if (in_singleton) {
		singleton = this;
	}

	CompressedTexture2D::request_3d_callback = _texture_reimport_3d;
	CompressedTexture2D::request_roughness_callback = _texture_reimport_roughness;
	CompressedTexture2D::request_normal_callback = _texture_reimport_normal;
}

ResourceImporterTexture::~ResourceImporterTexture() {
	if (singleton == this) {
		singleton = nullptr;
	}
}
