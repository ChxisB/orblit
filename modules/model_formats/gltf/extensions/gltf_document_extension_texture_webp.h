/**************************************************************************/
/*  gltf_document_extension_texture_webp.h                                */

#pragma once

#include "gltf_document_extension.h"

class GLTFDocumentExtensionTextureWebP : public GLTFDocumentExtension {
	ORBLIT_CLASS(GLTFDocumentExtensionTextureWebP, GLTFDocumentExtension);

public:
	// Import process.
	Error import_preflight(Ref<GLTFState> in_state_arg, const Vector<String> &in_extensions) override;
	Vector<String> get_supported_extensions() override;
	Error parse_image_data(Ref<GLTFState> in_state_arg, const PackedByteArray &in_image_data, const String &in_mime_type, Ref<Image> out_image_arg) override;
	String get_image_file_extension() override;
	Error parse_texture_json(Ref<GLTFState> in_state_arg, const Dictionary &in_texture_json, Ref<GLTFTexture> out_gltf_texture) override;
	// Export process.
	Vector<String> get_saveable_image_formats() override;
	PackedByteArray serialize_image_to_bytes(Ref<GLTFState> in_state_arg, Ref<Image> in_image_arg, Dictionary &out_image_dict, const String &in_image_format, float in_lossy_quality) override;
	Error save_image_at_path(Ref<GLTFState> in_state_arg, Ref<Image> in_image_arg, const String &in_full_path, const String &in_image_format, float in_lossy_quality) override;
	Error serialize_texture_json(Ref<GLTFState> in_state_arg, Dictionary &out_texture_json, Ref<GLTFTexture> in_gltf_texture, const String &in_image_format) override;
};
