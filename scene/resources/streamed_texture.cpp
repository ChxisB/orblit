/**************************************************************************/
/*  streamed_texture.cpp                                                  */

#include "streamed_texture.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/profiling/profiling.h"
#include "core/string/print_string.h"
#include "scene/resources/bit_map.h"
#include "scene/resources/compressed_texture.h"
#include "systems/rendering/rendering_system.h"

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_TEXTURE_STREAMING_ENABLED
#include "modules/rendering/texture_streaming/texture_streaming.h"
#endif

StreamedTexture2D::TextureFormatRoughnessRequestCallback StreamedTexture2D::request_roughness_callback = nullptr;
StreamedTexture2D::TextureFormatRequestCallback StreamedTexture2D::request_normal_callback = nullptr;

void StreamedTexture2D::_requested_roughness(void *in_ud, const String &in_normal_path, RenderingSystemEnums::TextureDetectRoughnessChannel in_roughness_channel) {
	StreamedTexture2D *ct = (StreamedTexture2D *)in_ud;
	Ref<StreamedTexture2D> ctex(ct);
	RETURN_IF_NULL(request_roughness_callback);
	request_roughness_callback(ctex, in_normal_path, in_roughness_channel);
}

void StreamedTexture2D::_requested_normal(void *in_ud) {
	StreamedTexture2D *ct = (StreamedTexture2D *)in_ud;
	Ref<StreamedTexture2D> ctex(ct);
	RETURN_IF_NULL(request_normal_callback);
	request_normal_callback(ctex);
}

void StreamedTexture2D::texture_reload(uint8_t in_mip_level) {
	OrblitProfileZone("StreamedTexture2D::texture_reload");

	RETURN_IF(texture.is_null());
	RETURN_IF(path_to_file.is_empty());

	const bool verbose_logging = OS::get_singleton()->is_stdout_verbose();
	uint64_t start_time = 0;
	if (verbose_logging) {
		start_time = OS::get_singleton()->get_ticks_msec();
	}

	// Clamp cached current mip to what is actually available in file.
	uint32_t current_mip = MIN((uint32_t)_current_mip.load(), num_mipmaps);
	if (current_mip != _current_mip.load()) {
		_current_mip.store((uint8_t)current_mip);
	}

	uint32_t new_mip = MIN((uint32_t)in_mip_level, num_mipmaps);

	// If the requested mip level is the same as the current, do nothing.
	if (current_mip == new_mip) {
		return;
	}

	_current_mip.store((uint8_t)new_mip); // Atomic store

	// Recreate the texture at the new mip level.
	StreamedTexture2DLoadData load_data;
	load_data.image.instantiate();
	Error err = _load_data(path_to_file, _current_mip.load(), load_data);
	if (err != OK) {
		PRINT_ERROR(vformat("Failed to load texture data for %s. Falling back to full reload.", path_to_file));
		_load_internal(path_to_file, false);
		return;
	}

	RID new_texture = RS::get_singleton()->texture_2d_create(load_data.image);
	if (new_texture.is_null()) {
		PRINT_ERROR(vformat("Failed to create new texture for %s. Falling back to full reload.", path_to_file));
		_load_internal(path_to_file, false);
		return;
	}

	RenderingSystem::get_singleton()->texture_set_path(new_texture, path_to_file);
	RS::get_singleton()->texture_replace_compatible(texture, new_texture);

#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	// Re-attach streaming state after texture replacement if streaming is active.
	if (use_streaming && streaming_state.is_valid()) {
		RS::get_singleton()->texture_2d_attach_streaming_state(texture, streaming_state);
	}
#endif

	if (verbose_logging) {
		const uint64_t end_time = OS::get_singleton()->get_ticks_msec();
		print_verbose(vformat("Streamed texture %s reloaded (%dx%d) in %d ms (start=%d, end=%d)", path_to_file, w, h, end_time - start_time, start_time, end_time));
	}
}

Error StreamedTexture2D::_parse_header(const String &in_path, StreamedTextureFileHeader &out_header_arg, Ref<FileAccess> &out_file) {
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(f.is_null(), ERR_CANT_OPEN, vformat("Unable to open file: %s.", in_path));

	// Check for Orblit Streamed Texture Format header (ie, GSTF).
	uint8_t header[4];
	f->get_buffer(header, 4);
	if (header[0] != 'G' || header[1] != 'S' || header[2] != 'T' || header[3] != 'F') {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_CORRUPT, "Streamed texture file is corrupt (Bad header).");
	}

	// Version.
	uint32_t version = f->get_32();
	constexpr uint32_t FORMAT_VERSION = 1;
	if (version > FORMAT_VERSION) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_CORRUPT, "Streamed texture file is too new.");
	}

	// Read width, height.
	out_header_arg.width = f->get_32();
	out_header_arg.height = f->get_32();

	// Read data size.
	out_header_arg.data_size = f->get_32();

	// Read image format.
	uint32_t format_value = f->get_32();
	RETURN_VALUE_IF_MSG(format_value >= Image::FORMAT_MAX, ERR_FILE_CORRUPT, "Streamed texture has invalid image format.");
	out_header_arg.format = (Image::Format)format_value;

	// Read mipmap count.
	out_header_arg.num_mipmaps = f->get_32();
	RETURN_VALUE_IF_MSG(out_header_arg.num_mipmaps > 16, ERR_FILE_CORRUPT, "Streamed texture has too many mipmaps.");

	// Read the offset and size for each mip level.
	out_header_arg.mipmap_offset_size.resize(out_header_arg.num_mipmaps + 1);
	for (uint32_t i = 0; i <= out_header_arg.num_mipmaps; i++) {
		out_header_arg.mipmap_offset_size[i].first = f->get_32();
		out_header_arg.mipmap_offset_size[i].second = f->get_32();
	}

	// Read flags.
	out_header_arg.flags = f->get_32();

	// Read streaming settings.
	out_header_arg.streaming_min = f->get_32();
	out_header_arg.streaming_max = f->get_32();

	// Reserved for future use.
	f->get_32();

	out_file = f;
	return OK;
}

Error StreamedTexture2D::_load_mips_from_file(Ref<FileAccess> in_file, const StreamedTextureFileHeader &in_header, uint32_t in_start_mip, uint32_t in_mip_count, Vector<uint8_t> &out_mip_data) {
	RETURN_VALUE_IF_MSG(
			in_start_mip + in_mip_count > in_header.num_mipmaps + 1,
			ERR_INVALID_PARAMETER,
			vformat("Requested mip range [%d, %d) exceeds available mip range [0, %d).", int(in_start_mip), int(in_start_mip + in_mip_count), int(in_header.num_mipmaps + 1)));

	uint64_t data_start = in_file->get_position();

	// Calculate total size needed for all requested mips.
	uint32_t total_size = 0;
	for (uint32_t i = 0; i < in_mip_count; i++) {
		total_size += in_header.mipmap_offset_size[in_start_mip + i].second;
	}

	// Load all mip data into a single buffer.
	out_mip_data.resize(total_size);
	uint32_t write_offset = 0;
	for (uint32_t i = 0; i < in_mip_count; i++) {
		uint32_t mip_index = in_start_mip + i;
		uint32_t mip_offset = in_header.mipmap_offset_size[mip_index].first;
		uint32_t mip_size = in_header.mipmap_offset_size[mip_index].second;

		in_file->seek(data_start + mip_offset);
		uint64_t bytes_read = in_file->get_buffer(out_mip_data.ptrw() + write_offset, mip_size);
		RETURN_VALUE_IF_MSG(bytes_read != mip_size, ERR_FILE_CORRUPT, "Streamed texture file is truncated.");
		write_offset += mip_size;
	}

	return OK;
}

Error StreamedTexture2D::_load_data(const String &in_path, const uint8_t in_mip_level, StreamedTexture2DLoadData &in_load_data) {
	RETURN_VALUE_IF(in_load_data.image.is_null(), ERR_INVALID_PARAMETER);

	StreamedTextureFileHeader header;
	Ref<FileAccess> f;
	Error err = _parse_header(in_path, header, f);
	RETURN_VALUE_IF(err != OK, err);

	// Validate dimensions.
	RETURN_VALUE_IF_MSG(header.width == 0 || header.height == 0, ERR_FILE_CORRUPT, "Streamed texture has invalid dimensions.");
	RETURN_VALUE_IF_MSG(header.width > 16384 || header.height > 16384, ERR_FILE_CORRUPT, "Streamed texture dimensions are too large.");

	// Populate load data from header.
	in_load_data.width = header.width;
	in_load_data.height = header.height;
	in_load_data.format = header.format;
	in_load_data.mipmap_count = header.num_mipmaps;
	in_load_data.streaming_min = header.streaming_min;
	in_load_data.streaming_max = header.streaming_max;

#ifdef TOOLS_ENABLED
	in_load_data.request_normal = request_normal_callback && (header.flags & FORMAT_BIT_DETECT_NORMAL);
	in_load_data.request_roughness = request_roughness_callback && (header.flags & FORMAT_BIT_DETECT_ROUGHNESS);
#else
	in_load_data.request_normal = false;
	in_load_data.request_roughness = false;
#endif

	// Validate that the file contains enough data.
	uint64_t header_end = f->get_position();
	uint64_t file_length = f->get_length();
	RETURN_VALUE_IF_MSG(file_length < header_end + header.data_size, ERR_FILE_CORRUPT, "Streamed texture file is truncated (file too small for declared data size).");

	// Clamp the mip level to valid range.
	uint32_t load_mip = MIN((uint32_t)in_mip_level, header.num_mipmaps);
	uint32_t mip_count = header.num_mipmaps - load_mip;

	// Load mip data from file.
	Vector<uint8_t> data;
	err = _load_mips_from_file(f, header, load_mip, mip_count + 1, data);
	RETURN_VALUE_IF(err != OK, err);

	// Calculate the dimensions at this mip level.
	uint32_t mip_width = MAX(1u, header.width >> load_mip);
	uint32_t mip_height = MAX(1u, header.height >> load_mip);

	in_load_data.image->set_data(mip_width, mip_height, mip_count > 0, header.format, data);

	return OK;
}

Error StreamedTexture2D::_save_data(const String &in_path, const Ref<Image> &in_image_arg, uint32_t in_flags_arg, uint32_t in_streaming_min, uint32_t in_streaming_max) {
	RETURN_VALUE_IF(in_image_arg.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_image_arg->is_empty(), ERR_INVALID_PARAMETER);

	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(f.is_null(), ERR_CANT_CREATE, vformat("Unable to create file: %s.", in_path));

	// Write Orblit Streamed Texture Format header (ie, GSTF).
	f->store_8('G');
	f->store_8('S');
	f->store_8('T');
	f->store_8('F');

	// Version.
	constexpr uint32_t FORMAT_VERSION = 1;
	f->store_32(FORMAT_VERSION);

	// Write width, height.
	f->store_32(in_image_arg->get_width());
	f->store_32(in_image_arg->get_height());

	// Get image data.
	Vector<uint8_t> data = in_image_arg->get_data();

	// Write data size.
	f->store_32(data.size());

	// Write image format.
	f->store_32((uint32_t)in_image_arg->get_format());

	// Write mipmap count.
	uint32_t num_mipmaps = in_image_arg->get_mipmap_count();
	f->store_32(num_mipmaps);

	// Write the offset and size for each mip level.
	for (uint32_t i = 0; i <= num_mipmaps; i++) {
		int64_t mip_offset, mip_size;
		in_image_arg->get_mipmap_offset_and_size(i, mip_offset, mip_size);
		f->store_32((uint32_t)mip_offset);
		f->store_32((uint32_t)mip_size);
	}

	// Write flags (request_normal, request_roughness).
	f->store_32(in_flags_arg);

	// Write streaming min size.
	f->store_32(in_streaming_min);

	// Write streaming max size.
	f->store_32(in_streaming_max);

	// Reserved for future use.
	f->store_32(0);

	// Write image data.
	f->store_buffer(data.ptr(), data.size());

	return OK;
}

uint8_t StreamedTexture2D::_get_initial_streaming_mip(uint32_t in_streaming_min, uint32_t in_streaming_max) const {
#ifndef MODULE_TEXTURE_STREAMING_ENABLED
	return 0;
#else
	// MAX_LOD_LEVEL is duplicated so this file still builds with the texture
	// streaming module disabled; the two must agree when it is enabled.
	static_assert(MAX_LOD_LEVEL == int(TextureStreaming::MAX_LOD_LEVEL),
			"StreamedTexture2D::MAX_LOD_LEVEL must match TextureStreaming::MAX_LOD_LEVEL.");

	uint8_t min_lod = in_streaming_min > 0 ? uint8_t(CLAMP(in_streaming_min - 1, 0u, uint32_t(MAX_LOD_LEVEL))) : uint8_t(CLAMP(int(GET_PROJECT_SETTING("rendering/textures/streaming/min_lod")), 0, MAX_LOD_LEVEL));
	uint8_t max_lod = in_streaming_max > 0 ? uint8_t(CLAMP(in_streaming_max - 1, 0u, uint32_t(MAX_LOD_LEVEL))) : uint8_t(CLAMP(int(GET_PROJECT_SETTING("rendering/textures/streaming/max_lod")), 0, MAX_LOD_LEVEL));
	return MAX(min_lod, max_lod);
#endif
}

Error StreamedTexture2D::_load_internal(const String &in_path, bool in_load_settings) {
	RETURN_VALUE_IF(in_path.is_empty(), ERR_FILE_BAD_PATH);
	alpha_cache.unref();

	if (in_load_settings && use_streaming) {
		StreamedTextureFileHeader header;
		Ref<FileAccess> header_file;
		Error header_err = _parse_header(in_path, header, header_file);
		RETURN_VALUE_IF(header_err != OK, header_err);
		_current_mip.store(_get_initial_streaming_mip(header.streaming_min, header.streaming_max));
	}

	StreamedTexture2DLoadData load_data;
	load_data.image.instantiate();
	Error err = _load_data(in_path, _current_mip.load(), load_data);
	RETURN_VALUE_IF(err != OK, err);

	RID new_texture = RS::get_singleton()->texture_2d_create(load_data.image);
	RenderingSystem::get_singleton()->texture_set_path(new_texture, in_path);
	path_to_file = in_path;

	if (texture.is_valid()) {
		RS::get_singleton()->texture_replace(texture, new_texture);
	} else {
		texture = new_texture;
	}

	w = load_data.width;
	h = load_data.height;
	format = load_data.format;
	// Use the mip count declared in file (not a computed full chain), as some files may not include all mips.
	num_mipmaps = load_data.mipmap_count;
	_current_mip.store(uint8_t(MIN((uint32_t)_current_mip.load(), num_mipmaps)));
#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	if (use_streaming) {
		if (in_load_settings) {
			// streaming_min in file = best quality limit (min mip), streaming_max = worst quality limit (max mip)
			min_lod_override = load_data.streaming_min;
			max_lod_override = load_data.streaming_max;
		}

		if (streaming_state.is_null()) {
			streaming_state = TextureStreaming::get_singleton()->texture_configure_streaming(
					texture,
					format,
					w,
					h,
					min_lod_override,
					max_lod_override,
					member_callable(this, &StreamedTexture2D::texture_reload));
		} else {
			TextureStreaming::get_singleton()->texture_update(streaming_state, w, h, min_lod_override, max_lod_override);
		}
	}
#endif

	if (in_load_settings) {
#ifdef TOOLS_ENABLED
		if (load_data.request_roughness) {
			RS::get_singleton()->texture_set_detect_roughness_callback(texture, _requested_roughness, this);
		} else {
			RS::get_singleton()->texture_set_detect_roughness_callback(texture, nullptr, nullptr);
		}

		if (load_data.request_normal) {
			RS::get_singleton()->texture_set_detect_normal_callback(texture, _requested_normal, this);
		} else {
			RS::get_singleton()->texture_set_detect_normal_callback(texture, nullptr, nullptr);
		}
#endif

		notify_property_list_changed();
		emit_changed();
	}

	return OK;
}

Error StreamedTexture2D::load(const String &in_path) {
	return _load_internal(in_path, true);
}

// Called when LOD settings change or after loading.
// Part of the reason this is done is to work around a limitation in the current texture
// system in orblit.  There are no notifications when a texture is changed.  So the only way
// for the editor to update the displayed texture after changing LOD settings is to "change"
// the texture so just do that.
void StreamedTexture2D::update_texture() {
	_load_internal(path_to_file, false);
#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	if (streaming_state.is_valid()) {
		TextureStreaming::get_singleton()->texture_update(streaming_state, w, h, min_lod_override, max_lod_override);
	}
#endif
}

void StreamedTexture2D::reload_from_file() {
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

void StreamedTexture2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("load", "path"), &StreamedTexture2D::load);
	ClassRegistry::bind_method(D_METHOD("get_load_path"), &StreamedTexture2D::get_load_path);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "load_path", PROPERTY_HINT_FILE, "*.stex"), "load", "get_load_path");

	ClassRegistry::bind_method(D_METHOD("set_max_lod_override", "max_lod"), &StreamedTexture2D::set_max_lod_override);
	ClassRegistry::bind_method(D_METHOD("get_max_lod_override"), &StreamedTexture2D::get_max_lod_override);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_lod_override", PROPERTY_HINT_ENUM, "Setting Default,0,1,2,3,4,5,6,7,8,9,10,11,12,13"), "set_max_lod_override", "get_max_lod_override");

	ClassRegistry::bind_method(D_METHOD("set_min_lod_override", "min_lod"), &StreamedTexture2D::set_min_lod_override);
	ClassRegistry::bind_method(D_METHOD("get_min_lod_override"), &StreamedTexture2D::get_min_lod_override);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "min_lod_override", PROPERTY_HINT_ENUM, "Setting Default,0,1,2,3,4,5,6,7,8,9,10,11,12,13"), "set_min_lod_override", "get_min_lod_override");
}

void StreamedTexture2D::set_max_lod_override(int in_max_lod) {
	max_lod_override = in_max_lod;
	update_texture();
}

int StreamedTexture2D::get_max_lod_override() const {
	return max_lod_override;
}

void StreamedTexture2D::set_min_lod_override(int in_min_lod) {
	min_lod_override = in_min_lod;
	update_texture();
}

int StreamedTexture2D::get_min_lod_override() const {
	return min_lod_override;
}

Image::Format StreamedTexture2D::get_format() const {
	return format;
}

String StreamedTexture2D::get_load_path() const {
	return path_to_file;
}

int StreamedTexture2D::get_width() const {
	return w;
}

int StreamedTexture2D::get_height() const {
	return h;
}

RID StreamedTexture2D::get_rid() const {
	if (!texture.is_valid()) {
		texture = RS::get_singleton()->texture_2d_placeholder_create();
	}
	return texture;
}

void StreamedTexture2D::set_path(const String &in_path, bool in_take_over) {
	if (texture.is_valid()) {
		RenderingSystem::get_singleton()->texture_set_path(texture, in_path);
	}

	Resource::set_path(in_path, in_take_over);
}

void StreamedTexture2D::draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate, bool in_transpose) const {
	if ((w | h) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect(in_canvas_item, Rect2(in_pos_arg, Size2(w, h)), texture, false, in_modulate, in_transpose);
}

void StreamedTexture2D::draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile, const Color &in_modulate, bool in_transpose) const {
	if ((w | h) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect(in_canvas_item, in_rect_arg, texture, in_tile, in_modulate, in_transpose);
}

void StreamedTexture2D::draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate, bool in_transpose, bool in_clip_uv) const {
	if ((w | h) == 0) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect_region(in_canvas_item, in_rect_arg, texture, in_src_rect, in_modulate, in_transpose, in_clip_uv);
}

bool StreamedTexture2D::has_alpha() const {
	return false;
}

Ref<Image> StreamedTexture2D::get_image() const {
	return _load_image(path_to_file, 0);
}

bool StreamedTexture2D::is_pixel_opaque(int in_x_arg, int in_y_arg) const {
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

StreamedTexture2D::StreamedTexture2D() {
	max_lod_override = 0;
	min_lod_override = 0;

#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	const bool streaming_enabled = GET_PROJECT_SETTING("rendering/textures/streaming/enabled");
	const String rendering_method = OS::get_singleton()->get_current_rendering_method();
	use_streaming = streaming_enabled && rendering_method != "gl_compatibility";
	if (!use_streaming) {
		_current_mip.store(0); // force full resolution (mip 0)
	} else {
		// Initial mip level from settings (higher mip = lower quality initially)
		_current_mip.store(uint8_t(GET_PROJECT_SETTING("rendering/textures/streaming/max_lod")));
	}
#else
	use_streaming = false;
	_current_mip.store(0); // force full resolution (mip 0)
#endif
}

StreamedTexture2D::~StreamedTexture2D() {
#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	if (streaming_state.is_valid()) {
		TextureStreaming::get_singleton()->texture_remove(streaming_state);
		streaming_state = RID();
	}
#endif

	if (texture.is_valid()) {
		RETURN_IF_NULL(RenderingSystem::get_singleton());
		RS::get_singleton()->free_rid(texture);
	}
}

Ref<Resource> ResourceFormatLoaderStreamedTexture2D::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	Ref<StreamedTexture2D> st;
	st.instantiate();

	Error err = st->load(in_path);
	if (out_error_arg) {
		*out_error_arg = err;
	}
	if (err != OK) {
		return Ref<Resource>();
	}

	return st;
}

void ResourceFormatLoaderStreamedTexture2D::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("stex");
}

bool ResourceFormatLoaderStreamedTexture2D::handles_type(const String &in_type_arg) const {
	return in_type_arg == "StreamedTexture2D";
}

String ResourceFormatLoaderStreamedTexture2D::get_resource_type(const String &in_path) const {
	if (in_path.get_extension().to_lower() == "stex") {
		return "StreamedTexture2D";
	}
	return "";
}
