/**************************************************************************/
/*  gltf_document_extension_texture_ktx.h                                 */

#pragma once

#include "gltf_document_extension.h"

class GLTFDocumentExtensionTextureKTX : public GLTFDocumentExtension {
	ORBLIT_CLASS(GLTFDocumentExtensionTextureKTX, GLTFDocumentExtension);

public:
	// Import process.
	Error import_preflight(Ref<GLTFState> in_state_arg, const Vector<String> &in_extensions) override;
	Vector<String> get_supported_extensions() override;
	Error parse_image_data(Ref<GLTFState> in_state_arg, const PackedByteArray &in_image_data, const String &in_mime_type, Ref<Image> out_image_arg) override;
	Error parse_texture_json(Ref<GLTFState> in_state_arg, const Dictionary &in_texture_json, Ref<GLTFTexture> out_gltf_texture) override;
};
