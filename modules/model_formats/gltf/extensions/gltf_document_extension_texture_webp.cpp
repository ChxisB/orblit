/**************************************************************************/
/*  gltf_document_extension_texture_webp.cpp                              */

#include "gltf_document_extension_texture_webp.h"

// Import process.
Error GLTFDocumentExtensionTextureWebP::import_preflight(Ref<GLTFState> in_state_arg, const Vector<String> &in_extensions) {
	if (!in_extensions.has("EXT_texture_webp")) {
		return ERR_SKIP;
	}
	return OK;
}

Vector<String> GLTFDocumentExtensionTextureWebP::get_supported_extensions() {
	Vector<String> ret;
	ret.push_back("EXT_texture_webp");
	return ret;
}

Error GLTFDocumentExtensionTextureWebP::parse_image_data(Ref<GLTFState> in_state_arg, const PackedByteArray &in_image_data, const String &in_mime_type, Ref<Image> out_image_arg) {
	if (in_mime_type == "image/webp") {
		return out_image_arg->load_webp_from_buffer(in_image_data);
	}
	return OK;
}

String GLTFDocumentExtensionTextureWebP::get_image_file_extension() {
	return ".webp";
}

Error GLTFDocumentExtensionTextureWebP::parse_texture_json(Ref<GLTFState> in_state_arg, const Dictionary &in_texture_json, Ref<GLTFTexture> out_gltf_texture) {
	if (!in_texture_json.has("extensions")) {
		return OK;
	}
	const Dictionary &extensions = in_texture_json["extensions"];
	if (!extensions.has("EXT_texture_webp")) {
		return OK;
	}
	const Dictionary &texture_webp = extensions["EXT_texture_webp"];
	RETURN_VALUE_IF(!texture_webp.has("source"), ERR_PARSE_ERROR);
	out_gltf_texture->set_src_image(texture_webp["source"]);
	return OK;
}

Vector<String> GLTFDocumentExtensionTextureWebP::get_saveable_image_formats() {
	Vector<String> ret;
	ret.push_back("Lossless WebP");
	ret.push_back("Lossy WebP");
	return ret;
}

PackedByteArray GLTFDocumentExtensionTextureWebP::serialize_image_to_bytes(Ref<GLTFState> in_state_arg, Ref<Image> in_image_arg, Dictionary &out_image_dict, const String &in_image_format, float in_lossy_quality) {
	if (in_image_format == "Lossless WebP") {
		out_image_dict["mimeType"] = "image/webp";
		return in_image_arg->save_webp_to_buffer(false);
	} else if (in_image_format == "Lossy WebP") {
		out_image_dict["mimeType"] = "image/webp";
		return in_image_arg->save_webp_to_buffer(true, in_lossy_quality);
	}
	RETURN_VALUE_AFTER_ERROR(PackedByteArray());
}

Error GLTFDocumentExtensionTextureWebP::save_image_at_path(Ref<GLTFState> in_state_arg, Ref<Image> in_image_arg, const String &in_file_path, const String &in_image_format, float in_lossy_quality) {
	if (in_image_format == "Lossless WebP") {
		in_image_arg->save_webp(in_file_path, false);
		return OK;
	} else if (in_image_format == "Lossy WebP") {
		in_image_arg->save_webp(in_file_path, true, in_lossy_quality);
		return OK;
	}
	return ERR_INVALID_PARAMETER;
}

Error GLTFDocumentExtensionTextureWebP::serialize_texture_json(Ref<GLTFState> in_state_arg, Dictionary &out_texture_json, Ref<GLTFTexture> in_gltf_texture, const String &in_image_format) {
	Dictionary ext_texture_webp;
	ext_texture_webp["source"] = in_gltf_texture->get_src_image();
	Dictionary texture_extensions;
	texture_extensions["EXT_texture_webp"] = ext_texture_webp;
	out_texture_json["extensions"] = texture_extensions;
	in_state_arg->add_used_extension("EXT_texture_webp", true);
	return OK;
}
