/**************************************************************************/
/*  image_texture.cpp                                                     */

#include "image_texture.h"

#include "core/io/image_loader.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "scene/resources/bit_map.h"
#include "scene/resources/placeholder_textures.h"
#include "systems/rendering/rendering_system.h"

void ImageTexture::reload_from_file() {
	String path = ResourceLoader::path_remap(get_path());
	if (!path.is_resource_file()) {
		return;
	}

	Ref<Image> img;
	img.instantiate();

	if (ImageLoader::load_image(path, img) == OK) {
		set_image(img);
	} else {
		Resource::reload_from_file();
		emit_changed();
	}
}

Ref<ImageTexture> ImageTexture::create_from_image(const Ref<Image> &in_image_arg) {
	RETURN_VALUE_IF_MSG(in_image_arg.is_null(), Ref<ImageTexture>(), "Invalid image: null");
	RETURN_VALUE_IF_MSG(in_image_arg->is_empty(), Ref<ImageTexture>(), "Invalid image: image is empty");

	Ref<ImageTexture> image_texture;
	image_texture.instantiate();
	image_texture->set_image(in_image_arg);
	return image_texture;
}

void ImageTexture::set_image(const Ref<Image> &in_image_arg) {
	if (in_image_arg.is_null() || in_image_arg->is_empty()) {
		if (image_stored) {
			PRINT_ERROR("Invalid image");
		}
		return;
	}

	w = in_image_arg->get_width();
	h = in_image_arg->get_height();
	format = in_image_arg->get_format();
	mipmaps = in_image_arg->has_mipmaps();

	if (texture.is_null()) {
		texture = RenderingSystem::get_singleton()->texture_2d_create(in_image_arg);
	} else {
		RID new_texture = RenderingSystem::get_singleton()->texture_2d_create(in_image_arg);
		RenderingSystem::get_singleton()->texture_replace(texture, new_texture);
	}
	emit_changed();

	image_stored = true;
}

Image::Format ImageTexture::get_format() const {
	return format;
}

void ImageTexture::update(const Ref<Image> &in_image_arg) {
	RETURN_IF_MSG(in_image_arg.is_null(), "Invalid image");
	RETURN_IF_MSG(texture.is_null(), "Texture is not initialized.");
	RETURN_IF_MSG(in_image_arg->get_width() != w || in_image_arg->get_height() != h,
			"The new image dimensions must match the texture size.");
	RETURN_IF_MSG(in_image_arg->get_format() != format,
			"The new image format must match the texture's image format.");
	RETURN_IF_MSG(mipmaps != in_image_arg->has_mipmaps(),
			"The new image mipmaps configuration must match the texture's image mipmaps configuration");

	RS::get_singleton()->texture_2d_update(texture, in_image_arg);

	emit_changed();

	alpha_cache.unref();
	image_stored = true;
}

Ref<Image> ImageTexture::get_image() const {
	if (image_stored) {
		return RenderingSystem::get_singleton()->texture_2d_get(texture);
	} else {
		return Ref<Image>();
	}
}

int ImageTexture::get_width() const {
	return w;
}

int ImageTexture::get_height() const {
	return h;
}

RID ImageTexture::get_rid() const {
	if (texture.is_null()) {
		// We are in trouble, create something temporary.
		texture = RenderingSystem::get_singleton()->texture_2d_placeholder_create();
	}
	return texture;
}

bool ImageTexture::has_alpha() const {
	return (format == Image::FORMAT_LA8 || format == Image::FORMAT_RGBA8);
}

void ImageTexture::draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate, bool in_transpose) const {
	if ((w | h) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect(in_canvas_item, Rect2(in_pos_arg, Size2(w, h)), texture, false, in_modulate, in_transpose);
}

void ImageTexture::draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile, const Color &in_modulate, bool in_transpose) const {
	if ((w | h) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect(in_canvas_item, in_rect_arg, texture, in_tile, in_modulate, in_transpose);
}

void ImageTexture::draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate, bool in_transpose, bool in_clip_uv) const {
	if ((w | h) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect_region(in_canvas_item, in_rect_arg, texture, in_src_rect, in_modulate, in_transpose, in_clip_uv);
}

void ImageTexture::draw_msdf_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate, int in_outline_size, float in_px_range, float in_scale) const {
	if ((w | h) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_msdf_texture_rect_region(in_canvas_item, in_rect_arg, texture, in_src_rect, in_modulate, in_outline_size, in_px_range, in_scale);
}

void ImageTexture::draw_lcd_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate) const {
	if ((w | h) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_lcd_texture_rect_region(in_canvas_item, in_rect_arg, texture, in_src_rect, in_modulate);
}

bool ImageTexture::is_pixel_opaque(int in_x_arg, int in_y_arg) const {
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

void ImageTexture::set_size_override(const Size2i &in_size_arg) {
	Size2i s = in_size_arg;
	if (s.x != 0) {
		w = s.x;
	}
	if (s.y != 0) {
		h = s.y;
	}
	RenderingSystem::get_singleton()->texture_set_size_override(texture, w, h);
}

void ImageTexture::set_path(const String &in_path, bool in_take_over) {
	if (texture.is_valid()) {
		RenderingSystem::get_singleton()->texture_set_path(texture, in_path);
	}

	Resource::set_path(in_path, in_take_over);
}

void ImageTexture::register_members() {
	ClassRegistry::bind_static_method("ImageTexture", D_METHOD("create_from_image", "image"), &ImageTexture::create_from_image);

	ClassRegistry::bind_method(D_METHOD("set_image", "image"), &ImageTexture::set_image);
	ClassRegistry::bind_method(D_METHOD("update", "image"), &ImageTexture::update);
	ClassRegistry::bind_method(D_METHOD("set_size_override", "size"), &ImageTexture::set_size_override);

	ClassRegistry::bind_method(D_METHOD("_set_image", "image"), &ImageTexture::set_image);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "image", PROPERTY_HINT_RESOURCE_TYPE, Image::get_static_class_name(), PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_INTERNAL | PROPERTY_USAGE_RESOURCE_NOT_PERSISTENT), "_set_image", "get_image");
}

ImageTexture::~ImageTexture() {
	if (texture.is_valid()) {
		RETURN_IF_NULL(RenderingSystem::get_singleton());
		RenderingSystem::get_singleton()->free_rid(texture);
	}
}

Image::Format ImageTextureLayered::get_format() const {
	return format;
}

int ImageTextureLayered::get_width() const {
	return width;
}

int ImageTextureLayered::get_height() const {
	return height;
}

int ImageTextureLayered::get_layers() const {
	return layers;
}

bool ImageTextureLayered::has_mipmaps() const {
	return mipmaps;
}

ImageTextureLayered::LayeredType ImageTextureLayered::get_layered_type() const {
	return layered_type;
}

Error ImageTextureLayered::_create_from_images(const TypedArray<Image> &in_images) {
	Vector<Ref<Image>> images;
	for (int i = 0; i < in_images.size(); i++) {
		Ref<Image> img = in_images[i];
		RETURN_VALUE_IF(img.is_null(), ERR_INVALID_PARAMETER);
		images.push_back(img);
	}

	return create_from_images(images);
}

TypedArray<Image> ImageTextureLayered::_get_images() const {
	TypedArray<Image> images;
	for (int i = 0; i < layers; i++) {
		images.push_back(get_layer_data(i));
	}
	return images;
}

void ImageTextureLayered::_set_images(const TypedArray<Image> &in_images) {
	RETURN_IF(_create_from_images(in_images) != OK);
}

Error ImageTextureLayered::create_from_images(Vector<Ref<Image>> in_images) {
	int new_layers = in_images.size();
	RETURN_VALUE_IF(new_layers == 0, ERR_INVALID_PARAMETER);
	if (layered_type == LAYERED_TYPE_CUBEMAP) {
		RETURN_VALUE_IF_MSG(new_layers != 6, ERR_INVALID_PARAMETER,
				"Cubemaps require exactly 6 layers");
	} else if (layered_type == LAYERED_TYPE_CUBEMAP_ARRAY) {
		RETURN_VALUE_IF_MSG((new_layers % 6) != 0, ERR_INVALID_PARAMETER,
				"Cubemap array layers must be a multiple of 6");
	}

	RETURN_VALUE_IF(in_images[0].is_null() || in_images[0]->is_empty(), ERR_INVALID_PARAMETER);

	Image::Format new_format = in_images[0]->get_format();
	int new_width = in_images[0]->get_width();
	int new_height = in_images[0]->get_height();
	bool new_mipmaps = in_images[0]->has_mipmaps();

	for (int i = 1; i < in_images.size(); i++) {
		RETURN_VALUE_IF_MSG(in_images[i]->get_format() != new_format, ERR_INVALID_PARAMETER,
				"All images must share the same format");
		RETURN_VALUE_IF_MSG(in_images[i]->get_width() != new_width || in_images[i]->get_height() != new_height, ERR_INVALID_PARAMETER,
				"All images must share the same dimensions");
		RETURN_VALUE_IF_MSG(in_images[i]->has_mipmaps() != new_mipmaps, ERR_INVALID_PARAMETER,
				"All images must share the usage of mipmaps");
	}

	if (texture.is_valid()) {
		RID new_texture = RS::get_singleton()->texture_2d_layered_create(in_images, RenderingSystemEnums::TextureLayeredType(layered_type));
		RETURN_VALUE_IF(!new_texture.is_valid(), ERR_CANT_CREATE);
		RS::get_singleton()->texture_replace(texture, new_texture);
	} else {
		texture = RS::get_singleton()->texture_2d_layered_create(in_images, RenderingSystemEnums::TextureLayeredType(layered_type));
		RETURN_VALUE_IF(!texture.is_valid(), ERR_CANT_CREATE);
	}

	format = new_format;
	width = new_width;
	height = new_height;
	layers = new_layers;
	mipmaps = new_mipmaps;
	return OK;
}

void ImageTextureLayered::update_layer(const Ref<Image> &in_image_arg, int in_layer) {
	RETURN_IF_MSG(texture.is_null(), "Texture is not initialized.");
	RETURN_IF_MSG(in_image_arg.is_null(), "Invalid image.");
	RETURN_IF_MSG(in_image_arg->get_format() != format, "Image format must match texture's image format.");
	RETURN_IF_MSG(in_image_arg->get_width() != width || in_image_arg->get_height() != height, "Image size must match texture's image size.");
	RETURN_IF_MSG(in_image_arg->has_mipmaps() != mipmaps, "Image mipmap configuration must match texture's image mipmap configuration.");
	RETURN_IF_BAD_INDEX_MSG(in_layer, layers, "Layer index is out of bounds.");
	RS::get_singleton()->texture_2d_update(texture, in_image_arg, in_layer);
}

Ref<Image> ImageTextureLayered::get_layer_data(int in_layer) const {
	RETURN_VALUE_IF_BAD_INDEX(in_layer, layers, Ref<Image>());
	return RS::get_singleton()->texture_2d_layer_get(texture, in_layer);
}

RID ImageTextureLayered::get_rid() const {
	if (texture.is_null()) {
		texture = RS::get_singleton()->texture_2d_layered_placeholder_create(RenderingSystemEnums::TextureLayeredType(layered_type));
	}
	return texture;
}

void ImageTextureLayered::set_path(const String &in_path, bool in_take_over) {
	if (texture.is_valid()) {
		RS::get_singleton()->texture_set_path(texture, in_path);
	}

	Resource::set_path(in_path, in_take_over);
}

void ImageTextureLayered::register_members() {
	ClassRegistry::bind_method(D_METHOD("create_from_images", "images"), &ImageTextureLayered::_create_from_images);
	ClassRegistry::bind_method(D_METHOD("update_layer", "image", "layer"), &ImageTextureLayered::update_layer);

	ClassRegistry::bind_method(D_METHOD("_get_images"), &ImageTextureLayered::_get_images);
	ClassRegistry::bind_method(D_METHOD("_set_images", "images"), &ImageTextureLayered::_set_images);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "_images", PROPERTY_HINT_ARRAY_TYPE, "Image", PROPERTY_USAGE_INTERNAL | PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_RESOURCE_NOT_PERSISTENT), "_set_images", "_get_images");
}

ImageTextureLayered::ImageTextureLayered(LayeredType in_layered_type) {
	layered_type = in_layered_type;
}

ImageTextureLayered::~ImageTextureLayered() {
	if (texture.is_valid()) {
		RETURN_IF_NULL(RenderingSystem::get_singleton());
		RS::get_singleton()->free_rid(texture);
	}
}

Image::Format ImageTexture3D::get_format() const {
	return format;
}
int ImageTexture3D::get_width() const {
	return width;
}
int ImageTexture3D::get_height() const {
	return height;
}
int ImageTexture3D::get_depth() const {
	return depth;
}
bool ImageTexture3D::has_mipmaps() const {
	return mipmaps;
}

Error ImageTexture3D::_create(Image::Format in_format_arg, int in_width_arg, int in_height_arg, int in_depth, bool in_mipmaps, const TypedArray<Image> &in_data_arg) {
	Vector<Ref<Image>> images;
	images.resize(in_data_arg.size());
	for (int i = 0; i < images.size(); i++) {
		images.write[i] = in_data_arg[i];
	}
	return create(in_format_arg, in_width_arg, in_height_arg, in_depth, in_mipmaps, images);
}

void ImageTexture3D::_update(const TypedArray<Image> &in_data_arg) {
	Vector<Ref<Image>> images;
	images.resize(in_data_arg.size());
	for (int i = 0; i < images.size(); i++) {
		images.write[i] = in_data_arg[i];
	}
	return update(images);
}

Error ImageTexture3D::create(Image::Format in_format_arg, int in_width_arg, int in_height_arg, int in_depth, bool in_mipmaps, const Vector<Ref<Image>> &in_data_arg) {
	RID tex = RenderingSystem::get_singleton()->texture_3d_create(in_format_arg, in_width_arg, in_height_arg, in_depth, in_mipmaps, in_data_arg);
	RETURN_VALUE_IF(tex.is_null(), ERR_CANT_CREATE);

	if (texture.is_valid()) {
		RenderingSystem::get_singleton()->texture_replace(texture, tex);
	} else {
		texture = tex;
	}

	format = in_format_arg;
	width = in_width_arg;
	height = in_height_arg;
	depth = in_depth;
	mipmaps = in_mipmaps;

	return OK;
}

void ImageTexture3D::update(const Vector<Ref<Image>> &in_data_arg) {
	RETURN_IF(!texture.is_valid());
	RenderingSystem::get_singleton()->texture_3d_update(texture, in_data_arg);
}

Vector<Ref<Image>> ImageTexture3D::get_data() const {
	RETURN_VALUE_IF(!texture.is_valid(), Vector<Ref<Image>>());
	return RS::get_singleton()->texture_3d_get(texture);
}

RID ImageTexture3D::get_rid() const {
	if (!texture.is_valid()) {
		texture = RS::get_singleton()->texture_3d_placeholder_create();
	}
	return texture;
}
void ImageTexture3D::set_path(const String &in_path, bool in_take_over) {
	if (texture.is_valid()) {
		RenderingSystem::get_singleton()->texture_set_path(texture, in_path);
	}

	Resource::set_path(in_path, in_take_over);
}

TypedArray<Image> ImageTexture3D::_get_images() const {
	TypedArray<Image> images;
	if (texture.is_valid()) {
		Vector<Ref<Image>> raw_images = get_data();
		RETURN_VALUE_IF(raw_images.is_empty(), TypedArray<Image>());

		for (int i = 0; i < raw_images.size(); i++) {
			images.push_back(raw_images[i]);
		}
	}
	return images;
}

void ImageTexture3D::_set_images(const TypedArray<Image> &in_images) {
	if (in_images.size() == 0) {
		if (images_stored) {
			PRINT_ERROR("Invalid images");
		}
		return;
	}

	Ref<Image> img_base = in_images[0];
	RETURN_IF(img_base.is_null());

	Image::Format new_format = img_base->get_format();
	int new_width = img_base->get_width();
	int new_height = img_base->get_height();
	int new_depth = 0;
	bool new_mipmaps = false;

	for (int i = 1; i < in_images.size(); i++) {
		Ref<Image> img = in_images[i];
		RETURN_IF(img.is_null());
		RETURN_IF_MSG(img->get_format() != new_format, "All images must share the same format.");

		if (img->get_width() != new_width || img->get_height() != new_height) {
			new_mipmaps = true;
			if (new_depth == 0) {
				new_depth = i;
			}
		}
	}

	if (new_depth == 0) {
		new_depth = in_images.size();
	}

	Error err = _create(new_format, new_width, new_height, new_depth, new_mipmaps, in_images);
	RETURN_IF(err != OK);

	images_stored = true;
}

void ImageTexture3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("create", "format", "width", "height", "depth", "use_mipmaps", "data"), &ImageTexture3D::_create);
	ClassRegistry::bind_method(D_METHOD("update", "data"), &ImageTexture3D::_update);
	ClassRegistry::bind_method(D_METHOD("_get_images"), &ImageTexture3D::_get_images);
	ClassRegistry::bind_method(D_METHOD("_set_images", "images"), &ImageTexture3D::_set_images);
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "_images", PROPERTY_HINT_ARRAY_TYPE, "Image", PROPERTY_USAGE_INTERNAL | PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_RESOURCE_NOT_PERSISTENT), "_set_images", "_get_images");
}

ImageTexture3D::ImageTexture3D() {
}

ImageTexture3D::~ImageTexture3D() {
	if (texture.is_valid()) {
		RETURN_IF_NULL(RenderingSystem::get_singleton());
		RS::get_singleton()->free_rid(texture);
	}
}

void Texture2DArray::register_members() {
	ClassRegistry::bind_method(D_METHOD("create_placeholder"), &Texture2DArray::create_placeholder);
}

Ref<Resource> Texture2DArray::create_placeholder() const {
	Ref<PlaceholderTexture2DArray> placeholder;
	placeholder.instantiate();
	placeholder->set_size(Size2i(get_width(), get_height()));
	placeholder->set_layers(get_layers());
	return placeholder;
}

void Cubemap::register_members() {
	ClassRegistry::bind_method(D_METHOD("create_placeholder"), &Cubemap::create_placeholder);
}

Ref<Resource> Cubemap::create_placeholder() const {
	Ref<PlaceholderCubemap> placeholder;
	placeholder.instantiate();
	placeholder->set_size(Size2i(get_width(), get_height()));
	placeholder->set_layers(get_layers());
	return placeholder;
}

void CubemapArray::register_members() {
	ClassRegistry::bind_method(D_METHOD("create_placeholder"), &CubemapArray::create_placeholder);
}

Ref<Resource> CubemapArray::create_placeholder() const {
	Ref<PlaceholderCubemapArray> placeholder;
	placeholder.instantiate();
	placeholder->set_size(Size2i(get_width(), get_height()));
	placeholder->set_layers(get_layers());
	return placeholder;
}
