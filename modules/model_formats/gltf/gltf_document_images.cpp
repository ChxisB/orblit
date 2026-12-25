/**************************************************************************/
/*  gltf_document_images.cpp                                              */
/**************************************************************************/

// How GLTFDocument writes the "images" array and reads it back.

#include "gltf_document.h"

#include "core/config/engine.h"
#include "core/crypto/crypto_core.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/portable_compressed_texture.h"

#ifdef TOOLS_ENABLED
#include "editor/file_system/editor_file_system.h"
#endif

Ref<GLTFDocumentExtension> GLTFDocument::_find_image_saver(const String &in_format) const {
	for (const Ref<GLTFDocumentExtension> &ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		if (ext->get_saveable_image_formats().has(in_format)) {
			return ext;
		}
	}
	return Ref<GLTFDocumentExtension>();
}

Error GLTFDocument::_serialize_images(Ref<GLTFState> in_state_arg) {
	_image_save_extension = _find_image_saver(_image_format);
	Array images;
	for (int i = 0; i < in_state_arg->images.size(); i++) {
		images.push_back(_serialize_state_image(in_state_arg, i));
	}
	print_verbose("Total images: " + itos(in_state_arg->images.size()));
	if (!images.is_empty()) {
		in_state_arg->json["images"] = images;
	}
	return OK;
}

// A missing image still takes an entry, so that texture indices stay true.
Dictionary GLTFDocument::_serialize_state_image(Ref<GLTFState> in_state_arg, int in_index) {
	const Ref<Texture2D> texture = in_state_arg->images[in_index];
	if (texture.is_null()) {
		PRINT_ERROR("glTF export: Image Texture2D is null.");
		return Dictionary();
	}
	const Ref<Image> image = texture->get_image();
	if (image.is_null()) {
		PRINT_ERROR("glTF export: Image's image is null.");
		return Dictionary();
	}
	const String texture_name = texture->get_name();
	image->set_name(_gen_unique_name(in_state_arg, texture_name.is_empty() ? itos(in_index).pad_zeros(3) : texture_name));
	return _serialize_image(in_state_arg, image, { _image_format, _lossy_quality, _image_save_extension });
}

Dictionary GLTFDocument::_serialize_image(Ref<GLTFState> in_state_arg, Ref<Image> in_image_arg, const ImageEncoding &in_encoding) {
	Dictionary image_dict;
	// The name is guaranteed to be set to a non-empty value by all callers of this internal function.
	const String image_name = in_image_arg->get_name();
	RETURN_VALUE_IF_MSG(image_name.is_empty(), image_dict, "glTF: Image name is empty.");
	image_dict["name"] = image_name;
	// The writers only take raw pixels. The caller keeps its compressed image.
	if (in_image_arg->is_compressed()) {
		in_image_arg = in_image_arg->duplicate();
		in_image_arg->decompress();
		RETURN_VALUE_IF_MSG(in_image_arg->is_compressed(), image_dict, "glTF: Image was compressed, but could not be decompressed.");
	}
	// A text file keeps its images beside it. A binary file carries them in its buffer.
	if (in_state_arg->filename.to_lower().ends_with("gltf")) {
		_write_image_file(in_state_arg, in_image_arg, in_encoding, image_dict);
	} else {
		_embed_image(in_state_arg, in_image_arg, in_encoding, image_dict);
	}
	return image_dict;
}

void GLTFDocument::_write_image_file(Ref<GLTFState> in_state_arg, Ref<Image> in_image_arg, const ImageEncoding &in_encoding, Dictionary &io_image) {
	const Ref<DirAccess> da = DirAccess::open(in_state_arg->base_path);
	RETURN_IF(da.is_null());
	const String folder = in_state_arg->base_path.path_join("textures");
	if (!da->dir_exists(folder)) {
		da->make_dir(folder);
	}
	String file_name = in_image_arg->get_name();
	if (in_encoding.saver.is_valid()) {
		file_name += in_encoding.saver->get_image_file_extension();
		const Error err = in_encoding.saver->save_image_at_path(in_state_arg, in_image_arg, folder.path_join(file_name), in_encoding.format, in_encoding.quality);
		RETURN_IF_MSG(err != OK, "glTF: Failed to save image in '" + in_encoding.format + "' format as a separate file, error " + itos(err) + ".");
	} else if (in_encoding.format == "PNG") {
		file_name += ".png";
		in_image_arg->save_png(folder.path_join(file_name));
	} else if (in_encoding.format == "JPEG") {
		file_name += ".jpg";
		in_image_arg->save_jpg(folder.path_join(file_name), in_encoding.quality);
	} else {
		RETURN_AFTER_ERROR_MSG("glTF: Unknown image format '" + in_encoding.format + "'.");
	}
	io_image["uri"] = String("textures").path_join(file_name).uri_encode();
}

// The bytes go on the end of the first buffer, and the entry gets a view of them.
// An image format of "None" leaves the state without images, so it never gets here.
void GLTFDocument::_embed_image(Ref<GLTFState> in_state_arg, Ref<Image> in_image_arg, const ImageEncoding &in_encoding, Dictionary &io_image) {
	const GLTFBufferIndex bi = 0;
	RETURN_IF_BAD_INDEX(bi, in_state_arg->buffers.size());
	Vector<uint8_t> bytes;
	if (in_encoding.saver.is_valid()) {
		bytes = in_encoding.saver->serialize_image_to_bytes(in_state_arg, in_image_arg, io_image, in_encoding.format, in_encoding.quality);
	} else if (in_encoding.format == "PNG") {
		bytes = in_image_arg->save_png_to_buffer();
		io_image["mimeType"] = "image/png";
	} else if (in_encoding.format == "JPEG") {
		bytes = in_image_arg->save_jpg_to_buffer(in_encoding.quality);
		io_image["mimeType"] = "image/jpeg";
	} else {
		RETURN_AFTER_ERROR_MSG("glTF: Unknown image format '" + in_encoding.format + "'.");
	}
	RETURN_IF_MSG(bytes.is_empty(), "glTF: Failed to save image in '" + in_encoding.format + "' format.");

	Ref<GLTFBufferView> view;
	view.instantiate();
	view->buffer = bi;
	view->byte_offset = in_state_arg->buffers[bi].size();
	view->byte_length = bytes.size();
	in_state_arg->buffers.write[bi].append_array(bytes);
	io_image["bufferView"] = in_state_arg->buffer_views.size();
	in_state_arg->buffer_views.push_back(view);
}

// Names become file names on extraction, so they are made safe and unique first.
static String _claim_gltf_image_name(const Dictionary &in_entry, int in_index, HashSet<String> &io_used_names) {
	String name = String(in_entry.get("name", String())).get_file().get_basename().validate_filename();
	if (name.is_empty()) {
		name = itos(in_index);
	}
	while (io_used_names.has(name)) {
		name += "_" + itos(in_index);
	}
	io_used_names.insert(name);
	return name;
}

Error GLTFDocument::_parse_images(Ref<GLTFState> in_state_arg, const String &in_base_path) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	if (!in_state_arg->json.has("images")) {
		return OK;
	}
	// The rules are in the "Images" section of the glTF 2.0 specification.
	const Array &entries = in_state_arg->json["images"];
	HashSet<String> used_names;
	for (int i = 0; i < entries.size(); i++) {
		const Dictionary entry = entries[i];
		CONTINUE_IF_MSG(!entry.has("uri") && !entry.has("bufferView"), "Invalid image definition in glTF file, it should specify an 'uri' or 'bufferView'.");
		ImageSource source;
		source.index = i;
		source.name = _claim_gltf_image_name(entry, i, used_names);
		source.base_path = in_base_path;
		const Error err = _parse_image(in_state_arg, entry, source);
		if (err != OK) {
			return err;
		}
	}
	print_verbose("glTF: Total images: " + itos(in_state_arg->images.size()));
	return OK;
}

// An error stops the whole import. A bad image only leaves a placeholder.
Error GLTFDocument::_parse_image(Ref<GLTFState> in_state_arg, const Dictionary &in_entry, ImageSource &io_source) {
	if (in_entry.has("uri") && in_entry.has("bufferView")) {
		PRINT_WARNING("Invalid image definition in glTF file using both 'uri' and 'bufferView'. 'uri' will take precedence.");
	}
	// Optional for files and data URIs. A buffer view has to name it.
	io_source.mime_type = in_entry.get("mimeType", String());
	const Error err = in_entry.has("uri") ? _read_image_uri(in_entry["uri"], io_source) : _read_image_view(in_state_arg, in_entry["bufferView"], io_source);
	if (err != OK) {
		return err;
	}
	if (io_source.texture.is_valid()) {
		_add_image(in_state_arg, io_source.texture, io_source.texture->get_image());
	} else if (io_source.bytes.is_empty()) {
		_add_missing_image(in_state_arg, io_source);
	} else {
		const Ref<Image> image = _decode_image(in_state_arg, io_source);
		image->set_name(io_source.name);
		_store_image(in_state_arg, io_source, image);
	}
	return OK;
}

Error GLTFDocument::_read_image_uri(const String &in_uri, ImageSource &io_source) {
	if (in_uri.begins_with("data:")) {
		io_source.bytes = _parse_base64_uri(in_uri);
		if (io_source.mime_type.is_empty() && in_uri.contains_char(';')) {
			// Skips the five characters of "data:" and stops at ";base64".
			io_source.mime_type = in_uri.substr(5, in_uri.find(";base64") - 5);
		}
		return OK;
	}
	const String &in_base_path = io_source.base_path;
	RETURN_VALUE_IF(in_base_path.is_empty(), ERR_INVALID_PARAMETER);
	// Windows paths can arrive with backslashes.
	const String path = in_base_path.path_join(in_uri.uri_file_decode()).replace_char('\\', '/');
	io_source.resource_uri = path.simplify_path();
	// The resource loader goes by file extension. The mime type only counts when that
	// fails, because loading from bytes embeds the image in the material.
	if (ResourceLoader::exists(io_source.resource_uri)) {
		io_source.texture = ResourceLoader::load(io_source.resource_uri, "Texture2D");
		if (io_source.texture.is_valid()) {
			return OK;
		}
	}
	if (io_source.mime_type.is_empty()) {
		io_source.mime_type = "image/" + io_source.resource_uri.get_extension();
	}
	io_source.bytes = FileAccess::get_file_as_bytes(io_source.resource_uri);
	return OK;
}

Error GLTFDocument::_read_image_view(Ref<GLTFState> in_state_arg, GLTFBufferViewIndex bvi, ImageSource &io_source) {
	RETURN_VALUE_IF_MSG(io_source.mime_type.is_empty(), ERR_FILE_CORRUPT, vformat("glTF: Image index '%d' specifies 'bufferView' but no 'mimeType', which is invalid.", io_source.index));
	RETURN_VALUE_IF_BAD_INDEX(bvi, in_state_arg->buffer_views.size(), ERR_PARAMETER_RANGE_ERROR);
	const Ref<GLTFBufferView> bv = in_state_arg->buffer_views[bvi];
	const GLTFBufferIndex bi = bv->buffer;
	RETURN_VALUE_IF_BAD_INDEX(bi, in_state_arg->buffers.size(), ERR_PARAMETER_RANGE_ERROR);
	RETURN_VALUE_IF(bv->byte_offset + bv->byte_length > in_state_arg->buffers[bi].size(), ERR_FILE_CORRUPT);
	io_source.bytes = in_state_arg->buffers[bi].slice(bv->byte_offset, bv->byte_offset + bv->byte_length);
	return OK;
}

// The two lists stay in step. A failed image leaves an empty pair to keep the indices.
void GLTFDocument::_add_image(Ref<GLTFState> in_state_arg, Ref<Texture2D> in_texture, Ref<Image> in_image_arg) {
	in_state_arg->images.push_back(in_texture);
	in_state_arg->source_images.push_back(in_image_arg);
}

void GLTFDocument::_add_missing_image(Ref<GLTFState> in_state_arg, const ImageSource &in_source) {
	// Only a file on disk has a resource URI to name in the warning.
	if (in_source.resource_uri.is_empty()) {
		PRINT_WARNING(vformat("glTF: Image index '%d' couldn't be loaded, no data found. Skipping it.", in_source.index));
	} else {
		PRINT_WARNING(vformat("glTF: Image index '%d' couldn't be loaded as a buffer of MIME type '%s' from URI: %s because there was no data to load. Skipping it.", in_source.index, in_source.mime_type, in_source.resource_uri));
	}
	_add_image(in_state_arg, Ref<Texture2D>(), Ref<Image>());
}

Ref<GLTFDocumentExtension> GLTFDocument::_decode_image_by_extension(Ref<GLTFState> in_state_arg, const ImageSource &in_source, Ref<Image> out_image) {
	for (Ref<GLTFDocumentExtension> ext : document_extensions) {
		CONTINUE_IF(ext.is_null());
		const Error err = ext->parse_image_data(in_state_arg, in_source.bytes, in_source.mime_type, out_image);
		CONTINUE_IF_MSG(err != OK, "glTF: Encountered error " + itos(err) + " when parsing image " + itos(in_source.index) + " in file " + in_state_arg->filename + ". Continuing.");
		if (!out_image->is_empty()) {
			return ext;
		}
	}
	return Ref<GLTFDocumentExtension>();
}

// Returns an empty image as a placeholder when nothing can read the bytes.
Ref<Image> GLTFDocument::_decode_image(Ref<GLTFState> in_state_arg, ImageSource &io_source) {
	Ref<Image> image;
	image.instantiate();
	const Ref<GLTFDocumentExtension> decoder = _decode_image_by_extension(in_state_arg, io_source, image);
	if (decoder.is_valid()) {
		io_source.file_extension = decoder->get_image_file_extension();
		return image;
	}
	// The mime type is tried first, then PNG and JPEG whatever it said. Real files in
	// production get it wrong, so this is more lenient than the specification.
	if (io_source.mime_type == "image/png") {
		image->load_png_from_buffer(io_source.bytes);
		io_source.file_extension = ".png";
	} else if (io_source.mime_type == "image/jpeg") {
		image->load_jpg_from_buffer(io_source.bytes);
		io_source.file_extension = ".jpg";
	}
	if (image->is_empty()) {
		image->load_png_from_buffer(io_source.bytes);
	}
	if (image->is_empty()) {
		image->load_jpg_from_buffer(io_source.bytes);
	}
	if (image->is_empty()) {
		PRINT_ERROR(vformat("glTF: Couldn't load image index '%d' with its given mimetype: %s.", io_source.index, io_source.mime_type));
	}
	return image;
}

// Also what extraction falls back to outside the editor.
static Ref<Texture2D> _make_gltf_embedded_texture(const Ref<Image> &in_image, bool in_basisu) {
	if (!in_basisu) {
		Ref<ImageTexture> plain;
		plain.instantiate();
		plain->set_name(in_image->get_name());
		plain->set_image(in_image);
		return plain;
	}
	Ref<PortableCompressedTexture2D> compressed;
	compressed.instantiate();
	compressed->set_name(in_image->get_name());
	compressed->set_keep_compressed_buffer(true);
	compressed->create_from_image(in_image, PortableCompressedTexture2D::COMPRESSION_MODE_BASIS_UNIVERSAL);
	return compressed;
}

void GLTFDocument::_store_image(Ref<GLTFState> in_state_arg, const ImageSource &in_source, Ref<Image> in_image_arg) {
	const GLTFState::HandleBinaryImageMode handling = in_state_arg->handle_binary_image_mode;
	if (in_image_arg->is_empty() || handling == GLTFState::HANDLE_BINARY_IMAGE_MODE_DISCARD_TEXTURES) {
		_add_image(in_state_arg, Ref<Texture2D>(), Ref<Image>());
		return;
	}
#ifdef TOOLS_ENABLED
	// Importing only works in the editor. ResourceLoader::import crashes elsewhere.
	if (Engine::get_singleton()->is_editor_hint() && handling == GLTFState::HANDLE_BINARY_IMAGE_MODE_EXTRACT_TEXTURES) {
		Ref<Texture2D> extracted;
		if (_extract_image(in_state_arg, in_source, in_image_arg, extracted) != OK) {
			return;
		}
		if (extracted.is_valid()) {
			_add_image(in_state_arg, extracted, extracted->get_image());
			return;
		}
	}
#endif // TOOLS_ENABLED
	_add_image(in_state_arg, _make_gltf_embedded_texture(in_image_arg, handling == GLTFState::HANDLE_BINARY_IMAGE_MODE_EMBED_AS_BASISU), in_image_arg);
}

#ifdef TOOLS_ENABLED
// Where an extracted image goes, and what has to happen to get it there.
struct GLTFImageExtraction {
	String path;
	Dictionary generator_parameters;
	bool write = true;
	bool import = true;
};

static GLTFImageExtraction _plan_gltf_image_extraction(const Ref<GLTFState> &in_state, const String &in_resource_uri, const String &in_file_name) {
	GLTFImageExtraction plan;
	// A file that already sits in the project is used where it is.
	if (!in_resource_uri.is_empty() && !in_resource_uri.begins_with("res://.orblit/imported") && !in_resource_uri.begins_with("res://..")) {
		plan.path = in_resource_uri;
		plan.write = !FileAccess::exists(plan.path);
		return plan;
	}
	plan.path = in_state->get_extract_path().path_join(in_state->get_extract_prefix() + "_" + in_file_name);
	if (!FileAccess::exists(plan.path + ".import")) {
		return plan;
	}
	Ref<ConfigFile> config;
	config.instantiate();
	config->load(plan.path + ".import");
	if (config->has_section_key("remap", "generator_parameters")) {
		plan.generator_parameters = (Dictionary)config->get_value("remap", "generator_parameters");
	}
	// Without a stored hash the file did not come from a glTF import. Leave it alone.
	if (!plan.generator_parameters.has("md5")) {
		plan.write = false;
		plan.import = false;
	}
	return plan;
}

// Rewriting an unchanged image would throw away edits to its import settings.
static void _skip_unchanged_gltf_image(GLTFImageExtraction &io_plan, const Vector<uint8_t> &in_pixels) {
	if (!io_plan.write) {
		return;
	}
	const String old_md5 = io_plan.generator_parameters["md5"];
	unsigned char hash[16];
	CryptoCore::md5(in_pixels.ptr(), in_pixels.size(), hash);
	const String new_md5 = String::hex_encode_buffer(hash, 16);
	io_plan.generator_parameters["md5"] = new_md5;
	if (new_md5 == old_md5) {
		io_plan.write = false;
		io_plan.import = false;
	}
}

// The original bytes are kept when their format is known. Otherwise the pixels go out as PNG.
static Error _write_gltf_extracted_image(const String &in_path, const Ref<Image> &in_image, const Vector<uint8_t> &in_original, const String &in_original_extension) {
	Error err = OK;
	if (in_original_extension.is_empty()) {
		err = in_image->save_png(in_path);
		RETURN_VALUE_IF(err != OK, err);
	} else {
		Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);
		RETURN_VALUE_IF(err != OK, err);
		file->store_buffer(in_original);
		file->close();
	}
	return OK;
}

static void _import_gltf_extracted_image(const GLTFImageExtraction &in_plan) {
	HashMap<StringName, Variant> custom_options;
	custom_options[CACHED_NAME("mipmaps/generate")] = true;
	EditorFileSystem::get_singleton()->update_file(in_plan.path);
	// An empty importer name keeps the project defaults.
	EditorFileSystem::get_singleton()->reimport_append(in_plan.path, custom_options, String(), in_plan.generator_parameters);
}

// Leaves the texture null when the image should be embedded after all.
Error GLTFDocument::_extract_image(Ref<GLTFState> in_state_arg, const ImageSource &in_source, Ref<Image> in_image_arg, Ref<Texture2D> &out_texture) {
	if (in_state_arg->extract_path.is_empty()) {
		PRINT_WARNING("glTF: Couldn't extract image because the base and extract paths are empty. It will be loaded directly instead, uncompressed.");
		return OK;
	}
	if (in_state_arg->extract_path.begins_with("res://.orblit/imported")) {
		PRINT_WARNING(vformat("glTF: Extract path is in the imported directory. Image index '%d' will be loaded directly, uncompressed.", in_source.index));
		return OK;
	}
	if (in_image_arg->get_name().is_empty()) {
		PRINT_WARNING(vformat("glTF: Image index '%d' did not have a name. It will be automatically given a name based on its index.", in_source.index));
		in_image_arg->set_name(itos(in_source.index));
	}
	const String extension = in_source.file_extension.is_empty() ? String(".png") : in_source.file_extension;
	GLTFImageExtraction plan = _plan_gltf_image_extraction(in_state_arg, in_source.resource_uri, in_image_arg->get_name() + extension);
	_skip_unchanged_gltf_image(plan, in_image_arg->get_data());
	if (plan.write) {
		const Error err = _write_gltf_extracted_image(plan.path, in_image_arg, in_source.bytes, in_source.file_extension);
		if (err != OK) {
			return err;
		}
	}
	if (plan.import) {
		_import_gltf_extracted_image(plan);
	}
	out_texture = ResourceLoader::load(plan.path, "Texture2D");
	if (out_texture.is_null()) {
		PRINT_WARNING(vformat("glTF: Image index '%d' with the name '%s' resolved to %s couldn't be imported. It will be loaded directly instead, uncompressed.", in_source.index, in_image_arg->get_name(), plan.path));
	}
	return OK;
}
#endif // TOOLS_ENABLED
