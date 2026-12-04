/**************************************************************************/
/*  compressed_texture.cpp                                                */

#include "compressed_texture.h"

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "scene/resources/bit_map.h"
#include "systems/rendering/rendering_system.h"

Error CompressedTexture2D::_load_data(const String &in_path, int &out_width_arg, int &out_height_arg, Ref<Image> &image, bool &out_request_3d, bool &out_request_normal, bool &out_request_roughness, int &mipmap_limit) {
	alpha_cache.unref();

	RETURN_VALUE_IF(image.is_null(), ERR_INVALID_PARAMETER);

	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(f.is_null(), ERR_CANT_OPEN, vformat("Unable to open file: %s.", in_path));

	uint8_t header[4];
	f->get_buffer(header, 4);
	if (header[0] != 'G' || header[1] != 'S' || header[2] != 'T' || header[3] != '2') {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_CORRUPT, "Compressed texture file is corrupt (Bad header).");
	}

	uint32_t version = f->get_32();

	if (version > FORMAT_VERSION) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_CORRUPT, "Compressed texture file is too new.");
	}
	out_width_arg = f->get_32();
	out_height_arg = f->get_32();

#ifdef TOOLS_ENABLED
	// df is only used in editor builds at the moment.
	uint32_t df = f->get_32(); //data format
#else
	f->get_32();
#endif

	//skip reserved
	mipmap_limit = int(f->get_32());
	//reserved
	f->get_32();
	f->get_32();
	f->get_32();

#ifdef TOOLS_ENABLED

	out_request_3d = request_3d_callback && df & FORMAT_BIT_DETECT_3D;
	out_request_roughness = request_roughness_callback && df & FORMAT_BIT_DETECT_ROUGNESS;
	out_request_normal = request_normal_callback && df & FORMAT_BIT_DETECT_NORMAL;

#else

	out_request_3d = false;
	out_request_roughness = false;
	out_request_normal = false;

#endif

	image = load_image_from_file(f);

	if (image.is_null() || image->is_empty()) {
		return ERR_CANT_OPEN;
	}

	return OK;
}

void CompressedTexture2D::set_path(const String &in_path, bool in_take_over) {
	if (texture.is_valid()) {
		RenderingSystem::get_singleton()->texture_set_path(texture, in_path);
	}

	Resource::set_path(in_path, in_take_over);
}

void CompressedTexture2D::_requested_3d(void *in_ud) {
	CompressedTexture2D *ct = (CompressedTexture2D *)in_ud;
	Ref<CompressedTexture2D> ctex(ct);
	RETURN_IF_NULL(request_3d_callback);
	request_3d_callback(ctex);
}

void CompressedTexture2D::_requested_roughness(void *in_ud, const String &in_normal_path, RenderingSystemEnums::TextureDetectRoughnessChannel in_roughness_channel) {
	CompressedTexture2D *ct = (CompressedTexture2D *)in_ud;
	Ref<CompressedTexture2D> ctex(ct);
	RETURN_IF_NULL(request_roughness_callback);
	request_roughness_callback(ctex, in_normal_path, in_roughness_channel);
}

void CompressedTexture2D::_requested_normal(void *in_ud) {
	CompressedTexture2D *ct = (CompressedTexture2D *)in_ud;
	Ref<CompressedTexture2D> ctex(ct);
	RETURN_IF_NULL(request_normal_callback);
	request_normal_callback(ctex);
}

CompressedTexture2D::TextureFormatRequestCallback CompressedTexture2D::request_3d_callback = nullptr;
CompressedTexture2D::TextureFormatRoughnessRequestCallback CompressedTexture2D::request_roughness_callback = nullptr;
CompressedTexture2D::TextureFormatRequestCallback CompressedTexture2D::request_normal_callback = nullptr;

Image::Format CompressedTexture2D::get_format() const {
	return format;
}

int CompressedTexture2D::get_mipmap_count() const {
	return mipmaps ? Image::get_image_required_mipmaps(w, h, format) : 0;
}

bool CompressedTexture2D::has_mipmaps() const {
	return mipmaps;
}

Error CompressedTexture2D::load(const String &in_path) {
	int lw, lh;
	Ref<Image> image;
	image.instantiate();

	bool request_3d;
	bool request_normal;
	bool request_roughness;
	int mipmap_limit;

	RETURN_IF_ERROR(_load_data(in_path, lw, lh, image, request_3d, request_normal, request_roughness, mipmap_limit));

	if (texture.is_valid()) {
		RID new_texture = RS::get_singleton()->texture_2d_create(image);
		RS::get_singleton()->texture_replace(texture, new_texture);
	} else {
		texture = RS::get_singleton()->texture_2d_create(image);
	}
	if (lw || lh) {
		RS::get_singleton()->texture_set_size_override(texture, lw, lh);
	}

	w = lw;
	h = lh;
	path_to_file = in_path;
	format = image->get_format();
	mipmaps = image->has_mipmaps();

	if (get_path().is_empty()) {
		//temporarily set path if no path set for resource, helps find errors
		RenderingSystem::get_singleton()->texture_set_path(texture, in_path);
	}

#ifdef TOOLS_ENABLED

	if (request_3d) {
		//print_line("request detect 3D at " + in_path);
		RS::get_singleton()->texture_set_detect_3d_callback(texture, _requested_3d, this);
	} else {
		//print_line("not requesting detect 3D at " + in_path);
		RS::get_singleton()->texture_set_detect_3d_callback(texture, nullptr, nullptr);
	}

	if (request_roughness) {
		//print_line("request detect srgb at " + in_path);
		RS::get_singleton()->texture_set_detect_roughness_callback(texture, _requested_roughness, this);
	} else {
		//print_line("not requesting detect srgb at " + in_path);
		RS::get_singleton()->texture_set_detect_roughness_callback(texture, nullptr, nullptr);
	}

	if (request_normal) {
		//print_line("request detect srgb at " + in_path);
		RS::get_singleton()->texture_set_detect_normal_callback(texture, _requested_normal, this);
	} else {
		//print_line("not requesting detect normal at " + in_path);
		RS::get_singleton()->texture_set_detect_normal_callback(texture, nullptr, nullptr);
	}

#endif
	notify_property_list_changed();
	emit_changed();
	return OK;
}

String CompressedTexture2D::get_load_path() const {
	return path_to_file;
}

int CompressedTexture2D::get_width() const {
	return w;
}

int CompressedTexture2D::get_height() const {
	return h;
}

RID CompressedTexture2D::get_rid() const {
	if (!texture.is_valid()) {
		texture = RS::get_singleton()->texture_2d_placeholder_create();
	}
	return texture;
}

void CompressedTexture2D::draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate, bool in_transpose) const {
	if ((w | h) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect(in_canvas_item, Rect2(in_pos_arg, Size2(w, h)), texture, false, in_modulate, in_transpose);
}

void CompressedTexture2D::draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile, const Color &in_modulate, bool in_transpose) const {
	if ((w | h) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect(in_canvas_item, in_rect_arg, texture, in_tile, in_modulate, in_transpose);
}

void CompressedTexture2D::draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate, bool in_transpose, bool in_clip_uv) const {
	if ((w | h) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect_region(in_canvas_item, in_rect_arg, texture, in_src_rect, in_modulate, in_transpose, in_clip_uv);
}

bool CompressedTexture2D::has_alpha() const {
	return false;
}

Ref<Image> CompressedTexture2D::get_image() const {
	if (texture.is_valid()) {
		return RS::get_singleton()->texture_2d_get(texture);
	} else {
		return Ref<Image>();
	}
}

bool CompressedTexture2D::is_pixel_opaque(int in_x_arg, int in_y_arg) const {
	if (alpha_cache.is_null()) {
		Ref<Image> img = get_image();
		if (img.is_valid()) {
			if (img->is_compressed()) { //must decompress, if compressed
				Ref<Image> decom = img->duplicate();
				decom->decompress();
				img = decom;
			}

			alpha_cache.instantiate();
			alpha_cache->create_from_image_alpha(img);
		}
	}

	if (alpha_cache.is_valid()) {
		int aw = int(alpha_cache->get_size().width);
		int ah = int(alpha_cache->get_size().height);
		if (aw == 0 || ah == 0) {
			return true;
		}

		int x = in_x_arg * aw / w;
		int y = in_y_arg * ah / h;

		x = CLAMP(x, 0, aw - 1);
		y = CLAMP(y, 0, ah - 1);

		return alpha_cache->get_bit(x, y);
	}

	return true;
}

void CompressedTexture2D::reload_from_file() {
	String path = get_path();
	if (!path.is_resource_file()) {
		return;
	}

	path = ResourceLoader::path_remap(path); //remap for translation
	path = ResourceLoader::import_remap(path); //remap for import
	if (!path.is_resource_file()) {
		return;
	}

	load(path);
}

Ref<Image> CompressedTexture2D::load_image_from_file(Ref<FileAccess> f) {
	uint32_t data_format = f->get_32();
	uint32_t w = f->get_16();
	uint32_t h = f->get_16();
	uint32_t mipmaps = f->get_32();
	Image::Format format = Image::Format(f->get_32());

	if (data_format == DATA_FORMAT_PNG || data_format == DATA_FORMAT_WEBP) {
		//look for a PNG or WebP file inside
		//mipmaps need to be read independently, they will be later combined
		Vector<Ref<Image>> mipmap_images;
		uint64_t total_size = 0;

		for (uint32_t i = 0; i < mipmaps + 1; i++) {
			uint32_t size = f->get_32();

			Vector<uint8_t> pv;
			pv.resize(size);
			{
				uint8_t *wr = pv.ptrw();
				f->get_buffer(wr, size);
			}

			Ref<Image> img;
			if (data_format == DATA_FORMAT_PNG && Image::png_unpacker) {
				img = Image::png_unpacker(pv);
			} else if (data_format == DATA_FORMAT_WEBP && Image::webp_unpacker) {
				img = Image::webp_unpacker(pv);
			}

			if (img.is_null() || img->is_empty()) {
				RETURN_VALUE_IF(img.is_null() || img->is_empty(), Ref<Image>());
			}
			// If the image is compressed and its format doesn't match the desired format, return an empty reference.
			// This is done to avoid recompressing the image on load.
			RETURN_VALUE_IF(img->is_compressed() && format != img->get_format(), Ref<Image>());

			// The format will actually be the format of the header,
			// as it may have changed on compression.
			if (format != img->get_format()) {
				// Convert the image to the desired format.
				// Note: We are not decompressing the image here, just changing its format.
				// It's important that all images in the texture array share the same format for correct rendering.
				img->convert(format);
			}

			total_size += img->get_data().size();

			mipmap_images.push_back(img);
		}

		//print_line("mipmap read total: " + itos(mipmap_images.size()));

		Ref<Image> image;
		image.instantiate();

		if (mipmap_images.size() == 1) {
			//only one image (which will most likely be the case anyway for this format)
			image = mipmap_images[0];
			return image;

		} else {
			//rarer use case, but needs to be supported
			Vector<uint8_t> img_data;
			img_data.resize(total_size);

			{
				uint8_t *wr = img_data.ptrw();

				int ofs = 0;
				for (int i = 0; i < mipmap_images.size(); i++) {
					Vector<uint8_t> id = mipmap_images[i]->get_data();
					int len = id.size();
					const uint8_t *r = id.ptr();
					memcpy(&wr[ofs], r, len);
					ofs += len;
				}
			}

			image->set_data(w, h, true, mipmap_images[0]->get_format(), img_data);
			return image;
		}

	} else if (data_format == DATA_FORMAT_BASIS_UNIVERSAL) {
		uint32_t size = f->get_32();
		Vector<uint8_t> pv;
		pv.resize(size);
		{
			uint8_t *wr = pv.ptrw();
			f->get_buffer(wr, size);
		}
		Ref<Image> img;
		img = Image::basis_universal_unpacker(pv);
		if (img.is_null() || img->is_empty()) {
			RETURN_VALUE_IF(img.is_null() || img->is_empty(), Ref<Image>());
		}
		format = img->get_format();
		return img;
	} else if (data_format == DATA_FORMAT_IMAGE) {
		int64_t size = Image::get_image_data_size(w, h, format, mipmaps > 0);
		Vector<uint8_t> data;
		data.resize(size);
		f->get_buffer(data.ptrw(), size);

		return Image::create_from_data(w, h, mipmaps > 0, format, data);
	}

	return Ref<Image>();
}

void CompressedTexture2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("load", "path"), &CompressedTexture2D::load);
	ClassRegistry::bind_method(D_METHOD("get_load_path"), &CompressedTexture2D::get_load_path);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "load_path", PROPERTY_HINT_FILE, "*.ctex"), "load", "get_load_path");
}

CompressedTexture2D::~CompressedTexture2D() {
	if (texture.is_valid()) {
		RETURN_IF_NULL(RenderingSystem::get_singleton());
		RS::get_singleton()->free_rid(texture);
	}
}

void CompressedTexture3D::set_path(const String &in_path, bool in_take_over) {
	if (texture.is_valid()) {
		RenderingSystem::get_singleton()->texture_set_path(texture, in_path);
	}

	Resource::set_path(in_path, in_take_over);
}

Image::Format CompressedTexture3D::get_format() const {
	return format;
}

Error CompressedTexture3D::_load_data(const String &in_path, Vector<Ref<Image>> &out_data_arg, Image::Format &out_format, int &out_width_arg, int &out_height_arg, int &out_depth, bool &out_mipmaps) {
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(f.is_null(), ERR_CANT_OPEN, vformat("Unable to open file: %s.", in_path));

	uint8_t header[4];
	f->get_buffer(header, 4);
	RETURN_VALUE_IF(header[0] != 'G' || header[1] != 'S' || header[2] != 'T' || header[3] != 'L', ERR_FILE_UNRECOGNIZED);

	//stored as compressed textures (used for lossless and lossy compression)
	uint32_t version = f->get_32();

	if (version > FORMAT_VERSION) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_CORRUPT, "Compressed texture file is too new.");
	}

	out_depth = f->get_32(); //depth
	f->get_32(); //ignored (mode)
	f->get_32(); // ignored (data format)

	f->get_32(); //ignored
	int mipmap_count = f->get_32();
	f->get_32(); //ignored
	f->get_32(); //ignored

	out_mipmaps = mipmap_count != 0;

	out_data_arg.clear();

	for (int i = 0; i < (out_depth + mipmap_count); i++) {
		Ref<Image> image = CompressedTexture2D::load_image_from_file(f);
		RETURN_VALUE_IF(image.is_null() || image->is_empty(), ERR_CANT_OPEN);
		if (i == 0) {
			out_format = image->get_format();
			out_width_arg = image->get_width();
			out_height_arg = image->get_height();
		}
		out_data_arg.push_back(image);
	}

	return OK;
}

Error CompressedTexture3D::load(const String &in_path) {
	Vector<Ref<Image>> data;

	int tw, th, td;
	Image::Format tfmt;
	bool tmm;

	RETURN_IF_ERROR(_load_data(in_path, data, tfmt, tw, th, td, tmm));

	if (texture.is_valid()) {
		RID new_texture = RS::get_singleton()->texture_3d_create(tfmt, tw, th, td, tmm, data);
		RS::get_singleton()->texture_replace(texture, new_texture);
	} else {
		texture = RS::get_singleton()->texture_3d_create(tfmt, tw, th, td, tmm, data);
	}

	w = tw;
	h = th;
	d = td;
	mipmaps = tmm;
	format = tfmt;

	path_to_file = in_path;

	if (get_path().is_empty()) {
		//temporarily set path if no path set for resource, helps find errors
		RenderingSystem::get_singleton()->texture_set_path(texture, in_path);
	}

	notify_property_list_changed();
	emit_changed();
	return OK;
}

String CompressedTexture3D::get_load_path() const {
	return path_to_file;
}

int CompressedTexture3D::get_width() const {
	return w;
}

int CompressedTexture3D::get_height() const {
	return h;
}

int CompressedTexture3D::get_depth() const {
	return d;
}

bool CompressedTexture3D::has_mipmaps() const {
	return mipmaps;
}

RID CompressedTexture3D::get_rid() const {
	if (!texture.is_valid()) {
		texture = RS::get_singleton()->texture_3d_placeholder_create();
	}
	return texture;
}

Vector<Ref<Image>> CompressedTexture3D::get_data() const {
	if (texture.is_valid()) {
		return RS::get_singleton()->texture_3d_get(texture);
	} else {
		return Vector<Ref<Image>>();
	}
}

void CompressedTexture3D::reload_from_file() {
	String path = get_path();
	if (!path.is_resource_file()) {
		return;
	}

	path = ResourceLoader::path_remap(path); //remap for translation
	path = ResourceLoader::import_remap(path); //remap for import
	if (!path.is_resource_file()) {
		return;
	}

	load(path);
}

void CompressedTexture3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("load", "path"), &CompressedTexture3D::load);
	ClassRegistry::bind_method(D_METHOD("get_load_path"), &CompressedTexture3D::get_load_path);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "load_path", PROPERTY_HINT_FILE, "*.ctex"), "load", "get_load_path");
}

CompressedTexture3D::~CompressedTexture3D() {
	if (texture.is_valid()) {
		RETURN_IF_NULL(RenderingSystem::get_singleton());
		RS::get_singleton()->free_rid(texture);
	}
}

void CompressedTextureLayered::set_path(const String &in_path, bool in_take_over) {
	if (texture.is_valid()) {
		RenderingSystem::get_singleton()->texture_set_path(texture, in_path);
	}

	Resource::set_path(in_path, in_take_over);
}

Image::Format CompressedTextureLayered::get_format() const {
	return format;
}

Error CompressedTextureLayered::_load_data(const String &in_path, Vector<Ref<Image>> &images, int &mipmap_limit) {
	RETURN_VALUE_IF(images.size() != 0, ERR_INVALID_PARAMETER);

	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(f.is_null(), ERR_CANT_OPEN, vformat("Unable to open file: %s.", in_path));

	uint8_t header[4];
	f->get_buffer(header, 4);
	if (header[0] != 'G' || header[1] != 'S' || header[2] != 'T' || header[3] != 'L') {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_CORRUPT, "Compressed texture layered file is corrupt (Bad header).");
	}

	uint32_t version = f->get_32();

	if (version > FORMAT_VERSION) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_CORRUPT, "Compressed texture file is too new.");
	}

	uint32_t layer_count = f->get_32(); //layer count
	uint32_t type = f->get_32(); //layer count
	RETURN_VALUE_IF((int)type != layered_type, ERR_INVALID_DATA);

	/* uint32_t df = */ f->get_32(); //data format (currently unused)
	mipmap_limit = int(f->get_32());
	//reserved
	f->get_32();
	f->get_32();
	f->get_32();

	images.resize(layer_count);

	for (uint32_t i = 0; i < layer_count; i++) {
		Ref<Image> image = CompressedTexture2D::load_image_from_file(f);
		RETURN_VALUE_IF(image.is_null() || image->is_empty(), ERR_CANT_OPEN);
		images.write[i] = image;
	}

	return OK;
}

Error CompressedTextureLayered::load(const String &in_path) {
	Vector<Ref<Image>> images;

	int mipmap_limit;

	RETURN_IF_ERROR(_load_data(in_path, images, mipmap_limit));

	if (texture.is_valid()) {
		RID new_texture = RS::get_singleton()->texture_2d_layered_create(images, RenderingSystemEnums::TextureLayeredType(layered_type));
		RS::get_singleton()->texture_replace(texture, new_texture);
	} else {
		texture = RS::get_singleton()->texture_2d_layered_create(images, RenderingSystemEnums::TextureLayeredType(layered_type));
	}

	w = images[0]->get_width();
	h = images[0]->get_height();
	mipmaps = images[0]->has_mipmaps();
	format = images[0]->get_format();
	layers = images.size();

	path_to_file = in_path;

	if (get_path().is_empty()) {
		//temporarily set path if no path set for resource, helps find errors
		RenderingSystem::get_singleton()->texture_set_path(texture, in_path);
	}

	notify_property_list_changed();
	emit_changed();
	return OK;
}

String CompressedTextureLayered::get_load_path() const {
	return path_to_file;
}

int CompressedTextureLayered::get_width() const {
	return w;
}

int CompressedTextureLayered::get_height() const {
	return h;
}

int CompressedTextureLayered::get_layers() const {
	return layers;
}

bool CompressedTextureLayered::has_mipmaps() const {
	return mipmaps;
}

TextureLayered::LayeredType CompressedTextureLayered::get_layered_type() const {
	return layered_type;
}

RID CompressedTextureLayered::get_rid() const {
	if (!texture.is_valid()) {
		texture = RS::get_singleton()->texture_2d_layered_placeholder_create(RenderingSystemEnums::TextureLayeredType(layered_type));
	}
	return texture;
}

Ref<Image> CompressedTextureLayered::get_layer_data(int in_layer) const {
	if (texture.is_valid()) {
		RETURN_VALUE_IF_BAD_INDEX(in_layer, get_layers(), Ref<Image>());
		return RS::get_singleton()->texture_2d_layer_get(texture, in_layer);
	} else {
		return Ref<Image>();
	}
}

void CompressedTextureLayered::reload_from_file() {
	String path = get_path();
	if (!path.is_resource_file()) {
		return;
	}

	path = ResourceLoader::path_remap(path); //remap for translation
	path = ResourceLoader::import_remap(path); //remap for import
	if (!path.is_resource_file()) {
		return;
	}

	load(path);
}

void CompressedTextureLayered::register_members() {
	ClassRegistry::bind_method(D_METHOD("load", "path"), &CompressedTextureLayered::load);
	ClassRegistry::bind_method(D_METHOD("get_load_path"), &CompressedTextureLayered::get_load_path);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "load_path", PROPERTY_HINT_FILE, "*.ctex"), "load", "get_load_path");
}

CompressedTextureLayered::CompressedTextureLayered(LayeredType in_type_arg) {
	layered_type = in_type_arg;
}

CompressedTextureLayered::~CompressedTextureLayered() {
	if (texture.is_valid()) {
		RETURN_IF_NULL(RenderingSystem::get_singleton());
		RS::get_singleton()->free_rid(texture);
	}
}
