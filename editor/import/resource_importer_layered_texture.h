/**************************************************************************/
/*  resource_importer_layered_texture.h                                   */

#pragma once

#include "core/io/image.h"
#include "core/io/resource_importer.h"
#include "core/object/ref_counted.h"

class CompressedTexture2D;

class LayeredTextureImport : public RefCounted {
	ORBLIT_CLASS(LayeredTextureImport, RefCounted);

public:
	Image::CompressSource *csource = nullptr;
	String save_path;
	HashMap<StringName, Variant> options;
	List<String> *platform_variants = nullptr;
	Ref<Image> image = nullptr;
	Array formats_imported;
	Vector<Ref<Image>> *slices = nullptr;
	int compress_mode = 0;
	float lossy = 1.0;

	Image::BasisUniversalPackerParams basisu_params;

	int hdr_compression = 0;
	bool mipmaps = true;
	bool high_quality = false;
	Image::CompressProfile compression_profile = Image::COMPRESS_PROFILE_AUTOMATIC;
	Image::UsedChannels used_channels = Image::USED_CHANNELS_RGBA;
};

class ResourceImporterLayeredTexture : public ResourceImporter {
	ORBLIT_CLASS(ResourceImporterLayeredTexture, ResourceImporter);

public:
	enum Mode {
		MODE_2D_ARRAY,
		MODE_CUBEMAP,
		MODE_CUBEMAP_ARRAY,
		MODE_3D,
	};

	enum CubemapFormat {
		CUBEMAP_FORMAT_1X6,
		CUBEMAP_FORMAT_2X3,
		CUBEMAP_FORMAT_3X2,
		CUBEMAP_FORMAT_6X1,
	};

	enum TextureFlags {
		TEXTURE_FLAGS_MIPMAPS = 1
	};

private:
	Mode mode;
	static const char *compression_formats[];

protected:
	static ResourceImporterLayeredTexture *singleton;

public:
	void _check_compress_ctex(const String &in_source_file, Ref<LayeredTextureImport> out_texture_import);

	static ResourceImporterLayeredTexture *get_singleton() { return singleton; }
	virtual String get_importer_name() const override;
	virtual String get_visible_name() const override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual String get_save_extension() const override;
	virtual String get_resource_type() const override;

	enum CompressMode {
		COMPRESS_LOSSLESS,
		COMPRESS_LOSSY,
		COMPRESS_VRAM_COMPRESSED,
		COMPRESS_VRAM_UNCOMPRESSED,
		COMPRESS_BASIS_UNIVERSAL
	};

	virtual int get_preset_count() const override;
	virtual String get_preset_name(int in_idx_arg) const override;

	virtual void get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset = 0) const override;
	virtual bool get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const override;

	void _save_tex(Vector<Ref<Image>> in_images, const String &in_to_path, int in_compress_mode, float in_lossy, const Image::BasisUniversalPackerParams &in_basisu_params, Image::CompressMode in_vram_compression, Image::CompressProfile in_vram_compression_profile, Image::CompressSource in_csource, Image::UsedChannels used_channels, bool in_mipmaps, Image::BPTCFormat in_bptc_format);

	virtual Error import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files = nullptr, Variant *out_metadata = nullptr) override;

	virtual bool are_import_settings_valid(const String &in_path, const Dictionary &in_meta) const override;
	virtual String get_import_settings_string() const override;

	virtual bool can_import_threaded() const override { return true; }

	void set_mode(Mode in_mode) { mode = in_mode; }

	ResourceImporterLayeredTexture(bool in_singleton = false);
	~ResourceImporterLayeredTexture();
};
