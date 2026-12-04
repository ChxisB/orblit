/**************************************************************************/
/*  resource_importer_streamed_texture.h                                  */

#pragma once

#include "core/io/resource_importer.h"
#include "systems/rendering/rendering_system_enums.h"

class StreamedTexture2D;

class ResourceImporterStreamedTexture : public ResourceImporter {
	ORBLIT_CLASS(ResourceImporterStreamedTexture, ResourceImporter);

	static ResourceImporterStreamedTexture *singleton;

	enum {
		MAKE_ROUGHNESS_FLAG = 1,
		MAKE_NORMAL_FLAG = 2,
	};

	Mutex mutex;
	struct MakeInfo {
		int flags = 0;
		String normal_path_for_roughness;
		RenderingSystemEnums::TextureDetectRoughnessChannel channel_for_roughness = RenderingSystemEnums::TEXTURE_DETECT_ROUGHNESS_R;
	};

	HashMap<StringName, MakeInfo> make_flags;

	static void _texture_reimport_roughness(const Ref<StreamedTexture2D> &in_tex, const String &in_normal_path, RenderingSystemEnums::TextureDetectRoughnessChannel in_channel);
	static void _texture_reimport_normal(const Ref<StreamedTexture2D> &in_tex);

public:
	static ResourceImporterStreamedTexture *get_singleton() { return singleton; }

	virtual String get_importer_name() const override;
	virtual String get_visible_name() const override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual String get_save_extension() const override;
	virtual String get_resource_type() const override;
	virtual float get_priority() const override {
		return -1.0; // Set lower than resource_importer_texture
	}

	void update_imports();

	virtual void get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset = 0) const override;
	virtual bool get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const override;
	virtual Error import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files = nullptr, Variant *out_metadata = nullptr) override;

	ResourceImporterStreamedTexture(bool in_singleton = false);
	virtual ~ResourceImporterStreamedTexture() = default;
};
