/**************************************************************************/
/*  gltf_document_extension_texture_ktx.cpp                               */

#include "gltf_document_extension_texture_ktx.h"

// Import process.
Error GLTFDocumentExtensionTextureKTX::import_preflight(Ref<GLTFState> in_state_arg, const Vector<String> &in_extensions) {
	if (!in_extensions.has("KHR_texture_basisu")) {
		return ERR_SKIP;
	}
	return OK;
}

Vector<String> GLTFDocumentExtensionTextureKTX::get_supported_extensions() {
	Vector<String> ret;
	ret.push_back("KHR_texture_basisu");
	return ret;
}

Error GLTFDocumentExtensionTextureKTX::parse_image_data(Ref<GLTFState> in_state_arg, const PackedByteArray &in_image_data, const String &in_mime_type, Ref<Image> out_image_arg) {
	if (in_mime_type == "image/ktx2") {
		return out_image_arg->load_ktx_from_buffer(in_image_data);
	}
	return OK;
}

Error GLTFDocumentExtensionTextureKTX::parse_texture_json(Ref<GLTFState> in_state_arg, const Dictionary &in_texture_json, Ref<GLTFTexture> out_gltf_texture) {
	if (!in_texture_json.has("extensions")) {
		return OK;
	}
	const Dictionary &extensions = in_texture_json["extensions"];
	if (!extensions.has("KHR_texture_basisu")) {
		return OK;
	}
	const Dictionary &texture_ktx = extensions["KHR_texture_basisu"];
	RETURN_VALUE_IF(!texture_ktx.has("source"), ERR_PARSE_ERROR);
	out_gltf_texture->set_src_image(texture_ktx["source"]);
	return OK;
}
