/**************************************************************************/
/*  dpi_texture.cpp                                                       */

#include "dpi_texture.h"

#include "core/object/class_registry.h"
#include "scene/resources/bit_map.h"
#include "systems/rendering/rendering_system.h"
#include "systems/text/text_system.h"

#include "modules/modules_enabled.gen.h" // For svg.
#ifdef MODULE_SVG_ENABLED
#include "modules/image_formats/svg/image_loader_svg.h"
#endif

Mutex DPITexture::mutex;
HashMap<double, DPITexture::ScalingLevel> DPITexture::scaling_levels;

void DPITexture::reference_scaling_level(double in_scale) {
	uint32_t oversampling = CLAMP(in_scale, 0.1, 100.0) * 64;
	if (oversampling == 64) {
		return;
	}
	double scale = double(oversampling) / 64.0;

	MutexLock lock(mutex);
	ScalingLevel *sl = scaling_levels.getptr(scale);
	if (sl) {
		sl->refcount++;
	} else {
		ScalingLevel new_sl;
		scaling_levels.insert(scale, new_sl);
	}
}

void DPITexture::unreference_scaling_level(double in_scale) {
	uint32_t oversampling = CLAMP(in_scale, 0.1, 100.0) * 64;
	if (oversampling == 64) {
		return;
	}
	double scale = double(oversampling) / 64.0;

	MutexLock lock(mutex);
	ScalingLevel *sl = scaling_levels.getptr(scale);
	if (sl) {
		sl->refcount--;
		if (sl->refcount == 0) {
			for (DPITexture *tx : sl->textures) {
				tx->_remove_scale(scale);
			}
			sl->textures.clear();
			scaling_levels.erase(scale);
		}
	}
}

Ref<DPITexture> DPITexture::create_from_string(const String &in_source, float in_scale, float in_saturation, const Dictionary &in_color_map) {
	Ref<DPITexture> dpi_texture;
	dpi_texture.instantiate();
	dpi_texture->set_source(in_source);
	dpi_texture->set_base_scale(in_scale);
	dpi_texture->set_saturation(in_saturation);
	dpi_texture->set_color_map(in_color_map);
	return dpi_texture;
}

void DPITexture::set_source(const String &in_source) {
	if (source == in_source) {
		return;
	}
	source = in_source;
	_update_texture();
}

String DPITexture::get_source() const {
	return source;
}

void DPITexture::set_fix_alpha_border(bool in_enabled) {
	if (fix_alpha_border == in_enabled) {
		return;
	}
	fix_alpha_border = in_enabled;
	_update_texture();
}

bool DPITexture::get_fix_alpha_border() const {
	return fix_alpha_border;
}

void DPITexture::set_premult_alpha(bool in_enabled) {
	if (premult_alpha == in_enabled) {
		return;
	}
	premult_alpha = in_enabled;
	_update_texture();
}

bool DPITexture::get_premult_alpha() const {
	return premult_alpha;
}

void DPITexture::set_base_scale(float in_scale) {
	if (base_scale == in_scale) {
		return;
	}
	RETURN_IF(in_scale <= 0.0);

	base_scale = in_scale;
	_update_texture();
}

float DPITexture::get_base_scale() const {
	return base_scale;
}

void DPITexture::set_saturation(float in_saturation) {
	if (saturation == in_saturation) {
		return;
	}

	saturation = in_saturation;
	_update_texture();
}

float DPITexture::get_saturation() const {
	return saturation;
}

void DPITexture::set_color_map(const Dictionary &in_color_map) {
	if (color_map == in_color_map) {
		return;
	}
	color_map = in_color_map;
	cmap.clear();
	for (const Variant *E = color_map.next(); E; E = color_map.next(E)) {
		cmap[*E] = color_map[*E];
	}
	_update_texture();
}

Dictionary DPITexture::get_color_map() const {
	return color_map;
}

void DPITexture::_remove_scale(double in_scale) {
	if (Math::is_equal_approx(in_scale, 1.0)) {
		return;
	}

	RID *rid = texture_cache.getptr(in_scale);
	if (rid) {
		if (rid->is_valid()) {
			RenderingSystem::get_singleton()->free_rid(*rid);
		}
		texture_cache.erase(in_scale);
	}
}

RID DPITexture::_ensure_scale(double in_scale) const {
	uint32_t oversampling = CLAMP(in_scale, 0.1, 100.0) * 64;
	if (oversampling == 64) {
		if (base_texture.is_null()) {
			base_texture = _load_at_scale(in_scale, true);
		}
		return base_texture;
	}
	double scale = double(oversampling) / 64.0;

	RID *rid = texture_cache.getptr(scale);
	if (rid) {
		return *rid;
	}

	MutexLock lock(mutex);
	ScalingLevel *sl = scaling_levels.getptr(scale);
	RETURN_VALUE_IF_NULL_MSG(sl, RID(), "Invalid scaling level");
	sl->textures.insert(const_cast<DPITexture *>(this));

	RID new_rid = _load_at_scale(scale, false);
	texture_cache[scale] = new_rid;
	return new_rid;
}

RID DPITexture::_load_at_scale(double in_scale, bool in_set_size) const {
	Ref<Image> img;
	img.instantiate();
#ifdef MODULE_SVG_ENABLED
	const bool upsample = !Math::is_equal_approx(Math::round(in_scale * base_scale), in_scale * base_scale);

	Error err = ImageLoaderSVG::create_image_from_string(img, source, in_scale * base_scale, upsample, cmap);
	if (err != OK) {
		return RID();
	}
#else
	img = Image::create_empty(Math::round(16 * in_scale * base_scale), Math::round(16 * in_scale * base_scale), false, Image::FORMAT_RGBA8);
#endif
	if (saturation != 1.0) {
		img->adjust_bcs(1.0, 1.0, saturation);
	}

	// Fix alpha border.
	if (fix_alpha_border) {
		img->fix_alpha_edges();
	}

	// Premultiply the alpha.
	if (premult_alpha) {
		img->premultiply_alpha();
	}

	Size2 current_size = size;
	if (in_set_size || size.is_zero_approx()) {
		size.x = img->get_width() / in_scale;
		base_size.x = size.x;
		if (size_override.x != 0) {
			size.x = size_override.x;
		}
		size.y = img->get_height() / in_scale;
		base_size.y = size.y;
		if (size_override.y != 0) {
			size.y = size_override.y;
		}
		current_size = size;
	}
	if (current_size.is_zero_approx()) {
		current_size.x = img->get_width();
		current_size.y = img->get_height();
	}

	RID rid = RenderingSystem::get_singleton()->texture_2d_create(img);
	RenderingSystem::get_singleton()->texture_set_size_override(rid, current_size.x, current_size.y);
	return rid;
}

void DPITexture::_clear() {
	for (KeyValue<double, RID> &tx : texture_cache) {
		if (tx.value.is_valid()) {
			RenderingSystem::get_singleton()->free_rid(tx.value);
		}
	}
	texture_cache.clear();
	if (base_texture.is_valid()) {
		RenderingSystem::get_singleton()->free_rid(base_texture);
	}
	base_texture = RID();
	alpha_cache.unref();
}

void DPITexture::_update_texture() {
	_clear();
	emit_changed();
}

Ref<Image> DPITexture::get_image() const {
	RID rid = _ensure_scale(1.0);
	if (rid.is_valid()) {
		return RenderingSystem::get_singleton()->texture_2d_get(rid);
	} else {
		return Ref<Image>();
	}
}

int DPITexture::get_width() const {
	_ensure_scale(1.0);
	return size.x;
}

int DPITexture::get_height() const {
	_ensure_scale(1.0);
	return size.y;
}

RID DPITexture::get_rid() const {
	return _ensure_scale(1.0);
}

bool DPITexture::has_alpha() const {
	return true;
}

RID DPITexture::get_scaled_rid() const {
	double scale = TextSystem::get_current_drawn_item_oversampling();
	if (scale == 0.0) {
		scale = 1.0;
	}
	return _ensure_scale(scale);
}

void DPITexture::draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate, bool in_transpose) const {
	RID rid = get_scaled_rid(); // Note: call `get_scaled_rid` before using `size` to ensure it is loaded.
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect(in_canvas_item, Rect2(in_pos_arg, size), rid, false, in_modulate, in_transpose);
}

void DPITexture::draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile, const Color &in_modulate, bool in_transpose) const {
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect(in_canvas_item, in_rect_arg, get_scaled_rid(), in_tile, in_modulate, in_transpose);
}

void DPITexture::draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate, bool in_transpose, bool in_clip_uv) const {
	RenderingSystem::get_singleton()->canvas_item_add_texture_rect_region(in_canvas_item, in_rect_arg, get_scaled_rid(), in_src_rect, in_modulate, in_transpose, in_clip_uv);
}

bool DPITexture::is_pixel_opaque(int in_x_arg, int in_y_arg) const {
	if (alpha_cache.is_null()) {
		Ref<Image> img = get_image();
		if (img.is_valid()) {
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

		int x = in_x_arg * aw / size.x;
		int y = in_y_arg * ah / size.y;

		x = CLAMP(x, 0, aw - 1);
		y = CLAMP(y, 0, ah - 1);

		return alpha_cache->get_bit(x, y);
	}

	return true;
}

void DPITexture::set_size_override(const Size2i &in_size_arg) {
	if (size_override == in_size_arg) {
		return;
	}
	size_override = in_size_arg;
	if (size_override.x == 0 || size_override.y == 0) {
		_ensure_scale(1.0);
		size = base_size;
	}
	if (size_override.x != 0) {
		size.x = size_override.x;
	}
	if (size_override.y != 0) {
		size.y = size_override.y;
	}
	for (KeyValue<double, RID> &tx : texture_cache) {
		if (tx.value.is_valid()) {
			RenderingSystem::get_singleton()->texture_set_size_override(tx.value, size.x, size.y);
		}
	}
	if (base_texture.is_valid()) {
		RenderingSystem::get_singleton()->texture_set_size_override(base_texture, size.x, size.y);
	}

	emit_changed();
}

void DPITexture::register_members() {
	ClassRegistry::bind_static_method("DPITexture", D_METHOD("create_from_string", "source", "scale", "saturation", "color_map"), &DPITexture::create_from_string, DEFVAL(1.0), DEFVAL(1.0), DEFVAL(Dictionary()));

	ClassRegistry::bind_method(D_METHOD("set_source", "source"), &DPITexture::set_source);
	ClassRegistry::bind_method(D_METHOD("get_source"), &DPITexture::get_source);
	ClassRegistry::bind_method(D_METHOD("set_fix_alpha_border", "fix_alpha_border"), &DPITexture::set_fix_alpha_border);
	ClassRegistry::bind_method(D_METHOD("get_fix_alpha_border"), &DPITexture::get_fix_alpha_border);
	ClassRegistry::bind_method(D_METHOD("set_premult_alpha", "premult_alpha"), &DPITexture::set_premult_alpha);
	ClassRegistry::bind_method(D_METHOD("get_premult_alpha"), &DPITexture::get_premult_alpha);
	ClassRegistry::bind_method(D_METHOD("set_base_scale", "base_scale"), &DPITexture::set_base_scale);
	ClassRegistry::bind_method(D_METHOD("get_base_scale"), &DPITexture::get_base_scale);
	ClassRegistry::bind_method(D_METHOD("set_saturation", "saturation"), &DPITexture::set_saturation);
	ClassRegistry::bind_method(D_METHOD("get_saturation"), &DPITexture::get_saturation);
	ClassRegistry::bind_method(D_METHOD("set_color_map", "color_map"), &DPITexture::set_color_map);
	ClassRegistry::bind_method(D_METHOD("get_color_map"), &DPITexture::get_color_map);
	ClassRegistry::bind_method(D_METHOD("set_size_override", "size"), &DPITexture::set_size_override);
	ClassRegistry::bind_method(D_METHOD("get_scaled_rid"), &DPITexture::get_scaled_rid);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "_source", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_INTERNAL | PROPERTY_USAGE_STORAGE), "set_source", "get_source");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "fix_alpha_border", PROPERTY_HINT_NONE, ""), "set_fix_alpha_border", "get_fix_alpha_border");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "premult_alpha", PROPERTY_HINT_NONE, ""), "set_premult_alpha", "get_premult_alpha");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "base_scale", PROPERTY_HINT_RANGE, "0.01,10.0,0.01"), "set_base_scale", "get_base_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "saturation", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), "set_saturation", "get_saturation");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "color_map", PROPERTY_HINT_DICTIONARY_TYPE, "Color;Color"), "set_color_map", "get_color_map");
}

DPITexture::~DPITexture() {
	_clear();

	MutexLock lock(mutex);
	for (KeyValue<double, ScalingLevel> &sl : scaling_levels) {
		sl.value.textures.erase(this);
	}
}
