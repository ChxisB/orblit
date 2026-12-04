/**************************************************************************/
/*  resource_importer_texture.h                                           */

#pragma once

#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/resource_importer.h"
#include "systems/rendering/rendering_system_enums.h"

class CompressedTexture2D;

class ResourceImporterTexture : public ResourceImporter {
	ORBLIT_CLASS(ResourceImporterTexture, ResourceImporter);

public:
	enum CompressMode {
		COMPRESS_LOSSLESS,
		COMPRESS_LOSSY,
		COMPRESS_VRAM_COMPRESSED,
		COMPRESS_VRAM_UNCOMPRESSED,
		COMPRESS_BASIS_UNIVERSAL
	};

	enum ChannelRemap {
		REMAP_R,
		REMAP_G,
		REMAP_B,
		REMAP_A,
		REMAP_INV_R,
		REMAP_INV_G,
		REMAP_INV_B,
		REMAP_INV_A,
		REMAP_UNUSED,
		REMAP_0,
		REMAP_1,
	};

protected:
	enum {
		MAKE_3D_FLAG = 1,
		MAKE_ROUGHNESS_FLAG = 2,
		MAKE_NORMAL_FLAG = 4
	};

	Mutex mutex;
	struct MakeInfo {
		int flags = 0;
		String normal_path_for_roughness;
		RenderingSystemEnums::TextureDetectRoughnessChannel channel_for_roughness = RenderingSystemEnums::TEXTURE_DETECT_ROUGHNESS_R;
	};

	HashMap<StringName, MakeInfo> make_flags;

	static void _texture_reimport_roughness(const Ref<CompressedTexture2D> &in_tex, const String &in_normal_path, RenderingSystemEnums::TextureDetectRoughnessChannel in_channel);
	static void _texture_reimport_3d(const Ref<CompressedTexture2D> &in_tex);
	static void _texture_reimport_normal(const Ref<CompressedTexture2D> &in_tex);

	static ResourceImporterTexture *singleton;
	static const char *compression_formats[];

	void _save_ctex(const Ref<Image> &in_image_arg, const String &in_to_path, CompressMode in_compress_mode, float in_lossy_quality, const Image::BasisUniversalPackerParams &in_basisu_params, Image::CompressMode in_vram_compression, Image::CompressProfile in_vram_compression_profile, bool in_mipmaps, bool in_detect_3d, bool in_detect_srgb, bool in_detect_normal, bool in_force_normal, bool in_srgb_friendly, uint32_t in_limit_mipmap, const Ref<Image> &in_normal, Image::RoughnessChannel in_roughness_channel, bool in_preserve_alpha_test_coverage, float in_alpha_test_threshold);
	void _save_editor_meta(const Dictionary &in_metadata, const String &in_to_path);
	Dictionary _load_editor_meta(const String &in_to_path) const;

	static inline void _remap_channels(Ref<Image> &out_image_arg, ChannelRemap in_options[4]);
	static inline void _clamp_hdr_exposure(Ref<Image> &out_image_arg);

public:
	static void save_to_ctex_format(Ref<FileAccess> f, const Ref<Image> &in_image_arg, CompressMode in_compress_mode, Image::UsedChannels in_channels_arg, Image::CompressMode in_compress_format, Image::CompressProfile in_compress_profile, float in_lossy_quality, const Image::BasisUniversalPackerParams &in_basisu_params, Image::BPTCFormat in_bptc_format);

	static ResourceImporterTexture *get_singleton() { return singleton; }
	virtual String get_importer_name() const override;
	virtual String get_visible_name() const override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual String get_save_extension() const override;
	virtual String get_resource_type() const override;

	enum Preset {
		PRESET_DETECT,
		PRESET_2D,
		PRESET_3D,
	};

	virtual int get_preset_count() const override;
	virtual String get_preset_name(int in_idx_arg) const override;

	virtual void get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset = 0) const override;
	virtual bool get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const override;

	virtual Error import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files = nullptr, Variant *out_metadata = nullptr) override;

	virtual bool can_import_threaded() const override { return true; }

	void update_imports();

	virtual bool are_import_settings_valid(const String &in_path, const Dictionary &in_meta) const override;
	virtual String get_import_settings_string() const override;

	ResourceImporterTexture(bool in_singleton = false);
	~ResourceImporterTexture();
};
