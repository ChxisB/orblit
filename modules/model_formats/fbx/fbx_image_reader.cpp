/**************************************************************************/
/*  fbx_image_reader.cpp                                                  */

// FBXDocument: the file's images, and the textures that show them.

#include "fbx_convert.h"
#include "fbx_document.h"

#include "core/config/engine.h"
#include "core/crypto/crypto_core.h"
#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/resource_loader.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/portable_compressed_texture.h"

#ifdef TOOLS_ENABLED
#include "editor/file_system/editor_file_system.h"
#endif

namespace {

struct ImageLoader {
	const char *extension;
	Error (Image::*load)(const Vector<uint8_t> &);
};

constexpr ImageLoader IMAGE_LOADERS[] = {
	{ ".png", &Image::load_png_from_buffer },
	{ ".jpg", &Image::load_jpg_from_buffer },
	{ ".tga", &Image::load_tga_from_buffer },
};

// Exporters often leave textures in a folder of one of these names, somewhere
// above the model.
constexpr const char *TEXTURE_FOLDERS[] = { "", "textures/", "Textures/", "images/", "Images/", "materials/", "Materials/", "maps/", "Maps/", "tex/", "Tex/" };

// Where the file is: at its own path, or under a texture folder at or above
// in_folder. Empty when it is nowhere.
String existing_texture_path(const String &in_folder, const String &in_path) {
	if (FileAccess::exists(in_path)) {
		return in_path.strip_edges();
	}
	const String file_name = in_path.get_file();
	String folder = in_folder;
	while (!folder.is_empty()) {
		for (const char *subfolder : TEXTURE_FOLDERS) {
			const String candidate = folder.path_join(subfolder + file_name);
			if (FileAccess::exists(candidate)) {
				return candidate.strip_edges();
			}
		}
		const String parent = folder.get_base_dir();
		if (parent == folder) {
			break;
		}
		folder = parent;
	}
	return String();
}

// An absolute path is one from the author's machine, so only its file name counts.
String texture_path_of(const ufbx_texture_file &in_file, const String &in_folder) {
	String path = FBXConvert::to_string(in_file.filename);
	if (path.is_absolute_path()) {
		path = path.get_file();
	}
	if (!in_folder.is_empty()) {
		path = in_folder.path_join(path);
	}
	return path.simplify_path();
}

// The image packed inside the model. Empty when the model only names a file.
Vector<uint8_t> packed_bytes(const ufbx_texture_file &in_file) {
	Vector<uint8_t> bytes;
	if (in_file.content.size > 0 && in_file.content.size <= INT_MAX) {
		bytes.resize(int(in_file.content.size));
		memcpy(bytes.ptrw(), in_file.content.data, in_file.content.size);
	}
	return bytes;
}

Ref<Texture2D> embedded_texture(const Ref<Image> &in_image, bool in_compressed) {
	if (in_compressed) {
		Ref<PortableCompressedTexture2D> texture;
		texture.instantiate();
		texture->set_name(in_image->get_name());
		texture->set_keep_compressed_buffer(true);
		texture->create_from_image(in_image, PortableCompressedTexture2D::COMPRESSION_MODE_BASIS_UNIVERSAL);
		return texture;
	}
	Ref<ImageTexture> texture;
	texture.instantiate();
	texture->set_name(in_image->get_name());
	texture->set_image(in_image);
	return texture;
}

#ifdef TOOLS_ENABLED
// The parameters to write and import the image with. Empty when the file on disk
// is to stay: it already holds these pixels, or no model import wrote it.
Dictionary parameters_for_stale_file(const String &in_file_path, const Vector<uint8_t> &in_pixels) {
	Dictionary parameters;
	const String import_path = in_file_path + ".import";
	if (FileAccess::exists(import_path)) {
		Ref<ConfigFile> config;
		config.instantiate();
		config->load(import_path);
		if (config->has_section_key("remap", "generator_parameters")) {
			parameters = (Dictionary)config->get_value("remap", "generator_parameters");
		}
		if (!parameters.has("md5")) {
			return Dictionary();
		}
	}
	unsigned char hash[16];
	CryptoCore::md5(in_pixels.ptr(), in_pixels.size(), hash);
	const String checksum = String::hex_encode_buffer(hash, 16);
	if (String(parameters.get("md5", String())) == checksum) {
		return Dictionary();
	}
	parameters["md5"] = checksum;
	return parameters;
}

void import_written_file(const String &in_file_path, const Dictionary &in_parameters) {
	HashMap<StringName, Variant> options;
	options[CACHED_NAME("mipmaps/generate")] = true;
	EditorFileSystem::get_singleton()->update_file(in_file_path);
	EditorFileSystem::get_singleton()->reimport_append(in_file_path, options, String(), in_parameters);
}
#endif // TOOLS_ENABLED

} // namespace

GLTFImageIndex FBXDocument::_add_image(Ref<FBXState> in_state_arg, const Ref<Texture2D> &in_texture, const Ref<Image> &in_source) {
	in_state_arg->images.push_back(in_texture);
	in_state_arg->source_images.push_back(in_source);
	return in_state_arg->images.size() - 1;
}

// An image from the file that cannot be had still takes its place in the list,
// so that later indices do not move. A generated one has no place to keep.
GLTFImageIndex FBXDocument::_add_missing_image(Ref<FBXState> in_state_arg, int in_index) {
	if (in_index < 0) {
		return -1;
	}
	return _add_image(in_state_arg, Ref<Texture2D>(), Ref<Image>());
}

Ref<Image> FBXDocument::_parse_image_bytes_into_image(const Vector<uint8_t> &in_bytes_arg, const String &in_filename, int in_index) {
	Ref<Image> image;
	image.instantiate();
	// The name says what to try first. Names can be wrong, so each loader also
	// gets a turn.
	const String filename_lower = in_filename.to_lower();
	for (const ImageLoader &loader : IMAGE_LOADERS) {
		if (filename_lower.ends_with(loader.extension)) {
			(image.ptr()->*loader.load)(in_bytes_arg);
		}
	}
	for (const ImageLoader &loader : IMAGE_LOADERS) {
		if (image->is_empty()) {
			(image.ptr()->*loader.load)(in_bytes_arg);
		}
	}
	// The empty image stays as a placeholder.
	if (image->is_empty()) {
		PRINT_ERROR(vformat("FBX: Couldn't load image index '%d'", in_index));
	}
	return image;
}

// in_index is the image's place in the file, or negative for one the importer made.
GLTFImageIndex FBXDocument::_parse_image_save_image(Ref<FBXState> in_state_arg, int in_index, const Ref<Image> &in_image_arg) {
	const FBXState::HandleBinaryImageMode handling = FBXState::HandleBinaryImageMode(in_state_arg->handle_binary_image_mode);
	if (in_image_arg->is_empty() || handling == FBXState::HANDLE_BINARY_IMAGE_MODE_DISCARD_TEXTURES) {
		return _add_missing_image(in_state_arg, in_index);
	}
#ifdef TOOLS_ENABLED
	// Only the editor can import a written file. Elsewhere the image is embedded.
	if (Engine::get_singleton()->is_editor_hint() && handling == FBXState::HANDLE_BINARY_IMAGE_MODE_EXTRACT_TEXTURES) {
		if (in_state_arg->base_path.is_empty()) {
			return _add_missing_image(in_state_arg, in_index);
		}
		if (in_image_arg->get_name().is_empty()) {
			if (in_index >= 0) {
				PRINT_WARNING(vformat("FBX: Image index '%d' couldn't be named. Skipping it.", in_index));
			}
			return _add_missing_image(in_state_arg, in_index);
		}
		const String file_path = in_state_arg->get_base_path().path_join(in_state_arg->filename.get_basename() + "_" + in_image_arg->get_name()) + ".png";
		const Dictionary parameters = parameters_for_stale_file(file_path, in_image_arg->get_data());
		if (!parameters.is_empty()) {
			const Error err = in_image_arg->save_png(file_path);
			RETURN_VALUE_IF(err != OK, -1);
			import_written_file(file_path, parameters);
		}
		const Ref<Texture2D> saved = ResourceLoader::load(existing_texture_path(in_state_arg->get_base_path(), file_path), "Texture2D");
		if (saved.is_valid()) {
			return _add_image(in_state_arg, saved, saved->get_image());
		}
		if (in_index >= 0) {
			PRINT_WARNING(vformat("FBX: Image index '%d' couldn't be loaded with the name: %s. Skipping it.", in_index, in_image_arg->get_name()));
		}
		return _add_missing_image(in_state_arg, in_index);
	}
#endif // TOOLS_ENABLED
	const bool compressed = handling == FBXState::HANDLE_BINARY_IMAGE_MODE_EMBED_AS_BASISU;
	return _add_image(in_state_arg, embedded_texture(in_image_arg, compressed), in_image_arg);
}

Error FBXDocument::_parse_images(Ref<FBXState> in_state_arg, const String &in_base_path) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);

	const ufbx_texture_file_list &files = in_state_arg->scene->texture_files;
	for (int texture_i = 0; texture_i < int(files.count); texture_i++) {
		const String path = texture_path_of(files[texture_i], in_base_path);
		Vector<uint8_t> data = packed_bytes(files[texture_i]);
		if (data.is_empty()) {
			// A texture the project has already imported is used as it is.
			const Ref<Texture2D> texture = ResourceLoader::load(existing_texture_path(in_state_arg->get_base_path(), path), "Texture2D");
			if (texture.is_valid()) {
				_add_image(in_state_arg, texture, texture->get_image());
				continue;
			}
			data = FileAccess::get_file_as_bytes(path);
			if (data.is_empty()) {
				PRINT_WARNING(vformat("FBX: Image index '%d' couldn't be loaded from path: %s because there was no data to load. Skipping it.", texture_i, path));
				_add_missing_image(in_state_arg, texture_i);
				continue;
			}
		}
		const Ref<Image> image = _parse_image_bytes_into_image(data, path, texture_i);
		image->set_name(itos(texture_i));
		_parse_image_save_image(in_state_arg, texture_i, image);
	}

	// One texture per file, in the same order, so a file index names its texture.
	for (int texture_i = 0; texture_i < int(files.count); texture_i++) {
		Ref<GLTFTexture> texture;
		texture.instantiate();
		texture->set_src_image(GLTFImageIndex(texture_i));
		in_state_arg->textures.push_back(texture);
	}

	print_verbose("FBX: Total images: " + itos(in_state_arg->images.size()));
	return OK;
}

Ref<Texture2D> FBXDocument::_get_texture(Ref<FBXState> in_state_arg, const GLTFTextureIndex in_texture, int in_texture_types) {
	RETURN_VALUE_IF_BAD_INDEX(in_texture, in_state_arg->textures.size(), Ref<Texture2D>());
	const GLTFImageIndex image = in_state_arg->textures[in_texture]->get_src_image();
	RETURN_VALUE_IF_BAD_INDEX(image, in_state_arg->images.size(), Ref<Texture2D>());
	if (FBXState::HandleBinaryImageMode(in_state_arg->handle_binary_image_mode) != FBXState::HANDLE_BINARY_IMAGE_MODE_EMBED_AS_BASISU) {
		return in_state_arg->images[image];
	}
	RETURN_VALUE_IF_BAD_INDEX(image, in_state_arg->source_images.size(), Ref<Texture2D>());
	// The placeholder for an image that never loaded has nothing to compress.
	if (in_state_arg->source_images[image].is_null()) {
		return in_state_arg->images[image];
	}
	// How the texture is used changes how it compresses, so compress it again.
	Ref<Image> new_img = in_state_arg->source_images[image]->duplicate();
	RETURN_VALUE_IF(new_img.is_null(), Ref<Texture2D>());
	new_img->generate_mipmaps();
	Ref<PortableCompressedTexture2D> compressed;
	compressed.instantiate();
	compressed->set_keep_compressed_buffer(true);
	compressed->create_from_image(new_img, PortableCompressedTexture2D::COMPRESSION_MODE_BASIS_UNIVERSAL, in_texture_types != 0);
	in_state_arg->images.write[image] = compressed;
	in_state_arg->source_images.write[image] = new_img;
	return in_state_arg->images[image];
}
