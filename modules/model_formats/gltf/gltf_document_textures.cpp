/**************************************************************************/
/*  gltf_document_textures.cpp                                            */
/**************************************************************************/

// The "textures" and "samplers" arrays of GLTFDocument.

#include "gltf_document.h"

#include "scene/resources/portable_compressed_texture.h"

void GLTFDocument::_serialize_fallback_image(Ref<GLTFState> in_state_arg, GLTFImageIndex in_source, Dictionary &io_texture_dict) {
	// A texture whose image never loaded has nothing to fall back to.
	if (in_source < 0 || in_source >= in_state_arg->source_images.size() || in_state_arg->source_images[in_source].is_null()) {
		return;
	}
	const Ref<Image> source = in_state_arg->source_images[in_source];
	const String fallback_name = _gen_unique_name(in_state_arg, source->get_name() + "_fallback");
	Ref<Image> image = source->duplicate();
	image->set_name(fallback_name);
	if (_fallback_image_format == "PNG") {
		image->resize(image->get_width() * _fallback_image_quality, image->get_height() * _fallback_image_quality);
	}
	Array json_images = in_state_arg->json["images"];
	io_texture_dict["source"] = json_images.size();
	// The extension that saves the main images has no say over the fallback.
	json_images.push_back(_serialize_image(in_state_arg, image, { _fallback_image_format, _fallback_image_quality, Ref<GLTFDocumentExtension>() }));
}

Error GLTFDocument::_serialize_textures(Ref<GLTFState> in_state_arg) {
	Array textures;
	for (const Ref<GLTFTexture> &gltf_texture : in_state_arg->textures) {
		Dictionary texture_dict;
		if (_image_save_extension.is_valid()) {
			const Error err = _image_save_extension->serialize_texture_json(in_state_arg, texture_dict, gltf_texture, _image_format);
			RETURN_VALUE_IF(err != OK, err);
			// Fallbacks go after all the other images, so that earlier indices stay put.
			if (_fallback_image_format != "None" && in_state_arg->json.has("images")) {
				_serialize_fallback_image(in_state_arg, gltf_texture->get_src_image(), texture_dict);
			}
		} else {
			CONTINUE_IF(gltf_texture->get_src_image() == -1);
			texture_dict["source"] = gltf_texture->get_src_image();
		}
		if (gltf_texture->get_sampler() != -1) {
			texture_dict["sampler"] = gltf_texture->get_sampler();
		}
		textures.push_back(texture_dict);
	}
	if (!in_state_arg->textures.is_empty()) {
		in_state_arg->json["textures"] = textures;
	}
	return OK;
}

// Extensions get the first say. The first one to name an image wins.
void GLTFDocument::_parse_texture_extensions(Ref<GLTFState> in_state_arg, const Dictionary &in_texture_dict, Ref<GLTFTexture> out_texture) {
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		const Error err = ext->parse_texture_json(in_state_arg, in_texture_dict, out_texture);
		CONTINUE_IF_MSG(err != OK, "glTF: Encountered error " + itos(err) + " when parsing texture JSON " + String(Variant(in_texture_dict)) + " in file " + in_state_arg->filename + ". Continuing.");
		if (out_texture->get_src_image() != -1) {
			return;
		}
	}
}

Error GLTFDocument::_parse_textures(Ref<GLTFState> in_state_arg) {
	if (!in_state_arg->json.has("textures")) {
		return OK;
	}
	const Array &entries = in_state_arg->json["textures"];
	for (const Variant &entry : entries) {
		const Dictionary texture_dict = entry;
		Ref<GLTFTexture> texture;
		texture.instantiate();
		_parse_texture_extensions(in_state_arg, texture_dict, texture);
		// The plain source is the only one, or the fallback for an extension nobody read.
		if (texture->get_src_image() == -1) {
			RETURN_VALUE_IF(!texture_dict.has("source"), ERR_PARSE_ERROR);
			texture->set_src_image(texture_dict["source"]);
		}
		if (texture->get_sampler() == -1 && texture_dict.has("sampler")) {
			texture->set_sampler(texture_dict["sampler"]);
		}
		in_state_arg->textures.push_back(texture);
	}
	return OK;
}

GLTFTextureIndex GLTFDocument::_set_texture(Ref<GLTFState> in_state_arg, Ref<Texture2D> in_texture, StandardMaterial3D::TextureFilter in_filter_mode, bool in_repeats) {
	RETURN_VALUE_IF(in_texture.is_null(), -1);
	Ref<GLTFTexture> gltf_texture;
	gltf_texture.instantiate();
	RETURN_VALUE_IF(in_texture->get_image().is_null(), -1);
	GLTFImageIndex gltf_src_image_i = in_state_arg->images.find(in_texture);
	if (gltf_src_image_i == -1) {
		gltf_src_image_i = in_state_arg->images.size();
		_add_image(in_state_arg, in_texture, in_texture->get_image());
	}
	gltf_texture->set_src_image(gltf_src_image_i);
	gltf_texture->set_sampler(_set_sampler_for_mode(in_state_arg, in_filter_mode, in_repeats));
	GLTFTextureIndex gltf_texture_i = in_state_arg->textures.size();
	in_state_arg->textures.push_back(gltf_texture);
	return gltf_texture_i;
}

// Basis Universal is encoded late, once a material says how the texture is used.
void GLTFDocument::_compress_image_to_basisu(Ref<GLTFState> in_state_arg, GLTFImageIndex in_image, bool in_is_normal_map) {
	const Ref<Image> source_image = in_state_arg->source_images[in_image];
	// An image that failed to load has no source. Its empty placeholder stands, as in the other modes.
	if (source_image.is_null()) {
		return;
	}
	Ref<Image> mipmapped = source_image->duplicate();
	mipmapped->generate_mipmaps();
	Ref<PortableCompressedTexture2D> compressed;
	compressed.instantiate();
	compressed->set_keep_compressed_buffer(true);
	compressed->create_from_image(mipmapped, PortableCompressedTexture2D::COMPRESSION_MODE_BASIS_UNIVERSAL, in_is_normal_map);
	in_state_arg->images.write[in_image] = compressed;
	in_state_arg->source_images.write[in_image] = mipmapped;
}

Ref<Texture2D> GLTFDocument::_get_texture(Ref<GLTFState> in_state_arg, const GLTFTextureIndex in_texture, int in_texture_types) {
	RETURN_VALUE_IF_MSG(in_state_arg->textures.is_empty(), Ref<Texture2D>(), "glTF import: Tried to read texture at index " + itos(in_texture) + ", but this glTF file does not contain any textures.");
	RETURN_VALUE_IF_BAD_INDEX(in_texture, in_state_arg->textures.size(), Ref<Texture2D>());
	const GLTFImageIndex image = in_state_arg->textures[in_texture]->get_src_image();
	RETURN_VALUE_IF_BAD_INDEX(image, in_state_arg->images.size(), Ref<Texture2D>());
	if (in_state_arg->handle_binary_image_mode == GLTFState::HANDLE_BINARY_IMAGE_MODE_EMBED_AS_BASISU) {
		RETURN_VALUE_IF_BAD_INDEX(image, in_state_arg->source_images.size(), Ref<Texture2D>());
		_compress_image_to_basisu(in_state_arg, image, in_texture_types != TEXTURE_TYPE_GENERIC);
	}
	return in_state_arg->images[image];
}

// Samplers are shared by filter mode alone. The first one's wrap mode stands for all.
GLTFTextureSamplerIndex GLTFDocument::_set_sampler_for_mode(Ref<GLTFState> in_state_arg, StandardMaterial3D::TextureFilter in_filter_mode, bool in_repeats) {
	for (int i = 0; i < in_state_arg->texture_samplers.size(); ++i) {
		if (in_state_arg->texture_samplers[i]->get_filter_mode() == in_filter_mode) {
			return i;
		}
	}
	Ref<GLTFTextureSampler> gltf_sampler;
	gltf_sampler.instantiate();
	gltf_sampler->set_filter_mode(in_filter_mode);
	gltf_sampler->set_wrap_mode(in_repeats);
	in_state_arg->texture_samplers.push_back(gltf_sampler);
	return in_state_arg->texture_samplers.size() - 1;
}

Ref<GLTFTextureSampler> GLTFDocument::_get_sampler_for_texture(Ref<GLTFState> in_state_arg, const GLTFTextureIndex in_texture) {
	RETURN_VALUE_IF_MSG(in_state_arg->textures.is_empty(), Ref<GLTFTextureSampler>(), "glTF import: Tried to read sampler for texture at index " + itos(in_texture) + ", but this glTF file does not contain any textures.");
	RETURN_VALUE_IF_BAD_INDEX(in_texture, in_state_arg->textures.size(), Ref<GLTFTextureSampler>());
	const GLTFTextureSamplerIndex sampler = in_state_arg->textures[in_texture]->get_sampler();
	if (sampler == -1) {
		return in_state_arg->default_texture_sampler;
	}
	RETURN_VALUE_IF_BAD_INDEX(sampler, in_state_arg->texture_samplers.size(), Ref<GLTFTextureSampler>());
	return in_state_arg->texture_samplers[sampler];
}

Error GLTFDocument::_serialize_texture_samplers(Ref<GLTFState> in_state_arg) {
	Array samplers;
	for (const Ref<GLTFTextureSampler> &sampler : in_state_arg->texture_samplers) {
		samplers.push_back(Dictionary{
				{ "magFilter", sampler->get_mag_filter() },
				{ "minFilter", sampler->get_min_filter() },
				{ "wrapS", sampler->get_wrap_s() },
				{ "wrapT", sampler->get_wrap_t() },
		});
	}
	if (!samplers.is_empty()) {
		in_state_arg->json["samplers"] = samplers;
	}
	return OK;
}

// An empty entry gives the sampler of a texture that names none.
static Ref<GLTFTextureSampler> _make_gltf_sampler(const Dictionary &in_entry) {
	Ref<GLTFTextureSampler> sampler;
	sampler.instantiate();
	sampler->set_min_filter(in_entry.get("minFilter", GLTFTextureSampler::LINEAR_MIPMAP_LINEAR));
	sampler->set_mag_filter(in_entry.get("magFilter", GLTFTextureSampler::LINEAR));
	sampler->set_wrap_s(in_entry.get("wrapS", GLTFTextureSampler::DEFAULT));
	sampler->set_wrap_t(in_entry.get("wrapT", GLTFTextureSampler::DEFAULT));
	return sampler;
}

Error GLTFDocument::_parse_texture_samplers(Ref<GLTFState> in_state_arg) {
	in_state_arg->default_texture_sampler = _make_gltf_sampler(Dictionary());
	if (!in_state_arg->json.has("samplers")) {
		return OK;
	}
	const Array &entries = in_state_arg->json["samplers"];
	for (const Variant &entry : entries) {
		in_state_arg->texture_samplers.push_back(_make_gltf_sampler(entry));
	}
	return OK;
}
