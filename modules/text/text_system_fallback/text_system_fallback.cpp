/**************************************************************************/
/*  text_system_fallback.cpp                                              */

#include "text_system_fallback.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/io/file_access.h"
#include "core/math/math_funcs_binary.h"
#include "core/object/callable_mp.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "core/string/translation_system.h"

#include "modules/modules_enabled.gen.h" // For freetype, msdfgen, svg.

// Thirdparty headers.

#ifdef MODULE_MSDFGEN_ENABLED
ORBLIT_GCC_WARNING_PUSH_AND_IGNORE("-Wshadow")
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4458) // "Declaration of 'identifier' hides class member".

#include <core/EdgeHolder.h>
#include <core/ShapeDistanceFinder.h>
#include <core/contour-combiners.h>
#include <core/edge-selectors.h>
#include <msdfgen.h>

ORBLIT_GCC_WARNING_POP
ORBLIT_MSVC_WARNING_POP
#endif

#ifdef MODULE_FREETYPE_ENABLED
#include FT_SFNT_NAMES_H
#include FT_TRUETYPE_IDS_H
#ifdef MODULE_SVG_ENABLED
#include "thorvg_svg_in_ot.h"
#endif
#endif

/*************************************************************************/

bool TextSystemFallback::_has_feature(Feature in_feature) const {
	switch (in_feature) {
		case FEATURE_SIMPLE_LAYOUT:
		case FEATURE_FONT_BITMAP:
#ifdef MODULE_FREETYPE_ENABLED
		case FEATURE_FONT_DYNAMIC:
#endif
#ifdef MODULE_MSDFGEN_ENABLED
		case FEATURE_FONT_MSDF:
#endif
			return true;
		default: {
		}
	}
	return false;
}

String TextSystemFallback::_get_name() const {
	return "Fallback (Built-in)";
}

String TextSystemFallback::_get_short_name() const {
	return "fallback";
}

int64_t TextSystemFallback::_get_features() const {
	int64_t interface_features = FEATURE_SIMPLE_LAYOUT | FEATURE_FONT_BITMAP;
#ifdef MODULE_FREETYPE_ENABLED
	interface_features |= FEATURE_FONT_DYNAMIC;
#endif
#ifdef MODULE_MSDFGEN_ENABLED
	interface_features |= FEATURE_FONT_MSDF;
#endif

	return interface_features;
}

void TextSystemFallback::_free_rid(const RID &in_rid) {
	_THREAD_SAFE_METHOD_
	if (font_owner.owns(in_rid)) {
		MutexLock ftlock(ft_mutex);

		FontFallback *fd = font_owner.get_or_null(in_rid);
		for (const KeyValue<Vector2i, FontForSizeFallback *> &ffsd : fd->cache) {
			OversamplingLevel *ol = oversampling_levels.getptr(ffsd.value->viewport_oversampling);
			if (ol != nullptr) {
				ol->fonts.erase(ffsd.value);
			}
		}
		{
			MutexLock lock(fd->mutex);
			font_owner.free(in_rid);
		}
		heap_delete(fd);
	} else if (font_var_owner.owns(in_rid)) {
		MutexLock ftlock(ft_mutex);

		FontFallbackLinkedVariation *fdv = font_var_owner.get_or_null(in_rid);
		{
			font_var_owner.free(in_rid);
		}
		heap_delete(fdv);
	} else if (shaped_owner.owns(in_rid)) {
		ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_rid);
		{
			MutexLock lock(sd->mutex);
			shaped_owner.free(in_rid);
		}
		heap_delete(sd);
	}
}

bool TextSystemFallback::_has(const RID &in_rid) {
	_THREAD_SAFE_METHOD_
	return font_owner.owns(in_rid) || shaped_owner.owns(in_rid);
}

String TextSystemFallback::_get_support_data_filename() const {
	return "";
}

String TextSystemFallback::_get_support_data_info() const {
	return "Not supported";
}

bool TextSystemFallback::_load_support_data(const String &in_filename) {
	return false; // No extra data used.
}

bool TextSystemFallback::_save_support_data(const String &in_filename) const {
	return false; // No extra data used.
}

PackedByteArray TextSystemFallback::_get_support_data() const {
	return PackedByteArray(); // No extra data used.
}

bool TextSystemFallback::_is_locale_using_support_data(const String &in_locale) const {
	return false; // No data support.
}

bool TextSystemFallback::_is_locale_right_to_left(const String &in_locale) const {
	return false; // No RTL support.
}

_FORCE_INLINE_ void TextSystemFallback::_insert_feature(const StringName &in_name_arg, int32_t in_tag) {
	feature_sets.insert(in_name_arg, in_tag);
	feature_sets_inv.insert(in_tag, in_name_arg);
}

void TextSystemFallback::_insert_feature_sets() {
	// Registered OpenType variation tag.
	_insert_feature("italic", OT_TAG('i', 't', 'a', 'l'));
	_insert_feature("optical_size", OT_TAG('o', 'p', 's', 'z'));
	_insert_feature("slant", OT_TAG('s', 'l', 'n', 't'));
	_insert_feature("width", OT_TAG('w', 'd', 't', 'h'));
	_insert_feature("weight", OT_TAG('w', 'g', 'h', 't'));
}

_FORCE_INLINE_ int32_t ot_tag_from_string(const char *in_str, int in_len_arg) {
	char tag[4];
	uint32_t i;

	if (!in_str || !in_len_arg || !*in_str) {
		return OT_TAG(0, 0, 0, 0);
	}

	if (in_len_arg < 0 || in_len_arg > 4) {
		in_len_arg = 4;
	}
	for (i = 0; i < (uint32_t)in_len_arg && in_str[i]; i++) {
		tag[i] = in_str[i];
	}

	for (; i < 4; i++) {
		tag[i] = ' ';
	}

	return OT_TAG(tag[0], tag[1], tag[2], tag[3]);
}

int64_t TextSystemFallback::_name_to_tag(const String &in_name_arg) const {
	if (feature_sets.has(in_name_arg)) {
		return feature_sets[in_name_arg];
	}

	// No readable name, use tag string.
	return ot_tag_from_string(in_name_arg.replace("custom_", "").ascii().get_data(), -1);
}

_FORCE_INLINE_ void ot_tag_to_string(int32_t in_tag, char *in_buf_arg) {
	in_buf_arg[0] = (char)(uint8_t)(in_tag >> 24);
	in_buf_arg[1] = (char)(uint8_t)(in_tag >> 16);
	in_buf_arg[2] = (char)(uint8_t)(in_tag >> 8);
	in_buf_arg[3] = (char)(uint8_t)(in_tag >> 0);
}

String TextSystemFallback::_tag_to_name(int64_t in_tag) const {
	if (feature_sets_inv.has(in_tag)) {
		return feature_sets_inv[in_tag];
	}

	// No readable name, use tag string.
	char name[5];
	memset(name, 0, 5);
	ot_tag_to_string(in_tag, name);
	return String("custom_") + String(name);
}

/* Font Glyph Rendering. */

#ifdef MODULE_MSDFGEN_ENABLED

// FreeType outline coordinates are 26.6 fixed point, so one pixel is 64 units.
// The `gui/fonts/compatibility/msdf_legacy_scaling` project setting restores a divisor of 60.
static double ft_units_per_pixel = 64.0;

struct MSContext {
	msdfgen::Point2 position;
	msdfgen::Shape *shape = nullptr;
	msdfgen::Contour *contour = nullptr;
};

class DistancePixelConversion {
	double invRange;

public:
	_FORCE_INLINE_ explicit DistancePixelConversion(double range) :
			invRange(1 / range) {}
	_FORCE_INLINE_ void operator()(float *pixels, const msdfgen::MultiAndTrueDistance &distance) const {
		pixels[0] = float(invRange * distance.r + .5);
		pixels[1] = float(invRange * distance.g + .5);
		pixels[2] = float(invRange * distance.b + .5);
		pixels[3] = float(invRange * distance.a + .5);
	}
};

struct MSDFThreadData {
	msdfgen::Bitmap<float, 4> *output;
	msdfgen::Shape *shape;
	msdfgen::Projection *projection;
	DistancePixelConversion *distancePixelConversion;
};

static msdfgen::Point2 ft_point2(const FT_Vector &vector) {
	return msdfgen::Point2(vector.x / ft_units_per_pixel, vector.y / ft_units_per_pixel);
}

static int ft_move_to(const FT_Vector *to, void *user) {
	MSContext *context = static_cast<MSContext *>(user);
	if (!(context->contour && context->contour->edges.empty())) {
		context->contour = &context->shape->addContour();
	}
	context->position = ft_point2(*to);
	return 0;
}

static int ft_line_to(const FT_Vector *to, void *user) {
	MSContext *context = static_cast<MSContext *>(user);
	msdfgen::Point2 endpoint = ft_point2(*to);
	if (endpoint != context->position) {
		context->contour->addEdge(new msdfgen::LinearSegment(context->position, endpoint));
		context->position = endpoint;
	}
	return 0;
}

static int ft_conic_to(const FT_Vector *control, const FT_Vector *to, void *user) {
	MSContext *context = static_cast<MSContext *>(user);
	context->contour->addEdge(new msdfgen::QuadraticSegment(context->position, ft_point2(*control), ft_point2(*to)));
	context->position = ft_point2(*to);
	return 0;
}

static int ft_cubic_to(const FT_Vector *control1, const FT_Vector *control2, const FT_Vector *to, void *user) {
	MSContext *context = static_cast<MSContext *>(user);
	context->contour->addEdge(new msdfgen::CubicSegment(context->position, ft_point2(*control1), ft_point2(*control2), ft_point2(*to)));
	context->position = ft_point2(*to);
	return 0;
}

void TextSystemFallback::_generateMTSDF_threaded(void *in_td, uint32_t in_y_arg) {
	MSDFThreadData *td = static_cast<MSDFThreadData *>(in_td);

	msdfgen::ShapeDistanceFinder<msdfgen::OverlappingContourCombiner<msdfgen::MultiAndTrueDistanceSelector>> distanceFinder(*td->shape);
	int row = td->shape->inverseYAxis ? td->output->height() - in_y_arg - 1 : in_y_arg;
	for (int col = 0; col < td->output->width(); ++col) {
		int x = (in_y_arg % 2) ? td->output->width() - col - 1 : col;
		msdfgen::Point2 p = td->projection->unproject(msdfgen::Point2(x + .5, in_y_arg + .5));
		msdfgen::MultiAndTrueDistance distance = distanceFinder.distance(p);
		td->distancePixelConversion->operator()(td->output->operator()(x, row), distance);
	}
}

// Turns a FreeType outline into a shape wound the way msdfgen expects.
static bool build_msdf_shape(FT_Outline *in_outline, msdfgen::Shape &out_shape) {
	out_shape.contours.clear();
	out_shape.inverseYAxis = false;

	MSContext context = {};
	context.shape = &out_shape;
	FT_Outline_Funcs callbacks;
	callbacks.move_to = &ft_move_to;
	callbacks.line_to = &ft_line_to;
	callbacks.conic_to = &ft_conic_to;
	callbacks.cubic_to = &ft_cubic_to;
	callbacks.shift = 0;
	callbacks.delta = 0;

	const int error = FT_Outline_Decompose(in_outline, &callbacks, &context);
	RETURN_VALUE_IF_MSG(error, false, "FreeType: Outline decomposition error: '" + String(FT_Error_String(error)) + "'.");
	if (!out_shape.contours.empty() && out_shape.contours.back().edges.empty()) {
		out_shape.contours.pop_back();
	}
	if (FT_Outline_Get_Orientation(in_outline) == 1) {
		for (msdfgen::Contour &contour : out_shape.contours) {
			contour.reverse();
		}
	}
	out_shape.inverseYAxis = true;
	out_shape.normalize();
	return true;
}

// Copies the four channel distance field into its place in the page.
static bool write_distance_field(const msdfgen::Bitmap<float, 4> &in_field, GlyphAtlasPage &io_page, const Vector2i &in_at) {
	uint8_t *pixels = io_page.image->ptrw();
	for (int y = 0; y < in_field.height(); y++) {
		for (int x = 0; x < in_field.width(); x++) {
			const int offset = ((in_at.y + y) * io_page.width + in_at.x + x) * 4;
			RETURN_VALUE_IF(offset >= io_page.image->get_data_size(), false);
			for (int channel = 0; channel < 4; channel++) {
				pixels[offset + channel] = (uint8_t)(CLAMP(in_field(x, y)[channel] * 256.f, 0.f, 255.f));
			}
		}
	}
	return true;
}

_FORCE_INLINE_ TextSystemFallback::FontGlyph TextSystemFallback::rasterize_msdf(FontFallback *in_font_data, FontForSizeFallback *in_data_arg, int in_pixel_range, int in_rect_margin, FT_Outline *in_outline, const Vector2 &in_advance) const {
	msdfgen::Shape shape;
	if (!build_msdf_shape(in_outline, shape)) {
		return FontGlyph();
	}
	const msdfgen::Shape::Bounds bounds = shape.getBounds(in_pixel_range);

	FontGlyph glyph;
	glyph.found = true;
	glyph.advance = in_advance;
	if (!shape.validate() || shape.contours.empty()) {
		return glyph;
	}

	// Rounded up so the bitmap covers the whole shape.
	const int width = Math::ceil(bounds.r - bounds.l);
	const int height = Math::ceil(bounds.t - bounds.b);
	if (width == 0 || height == 0) {
		glyph.texture_idx = -1;
		return glyph;
	}
	const int slot_width = width + in_rect_margin * 4;
	const int slot_height = height + in_rect_margin * 4;
	RETURN_VALUE_IF(slot_width > 4096, FontGlyph());
	RETURN_VALUE_IF(slot_height > 4096, FontGlyph());

	const GlyphSlot slot = reserve_glyph_slot(in_data_arg->textures, { in_data_arg->size.x, slot_width, slot_height, Image::FORMAT_RGBA8, true });
	RETURN_VALUE_IF(!slot.is_found(), FontGlyph());
	GlyphAtlasPage &page = in_data_arg->textures.write[slot.page];

	edgeColoringSimple(shape, 3.0); // Max. angle.
	msdfgen::Bitmap<float, 4> field(width, height);
	DistancePixelConversion conversion(in_pixel_range);
	msdfgen::Projection projection(msdfgen::Vector2(1.0, 1.0), msdfgen::Vector2(-bounds.l, -bounds.b));
	const msdfgen::MSDFGeneratorConfig config(true, msdfgen::ErrorCorrectionConfig());

	MSDFThreadData thread_data;
	thread_data.output = &field;
	thread_data.shape = &shape;
	thread_data.projection = &projection;
	thread_data.distancePixelConversion = &conversion;
	const WorkerThreadPool::GroupID rows = WorkerThreadPool::get_singleton()->add_native_group_task(&TextSystemFallback::_generateMTSDF_threaded, &thread_data, height, -1, true, String("TextSystemFBRenderMSDF"));
	WorkerThreadPool::get_singleton()->wait_for_group_task_completion(rows);
	msdfgen::msdfErrorCorrection(field, shape, projection, in_pixel_range, config);

	if (!write_distance_field(field, page, Vector2i(slot.x + in_rect_margin * 2, slot.y + in_rect_margin * 2))) {
		return FontGlyph();
	}
	page.dirty = true;

	glyph.texture_idx = slot.page;
	glyph.uv_rect = Rect2(slot.x + in_rect_margin, slot.y + in_rect_margin, width + in_rect_margin * 2, height + in_rect_margin * 2);
	// Placed from the bottom left corner, the anchor the field was drawn from.
	glyph.rect.position = Vector2(bounds.l - in_rect_margin, -(bounds.b + height) - in_rect_margin);
	glyph.rect.size = glyph.uv_rect.size;
	return glyph;
}
#endif

#ifdef MODULE_FREETYPE_ENABLED
// Writes three coverage samples, in_step bytes apart, as one opaque pixel.
static void write_subpixels(const uint8_t *in_samples, int in_step, bool in_bgr, uint8_t *out_pixel) {
	out_pixel[0] = in_samples[in_bgr ? in_step * 2 : 0];
	out_pixel[1] = in_samples[in_step];
	out_pixel[2] = in_samples[in_bgr ? 0 : in_step * 2];
	out_pixel[3] = 255;
}

// Converts one FreeType pixel to gray with alpha or to RGBA. False for other pixel modes.
static bool write_glyph_pixel(const FT_Bitmap &in_bitmap, const Vector2i &in_at, bool in_bgr, uint8_t *out_pixel) {
	const uint8_t *row = in_bitmap.buffer + in_at.y * in_bitmap.pitch;
	switch (in_bitmap.pixel_mode) {
		case FT_PIXEL_MODE_MONO: {
			out_pixel[0] = 255;
			out_pixel[1] = (row[in_at.x >> 3] & (0x80 >> (in_at.x % 8))) ? 255 : 0;
		} break;
		case FT_PIXEL_MODE_GRAY: {
			out_pixel[0] = 255;
			out_pixel[1] = row[in_at.x];
		} break;
		case FT_PIXEL_MODE_BGRA: {
			const uint8_t *source = row + (in_at.x << 2);
			out_pixel[0] = source[2];
			out_pixel[1] = source[1];
			out_pixel[2] = source[0];
			out_pixel[3] = source[3];
		} break;
		case FT_PIXEL_MODE_LCD: {
			write_subpixels(row + in_at.x * 3, 1, in_bgr, out_pixel);
		} break;
		case FT_PIXEL_MODE_LCD_V: {
			// The three samples of a pixel are on three rows.
			write_subpixels(in_bitmap.buffer + in_at.y * in_bitmap.pitch * 3 + in_at.x, in_bitmap.pitch, in_bgr, out_pixel);
		} break;
		default:
			return false;
	}
	return true;
}

_FORCE_INLINE_ TextSystemFallback::FontGlyph TextSystemFallback::rasterize_bitmap(FontForSizeFallback *in_data_arg, int in_rect_margin, FT_Bitmap in_bitmap, int in_yofs, int in_xofs, const Vector2 &in_advance, bool in_bgra) const {
	FontGlyph glyph;
	glyph.advance = in_advance * in_data_arg->scale;
	glyph.found = true;

	int width = in_bitmap.width;
	int height = in_bitmap.rows;
	if (width == 0 || height == 0) {
		glyph.texture_idx = -1;
		return glyph;
	}

	const bool is_lcd = in_bitmap.pixel_mode == FT_PIXEL_MODE_LCD || in_bitmap.pixel_mode == FT_PIXEL_MODE_LCD_V;
	const int channels = is_lcd || in_bitmap.pixel_mode == FT_PIXEL_MODE_BGRA ? 4 : 2;
	if (in_bitmap.pixel_mode == FT_PIXEL_MODE_LCD) {
		width /= 3;
	} else if (in_bitmap.pixel_mode == FT_PIXEL_MODE_LCD_V) {
		height /= 3;
	}

	const int slot_width = width + in_rect_margin * 4;
	const int slot_height = height + in_rect_margin * 4;
	RETURN_VALUE_IF(slot_width > 4096, FontGlyph());
	RETURN_VALUE_IF(slot_height > 4096, FontGlyph());

	const Image::Format format = channels == 4 ? Image::FORMAT_RGBA8 : Image::FORMAT_LA8;
	const GlyphSlot slot = reserve_glyph_slot(in_data_arg->textures, { in_data_arg->size.x, slot_width, slot_height, format, false });
	RETURN_VALUE_IF(!slot.is_found(), FontGlyph());
	GlyphAtlasPage &page = in_data_arg->textures.write[slot.page];

	uint8_t *pixels = page.image->ptrw();
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			const int offset = ((y + slot.y + in_rect_margin * 2) * page.width + x + slot.x + in_rect_margin * 2) * channels;
			RETURN_VALUE_IF(offset >= page.image->get_data_size(), FontGlyph());
			const bool written = write_glyph_pixel(in_bitmap, Vector2i(x, y), in_bgra, pixels + offset);
			RETURN_VALUE_IF_MSG(!written, FontGlyph(), "Font uses unsupported pixel format: " + String::num_int64(in_bitmap.pixel_mode) + ".");
		}
	}
	page.dirty = true;

	glyph.texture_idx = slot.page;
	glyph.uv_rect = Rect2(slot.x + in_rect_margin, slot.y + in_rect_margin, width + in_rect_margin * 2, height + in_rect_margin * 2);
	glyph.rect.position = Vector2(in_xofs - in_rect_margin, -in_yofs - in_rect_margin) * in_data_arg->scale;
	glyph.rect.size = glyph.uv_rect.size * in_data_arg->scale;
	return glyph;
}
#endif

/* Font Cache. */

// Sub-pixel positions a glyph of this size is rendered at. in_unit is 64 where the size is in 26.6 units.
int TextSystemFallback::_subpixel_steps(const FontFallback *in_font_data, int in_size, int in_unit) const {
	const SubpixelPositioning mode = in_font_data->subpixel_positioning;
	if (mode == SUBPIXEL_POSITIONING_ONE_QUARTER || (mode == SUBPIXEL_POSITIONING_AUTO && in_size <= SUBPIXEL_POSITIONING_ONE_QUARTER_MAX_SIZE * in_unit)) {
		return 4;
	}
	if (mode == SUBPIXEL_POSITIONING_ONE_HALF || (mode == SUBPIXEL_POSITIONING_AUTO && in_size <= SUBPIXEL_POSITIONING_ONE_HALF_MAX_SIZE * in_unit)) {
		return 2;
	}
	return 1;
}

// A cached glyph, unless the texture it points at is gone.
bool TextSystemFallback::_try_cached_glyph(const FontForSizeFallback *in_cache, int32_t in_glyph, FontGlyph &out_glyph) const {
	const HashMap<int32_t, FontGlyph>::ConstIterator found = in_cache->glyph_map.find(in_glyph);
	if (!found) {
		return false;
	}
	const int page = found->value.texture_idx;
	if (page >= 0 && (page >= in_cache->textures.size() || in_cache->textures[page].image.is_null())) {
#ifdef DEBUG_ENABLED
		PRINT_WARNING(vformat("Invalid texture cache for glyph %x in font %s, glyph will be re-rendered. Re-import this font to regenerate textures.", in_glyph & 0xffffff, in_cache->owner->font_name));
#endif
		return false;
	}
	out_glyph = found->value;
	return true;
}

#ifdef MODULE_FREETYPE_ENABLED
static FT_Int32 glyph_load_flags(TextSystem::Hinting in_hinting, bool in_autohint) {
	FT_Int32 flags = FT_LOAD_TARGET_NORMAL;
	if (in_hinting == TextSystem::HINTING_NONE) {
		flags = FT_LOAD_NO_HINTING;
	} else if (in_hinting == TextSystem::HINTING_LIGHT) {
		flags = FT_LOAD_TARGET_LIGHT;
	}
	return in_autohint ? flags | FT_LOAD_FORCE_AUTOHINT : flags;
}

// Color and embedded bitmaps cannot be stroked, so an outline never loads them.
FT_Int32 TextSystemFallback::_glyph_load_flags(const FontFallback *in_font_data, bool in_outlined) const {
	const FT_Int32 flags = glyph_load_flags(in_font_data->hinting, in_font_data->force_autohinter);
	if (in_outlined || (in_font_data->disable_embedded_bitmaps && !FT_HAS_COLOR(in_font_data->face))) {
		return flags | FT_LOAD_NO_BITMAP;
	}
	return FT_HAS_COLOR(in_font_data->face) ? flags | FT_LOAD_COLOR : flags;
}

// The synthetic bold and slant of the font.
void TextSystemFallback::_apply_synthetic_style(const FontFallback *in_font_data, int in_size, FT_Outline *io_outline) const {
	if (in_font_data->embolden != 0.f) {
		const FT_Pos strength = in_font_data->embolden * in_size / 16; // 26.6 fractional units (1 / 64).
		FT_Outline_Embolden(io_outline, strength);
	}
	if (in_font_data->transform != Transform2D()) {
		const Transform2D &transform = in_font_data->transform;
		const FT_Matrix matrix = { FT_Fixed(transform[0][0] * 65536), FT_Fixed(transform[0][1] * 65536), FT_Fixed(transform[1][0] * 65536), FT_Fixed(transform[1][1] * 65536) }; // 16.16 fractional units (1 / 65536).
		FT_Outline_Transform(io_outline, &matrix);
	}
}

// The LCD layout travels in bits 24 to 26 of the glyph index.
TextSystemFallback::GlyphRenderMode TextSystemFallback::_glyph_render_mode(FontAntialiasing in_antialiasing, int32_t in_glyph) {
	if (in_antialiasing == TextSystem::FONT_ANTIALIASING_NONE) {
		return { FT_RENDER_MODE_MONO, false };
	}
	if (in_antialiasing != TextSystem::FONT_ANTIALIASING_LCD) {
		return {};
	}
	switch ((in_glyph >> 24) & 7) {
		case TextSystem::FONT_LCD_SUBPIXEL_LAYOUT_HRGB:
			return { FT_RENDER_MODE_LCD, false };
		case TextSystem::FONT_LCD_SUBPIXEL_LAYOUT_HBGR:
			return { FT_RENDER_MODE_LCD, true };
		case TextSystem::FONT_LCD_SUBPIXEL_LAYOUT_VRGB:
			return { FT_RENDER_MODE_LCD_V, false };
		case TextSystem::FONT_LCD_SUBPIXEL_LAYOUT_VBGR:
			return { FT_RENDER_MODE_LCD_V, true };
		default:
			return {};
	}
}

// Strokes the loaded glyph. False when FreeType has no stroker to give.
bool TextSystemFallback::_try_render_stroke(FontForSizeFallback *in_cache, const GlyphRenderMode &in_mode, FontGlyph &out_glyph) const {
	FT_Stroker stroker;
	RETURN_VALUE_IF_MSG(FT_Stroker_New(ft_library, &stroker) != 0, false, "FreeType: Failed to load glyph stroker.");
	// The bitmap is drawn scaled, so the radius is divided by the scale to reach the requested size.
	FT_Stroker_Set(stroker, (int)(in_cache->size.y * 16.0 / in_cache->scale), FT_STROKER_LINECAP_BUTT, FT_STROKER_LINEJOIN_ROUND, 0);

	FT_Glyph stroked;
	if (FT_Get_Glyph(in_cache->owner->face->glyph, &stroked) == 0) {
		if (FT_Glyph_Stroke(&stroked, stroker, 1) == 0 && FT_Glyph_To_Bitmap(&stroked, in_mode.mode, nullptr, 1) == 0) {
			const FT_BitmapGlyph bitmap = (FT_BitmapGlyph)stroked;
			out_glyph = rasterize_bitmap(in_cache, rect_range, bitmap->bitmap, bitmap->top, bitmap->left, Vector2(), in_mode.bgr);
		}
		FT_Done_Glyph(stroked);
	}
	FT_Stroker_Done(stroker);
	return true;
}

TextSystemFallback::FontGlyph TextSystemFallback::_render_fill(FontForSizeFallback *in_cache, const Vector2 &in_advance, const GlyphRenderMode &in_mode) const {
	FontFallback *font_data = in_cache->owner;
	FT_GlyphSlot slot = font_data->face->glyph;
	if (font_data->msdf) {
#ifdef MODULE_MSDFGEN_ENABLED
		return rasterize_msdf(font_data, in_cache, font_data->msdf_range, rect_range, &slot->outline, in_advance);
#else
		RETURN_VALUE_AFTER_ERROR_MSG(FontGlyph(), "Compiled without MSDFGEN support!");
#endif
	}
	if (FT_Render_Glyph(slot, in_mode.mode) != 0) {
		return FontGlyph();
	}
	return rasterize_bitmap(in_cache, rect_range, slot->bitmap, slot->bitmap_top, slot->bitmap_left, in_advance, in_mode.bgr);
}

// Loads a glyph from the face, rasterizes it and caches it.
bool TextSystemFallback::_render_glyph(FontForSizeFallback *in_cache, int32_t in_glyph, FontGlyph &out_glyph) const {
	const FontFallback *font_data = in_cache->owner;
	const Vector2i size = in_cache->size;
	const bool outlined = size.y > 0;
	const FT_Int32 flags = _glyph_load_flags(font_data, outlined);
	const FT_UInt face_glyph = FT_Get_Char_Index(font_data->face, in_glyph & 0xffffff);

	FT_Fixed vertical, horizontal;
	FT_Get_Advance(font_data->face, face_glyph, flags, &horizontal);
	FT_Get_Advance(font_data->face, face_glyph, flags | FT_LOAD_VERTICAL_LAYOUT, &vertical);
	if (FT_Load_Glyph(font_data->face, face_glyph, flags) != 0) {
		out_glyph = in_cache->glyph_map.insert(in_glyph, FontGlyph())->value;
		return false;
	}

	FT_GlyphSlot slot = font_data->face->glyph;
	const int steps = _subpixel_steps(font_data, size.x, 64);
	if (!font_data->msdf && steps > 1) {
		// Bits 27 and 28 hold the shift. One step is 64 / steps.
		const FT_Pos shift = (int)((in_glyph >> 27) & 3) << (steps == 4 ? 4 : 5);
		FT_Outline_Translate(&slot->outline, shift, 0);
	}
	_apply_synthetic_style(font_data, size.x, &slot->outline);

	const GlyphRenderMode mode = _glyph_render_mode(font_data->antialiasing, in_glyph);
	const bool from_svg = slot->format == FT_GLYPH_FORMAT_SVG; // Rendering turns the format into a bitmap.
	FontGlyph glyph;
	if (!outlined) {
		glyph = _render_fill(in_cache, Vector2((horizontal + (1 << 9)) >> 10, (vertical + (1 << 9)) >> 10) / 64.0, mode);
	} else if (!_try_render_stroke(in_cache, mode, glyph)) {
		in_cache->glyph_map[in_glyph] = FontGlyph();
		return false;
	}
	glyph.from_svg = from_svg;
	out_glyph = in_cache->glyph_map.insert(in_glyph, glyph)->value;
	return glyph.found;
}
#endif

bool TextSystemFallback::_ensure_glyph(FontFallback *in_font_data, const Vector2i &in_size_arg, int32_t in_glyph, FontGlyph &out_glyph, uint32_t in_oversampling) const {
	FontForSizeFallback *cache = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(in_font_data, in_size_arg, cache, false, in_oversampling), false);

	if (_try_cached_glyph(cache, in_glyph, out_glyph)) {
		return out_glyph.found;
	}
	// Glyph zero draws nothing, which is not a failure.
	if ((in_glyph & 0xffffff) == 0) {
		out_glyph = cache->glyph_map.insert(in_glyph, FontGlyph())->value;
		return true;
	}
#ifdef MODULE_FREETYPE_ENABLED
	if (in_font_data->face) {
		return _render_glyph(cache, in_glyph, out_glyph);
	}
#endif
	out_glyph = cache->glyph_map.insert(in_glyph, FontGlyph())->value;
	return false;
}

#ifdef MODULE_FREETYPE_ENABLED
// Creates the shared FreeType library on first use.
bool TextSystemFallback::_init_freetype(bool in_silent) const {
	if (ft_library) {
		return true;
	}
	const int error = FT_Init_FreeType(&ft_library);
	if (error != 0) {
		if (!in_silent) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, "FreeType: Error initializing library: '" + String(FT_Error_String(error)) + "'.");
		}
		return false;
	}
#ifdef MODULE_SVG_ENABLED
	FT_Property_Set(ft_library, "ot-svg", "svg-hooks", get_tvg_svg_in_ot_hooks());
#endif
	return true;
}

// Points FreeType at a font held in memory.
static void open_from_memory(const uint8_t *in_data, int64_t in_size, FT_StreamRec &out_stream, FT_Open_Args &out_source) {
	memset(&out_stream, 0, sizeof(FT_StreamRec));
	out_stream.base = (unsigned char *)in_data;
	out_stream.size = in_size;
	out_stream.pos = 0;
	memset(&out_source, 0, sizeof(FT_Open_Args));
	out_source.memory_base = (unsigned char *)in_data;
	out_source.memory_size = in_size;
	out_source.flags = FT_OPEN_MEMORY;
	out_source.stream = &out_stream;
}

// The number of faces in a font file, or zero when it does not open.
static int probe_face_count(FT_Library in_library, const FT_Open_Args &in_source) {
	FT_Face probe = nullptr;
	const int error = FT_Open_Face(in_library, &in_source, -1, &probe);
	const int count = error == 0 && probe ? probe->num_faces : 0;
	if (probe) {
		FT_Done_Face(probe);
	}
	return count;
}

bool TextSystemFallback::_load_face(FontFallback *in_font_data, bool in_silent) const {
	FT_Open_Args source;
	open_from_memory(in_font_data->data_ptr, in_font_data->data_size, in_font_data->stream, source);
	// The face count is read first so the requested index can be clamped to it.
	const int last_face = MAX(probe_face_count(ft_library, source) - 1, 0);
	const int error = FT_Open_Face(ft_library, &source, CLAMP(in_font_data->face_index, 0, last_face), &in_font_data->face);
	if (error) {
		FT_Done_Face(in_font_data->face);
		in_font_data->face = nullptr;
		if (!in_silent) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, "FreeType: Error loading font: '" + String(FT_Error_String(error)) + "'.");
		}
		return false;
	}
	return true;
}

// A color font only has the sizes it ships, so the nearest one is scaled.
static void select_strike(FT_Face in_face, double in_wanted, double &out_scale) {
	int best = 0;
	int smallest_gap = Math::abs(in_wanted - ((int64_t)in_face->available_sizes[0].width));
	out_scale = in_wanted / in_face->available_sizes[0].width;
	for (int i = 1; i < in_face->num_fixed_sizes; i++) {
		const int gap = Math::abs(in_wanted - ((int64_t)in_face->available_sizes[i].width));
		if (gap < smallest_gap) {
			best = i;
			smallest_gap = gap;
			out_scale = in_wanted / in_face->available_sizes[i].width;
		}
	}
	FT_Select_Size(in_face, best);
}

static void select_nominal_size(FT_Face in_face, double in_wanted, double &io_scale) {
	FT_Size_RequestRec request;
	request.type = FT_SIZE_REQUEST_TYPE_NOMINAL;
	request.width = MIN(2048.0, in_wanted) * 64.0;
	request.height = MIN(2048.0, in_wanted) * 64.0;
	request.horiResolution = 0;
	request.vertResolution = 0;
	FT_Request_Size(in_face, &request);
	if (in_face->size->metrics.y_ppem != 0) {
		io_scale = in_wanted / (double)in_face->size->metrics.y_ppem;
	}
}

void TextSystemFallback::_select_size(FontForSizeFallback *in_cache) const {
	const FontFallback *font_data = in_cache->owner;
	FT_Face face = font_data->face;
	double wanted = double(in_cache->size.x) / 64.0;
	if (font_data->msdf) {
		wanted = font_data->msdf_source_size;
	}
	if (FT_HAS_COLOR(face) && face->num_fixed_sizes > 0) {
		select_strike(face, wanted, in_cache->scale);
	} else {
		select_nominal_size(face, wanted, in_cache->scale);
	}

	in_cache->ascent = (face->size->metrics.ascender / 64.0) * in_cache->scale;
	in_cache->descent = (-face->size->metrics.descender / 64.0) * in_cache->scale;
	in_cache->underline_position = (-FT_MulFix(face->underline_position, face->size->metrics.y_scale) / 64.0) * in_cache->scale;
	in_cache->underline_thickness = (FT_MulFix(face->underline_thickness, face->size->metrics.y_scale) / 64.0) * in_cache->scale;
}

// FreeType turns non ASCII characters of a family name it makes up into "?",
// so the name stored in the font is read directly. English wins over other languages.
static String read_family_name(FT_Face in_face) {
	String name;
	const int count = FT_IS_SFNT(in_face) ? FT_Get_Sfnt_Name_Count(in_face) : 0;
	for (int i = 0; i < count; i++) {
		FT_SfntName entry;
		if (FT_Get_Sfnt_Name(in_face, i, &entry) != 0) {
			continue;
		}
		const bool is_family = entry.name_id == TT_NAME_ID_FONT_FAMILY || entry.name_id == TT_NAME_ID_TYPOGRAPHIC_FAMILY;
		if (!is_family || (!name.is_empty() && entry.language_id != TT_MS_LANGID_ENGLISH_UNITED_STATES)) {
			continue;
		}
		const bool is_unicode = entry.platform_id == TT_PLATFORM_APPLE_UNICODE || (entry.platform_id == TT_PLATFORM_MICROSOFT && (entry.encoding_id == TT_MS_ID_UNICODE_CS || entry.encoding_id == TT_MS_ID_UCS_4));
		if (is_unicode) {
			name.clear();
			name.append_utf16((const char16_t *)entry.string, entry.string_len / 2, false);
		}
	}
	if (name.is_empty() && in_face->family_name != nullptr) {
		name = String::utf8((const char *)in_face->family_name);
	}
	return name;
}

void TextSystemFallback::_read_variation_axes(FontFallback *in_font_data) const {
	in_font_data->supported_varaitions.clear();
	if (!(in_font_data->face->face_flags & FT_FACE_FLAG_MULTIPLE_MASTERS)) {
		return;
	}
	FT_MM_Var *master;
	FT_Get_MM_Var(in_font_data->face, &master);
	for (FT_UInt i = 0; i < master->num_axis; i++) {
		const FT_Var_Axis &axis = master->axis[i];
		in_font_data->supported_varaitions[(int32_t)axis.tag] = Vector3i(axis.minimum / 65536, axis.maximum / 65536, axis.def / 65536);
	}
	FT_Done_MM_Var(ft_library, master);
}

// Reads what does not change with the size, once per face.
void TextSystemFallback::_read_face_info(FontFallback *in_font_data) const {
	const FT_Face face = in_font_data->face;
	in_font_data->font_name = read_family_name(face);
	if (face->style_name != nullptr) {
		in_font_data->style_name = String::utf8((const char *)face->style_name);
	}
	const String style = in_font_data->style_name.to_lower();
	in_font_data->weight = font_weight_from_style_name(style);
	in_font_data->stretch = font_stretch_from_style_name(style);
	in_font_data->style_flags = 0;
	if ((face->style_flags & FT_STYLE_FLAG_BOLD) || in_font_data->weight >= 700) {
		in_font_data->style_flags.set_flag(FONT_BOLD);
	}
	if ((face->style_flags & FT_STYLE_FLAG_ITALIC) || is_italic_style_name(style)) {
		in_font_data->style_flags.set_flag(FONT_ITALIC);
	}
	if (face->face_flags & FT_FACE_FLAG_FIXED_WIDTH) {
		in_font_data->style_flags.set_flag(FONT_FIXED_WIDTH);
	}
	_read_variation_axes(in_font_data);
	in_font_data->face_init = true;
}

#if defined(MACOS_ENABLED) || defined(IOS_ENABLED)
// Apple's color emoji font leaves out its baseline offset, so it is added here.
static void add_emoji_baseline(FT_Face in_face, const String &in_family, double &io_offset) {
	if (in_family != ".Apple Color Emoji UI" && in_family != "Apple Color Emoji") {
		return;
	}
	if (!FT_Load_Glyph(in_face, FT_Get_Char_Index(in_face, 0x1F92E), FT_LOAD_DEFAULT | FT_LOAD_COLOR) && in_face->glyph->metrics.horiBearingY == in_face->glyph->metrics.height) {
		io_offset = 0.15;
	}
}
#endif

// The requested value of one axis, by tag or else by name. The name wins when both are set.
FT_Fixed TextSystemFallback::_axis_coordinate(const Dictionary &in_requested, const FT_Var_Axis &in_axis) const {
	const int32_t tag = in_axis.tag;
	FT_Fixed coordinate = in_axis.def;
	if (in_requested.has(tag)) {
		const double value = in_requested[tag];
		coordinate = CLAMP(value * 65536.0, in_axis.minimum, in_axis.maximum);
	}
	if (in_requested.has(tag_to_name(tag))) {
		const double value = in_requested[tag_to_name(tag)];
		coordinate = CLAMP(value * 65536.0, in_axis.minimum, in_axis.maximum);
	}
	return coordinate;
}

void TextSystemFallback::_apply_variation_coordinates(FontFallback *in_font_data) const {
	if (!(in_font_data->face->face_flags & FT_FACE_FLAG_MULTIPLE_MASTERS)) {
		return;
	}
	FT_MM_Var *master;
	FT_Get_MM_Var(in_font_data->face, &master);
	Vector<FT_Fixed> coordinates;
	coordinates.resize(master->num_axis);
	FT_Get_Var_Design_Coordinates(in_font_data->face, coordinates.size(), coordinates.ptrw());
	for (FT_UInt i = 0; i < master->num_axis; i++) {
		coordinates.write[i] = _axis_coordinate(in_font_data->variation_coordinates, master->axis[i]);
	}
	FT_Set_Var_Design_Coordinates(in_font_data->face, coordinates.size(), coordinates.ptrw());
	FT_Done_MM_Var(ft_library, master);
}

// Opens the face if needed and sets the cache up for its size.
bool TextSystemFallback::_load_dynamic_size(FontForSizeFallback *in_cache, bool in_silent) const {
	FontFallback *font_data = in_cache->owner;
	{
		MutexLock ftlock(ft_mutex);
		if (!_init_freetype(in_silent) || (font_data->face == nullptr && !_load_face(font_data, in_silent))) {
			return false;
		}
		FT_New_Size(font_data->face, &in_cache->fsize);
		FT_Activate_Size(in_cache->fsize);
	}
	_select_size(in_cache);
	if (!font_data->face_init) {
		_read_face_info(font_data);
	}
#if defined(MACOS_ENABLED) || defined(IOS_ENABLED)
	add_emoji_baseline(font_data->face, font_data->font_name, font_data->baseline_offset);
#endif
	_apply_variation_coordinates(font_data);
	return true;
}
#endif

bool TextSystemFallback::_ensure_cache_for_size(FontFallback *in_font_data, const Vector2i &in_size_arg, FontForSizeFallback *&out_cache_for_size, bool in_silent, uint32_t in_oversampling) const {
	RETURN_VALUE_IF(in_size_arg.x <= 0, false);

	HashMap<Vector2i, FontForSizeFallback *>::Iterator found = in_font_data->cache.find(in_size_arg);
	if (found) {
		FontForSizeFallback *cache = found->value;
#ifdef MODULE_FREETYPE_ENABLED
		if (cache->fsize != nullptr) {
			FT_Activate_Size(cache->fsize);
		}
#endif
		out_cache_for_size = cache;
		// A size now used directly no longer goes away with its oversampling level.
		if (in_oversampling == 0 && cache->viewport_oversampling != 0) {
			OversamplingLevel *level = oversampling_levels.getptr(cache->viewport_oversampling);
			if (level) {
				level->fonts.erase(cache);
			}
		}
		return true;
	}

	out_cache_for_size = nullptr;
	FontForSizeFallback *cache = heap_new(FontForSizeFallback);
	cache->size = in_size_arg;
	cache->owner = in_font_data;
	if (in_font_data->data_ptr && (in_font_data->data_size > 0)) {
#ifdef MODULE_FREETYPE_ENABLED
		if (!_load_dynamic_size(cache, in_silent)) {
			heap_delete(cache);
			return false;
		}
#else
		heap_delete(cache);
		if (!in_silent) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, "FreeType: Can't load dynamic font, engine is compiled without FreeType support!");
		}
		return false;
#endif
	}

	in_font_data->cache.insert(in_size_arg, cache);
	out_cache_for_size = cache;
	if (in_oversampling != 0) {
		OversamplingLevel *level = oversampling_levels.getptr(in_oversampling);
		if (level) {
			cache->viewport_oversampling = in_oversampling;
			level->fonts.insert(cache);
		}
	}
	return true;
}

void TextSystemFallback::_reference_oversampling_level(double in_oversampling) {
	uint32_t oversampling = CLAMP(in_oversampling, 0.1, 100.0) * 64;
	if (oversampling == 64) {
		return;
	}
	OversamplingLevel *ol = oversampling_levels.getptr(oversampling);
	if (ol) {
		ol->refcount++;
	} else {
		OversamplingLevel new_ol;
		oversampling_levels.insert(oversampling, new_ol);
	}
}

void TextSystemFallback::_unreference_oversampling_level(double in_oversampling) {
	uint32_t oversampling = CLAMP(in_oversampling, 0.1, 100.0) * 64;
	if (oversampling == 64) {
		return;
	}
	OversamplingLevel *ol = oversampling_levels.getptr(oversampling);
	if (ol) {
		ol->refcount--;
		if (ol->refcount == 0) {
			for (FontForSizeFallback *fd : ol->fonts) {
				fd->owner->cache.erase(fd->size);
				heap_delete(fd);
			}
			ol->fonts.clear();
			oversampling_levels.erase(oversampling);
		}
	}
}

_FORCE_INLINE_ bool TextSystemFallback::_font_validate(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	return _ensure_cache_for_size(fd, size, ffsd, true);
}

_FORCE_INLINE_ void TextSystemFallback::_font_clear_cache(FontFallback *in_font_data) {
	MutexLock ftlock(ft_mutex);

	for (const KeyValue<Vector2i, FontForSizeFallback *> &E : in_font_data->cache) {
		if (E.value->viewport_oversampling != 0) {
			OversamplingLevel *ol = oversampling_levels.getptr(E.value->viewport_oversampling);
			if (ol) {
				ol->fonts.erase(E.value);
			}
		}
		heap_delete(E.value);
	}

	in_font_data->cache.clear();
	in_font_data->face_init = false;
	in_font_data->supported_varaitions.clear();
}

RID TextSystemFallback::_create_font() {
	_THREAD_SAFE_METHOD_

	FontFallback *fd = heap_new(FontFallback);

	return font_owner.make_rid(fd);
}

RID TextSystemFallback::_create_font_linked_variation(const RID &in_font_rid) {
	_THREAD_SAFE_METHOD_

	RID rid = in_font_rid;
	FontFallbackLinkedVariation *fdv = font_var_owner.get_or_null(rid);
	if (unlikely(fdv)) {
		rid = fdv->base_font;
	}
	RETURN_VALUE_IF(!font_owner.owns(rid), RID());

	FontFallbackLinkedVariation *new_fdv = heap_new(FontFallbackLinkedVariation);
	new_fdv->base_font = rid;

	return font_var_owner.make_rid(new_fdv);
}

void TextSystemFallback::_font_set_data(const RID &in_font_rid, const PackedByteArray &in_data_arg) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	_font_clear_cache(fd);
	fd->data = in_data_arg;
	fd->data_ptr = fd->data.ptr();
	fd->data_size = fd->data.size();
}

void TextSystemFallback::_font_set_data_ptr(const RID &in_font_rid, const uint8_t *in_data_ptr, int64_t in_data_size) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	_font_clear_cache(fd);
	fd->data.resize(0);
	fd->data_ptr = in_data_ptr;
	fd->data_size = in_data_size;
}

void TextSystemFallback::_font_set_style(const RID &in_font_rid, BitField<FontStyle> in_style) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->style_flags = in_style;
}

void TextSystemFallback::_font_set_face_index(const RID &in_font_rid, int64_t in_face_index) {
	RETURN_IF(in_face_index < 0);
	RETURN_IF(in_face_index >= 0x7FFF);

	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->face_index != in_face_index) {
		fd->face_index = in_face_index;
		_font_clear_cache(fd);
#ifdef MODULE_FREETYPE_ENABLED
		if (fd->face) {
			FT_Done_Face(fd->face);
			fd->face = nullptr;
		}
#endif
	}
}

int64_t TextSystemFallback::_font_get_face_index(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
	return fd->face_index;
}

int64_t TextSystemFallback::_font_get_face_count(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
#ifdef MODULE_FREETYPE_ENABLED
	if (fd->data_ptr && (fd->data_size > 0)) {
		MutexLock ftlock(ft_mutex);
		if (!_init_freetype(false)) {
			return 0;
		}
		FT_StreamRec stream;
		FT_Open_Args source;
		open_from_memory(fd->data_ptr, fd->data_size, stream, source);
		return probe_face_count(ft_library, source);
	}
#endif
	return 0;
}

BitField<TextSystem::FontStyle> TextSystemFallback::_font_get_style(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0);
	return fd->style_flags;
}

void TextSystemFallback::_font_set_style_name(const RID &in_font_rid, const String &in_name_arg) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->style_name = in_name_arg;
}

String TextSystemFallback::_font_get_style_name(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, String());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), String());
	return fd->style_name;
}

void TextSystemFallback::_font_set_weight(const RID &in_font_rid, int64_t in_weight) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->weight = CLAMP(in_weight, 100, 999);
}

int64_t TextSystemFallback::_font_get_weight(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 400);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 400);
	return fd->weight;
}

void TextSystemFallback::_font_set_stretch(const RID &in_font_rid, int64_t in_stretch) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->stretch = CLAMP(in_stretch, 50, 200);
}

int64_t TextSystemFallback::_font_get_stretch(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 100);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 100);
	return fd->stretch;
}

void TextSystemFallback::_font_set_name(const RID &in_font_rid, const String &in_name_arg) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->font_name = in_name_arg;
}

String TextSystemFallback::_font_get_name(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, String());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), String());
	return fd->font_name;
}

void TextSystemFallback::_font_set_antialiasing(const RID &in_font_rid, TextSystem::FontAntialiasing in_antialiasing) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->antialiasing != in_antialiasing) {
		_font_clear_cache(fd);
		fd->antialiasing = in_antialiasing;
	}
}

TextSystem::FontAntialiasing TextSystemFallback::_font_get_antialiasing(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, TextSystem::FONT_ANTIALIASING_NONE);

	MutexLock lock(fd->mutex);
	return fd->antialiasing;
}

void TextSystemFallback::_font_set_disable_embedded_bitmaps(const RID &in_font_rid, bool in_disable_embedded_bitmaps) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->disable_embedded_bitmaps != in_disable_embedded_bitmaps) {
		_font_clear_cache(fd);
		fd->disable_embedded_bitmaps = in_disable_embedded_bitmaps;
	}
}

bool TextSystemFallback::_font_get_disable_embedded_bitmaps(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->disable_embedded_bitmaps;
}

void TextSystemFallback::_font_set_generate_mipmaps(const RID &in_font_rid, bool in_generate_mipmaps) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->mipmaps != in_generate_mipmaps) {
		for (KeyValue<Vector2i, FontForSizeFallback *> &E : fd->cache) {
			for (int i = 0; i < E.value->textures.size(); i++) {
				E.value->textures.write[i].dirty = true;
				E.value->textures.write[i].texture = Ref<ImageTexture>();
			}
		}
		fd->mipmaps = in_generate_mipmaps;
	}
}

bool TextSystemFallback::_font_get_generate_mipmaps(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->mipmaps;
}

void TextSystemFallback::_font_set_multichannel_signed_distance_field(const RID &in_font_rid, bool in_msdf) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->msdf != in_msdf) {
		_font_clear_cache(fd);
		fd->msdf = in_msdf;
	}
}

bool TextSystemFallback::_font_is_multichannel_signed_distance_field(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->msdf;
}

void TextSystemFallback::_font_set_msdf_pixel_range(const RID &in_font_rid, int64_t in_msdf_pixel_range) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->msdf_range != in_msdf_pixel_range) {
		_font_clear_cache(fd);
		fd->msdf_range = in_msdf_pixel_range;
	}
}

int64_t TextSystemFallback::_font_get_msdf_pixel_range(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->msdf_range;
}

void TextSystemFallback::_font_set_msdf_size(const RID &in_font_rid, int64_t in_msdf_size) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->msdf_source_size != in_msdf_size) {
		_font_clear_cache(fd);
		fd->msdf_source_size = in_msdf_size;
	}
}

int64_t TextSystemFallback::_font_get_msdf_size(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
	return fd->msdf_source_size;
}

void TextSystemFallback::_font_set_fixed_size(const RID &in_font_rid, int64_t in_fixed_size) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->fixed_size = in_fixed_size;
}

int64_t TextSystemFallback::_font_get_fixed_size(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
	return fd->fixed_size;
}

void TextSystemFallback::_font_set_fixed_size_scale_mode(const RID &in_font_rid, TextSystem::FixedSizeScaleMode in_fixed_size_scale_mode) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->fixed_size_scale_mode = in_fixed_size_scale_mode;
}

TextSystem::FixedSizeScaleMode TextSystemFallback::_font_get_fixed_size_scale_mode(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, FIXED_SIZE_SCALE_DISABLE);

	MutexLock lock(fd->mutex);
	return fd->fixed_size_scale_mode;
}

void TextSystemFallback::_font_set_allow_system_fallback(const RID &in_font_rid, bool in_allow_system_fallback) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->allow_system_fallback = in_allow_system_fallback;
}

bool TextSystemFallback::_font_is_allow_system_fallback(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->allow_system_fallback;
}

void TextSystemFallback::_font_set_force_autohinter(const RID &in_font_rid, bool in_force_autohinter) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->force_autohinter != in_force_autohinter) {
		_font_clear_cache(fd);
		fd->force_autohinter = in_force_autohinter;
	}
}

bool TextSystemFallback::_font_is_force_autohinter(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->force_autohinter;
}

void TextSystemFallback::_font_set_modulate_color_glyphs(const RID &in_font_rid, bool in_modulate) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->modulate_color_glyphs != in_modulate) {
		fd->modulate_color_glyphs = in_modulate;
	}
}

bool TextSystemFallback::_font_is_modulate_color_glyphs(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->modulate_color_glyphs;
}

int64_t TextSystemFallback::_font_get_palette_count(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	return 0;
}

String TextSystemFallback::_font_get_palette_name(const RID &in_font_rid, int64_t in_index) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, String());

	return String();
}

Vector<Color> TextSystemFallback::_font_get_palette_colors(const RID &in_font_rid, int64_t in_index) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Vector<Color>());

	return Vector<Color>();
}

void TextSystemFallback::_font_set_palette_custom_colors(const RID &in_font_rid, const Vector<Color> &in_colors) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
}

Vector<Color> TextSystemFallback::_font_get_palette_custom_colors(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Vector<Color>());

	return Vector<Color>();
}

int64_t TextSystemFallback::_font_get_used_palette(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	return 0;
}

void TextSystemFallback::_font_set_used_palette(const RID &in_font_rid, int64_t in_index) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
}

void TextSystemFallback::_font_set_hinting(const RID &in_font_rid, TextSystem::Hinting in_hinting) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->hinting != in_hinting) {
		_font_clear_cache(fd);
		fd->hinting = in_hinting;
	}
}

TextSystem::Hinting TextSystemFallback::_font_get_hinting(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, HINTING_NONE);

	MutexLock lock(fd->mutex);
	return fd->hinting;
}

void TextSystemFallback::_font_set_subpixel_positioning(const RID &in_font_rid, TextSystem::SubpixelPositioning in_subpixel) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->subpixel_positioning = in_subpixel;
}

TextSystem::SubpixelPositioning TextSystemFallback::_font_get_subpixel_positioning(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, SUBPIXEL_POSITIONING_DISABLED);

	MutexLock lock(fd->mutex);
	return fd->subpixel_positioning;
}

void TextSystemFallback::_font_set_keep_rounding_remainders(const RID &in_font_rid, bool in_keep_rounding_remainders) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->keep_rounding_remainders = in_keep_rounding_remainders;
}

bool TextSystemFallback::_font_get_keep_rounding_remainders(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->keep_rounding_remainders;
}

void TextSystemFallback::_font_set_embolden(const RID &in_font_rid, double in_strength) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->embolden != in_strength) {
		_font_clear_cache(fd);
		fd->embolden = in_strength;
	}
}

double TextSystemFallback::_font_get_embolden(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	return fd->embolden;
}

void TextSystemFallback::_font_set_spacing(const RID &in_font_rid, SpacingType in_spacing, int64_t in_value) {
	RETURN_IF_BAD_INDEX((int)in_spacing, 4);
	FontFallbackLinkedVariation *fdv = font_var_owner.get_or_null(in_font_rid);
	if (fdv) {
		if (fdv->extra_spacing[in_spacing] != in_value) {
			fdv->extra_spacing[in_spacing] = in_value;
		}
	} else {
		FontFallback *fd = font_owner.get_or_null(in_font_rid);
		RETURN_IF_NULL(fd);

		MutexLock lock(fd->mutex);
		if (fd->extra_spacing[in_spacing] != in_value) {
			_font_clear_cache(fd);
			fd->extra_spacing[in_spacing] = in_value;
		}
	}
}

int64_t TextSystemFallback::_font_get_spacing(const RID &in_font_rid, SpacingType in_spacing) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_spacing, 4, 0);
	FontFallbackLinkedVariation *fdv = font_var_owner.get_or_null(in_font_rid);
	if (fdv) {
		return fdv->extra_spacing[in_spacing];
	} else {
		FontFallback *fd = font_owner.get_or_null(in_font_rid);
		RETURN_VALUE_IF_NULL(fd, 0);

		MutexLock lock(fd->mutex);
		return fd->extra_spacing[in_spacing];
	}
}

void TextSystemFallback::_font_set_baseline_offset(const RID &in_font_rid, double in_baseline_offset) {
	FontFallbackLinkedVariation *fdv = font_var_owner.get_or_null(in_font_rid);
	if (fdv) {
		if (fdv->baseline_offset != in_baseline_offset) {
			fdv->baseline_offset = in_baseline_offset;
		}
	} else {
		FontFallback *fd = font_owner.get_or_null(in_font_rid);
		RETURN_IF_NULL(fd);

		MutexLock lock(fd->mutex);
		if (fd->baseline_offset != in_baseline_offset) {
			_font_clear_cache(fd);
			fd->baseline_offset = in_baseline_offset;
		}
	}
}

double TextSystemFallback::_font_get_baseline_offset(const RID &in_font_rid) const {
	FontFallbackLinkedVariation *fdv = font_var_owner.get_or_null(in_font_rid);
	if (fdv) {
		return fdv->baseline_offset;
	} else {
		FontFallback *fd = font_owner.get_or_null(in_font_rid);
		RETURN_VALUE_IF_NULL(fd, 0.0);

		MutexLock lock(fd->mutex);
		return fd->baseline_offset;
	}
}

void TextSystemFallback::_font_set_transform(const RID &in_font_rid, const Transform2D &in_transform) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->transform != in_transform) {
		_font_clear_cache(fd);
		fd->transform = in_transform;
	}
}

Transform2D TextSystemFallback::_font_get_transform(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Transform2D());

	MutexLock lock(fd->mutex);
	return fd->transform;
}

void TextSystemFallback::_font_set_variation_coordinates(const RID &in_font_rid, const Dictionary &in_variation_coordinates) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (!fd->variation_coordinates.recursive_equal(in_variation_coordinates, 1)) {
		_font_clear_cache(fd);
		fd->variation_coordinates = in_variation_coordinates.duplicate();
	}
}

double TextSystemFallback::_font_get_oversampling(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, -1.0);

	MutexLock lock(fd->mutex);
	return fd->oversampling_override;
}

void TextSystemFallback::_font_set_oversampling(const RID &in_font_rid, double in_oversampling) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->oversampling_override != in_oversampling) {
		_font_clear_cache(fd);
		fd->oversampling_override = in_oversampling;
	}
}

Dictionary TextSystemFallback::_font_get_variation_coordinates(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Dictionary());

	MutexLock lock(fd->mutex);
	return fd->variation_coordinates;
}

TypedArray<Vector2i> TextSystemFallback::_font_get_size_cache_list(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, TypedArray<Vector2i>());

	MutexLock lock(fd->mutex);
	TypedArray<Vector2i> ret;
	for (const KeyValue<Vector2i, FontForSizeFallback *> &E : fd->cache) {
		if ((E.key.x % 64 == 0) && (E.value->viewport_oversampling == 0)) {
			ret.push_back(Vector2i(E.key.x / 64, E.key.y));
		}
	}
	return ret;
}

TypedArray<Dictionary> TextSystemFallback::_font_get_size_cache_info(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, TypedArray<Dictionary>());

	MutexLock lock(fd->mutex);
	TypedArray<Dictionary> ret;
	for (const KeyValue<Vector2i, FontForSizeFallback *> &E : fd->cache) {
		Dictionary size_info;
		size_info["size_px"] = Vector2i(E.key.x / 64, E.key.y);
		if (E.value->viewport_oversampling) {
			size_info["viewport_oversampling"] = double(E.value->viewport_oversampling) / 64.0;
		}
		size_info["glyphs"] = E.value->glyph_map.size();
		size_info["textures"] = E.value->textures.size();
		uint64_t sz = 0;
		for (const GlyphAtlasPage &tx : E.value->textures) {
			// A page made by setting only its shelf offsets has no image yet.
			if (tx.image.is_valid()) {
				sz += tx.image->get_data_size() * 2;
			}
		}
		size_info["textures_size"] = sz;
		ret.push_back(size_info);
	}

	return ret;
}

void TextSystemFallback::_font_clear_size_cache(const RID &in_font_rid) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	MutexLock ftlock(ft_mutex);
	for (const KeyValue<Vector2i, FontForSizeFallback *> &E : fd->cache) {
		if (E.value->viewport_oversampling != 0) {
			OversamplingLevel *ol = oversampling_levels.getptr(E.value->viewport_oversampling);
			if (ol) {
				ol->fonts.erase(E.value);
			}
		}
		heap_delete(E.value);
	}
	fd->cache.clear();
}

void TextSystemFallback::_font_remove_size_cache(const RID &in_font_rid, const Vector2i &in_size_arg) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	MutexLock ftlock(ft_mutex);
	Vector2i size = Vector2i(in_size_arg.x * 64, in_size_arg.y);
	if (fd->cache.has(size)) {
		if (fd->cache[size]->viewport_oversampling != 0) {
			OversamplingLevel *ol = oversampling_levels.getptr(fd->cache[size]->viewport_oversampling);
			if (ol) {
				ol->fonts.erase(fd->cache[size]);
			}
		}
		heap_delete(fd->cache[size]);
		fd->cache.erase(size);
	}
}

void TextSystemFallback::_font_set_ascent(const RID &in_font_rid, int64_t in_size_arg, double in_ascent) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->ascent = in_ascent;
}

double TextSystemFallback::_font_get_ascent(const RID &in_font_rid, int64_t in_size_arg) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0.0);

	if (fd->msdf) {
		return ffsd->ascent * (double)in_size_arg / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return ffsd->ascent * (double)in_size_arg / (double)fd->fixed_size;
		} else {
			return ffsd->ascent * Math::round((double)in_size_arg / (double)fd->fixed_size);
		}
	} else {
		return ffsd->ascent;
	}
}

void TextSystemFallback::_font_set_descent(const RID &in_font_rid, int64_t in_size_arg, double in_descent) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->descent = in_descent;
}

double TextSystemFallback::_font_get_descent(const RID &in_font_rid, int64_t in_size_arg) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0.0);

	if (fd->msdf) {
		return ffsd->descent * (double)in_size_arg / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return ffsd->descent * (double)in_size_arg / (double)fd->fixed_size;
		} else {
			return ffsd->descent * Math::round((double)in_size_arg / (double)fd->fixed_size);
		}
	} else {
		return ffsd->descent;
	}
}

void TextSystemFallback::_font_set_underline_position(const RID &in_font_rid, int64_t in_size_arg, double in_underline_position) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->underline_position = in_underline_position;
}

double TextSystemFallback::_font_get_underline_position(const RID &in_font_rid, int64_t in_size_arg) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0.0);

	if (fd->msdf) {
		return ffsd->underline_position * (double)in_size_arg / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return ffsd->underline_position * (double)in_size_arg / (double)fd->fixed_size;
		} else {
			return ffsd->underline_position * Math::round((double)in_size_arg / (double)fd->fixed_size);
		}
	} else {
		return ffsd->underline_position;
	}
}

void TextSystemFallback::_font_set_underline_thickness(const RID &in_font_rid, int64_t in_size_arg, double in_underline_thickness) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->underline_thickness = in_underline_thickness;
}

double TextSystemFallback::_font_get_underline_thickness(const RID &in_font_rid, int64_t in_size_arg) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0.0);

	if (fd->msdf) {
		return ffsd->underline_thickness * (double)in_size_arg / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return ffsd->underline_thickness * (double)in_size_arg / (double)fd->fixed_size;
		} else {
			return ffsd->underline_thickness * Math::round((double)in_size_arg / (double)fd->fixed_size);
		}
	} else {
		return ffsd->underline_thickness;
	}
}

void TextSystemFallback::_font_set_scale(const RID &in_font_rid, int64_t in_size_arg, double in_scale) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
#ifdef MODULE_FREETYPE_ENABLED
	if (fd->face) {
		return; // Do not override scale for dynamic fonts, it's calculated automatically.
	}
#endif
	ffsd->scale = in_scale;
}

double TextSystemFallback::_font_get_scale(const RID &in_font_rid, int64_t in_size_arg) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0.0);

	if (fd->msdf) {
		return ffsd->scale * (double)in_size_arg / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return ffsd->scale * (double)in_size_arg / (double)fd->fixed_size;
		} else {
			return ffsd->scale * Math::round((double)in_size_arg / (double)fd->fixed_size);
		}
	} else {
		return ffsd->scale;
	}
}

int64_t TextSystemFallback::_font_get_texture_count(const RID &in_font_rid, const Vector2i &in_size_arg) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0);

	return ffsd->textures.size();
}

void TextSystemFallback::_font_clear_textures(const RID &in_font_rid, const Vector2i &in_size_arg) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->textures.clear();
}

void TextSystemFallback::_font_remove_texture(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	RETURN_IF_BAD_INDEX(in_texture_index, ffsd->textures.size());

	ffsd->textures.remove_at(in_texture_index);
}

void TextSystemFallback::_font_set_texture_image(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index, const Ref<Image> &in_image_arg) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
	RETURN_IF(in_image_arg.is_null());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	RETURN_IF(in_texture_index < 0);
	if (in_texture_index >= ffsd->textures.size()) {
		ffsd->textures.resize(in_texture_index + 1);
	}

	ffsd->textures.write[in_texture_index].adopt_image(in_image_arg, fd->mipmaps);
}

Ref<Image> TextSystemFallback::_font_get_texture_image(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Ref<Image>());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Ref<Image>());
	RETURN_VALUE_IF_BAD_INDEX(in_texture_index, ffsd->textures.size(), Ref<Image>());

	const GlyphAtlasPage &tex = ffsd->textures[in_texture_index];
	return tex.image;
}

void TextSystemFallback::_font_set_texture_offsets(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index, const PackedInt32Array &in_offsets) {
	RETURN_IF(in_offsets.size() % 4 != 0);
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	RETURN_IF(in_texture_index < 0);
	if (in_texture_index >= ffsd->textures.size()) {
		ffsd->textures.resize(in_texture_index + 1);
	}

	ffsd->textures.write[in_texture_index].set_shelf_offsets(in_offsets);
}

PackedInt32Array TextSystemFallback::_font_get_texture_offsets(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, PackedInt32Array());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), PackedInt32Array());
	RETURN_VALUE_IF_BAD_INDEX(in_texture_index, ffsd->textures.size(), PackedInt32Array());

	return ffsd->textures[in_texture_index].get_shelf_offsets();
}

PackedInt32Array TextSystemFallback::_font_get_glyph_list(const RID &in_font_rid, const Vector2i &in_size_arg) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, PackedInt32Array());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), PackedInt32Array());

	PackedInt32Array ret;
	const HashMap<int32_t, FontGlyph> &gl = ffsd->glyph_map;
	for (const KeyValue<int32_t, FontGlyph> &E : gl) {
		ret.push_back(E.key);
	}
	return ret;
}

void TextSystemFallback::_font_clear_glyphs(const RID &in_font_rid, const Vector2i &in_size_arg) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	ffsd->glyph_map.clear();
}

void TextSystemFallback::_font_remove_glyph(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	ffsd->glyph_map.erase(in_glyph);
}

Vector2 TextSystemFallback::_font_get_glyph_advance(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Vector2());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Vector2());

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return Vector2(); // Invalid or non graphicl glyph, do not display errors.
	}

	Vector2 ea;
	if (fd->embolden != 0.0) {
		ea.x = fd->embolden * double(size.x) / 4096.0;
	}

	double scale = _font_get_scale(in_font_rid, in_size_arg);
	if (fd->msdf) {
		return (fgl.advance + ea) * (double)in_size_arg / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return (fgl.advance + ea) * (double)in_size_arg / (double)fd->fixed_size;
		} else {
			return (fgl.advance + ea) * Math::round((double)in_size_arg / (double)fd->fixed_size);
		}
	} else if ((scale == 1.0) && ((fd->subpixel_positioning == SUBPIXEL_POSITIONING_DISABLED) || (fd->subpixel_positioning == SUBPIXEL_POSITIONING_AUTO && size.x > SUBPIXEL_POSITIONING_ONE_HALF_MAX_SIZE * 64))) {
		return (fgl.advance + ea).round();
	} else {
		return fgl.advance + ea;
	}
}

void TextSystemFallback::_font_set_glyph_advance(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph, const Vector2 &in_advance) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	FontGlyph &fgl = ffsd->glyph_map[in_glyph];

	fgl.advance = in_advance;
	fgl.found = true;
}

Vector2 TextSystemFallback::_font_get_glyph_offset(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Vector2());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Vector2());

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return Vector2(); // Invalid or non graphicl glyph, do not display errors.
	}

	if (fd->msdf) {
		return fgl.rect.position * (double)in_size_arg.x / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg.x * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return fgl.rect.position * (double)in_size_arg.x / (double)fd->fixed_size;
		} else {
			return fgl.rect.position * Math::round((double)in_size_arg.x / (double)fd->fixed_size);
		}
	} else {
		return fgl.rect.position;
	}
}

void TextSystemFallback::_font_set_glyph_offset(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Vector2 &in_offset_arg) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	FontGlyph &fgl = ffsd->glyph_map[in_glyph];

	fgl.rect.position = in_offset_arg;
	fgl.found = true;
}

Vector2 TextSystemFallback::_font_get_glyph_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Vector2());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Vector2());

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return Vector2(); // Invalid or non graphicl glyph, do not display errors.
	}

	if (fd->msdf) {
		return fgl.rect.size * (double)in_size_arg.x / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg.x * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return fgl.rect.size * (double)in_size_arg.x / (double)fd->fixed_size;
		} else {
			return fgl.rect.size * Math::round((double)in_size_arg.x / (double)fd->fixed_size);
		}
	} else {
		return fgl.rect.size;
	}
}

void TextSystemFallback::_font_set_glyph_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Vector2 &in_gl_size) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	FontGlyph &fgl = ffsd->glyph_map[in_glyph];

	fgl.rect.size = in_gl_size;
	fgl.found = true;
}

Rect2 TextSystemFallback::_font_get_glyph_uv_rect(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Rect2());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Rect2());

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return Rect2(); // Invalid or non graphicl glyph, do not display errors.
	}

	return fgl.uv_rect;
}

void TextSystemFallback::_font_set_glyph_uv_rect(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Rect2 &in_uv_rect) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	FontGlyph &fgl = ffsd->glyph_map[in_glyph];

	fgl.uv_rect = in_uv_rect;
	fgl.found = true;
}

int64_t TextSystemFallback::_font_get_glyph_texture_idx(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, -1);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), -1);

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return -1; // Invalid or non graphicl glyph, do not display errors.
	}

	return fgl.texture_idx;
}

void TextSystemFallback::_font_set_glyph_texture_idx(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, int64_t in_texture_idx) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	FontGlyph &fgl = ffsd->glyph_map[in_glyph];

	fgl.texture_idx = in_texture_idx;
	fgl.found = true;
}

RID TextSystemFallback::_font_get_glyph_texture_rid(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, RID());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), RID());

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return RID(); // Invalid or non graphicl glyph, do not display errors.
	}

	RETURN_VALUE_IF(fgl.texture_idx < -1 || fgl.texture_idx >= ffsd->textures.size(), RID());

	if (fgl.texture_idx != -1) {
		ffsd->textures.write[fgl.texture_idx].upload_if_dirty(fd->mipmaps, fgl.from_svg);
		return ffsd->textures[fgl.texture_idx].texture->get_rid();
	}

	return RID();
}

Size2 TextSystemFallback::_font_get_glyph_texture_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Size2());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Size2());

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return Size2(); // Invalid or non graphicl glyph, do not display errors.
	}

	RETURN_VALUE_IF(fgl.texture_idx < -1 || fgl.texture_idx >= ffsd->textures.size(), Size2());

	if (fgl.texture_idx != -1) {
		ffsd->textures.write[fgl.texture_idx].upload_if_dirty(fd->mipmaps, fgl.from_svg);
		return ffsd->textures[fgl.texture_idx].texture->get_size();
	}

	return Size2();
}

#ifdef MODULE_FREETYPE_ENABLED
// Turns 26.6 face units into pixels at the requested size.
double TextSystemFallback::_contour_scale(const FontForSizeFallback *in_cache, int64_t in_size) const {
	const FontFallback *font_data = in_cache->owner;
	double scale = (1.0 / 64.0) * in_cache->scale;
	if (font_data->msdf) {
		return scale * (double)in_size / (double)font_data->msdf_source_size;
	}
	if (font_data->fixed_size <= 0 || font_data->fixed_size_scale_mode == FIXED_SIZE_SCALE_DISABLE || in_cache->size.x == in_size * 64) {
		return scale;
	}
	if (font_data->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
		return scale * (double)in_size / (double)font_data->fixed_size;
	}
	return scale * Math::round((double)in_size / (double)font_data->fixed_size);
}

static Dictionary outline_to_dictionary(FT_Outline &in_outline, double in_scale) {
	PackedVector3Array points;
	PackedInt32Array contours;
	for (short i = 0; i < in_outline.n_points; i++) {
		points.push_back(Vector3(in_outline.points[i].x * in_scale, -in_outline.points[i].y * in_scale, FT_CURVE_TAG(in_outline.tags[i])));
	}
	for (short i = 0; i < in_outline.n_contours; i++) {
		contours.push_back(in_outline.contours[i]);
	}
	Dictionary out;
	out["points"] = points;
	out["contours"] = contours;
	out["orientation"] = FT_Outline_Get_Orientation(&in_outline) == FT_ORIENTATION_FILL_RIGHT;
	return out;
}
#endif

Dictionary TextSystemFallback::_font_get_glyph_contours(const RID &in_font_rid, int64_t in_size_arg, int64_t in_index) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Dictionary());

	MutexLock lock(fd->mutex);
	const Vector2i size = _get_size(fd, in_size_arg);
	FontForSizeFallback *cache = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, cache), Dictionary());

#ifdef MODULE_FREETYPE_ENABLED
	const FT_Int32 flags = FT_LOAD_NO_BITMAP | (fd->force_autohinter ? FT_LOAD_FORCE_AUTOHINT : 0);
	const int error = FT_Load_Glyph(fd->face, FT_Get_Char_Index(fd->face, in_index & 0xffffff), flags);
	RETURN_VALUE_IF(error, Dictionary());
	_apply_synthetic_style(fd, size.x, &fd->face->glyph->outline);
	return outline_to_dictionary(fd->face->glyph->outline, _contour_scale(cache, in_size_arg));
#else
	return Dictionary();
#endif
}

TypedArray<Vector2i> TextSystemFallback::_font_get_kerning_list(const RID &in_font_rid, int64_t in_size_arg) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, TypedArray<Vector2i>());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), TypedArray<Vector2i>());

	TypedArray<Vector2i> ret;
	for (const KeyValue<Vector2i, Vector2> &E : ffsd->kerning_map) {
		ret.push_back(E.key);
	}
	return ret;
}

void TextSystemFallback::_font_clear_kerning_map(const RID &in_font_rid, int64_t in_size_arg) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->kerning_map.clear();
}

void TextSystemFallback::_font_remove_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->kerning_map.erase(in_glyph_pair);
}

void TextSystemFallback::_font_set_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair, const Vector2 &in_kerning) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->kerning_map[in_glyph_pair] = in_kerning;
}

Vector2 TextSystemFallback::_font_get_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Vector2());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Vector2());

	const HashMap<Vector2i, Vector2> &kern = ffsd->kerning_map;

	if (kern.has(in_glyph_pair)) {
		if (fd->msdf) {
			return kern[in_glyph_pair] * (double)in_size_arg / (double)fd->msdf_source_size;
		} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
			if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
				return kern[in_glyph_pair] * (double)in_size_arg / (double)fd->fixed_size;
			} else {
				return kern[in_glyph_pair] * Math::round((double)in_size_arg / (double)fd->fixed_size);
			}
		} else {
			return kern[in_glyph_pair];
		}
	} else {
#ifdef MODULE_FREETYPE_ENABLED
		if (fd->face) {
			FT_Vector delta;
			int32_t glyph_a = FT_Get_Char_Index(fd->face, in_glyph_pair.x);
			int32_t glyph_b = FT_Get_Char_Index(fd->face, in_glyph_pair.y);
			FT_Get_Kerning(fd->face, glyph_a, glyph_b, FT_KERNING_DEFAULT, &delta);
			delta.x /= 64;
			delta.y /= 64;
			if (fd->msdf) {
				return Vector2(delta.x, delta.y) * (double)in_size_arg / (double)fd->msdf_source_size;
			} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
				if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
					return Vector2(delta.x, delta.y) * (double)in_size_arg / (double)fd->fixed_size;
				} else {
					return Vector2(delta.x, delta.y) * Math::round((double)in_size_arg / (double)fd->fixed_size);
				}
			} else {
				return Vector2(delta.x, delta.y);
			}
		}
#endif
	}
	return Vector2();
}

int64_t TextSystemFallback::_font_get_glyph_index(const RID &in_font_rid, int64_t in_size_arg, int64_t in_char, int64_t in_variation_selector) const {
	RETURN_VALUE_IF_MSG((in_char >= 0xd800 && in_char <= 0xdfff) || (in_char > 0x10ffff), 0, "Unicode parsing error: Invalid unicode codepoint " + String::num_int64(in_char, 16) + ".");
	return (int64_t)in_char;
}

int64_t TextSystemFallback::_font_get_char_from_glyph_index(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph_index) const {
	return in_glyph_index;
}

bool TextSystemFallback::_font_has_char(const RID &in_font_rid, int64_t in_char) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_MSG((in_char >= 0xd800 && in_char <= 0xdfff) || (in_char > 0x10ffff), false, "Unicode parsing error: Invalid unicode codepoint " + String::num_int64(in_char, 16) + ".");
	if (!fd) {
		return false;
	}

	MutexLock lock(fd->mutex);
	FontForSizeFallback *ffsd = nullptr;
	if (fd->cache.is_empty()) {
		RETURN_VALUE_IF(!_ensure_cache_for_size(fd, fd->msdf ? Vector2i(fd->msdf_source_size * 64, 0) : Vector2i(16 * 64, 0), ffsd), false);
	} else {
		ffsd = fd->cache.begin()->value;
	}

#ifdef MODULE_FREETYPE_ENABLED
	if (fd->face) {
		return FT_Get_Char_Index(fd->face, in_char) != 0;
	}
#endif
	return ffsd->glyph_map.has((int32_t)in_char);
}

// Any rendered size will do to ask a font what it holds.
bool TextSystemFallback::_try_any_size_cache(FontFallback *in_font_data, FontForSizeFallback *&out_cache) const {
	if (!in_font_data->cache.is_empty()) {
		out_cache = in_font_data->cache.begin()->value;
		return true;
	}
	const int size = in_font_data->msdf ? in_font_data->msdf_source_size : 16;
	return _ensure_cache_for_size(in_font_data, Vector2i(size * 64, 0), out_cache);
}

#ifdef MODULE_FREETYPE_ENABLED
// Visits each character the face maps, with its glyph.
template <typename T_visit>
static void visit_face_chars(FT_Face in_face, T_visit in_visit) {
	FT_UInt glyph = 0;
	for (FT_ULong code = FT_Get_First_Char(in_face, &glyph); glyph != 0; code = FT_Get_Next_Char(in_face, code, &glyph)) {
		in_visit(code, glyph);
	}
}
#endif

String TextSystemFallback::_font_get_supported_chars(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, String());

	MutexLock lock(fd->mutex);
	FontForSizeFallback *cache = nullptr;
	RETURN_VALUE_IF(!_try_any_size_cache(fd, cache), String());

	String chars;
#ifdef MODULE_FREETYPE_ENABLED
	if (fd->face) {
		visit_face_chars(fd->face, [&](FT_ULong in_code, FT_UInt) {
			if (in_code != 0) {
				chars += String::chr(in_code);
			}
		});
		return chars;
	}
#endif
	for (const KeyValue<int32_t, FontGlyph> &E : cache->glyph_map) {
		chars += String::chr(E.key);
	}
	return chars;
}

PackedInt32Array TextSystemFallback::_font_get_supported_glyphs(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, PackedInt32Array());

	MutexLock lock(fd->mutex);
	FontForSizeFallback *cache = nullptr;
	RETURN_VALUE_IF(!_try_any_size_cache(fd, cache), PackedInt32Array());

	PackedInt32Array glyphs;
#ifdef MODULE_FREETYPE_ENABLED
	if (fd->face) {
		visit_face_chars(fd->face, [&](FT_ULong, FT_UInt in_glyph) {
			glyphs.push_back(in_glyph);
		});
		return glyphs;
	}
#endif
	for (const KeyValue<int32_t, FontGlyph> &E : cache->glyph_map) {
		glyphs.push_back(E.key);
	}
	return glyphs;
}

#ifdef MODULE_FREETYPE_ENABLED
// Renders each LCD layout and sub-pixel shift a draw could ask for.
void TextSystemFallback::_render_variants(FontFallback *in_font_data, const Vector2i &in_size, int32_t in_index) {
	FontGlyph glyph;
	if (in_font_data->msdf) {
		_ensure_glyph(in_font_data, in_size, in_index, glyph);
		return;
	}
	const int layouts = in_font_data->antialiasing == FONT_ANTIALIASING_LCD ? FONT_LCD_SUBPIXEL_LAYOUT_MAX : 1;
	for (int layout = 0; layout < layouts; layout++) {
		const int32_t index = in_index | (layout << 24);
		const int steps = _subpixel_steps(in_font_data, in_size.x, 64);
		if (steps == 4) {
			for (int shift = 0; shift < 4; shift++) {
				_ensure_glyph(in_font_data, in_size, index | (shift << 27), glyph);
			}
			continue;
		}
		// Half steps render the shifted glyph first, which fixes its place in the atlas.
		if (steps == 2) {
			_ensure_glyph(in_font_data, in_size, index | (1 << 27), glyph);
		}
		_ensure_glyph(in_font_data, in_size, index, glyph);
	}
}
#endif

void TextSystemFallback::_font_render_range(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_start, int64_t in_end_arg) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
	RETURN_IF_MSG((in_start >= 0xd800 && in_start <= 0xdfff) || (in_start > 0x10ffff), "Unicode parsing error: Invalid unicode codepoint " + String::num_int64(in_start, 16) + ".");
	RETURN_IF_MSG((in_end_arg >= 0xd800 && in_end_arg <= 0xdfff) || (in_end_arg > 0x10ffff), "Unicode parsing error: Invalid unicode codepoint " + String::num_int64(in_end_arg, 16) + ".");

	MutexLock lock(fd->mutex);
	const Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeFallback *cache = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, cache));
#ifdef MODULE_FREETYPE_ENABLED
	if (!fd->face) {
		return;
	}
	for (int64_t i = in_start; i <= in_end_arg; i++) {
		_render_variants(fd, size, i);
	}
#endif
}

void TextSystemFallback::_font_render_glyph(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_index) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	const Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeFallback *cache = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, cache));
#ifdef MODULE_FREETYPE_ENABLED
	if (fd->face) {
		_render_variants(fd, size, in_index & 0xffffff);
	}
#endif
}

// The factor glyphs are rendered at before being scaled back down.
TextSystemFallback::DrawScale TextSystemFallback::_draw_scale(const FontFallback *in_font_data, float in_requested) const {
	DrawScale scale;
	float factor = in_requested;
	if (in_requested <= 0.0) {
		if (in_font_data->oversampling_override > 0.0) {
			factor = in_font_data->oversampling_override;
		} else if (vp_oversampling > 0.0) {
			factor = vp_oversampling;
			scale.from_viewport = true;
		} else {
			factor = 1.0;
		}
	}
	// Distance fields and fixed size fonts are rendered at one size only.
	scale.fixed = in_font_data->msdf || in_font_data->fixed_size > 0;
	if (scale.fixed) {
		scale.factor = 1.0;
	} else {
		const uint64_t level = CLAMP(factor, 0.1, 100.0) * 64;
		scale.factor = double(level) / 64.0;
	}
	return scale;
}

bool TextSystemFallback::_is_drawn_lcd(const FontFallback *in_font_data) const {
#ifdef MODULE_FREETYPE_ENABLED
	return !in_font_data->msdf && in_font_data->face && in_font_data->antialiasing == FONT_ANTIALIASING_LCD && lcd_subpixel_layout.get() != FONT_LCD_SUBPIXEL_LAYOUT_NONE;
#else
	return false;
#endif
}

// Packs the LCD layout into bits 24 to 26 and the sub-pixel shift into bits 27 and 28.
int32_t TextSystemFallback::_drawn_glyph_index(const FontFallback *in_font_data, int in_size, real_t in_pos_x, int64_t in_index) const {
	int32_t index = in_index & 0xffffff;
#ifdef MODULE_FREETYPE_ENABLED
	if (!in_font_data->msdf && in_font_data->face) {
		if (_is_drawn_lcd(in_font_data)) {
			index = index | (lcd_subpixel_layout.get() << 24);
		}
		const int steps = _subpixel_steps(in_font_data, in_size, 64);
		if (steps > 1) {
			const double bias = 0.5 / steps;
			const int shift = (int)(Math::floor(steps * (in_pos_x + bias)) - steps * Math::floor(in_pos_x + bias));
			index = index | (shift << 27);
		}
	}
#endif
	return index;
}

// Renders the glyph if needed. False when there is no texture to draw from.
bool TextSystemFallback::_try_load_drawn_glyph(FontFallback *in_font_data, real_t in_pos_x, int64_t in_index, GlyphDraw &io_draw) const {
	const uint32_t level = io_draw.scale.from_viewport ? 64 * io_draw.scale.factor : 0;
	RETURN_VALUE_IF(!_ensure_cache_for_size(in_font_data, io_draw.size, io_draw.cache, false, level), false);

	const int32_t index = _drawn_glyph_index(in_font_data, io_draw.size.x, in_pos_x, in_index);
	if (!_ensure_glyph(in_font_data, io_draw.size, index, io_draw.glyph, level) || !io_draw.glyph.found) {
		return false;
	}
	const int page = io_draw.glyph.texture_idx;
	RETURN_VALUE_IF(page < -1 || page >= io_draw.cache->textures.size(), false);
	return page != -1;
}

// A color glyph keeps its own colors and takes only the alpha of the draw color.
bool TextSystemFallback::_is_color_glyph(const FontFallback *in_font_data, const GlyphDraw &in_draw) const {
#ifdef MODULE_FREETYPE_ENABLED
	const Ref<Image> &image = in_draw.cache->textures[in_draw.glyph.texture_idx].image;
	return in_font_data->face && image.is_valid() && image->get_format() == Image::FORMAT_RGBA8 && !_is_drawn_lcd(in_font_data) && !in_font_data->msdf;
#else
	return false;
#endif
}

// Where a bitmap glyph lands, scaled from the size it was rendered at.
Rect2 TextSystemFallback::_bitmap_glyph_rect(const FontFallback *in_font_data, const GlyphDraw &in_draw, const GlyphTarget &in_target) const {
	Point2 corner = in_target.pos;
	// The size is in 64ths while the limits are whole pixels, so AUTO rarely nudges here.
	const int steps = _subpixel_steps(in_font_data, in_draw.size.x, 1);
	if (steps > 1) {
		corner.x = corner.x + 0.5 / steps;
	}
	if (_font_get_scale(in_target.font, in_target.font_size) / in_draw.scale.factor == 1.0) {
		corner = corner.floor();
	}
	Vector2 offset = in_draw.glyph.rect.position;
	Size2 extent = in_draw.glyph.rect.size;
	if (in_font_data->fixed_size > 0 && in_font_data->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE) {
		if (in_draw.size.x != in_target.font_size * 64) {
			double ratio = (double)in_target.font_size / (double)in_font_data->fixed_size;
			if (in_font_data->fixed_size_scale_mode != FIXED_SIZE_SCALE_ENABLED) {
				ratio = Math::round(ratio);
			}
			offset *= ratio;
			extent *= ratio;
		}
	} else {
		offset /= in_draw.scale.factor;
		extent /= in_draw.scale.factor;
	}
	return Rect2(corner + offset, extent);
}

void TextSystemFallback::_emit_glyph(const FontFallback *in_font_data, const GlyphDraw &in_draw, const GlyphTarget &in_target) const {
	const Ref<ImageTexture> &texture = in_draw.cache->textures[in_draw.glyph.texture_idx].texture;
	const Rect2 &uv = in_draw.glyph.uv_rect;
	if (in_font_data->msdf) {
		Point2 corner = in_target.pos;
		corner += in_draw.glyph.rect.position * (double)in_target.font_size / (double)in_font_data->msdf_source_size;
		const Size2 extent = in_draw.glyph.rect.size * (double)in_target.font_size / (double)in_font_data->msdf_source_size;
		texture->draw_msdf_rect_region(in_target.canvas, Rect2(corner, extent), uv, in_target.modulate, in_target.outline_size, in_font_data->msdf_range, (double)in_target.font_size / (double)in_font_data->msdf_source_size);
		return;
	}
	const Rect2 rect = _bitmap_glyph_rect(in_font_data, in_draw, in_target);
	if (_is_drawn_lcd(in_font_data)) {
		texture->draw_lcd_rect_region(in_target.canvas, rect, uv, in_target.modulate);
	} else {
		texture->draw_rect_region(in_target.canvas, rect, uv, in_target.modulate, false, false);
	}
}

void TextSystemFallback::_font_draw_glyph(const RID &in_font_rid, const RID &in_canvas, int64_t in_size_arg, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color, float in_oversampling) const {
	if (in_index == 0) {
		return; // Non visual character, skip.
	}
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
	MutexLock lock(fd->mutex);

	GlyphDraw draw;
	draw.scale = _draw_scale(fd, in_oversampling);
	draw.size = draw.scale.fixed ? _get_size(fd, in_size_arg) : Vector2i(in_size_arg * 64 * draw.scale.factor, 0);
	if (!_try_load_drawn_glyph(fd, in_pos_arg.x, in_index, draw)) {
		return;
	}

	Color modulate = in_color;
	if (!fd->modulate_color_glyphs && _is_color_glyph(fd, draw)) {
		modulate.r = modulate.g = modulate.b = 1.0;
	}
	draw.cache->textures.write[draw.glyph.texture_idx].upload_if_dirty(fd->mipmaps, draw.glyph.from_svg);
	_emit_glyph(fd, draw, { in_font_rid, in_canvas, in_pos_arg, in_size_arg, 0, modulate });
}

void TextSystemFallback::_font_draw_glyph_outline(const RID &in_font_rid, const RID &in_canvas, int64_t in_size_arg, int64_t in_outline_size, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color, float in_oversampling) const {
	if (in_index == 0) {
		return; // Non visual character, skip.
	}
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
	MutexLock lock(fd->mutex);

	GlyphDraw draw;
	draw.scale = _draw_scale(fd, in_oversampling);
	draw.size = draw.scale.fixed ? _get_size_outline(fd, Vector2i(in_size_arg, in_outline_size)) : Vector2i(in_size_arg * 64 * draw.scale.factor, in_outline_size * draw.scale.factor);
	if (!_try_load_drawn_glyph(fd, in_pos_arg.x, in_index, draw)) {
		return;
	}

	Color modulate = in_color;
	if (_is_color_glyph(fd, draw)) {
		modulate.r = modulate.g = modulate.b = 1.0;
	}
	draw.cache->textures.write[draw.glyph.texture_idx].upload_if_dirty(fd->mipmaps, false);
	_emit_glyph(fd, draw, { in_font_rid, in_canvas, in_pos_arg, in_size_arg, in_outline_size, modulate });
}

bool TextSystemFallback::_font_is_language_supported(const RID &in_font_rid, const String &in_language) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	if (fd->language_support_overrides.has(in_language)) {
		return fd->language_support_overrides[in_language];
	} else {
		if (fd->language_support_overrides.has("*")) {
			return fd->language_support_overrides["*"];
		}
		return true;
	}
}

void TextSystemFallback::_font_set_language_support_override(const RID &in_font_rid, const String &in_language, bool in_supported) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->language_support_overrides[in_language] = in_supported;
}

bool TextSystemFallback::_font_get_language_support_override(const RID &in_font_rid, const String &in_language) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->language_support_overrides[in_language];
}

void TextSystemFallback::_font_remove_language_support_override(const RID &in_font_rid, const String &in_language) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->language_support_overrides.erase(in_language);
}

PackedStringArray TextSystemFallback::_font_get_language_support_overrides(const RID &in_font_rid) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, PackedStringArray());

	MutexLock lock(fd->mutex);
	PackedStringArray out;
	for (const KeyValue<String, bool> &E : fd->language_support_overrides) {
		out.push_back(E.key);
	}
	return out;
}

bool TextSystemFallback::_font_is_script_supported(const RID &in_font_rid, const String &in_script) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	if (fd->script_support_overrides.has(in_script)) {
		return fd->script_support_overrides[in_script];
	} else {
		if (fd->script_support_overrides.has("*")) {
			return fd->script_support_overrides["*"];
		}
		return true;
	}
}

void TextSystemFallback::_font_set_script_support_override(const RID &in_font_rid, const String &in_script, bool in_supported) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->script_support_overrides[in_script] = in_supported;
}

bool TextSystemFallback::_font_get_script_support_override(const RID &in_font_rid, const String &in_script) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->script_support_overrides[in_script];
}

void TextSystemFallback::_font_remove_script_support_override(const RID &in_font_rid, const String &in_script) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->script_support_overrides.erase(in_script);
}

PackedStringArray TextSystemFallback::_font_get_script_support_overrides(const RID &in_font_rid) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, PackedStringArray());

	MutexLock lock(fd->mutex);
	PackedStringArray out;
	for (const KeyValue<String, bool> &E : fd->script_support_overrides) {
		out.push_back(E.key);
	}
	return out;
}

void TextSystemFallback::_font_set_opentype_feature_overrides(const RID &in_font_rid, const Dictionary &in_overrides) {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->feature_overrides = in_overrides;
}

Dictionary TextSystemFallback::_font_get_opentype_feature_overrides(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Dictionary());

	MutexLock lock(fd->mutex);
	return fd->feature_overrides;
}

Dictionary TextSystemFallback::_font_supported_feature_list(const RID &in_font_rid) const {
	return Dictionary();
}

Dictionary TextSystemFallback::_font_supported_variation_list(const RID &in_font_rid) const {
	FontFallback *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Dictionary());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeFallback *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Dictionary());
	return fd->supported_varaitions;
}

/* Shaped text buffer interface. */

void TextSystemFallback::invalidate(ShapedTextDataFallback *in_shaped) {
	in_shaped->valid.clear();
	in_shaped->sort_valid = false;
	in_shaped->line_breaks_valid = false;
	in_shaped->justification_ops_valid = false;
	in_shaped->ascent = 0.0;
	in_shaped->descent = 0.0;
	in_shaped->width = 0.0;
	in_shaped->upos = 0.0;
	in_shaped->uthk = 0.0;
	in_shaped->glyphs.clear();
	in_shaped->glyphs_logical.clear();
	in_shaped->runs.clear();
	in_shaped->runs_dirty = true;
}

void TextSystemFallback::full_copy(ShapedTextDataFallback *in_shaped) {
	ShapedTextDataFallback *parent = shaped_owner.get_or_null(in_shaped->parent);

	for (const KeyValue<Variant, ShapedTextDataFallback::EmbeddedObject> &E : parent->objects) {
		if (E.value.start >= in_shaped->start && E.value.start < in_shaped->end) {
			in_shaped->objects[E.key] = E.value;
		}
	}

	for (int i = MAX(0, in_shaped->first_span); i <= MIN(in_shaped->last_span, parent->spans.size() - 1); i++) {
		ShapedTextDataFallback::Span span = parent->spans[i];
		span.start = MAX(in_shaped->start, span.start);
		span.end = MIN(in_shaped->end, span.end);
		in_shaped->spans.push_back(span);
	}
	in_shaped->first_span = 0;
	in_shaped->last_span = 0;

	in_shaped->parent = RID();
}

RID TextSystemFallback::_create_shaped_text(TextSystem::Direction in_direction, TextSystem::Orientation in_orientation) {
	_THREAD_SAFE_METHOD_
	RETURN_VALUE_IF_MSG(in_direction == DIRECTION_INHERITED, RID(), "Invalid text direction.");

	ShapedTextDataFallback *sd = heap_new(ShapedTextDataFallback);
	sd->direction = in_direction;
	sd->orientation = in_orientation;

	return shaped_owner.make_rid(sd);
}

void TextSystemFallback::_shaped_text_clear(const RID &in_shaped) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);

	MutexLock lock(sd->mutex);
	sd->parent = RID();
	sd->start = 0;
	sd->end = 0;
	sd->text = String();
	sd->spans.clear();
	sd->first_span = 0;
	sd->last_span = 0;
	sd->objects.clear();
	invalidate(sd);
}

RID TextSystemFallback::_shaped_text_duplicate(const RID &in_shaped) {
	_THREAD_SAFE_METHOD_

	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, RID());

	MutexLock lock(sd->mutex);

	ShapedTextDataFallback *new_sd = heap_new(ShapedTextDataFallback);
	new_sd->parent = in_shaped;
	new_sd->start = sd->start;
	new_sd->end = sd->end;
	new_sd->first_span = sd->first_span;
	new_sd->last_span = sd->last_span;
	new_sd->text = sd->text;
	_copy_settings(sd, new_sd);
	new_sd->runs_dirty = true;
	new_sd->objects = sd->objects;
	new_sd->spans = sd->spans;
	new_sd->valid.clear();

	return shaped_owner.make_rid(new_sd);
}

void TextSystemFallback::_shaped_text_set_direction(const RID &in_shaped, TextSystem::Direction in_direction) {
	RETURN_IF_MSG(in_direction == DIRECTION_INHERITED, "Invalid text direction.");
	if (in_direction == DIRECTION_RTL) {
		PRINT_ERROR_ONCE("Right-to-left layout is not supported by this text server.");
	}
}

TextSystem::Direction TextSystemFallback::_shaped_text_get_direction(const RID &in_shaped) const {
	return TextSystem::DIRECTION_LTR;
}

TextSystem::Direction TextSystemFallback::_shaped_text_get_inferred_direction(const RID &in_shaped) const {
	return TextSystem::DIRECTION_LTR;
}

void TextSystemFallback::_shaped_text_set_custom_punctuation(const RID &in_shaped, const String &in_punct) {
	_THREAD_SAFE_METHOD_
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);

	if (sd->custom_punct != in_punct) {
		if (sd->parent != RID()) {
			full_copy(sd);
		}
		sd->custom_punct = in_punct;
		invalidate(sd);
	}
}

String TextSystemFallback::_shaped_text_get_custom_punctuation(const RID &in_shaped) const {
	_THREAD_SAFE_METHOD_
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, String());
	return sd->custom_punct;
}

void TextSystemFallback::_shaped_text_set_custom_ellipsis(const RID &in_shaped, int64_t in_char) {
	_THREAD_SAFE_METHOD_
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);
	sd->el_char = in_char;
}

int64_t TextSystemFallback::_shaped_text_get_custom_ellipsis(const RID &in_shaped) const {
	_THREAD_SAFE_METHOD_
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0);
	return sd->el_char;
}

void TextSystemFallback::_shaped_text_set_orientation(const RID &in_shaped, TextSystem::Orientation in_orientation) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);

	MutexLock lock(sd->mutex);
	if (sd->orientation != in_orientation) {
		if (sd->parent != RID()) {
			full_copy(sd);
		}
		sd->orientation = in_orientation;
		invalidate(sd);
	}
}

void TextSystemFallback::_shaped_text_set_bidi_override(const RID &in_shaped, const Array &in_override) {
	// No BiDi support, ignore.
}

TextSystem::Orientation TextSystemFallback::_shaped_text_get_orientation(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, TextSystem::ORIENTATION_HORIZONTAL);

	MutexLock lock(sd->mutex);
	return sd->orientation;
}

void TextSystemFallback::_shaped_text_set_preserve_invalid(const RID &in_shaped, bool in_enabled) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);

	MutexLock lock(sd->mutex);
	RETURN_IF_NULL(sd);
	if (sd->preserve_invalid != in_enabled) {
		if (sd->parent != RID()) {
			full_copy(sd);
		}
		sd->preserve_invalid = in_enabled;
		invalidate(sd);
	}
}

bool TextSystemFallback::_shaped_text_get_preserve_invalid(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	return sd->preserve_invalid;
}

void TextSystemFallback::_shaped_text_set_preserve_control(const RID &in_shaped, bool in_enabled) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);

	MutexLock lock(sd->mutex);
	if (sd->preserve_control != in_enabled) {
		if (sd->parent != RID()) {
			full_copy(sd);
		}
		sd->preserve_control = in_enabled;
		invalidate(sd);
	}
}

bool TextSystemFallback::_shaped_text_get_preserve_control(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	return sd->preserve_control;
}

void TextSystemFallback::_shaped_text_set_spacing(const RID &in_shaped, SpacingType in_spacing, int64_t in_value) {
	RETURN_IF_BAD_INDEX((int)in_spacing, 4);
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);

	MutexLock lock(sd->mutex);
	if (sd->extra_spacing[in_spacing] != in_value) {
		if (sd->parent != RID()) {
			full_copy(sd);
		}
		sd->extra_spacing[in_spacing] = in_value;
		invalidate(sd);
	}
}

int64_t TextSystemFallback::_shaped_text_get_spacing(const RID &in_shaped, SpacingType in_spacing) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_spacing, 4, 0);

	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0);

	MutexLock lock(sd->mutex);
	return sd->extra_spacing[in_spacing];
}

int64_t TextSystemFallback::_shaped_get_span_count(const RID &in_shaped) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0);

	if (sd->parent != RID()) {
		return sd->last_span - sd->first_span + 1;
	} else {
		return sd->spans.size();
	}
}

Variant TextSystemFallback::_shaped_get_span_meta(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Variant());
	if (sd->parent != RID()) {
		ShapedTextDataFallback *parent_sd = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF(!parent_sd->valid.is_set(), Variant());
		RETURN_VALUE_IF_BAD_INDEX(in_index + sd->first_span, parent_sd->spans.size(), Variant());
		return parent_sd->spans[in_index + sd->first_span].meta;
	} else {
		RETURN_VALUE_IF_BAD_INDEX(in_index, sd->spans.size(), Variant());
		return sd->spans[in_index].meta;
	}
}

Variant TextSystemFallback::_shaped_get_span_embedded_object(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Variant());
	if (sd->parent != RID()) {
		ShapedTextDataFallback *parent_sd = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF(!parent_sd->valid.is_set(), Variant());
		RETURN_VALUE_IF_BAD_INDEX(in_index + sd->first_span, parent_sd->spans.size(), Variant());
		return parent_sd->spans[in_index + sd->first_span].embedded_key;
	} else {
		RETURN_VALUE_IF_BAD_INDEX(in_index, sd->spans.size(), Variant());
		return sd->spans[in_index].embedded_key;
	}
}

String TextSystemFallback::_shaped_get_span_text(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, String());
	ShapedTextDataFallback *span_sd = sd;
	if (sd->parent.is_valid()) {
		span_sd = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF_NULL(span_sd, String());
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, span_sd->spans.size(), String());
	return span_sd->text.substr(span_sd->spans[in_index].start, span_sd->spans[in_index].end - span_sd->spans[in_index].start);
}

Variant TextSystemFallback::_shaped_get_span_object(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Variant());
	ShapedTextDataFallback *span_sd = sd;
	if (sd->parent.is_valid()) {
		span_sd = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF_NULL(span_sd, Variant());
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, span_sd->spans.size(), Variant());
	return span_sd->spans[in_index].embedded_key;
}

// The span that holds the whole glyph, or -1.
int TextSystemFallback::_find_span_around(const Vector<ShapedTextDataFallback::Span> &in_spans, const Glyph &in_glyph) const {
	for (int i = 0; i < in_spans.size(); i++) {
		if (in_glyph.start >= in_spans[i].start && in_glyph.end <= in_spans[i].end) {
			return i;
		}
	}
	return -1;
}

// Groups neighboring glyphs that share a font, size and span.
void TextSystemFallback::_generate_runs(ShapedTextDataFallback *in_sd) const {
	RETURN_IF_NULL(in_sd);
	in_sd->runs.clear();

	const ShapedTextDataFallback *span_sd = in_sd;
	if (in_sd->parent.is_valid()) {
		span_sd = shaped_owner.get_or_null(in_sd->parent);
		RETURN_IF_NULL(span_sd);
	}

	const Glyph *glyphs = in_sd->glyphs.ptr();
	int span = -1;
	Vector2i covered(-1, -1); // Text range of that span.
	TextRun run;
	for (int i = 0; i < in_sd->glyphs.size(); i += glyphs[i].count) {
		const Glyph &glyph = glyphs[i];
		if (glyph.start < 0 || glyph.end < 0) {
			continue;
		}
		if (glyph.start < covered.x || glyph.start >= covered.y) {
			span = _find_span_around(span_sd->spans, glyph);
			covered = span == -1 ? Vector2i(-1, -1) : Vector2i(span_sd->spans[span].start, span_sd->spans[span].end);
		}
		if (run.font_rid != glyph.font_rid || run.font_size != glyph.font_size || run.span_index != span) {
			if (run.span_index >= 0) {
				in_sd->runs.push_back(run);
			}
			run.range = Vector2i(glyph.start, glyph.end);
			run.gl_range = Vector2i(i, i);
			run.font_rid = glyph.font_rid;
			run.font_size = glyph.font_size;
			run.span_index = span;
		}
		run.range.x = MIN(run.range.x, glyph.start);
		run.range.y = MAX(run.range.y, glyph.end);
		run.gl_range.x = MIN(run.gl_range.x, i);
		run.gl_range.y = MAX(run.gl_range.y, i);
	}
	if (run.span_index >= 0) {
		in_sd->runs.push_back(run);
	}
	in_sd->runs_dirty = false;
}

int64_t TextSystemFallback::_shaped_get_run_count(const RID &in_shaped) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0);
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	return sd->runs.size();
}

String TextSystemFallback::_shaped_get_run_text(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, String());
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), String());
	return sd->text.substr(sd->runs[in_index].range.x - sd->start, sd->runs[in_index].range.y - sd->runs[in_index].range.x);
}

Vector2i TextSystemFallback::_shaped_get_run_range(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Vector2i());
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), Vector2i());
	return sd->runs[in_index].range;
}

Vector2i TextSystemFallback::_shaped_get_run_glyph_range(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Vector2i());
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), Vector2i());
	return sd->runs[in_index].gl_range;
}

RID TextSystemFallback::_shaped_get_run_font_rid(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, RID());
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), RID());
	return sd->runs[in_index].font_rid;
}

int TextSystemFallback::_shaped_get_run_font_size(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0);
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), 0);
	return sd->runs[in_index].font_size;
}

String TextSystemFallback::_shaped_get_run_language(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, String());
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), String());

	int span_idx = sd->runs[in_index].span_index;
	ShapedTextDataFallback *span_sd = sd;
	if (sd->parent.is_valid()) {
		span_sd = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF_NULL(span_sd, String());
	}
	RETURN_VALUE_IF_BAD_INDEX(span_idx, span_sd->spans.size(), String());
	return span_sd->spans[span_idx].language;
}

TextSystem::Direction TextSystemFallback::_shaped_get_run_direction(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, TextSystem::DIRECTION_LTR);
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), TextSystem::DIRECTION_LTR);
	return TextSystem::DIRECTION_LTR;
}

Variant TextSystemFallback::_shaped_get_run_object(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Variant());
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), Variant());

	int span_idx = sd->runs[in_index].span_index;
	ShapedTextDataFallback *span_sd = sd;
	if (sd->parent.is_valid()) {
		span_sd = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF_NULL(span_sd, Variant());
	}
	RETURN_VALUE_IF_BAD_INDEX(span_idx, span_sd->spans.size(), Variant());
	return span_sd->spans[span_idx].embedded_key;
}

void TextSystemFallback::_shaped_set_span_update_font(const RID &in_shaped, int64_t in_index, const TypedArray<RID> &in_fonts, int64_t in_size_arg, const Dictionary &in_opentype_features) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);
	if (sd->parent != RID()) {
		full_copy(sd);
	}
	RETURN_IF_BAD_INDEX(in_index, sd->spans.size());

	ShapedTextDataFallback::Span &span = sd->spans.ptrw()[in_index];
	span.fonts.clear();
	// Pre-sort fonts, push fonts with the language support first.
	Array fonts_no_match;
	int font_count = in_fonts.size();
	for (int i = 0; i < font_count; i++) {
		if (_font_is_language_supported(in_fonts[i], span.language)) {
			span.fonts.push_back(in_fonts[i]);
		} else {
			fonts_no_match.push_back(in_fonts[i]);
		}
	}
	span.fonts.append_array(fonts_no_match);
	span.font_size = in_size_arg;
	span.features = in_opentype_features;

	sd->valid.clear();
}

bool TextSystemFallback::_shaped_text_add_string(const RID &in_shaped, const String &in_text, const TypedArray<RID> &in_fonts, int64_t in_size_arg, const Dictionary &in_opentype_features, const String &in_language, const Variant &in_meta) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	RETURN_VALUE_IF(in_size_arg <= 0, false);

	for (int i = 0; i < in_fonts.size(); i++) {
		RETURN_VALUE_IF_NULL(_get_font_data(in_fonts[i]), false);
	}

	if (in_text.is_empty()) {
		return true;
	}

	if (sd->parent != RID()) {
		full_copy(sd);
	}

	ShapedTextDataFallback::Span span;
	span.start = sd->text.length();
	span.end = span.start + in_text.length();

	// Pre-sort fonts, push fonts with the language support first.
	Array fonts_no_match;
	int font_count = in_fonts.size();
	if (font_count > 0) {
		span.fonts.push_back(in_fonts[0]);
	}
	for (int i = 1; i < font_count; i++) {
		if (_font_is_language_supported(in_fonts[i], in_language)) {
			span.fonts.push_back(in_fonts[i]);
		} else {
			fonts_no_match.push_back(in_fonts[i]);
		}
	}
	span.fonts.append_array(fonts_no_match);

	RETURN_VALUE_IF(span.fonts.is_empty(), false);
	span.font_size = in_size_arg;
	span.language = in_language;
	span.meta = in_meta;

	sd->spans.push_back(span);
	sd->text = sd->text + in_text;
	sd->end += in_text.length();
	invalidate(sd);

	return true;
}

bool TextSystemFallback::_shaped_text_add_object(const RID &in_shaped, const Variant &in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align, int64_t in_length_arg, double in_baseline) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	RETURN_VALUE_IF(in_key == Variant(), false);
	RETURN_VALUE_IF(sd->objects.has(in_key), false);

	if (sd->parent != RID()) {
		full_copy(sd);
	}

	ShapedTextDataFallback::Span span;
	span.start = sd->start + sd->text.length();
	span.end = span.start + in_length_arg;
	span.embedded_key = in_key;

	ShapedTextDataFallback::EmbeddedObject obj;
	obj.inline_align = in_inline_align;
	obj.rect.size = in_size_arg;
	obj.start = span.start;
	obj.end = span.end;
	obj.baseline = in_baseline;

	sd->spans.push_back(span);
	sd->text = sd->text + String::chr(0xfffc).repeat(in_length_arg);
	sd->end += in_length_arg;
	sd->objects[in_key] = obj;
	invalidate(sd);

	return true;
}

String TextSystemFallback::_shaped_get_text(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, String());

	return sd->text;
}

bool TextSystemFallback::_shaped_text_has_object(const RID &in_shaped, const Variant &in_key) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	return sd->objects.has(in_key);
}

// Sums the line's size again from its glyphs, moving each object to its new place.
void TextSystemFallback::_remeasure(ShapedTextDataFallback *in_sd) const {
	in_sd->ascent = 0;
	in_sd->descent = 0;
	in_sd->width = 0;
	in_sd->upos = 0;
	in_sd->uthk = 0;
	for (int i = 0; i < in_sd->glyphs.size(); i++) {
		const Glyph glyph = in_sd->glyphs[i];
		const int span = glyph.span_index + in_sd->first_span;
		Variant key;
		if ((glyph.flags & GRAPHEME_IS_EMBEDDED_OBJECT) == GRAPHEME_IS_EMBEDDED_OBJECT && span >= 0 && span < in_sd->spans.size()) {
			key = in_sd->spans[span].embedded_key;
		}
		if (key != Variant()) {
			const double advance = _place_object(in_sd, in_sd->objects[key]);
			in_sd->glyphs.write[i].advance = advance;
			continue;
		}
		_grow_line_height(in_sd, glyph);
		if (glyph.font_rid.is_valid()) {
			in_sd->upos = MAX(in_sd->upos, _font_get_underline_position(glyph.font_rid, glyph.font_size));
			in_sd->uthk = MAX(in_sd->uthk, _font_get_underline_thickness(glyph.font_rid, glyph.font_size));
		}
		in_sd->width += glyph.advance * glyph.repeat;
	}
}

bool TextSystemFallback::_shaped_text_resize_object(const RID &in_shaped, const Variant &in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align, double in_baseline) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	RETURN_VALUE_IF(!sd->objects.has(in_key), false);
	ShapedTextDataFallback::EmbeddedObject &object = sd->objects[in_key];
	object.rect.size = in_size_arg;
	object.inline_align = in_inline_align;
	object.baseline = in_baseline;
	if (!sd->valid.is_set()) {
		return true;
	}

	// A substring takes its parent's spans to find which glyphs are objects.
	if (sd->parent != RID()) {
		const ShapedTextDataFallback *parent = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF(!parent || !parent->valid.is_set(), false);
		sd->spans = parent->spans;
	}
	_remeasure(sd);
	_realign(sd);
	return true;
}

// The point of the text an object is aligned to, measured from the baseline.
static double text_anchor(int in_align, double in_ascent, double in_descent) {
	switch (in_align & INLINE_ALIGNMENT_TEXT_MASK) {
		case INLINE_ALIGNMENT_TO_TOP:
			return -in_ascent;
		case INLINE_ALIGNMENT_TO_CENTER:
			return (-in_ascent + in_descent) / 2;
		case INLINE_ALIGNMENT_TO_BOTTOM:
			return in_descent;
		default:
			return 0;
	}
}

// The point of the object that sits on that anchor, measured from its start.
static double object_anchor(int in_align, real_t in_extent, double in_baseline) {
	switch (in_align & INLINE_ALIGNMENT_IMAGE_MASK) {
		case INLINE_ALIGNMENT_BOTTOM_TO:
			return in_extent;
		case INLINE_ALIGNMENT_CENTER_TO:
			return in_extent / 2;
		case INLINE_ALIGNMENT_BASELINE_TO:
			return in_baseline;
		default:
			return 0;
	}
}

// Aligns inline objects to the text and grows the line to hold them.
void TextSystemFallback::_realign(ShapedTextDataFallback *in_sd) const {
	const int axis = in_sd->orientation == ORIENTATION_HORIZONTAL ? 1 : 0;
	double full_ascent = in_sd->ascent;
	double full_descent = in_sd->descent;
	for (KeyValue<Variant, ShapedTextDataFallback::EmbeddedObject> &E : in_sd->objects) {
		ShapedTextDataFallback::EmbeddedObject &object = E.value;
		if (object.start < in_sd->start || object.start >= in_sd->end) {
			continue;
		}
		real_t &offset = object.rect.position[axis];
		const real_t extent = object.rect.size[axis];
		offset = text_anchor(object.inline_align, in_sd->ascent, in_sd->descent);
		offset -= object_anchor(object.inline_align, extent, object.baseline);
		full_ascent = MAX(full_ascent, -offset);
		full_descent = MAX(full_descent, offset + extent);
	}
	in_sd->ascent = full_ascent;
	in_sd->descent = full_descent;
}

// What a substring or a duplicate takes from the text it comes from.
void TextSystemFallback::_copy_settings(const ShapedTextDataFallback *in_source, ShapedTextDataFallback *out_copy) const {
	out_copy->orientation = in_source->orientation;
	out_copy->direction = in_source->direction;
	out_copy->custom_punct = in_source->custom_punct;
	out_copy->para_direction = in_source->para_direction;
	out_copy->line_breaks_valid = in_source->line_breaks_valid;
	out_copy->justification_ops_valid = in_source->justification_ops_valid;
	out_copy->sort_valid = false;
	out_copy->upos = in_source->upos;
	out_copy->uthk = in_source->uthk;
	for (int i = 0; i < TextSystem::SPACING_MAX; i++) {
		out_copy->extra_spacing[i] = in_source->extra_spacing[i];
	}
}

// The first and last span that reach into the substring.
void TextSystemFallback::_find_span_range(const ShapedTextDataFallback *in_source, ShapedTextDataFallback *io_copy) const {
	io_copy->first_span = 0;
	io_copy->last_span = in_source->spans.size() - 1;
	for (int i = 0; i < in_source->spans.size(); i++) {
		const ShapedTextDataFallback::Span &span = in_source->spans[i];
		if (span.end <= io_copy->start) {
			io_copy->first_span = i + 1;
		} else if (span.start >= io_copy->end) {
			io_copy->last_span = i - 1;
			break;
		}
	}
}

// A soft hyphen that ends up last on its line is drawn.
void TextSystemFallback::_show_soft_hyphen(const ShapedTextDataFallback *in_copy, Glyph &io_glyph) const {
	if (io_glyph.end == in_copy->end && (io_glyph.flags & GRAPHEME_IS_SOFT_HYPHEN) == GRAPHEME_IS_SOFT_HYPHEN) {
		io_glyph.index = 0x00ad;
		io_glyph.advance = font_get_glyph_advance(io_glyph.font_rid, io_glyph.font_size, 0x00ad).x;
	}
}

void TextSystemFallback::_append_substr_glyph(const ShapedTextDataFallback *in_source, ShapedTextDataFallback *io_copy, Glyph in_glyph) const {
	if (in_glyph.span_index >= 0) {
		in_glyph.span_index -= io_copy->first_span;
	}
	_show_soft_hyphen(io_copy, in_glyph);

	const int span = in_glyph.span_index + io_copy->first_span;
	if ((in_glyph.flags & GRAPHEME_IS_EMBEDDED_OBJECT) == GRAPHEME_IS_EMBEDDED_OBJECT && span >= 0 && span < in_source->spans.size()) {
		const Variant key = in_source->spans[span].embedded_key;
		if (key != Variant()) {
			ShapedTextDataFallback::EmbeddedObject object = in_source->objects[key];
			_place_object(io_copy, object);
			io_copy->objects[key] = object;
		}
	} else {
		_grow_line_height(io_copy, in_glyph);
		if (io_copy->glyphs.is_empty() && in_glyph.x_off < 0.0) {
			in_glyph.advance += -in_glyph.x_off;
			in_glyph.x_off = 0.0;
		}
		io_copy->width += in_glyph.advance * in_glyph.repeat;
	}
	io_copy->glyphs.push_back(in_glyph);
}

RID TextSystemFallback::_shaped_text_substr(const RID &in_shaped, int64_t in_start, int64_t in_length_arg) const {
	_THREAD_SAFE_METHOD_

	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, RID());

	MutexLock lock(sd->mutex);
	if (sd->parent != RID()) {
		return _shaped_text_substr(sd->parent, in_start, in_length_arg);
	}
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	RETURN_VALUE_IF(in_start < 0 || in_length_arg < 0, RID());
	RETURN_VALUE_IF(sd->start > in_start || sd->end < in_start, RID());
	RETURN_VALUE_IF(sd->end < in_start + in_length_arg, RID());

	ShapedTextDataFallback *new_sd = heap_new(ShapedTextDataFallback);
	new_sd->parent = in_shaped;
	new_sd->start = in_start;
	new_sd->end = in_start + in_length_arg;
	_copy_settings(sd, new_sd);

	if (in_length_arg > 0) {
		new_sd->text = sd->text.substr(in_start - sd->start, in_length_arg);
		_find_span_range(sd, new_sd);
		for (const Glyph &glyph : sd->glyphs) {
			if (glyph.start >= new_sd->start && glyph.end <= new_sd->end) {
				_append_substr_glyph(sd, new_sd, glyph);
			}
		}
		_realign(new_sd);
	}
	new_sd->valid.set();

	return shaped_owner.make_rid(new_sd);
}

RID TextSystemFallback::_shaped_text_get_parent(const RID &in_shaped) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, RID());

	MutexLock lock(sd->mutex);
	return sd->parent;
}

namespace {

// The glyphs justification works on, both ends included.
struct GlyphSpan {
	int first = 0;
	int last = 0;
};

bool has_flags(const Glyph &in_glyph, int in_flags) {
	return (in_glyph.flags & in_flags) == in_flags;
}

bool is_break_glyph(const Glyph &in_glyph) {
	return !has_flags(in_glyph, TextSystem::GRAPHEME_IS_SOFT_HYPHEN) && (has_flags(in_glyph, TextSystem::GRAPHEME_IS_BREAK_HARD) || has_flags(in_glyph, TextSystem::GRAPHEME_IS_BREAK_SOFT));
}

bool is_edge_space(const Glyph &in_glyph) {
	return is_break_glyph(in_glyph) || (!has_flags(in_glyph, TextSystem::GRAPHEME_IS_SOFT_HYPHEN) && has_flags(in_glyph, TextSystem::GRAPHEME_IS_SPACE));
}

bool is_stretchable_space(const Glyph &in_glyph) {
	return in_glyph.count > 0 && !has_flags(in_glyph, TextSystem::GRAPHEME_IS_SOFT_HYPHEN) && has_flags(in_glyph, TextSystem::GRAPHEME_IS_SPACE) && !has_flags(in_glyph, TextSystem::GRAPHEME_IS_PUNCTUATION);
}

// Justification starts after the last tab in reading order.
void limit_to_last_tab(const Vector<Glyph> &in_glyphs, bool in_left_to_right, GlyphSpan &io_span) {
	const int size = in_glyphs.size();
	for (int step = 0; step < size; step++) {
		const int i = in_left_to_right ? size - 1 - step : step;
		if (has_flags(in_glyphs[i], TextSystem::GRAPHEME_IS_TAB)) {
			(in_left_to_right ? io_span.first : io_span.last) = i;
			return;
		}
	}
}

// Gives spaces and breaks at both ends no width.
void collapse_edge_spaces(Glyph *io_glyphs, GlyphSpan &io_span, double &io_width) {
	const auto collapse = [&](Glyph &io_glyph) {
		io_width -= io_glyph.advance * io_glyph.repeat;
		io_glyph.advance = 0;
		return io_glyph.count;
	};
	while (io_span.first < io_span.last && is_edge_space(io_glyphs[io_span.first])) {
		io_span.first += collapse(io_glyphs[io_span.first]);
	}
	while (io_span.first < io_span.last && is_edge_space(io_glyphs[io_span.last])) {
		io_span.last -= collapse(io_glyphs[io_span.last]);
	}
}

// Leaves breaks at both ends as they are and justifies between them.
void skip_edge_breaks(const Glyph *in_glyphs, GlyphSpan &io_span) {
	while (io_span.first < io_span.last && is_break_glyph(in_glyphs[io_span.first])) {
		io_span.first += in_glyphs[io_span.first].count;
	}
	while (io_span.first < io_span.last && is_break_glyph(in_glyphs[io_span.last])) {
		io_span.last -= in_glyphs[io_span.last].count;
	}
}

// Widens or narrows each space by an equal share of the missing width.
void stretch_spaces(Glyph *io_glyphs, const GlyphSpan &in_span, double in_target, double &io_width) {
	int spaces = 0;
	for (int i = in_span.first; i <= in_span.last; i++) {
		spaces += is_stretchable_space(io_glyphs[i]) ? 1 : 0;
	}
	if (spaces == 0) {
		return;
	}
	const double share = (in_target - io_width) / spaces;
	for (int i = in_span.first; i <= in_span.last; i++) {
		Glyph &glyph = io_glyphs[i];
		if (!is_stretchable_space(glyph)) {
			continue;
		}
		const double previous = glyph.advance;
		// A space keeps at least a tenth of the font size.
		glyph.advance = MAX(glyph.advance + share, Math::round(0.1 * glyph.font_size));
		io_width += (glyph.advance - previous);
	}
}

} // namespace

double TextSystemFallback::_shaped_text_fit_to_width(const RID &in_shaped, double in_width_arg, BitField<JustificationFlag> in_jst_flags) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		_shaped_text_shape(in_shaped);
	}
	if (!sd->justification_ops_valid) {
		_shaped_text_update_justification_ops(in_shaped);
	}

	GlyphSpan span = { 0, int(sd->glyphs.size()) - 1 };
	if (in_jst_flags.has_flag(JUSTIFICATION_AFTER_LAST_TAB)) {
		limit_to_last_tab(sd->glyphs, sd->para_direction == DIRECTION_LTR, span);
	}

	// An ellipsis ends the justified part, and the trimmed width is the one to fill.
	const bool keeps_ellipsis = in_jst_flags.has_flag(JUSTIFICATION_CONSTRAIN_ELLIPSIS);
	double width = sd->width;
	if (keeps_ellipsis) {
		const int trim_pos = sd->overrun_trim_data.trim_pos;
		if (trim_pos < 0) {
			return Math::ceil(sd->width);
		}
		span.last = trim_pos;
		width = sd->width_trimmed;
	}

	Glyph *glyphs = sd->glyphs.ptrw();
	if (in_jst_flags.has_flag(JUSTIFICATION_TRIM_EDGE_SPACES)) {
		collapse_edge_spaces(glyphs, span, width);
	} else {
		skip_edge_breaks(glyphs, span);
	}
	if (in_jst_flags.has_flag(JUSTIFICATION_WORD_BOUND)) {
		stretch_spaces(glyphs, span, in_width_arg, width);
	}

	if (Math::floor(in_width_arg) < Math::floor(width)) {
		sd->fit_width_minimum_reached = true;
	}
	if (!keeps_ellipsis) {
		sd->width = width;
	}
	_update_object_offsets(sd);

	return Math::ceil(width);
}

// Justification changes the advances after the shaper placed the objects, so each offset is summed again.
void TextSystemFallback::_update_object_offsets(ShapedTextDataFallback *in_sd) const {
	if (in_sd->objects.is_empty()) {
		return;
	}
	const ShapedTextDataFallback *span_sd = in_sd->parent != RID() ? shaped_owner.get_or_null(in_sd->parent) : in_sd;
	RETURN_IF_NULL(span_sd);

	const int span_size = span_sd->spans.size();
	const Glyph *glyphs = in_sd->glyphs.ptr();
	double offset = 0.0;
	for (int i = 0; i < in_sd->glyphs.size(); i++) {
		const Glyph &gl = glyphs[i];
		const int span_index = gl.span_index + in_sd->first_span;
		if ((gl.flags & GRAPHEME_IS_EMBEDDED_OBJECT) == GRAPHEME_IS_EMBEDDED_OBJECT && span_index >= 0 && span_index < span_size) {
			ShapedTextDataFallback::EmbeddedObject *object = in_sd->objects.getptr(span_sd->spans[span_index].embedded_key);
			if (object) {
				(in_sd->orientation == ORIENTATION_HORIZONTAL ? object->rect.position.x : object->rect.position.y) = offset;
			}
			offset += gl.advance;
		} else {
			offset += gl.advance * gl.repeat;
		}
	}
}

double TextSystemFallback::_shaped_text_tab_align(const RID &in_shaped, const PackedFloat32Array &in_tab_stops) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		_shaped_text_shape(in_shaped);
	}
	if (!sd->line_breaks_valid) {
		_shaped_text_update_breaks(in_shaped);
	}
	for (const float stop : in_tab_stops) {
		if (stop <= 0) {
			return 0.0;
		}
	}

	const bool left_to_right = sd->para_direction == DIRECTION_LTR;
	const int size = sd->glyphs.size();
	Glyph *glyphs = sd->glyphs.ptrw();
	int next_stop = 0;
	double offset = 0.0; // Width since the last tab.
	for (int step = 0; step < size; step++) {
		Glyph &glyph = glyphs[left_to_right ? step : size - 1 - step];
		if ((glyph.flags & GRAPHEME_IS_TAB) != GRAPHEME_IS_TAB) {
			offset += glyph.advance * glyph.repeat;
			continue;
		}
		// The stops repeat until one lies past the text.
		double stop = 0.0;
		while (stop <= offset) {
			stop += in_tab_stops[next_stop];
			next_stop = (next_stop + 1) % in_tab_stops.size();
		}
		const double previous = glyph.advance;
		glyph.advance = stop - offset;
		sd->width += glyph.advance - previous;
		offset = 0;
	}
	_update_object_offsets(sd);

	return 0.0;
}

// Spaces that a line must not break at.
static bool is_non_breaking_space(char32_t in_char) {
	return in_char == 0x00A0 || in_char == 0x202F || in_char == 0x2060 || in_char == 0x2007;
}

// What a character allows a line to do, and what kind it is.
static int break_flags(char32_t in_char, char32_t in_next) {
	int flags = is_underscore(in_char) ? TextSystem::GRAPHEME_IS_UNDERSCORE : 0;
	if (is_linebreak(in_char)) {
		flags |= TextSystem::GRAPHEME_IS_SPACE;
		// A CR and LF pair breaks once, at the LF.
		if (in_char != 0x000D || in_next != 0x000A) {
			flags |= TextSystem::GRAPHEME_IS_BREAK_HARD;
		}
	} else if (is_whitespace(in_char)) {
		flags |= TextSystem::GRAPHEME_IS_SPACE;
		if (!is_non_breaking_space(in_char)) {
			flags |= TextSystem::GRAPHEME_IS_BREAK_SOFT;
		}
	}
	if (in_char == 0x0009 || in_char == 0x000b) {
		flags |= TextSystem::GRAPHEME_IS_TAB;
	}
	if (in_char == 0x00ad) {
		flags |= TextSystem::GRAPHEME_IS_SOFT_HYPHEN;
	}
	return flags;
}

// A custom list replaces the default set of punctuation.
static bool is_listed_punct(const String &in_custom, char32_t in_char) {
	if (in_custom.is_empty()) {
		return is_punct(in_char) && in_char != 0x005F && in_char != ' ';
	}
	return in_custom.find_char(in_char) != -1;
}

bool TextSystemFallback::_shaped_text_update_breaks(const RID &in_shaped) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		_shaped_text_shape(in_shaped);
	}
	if (sd->line_breaks_valid) {
		return true;
	}

	const int size = sd->glyphs.size();
	Glyph *glyphs = sd->glyphs.ptrw();
	for (int i = 0; i < size; i++) {
		Glyph &glyph = glyphs[i];
		if (glyph.count <= 0) {
			continue;
		}
		const int position = glyph.start - sd->start;
		const char32_t c = sd->text[position];
		if (is_listed_punct(sd->custom_punct, c)) {
			glyph.flags |= GRAPHEME_IS_PUNCTUATION;
		}
		glyph.flags |= break_flags(c, sd->text[position + 1]);
		i += glyph.count - 1;
	}
	sd->line_breaks_valid = true;
	return true;
}

bool TextSystemFallback::_shaped_text_update_justification_ops(const RID &in_shaped) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		_shaped_text_shape(in_shaped);
	}
	if (!sd->line_breaks_valid) {
		_shaped_text_update_breaks(in_shaped);
	}

	sd->justification_ops_valid = true; // Not supported by fallback server.
	return true;
}

// The style a system font should match, taken from the font that falls back to it.
SystemFontRequest TextSystemFallback::_system_font_request(const RID &in_fdef) const {
	SystemFontRequest request;
	request.name = _font_get_name(in_fdef);
	request.italic = BitField<FontStyle>(_font_get_style(in_fdef)).has_flag(TextSystem::FONT_ITALIC);
	request.weight = _font_get_weight(in_fdef);
	request.stretch = _font_get_stretch(in_fdef);
	request.variation = _font_get_variation_coordinates(in_fdef);
	request.weight_tag = name_to_tag("weight");
	request.width_tag = name_to_tag("width");
	request.italic_tag = name_to_tag("italic");
	if (request.variation.has(request.weight_tag)) {
		request.weight = request.variation[request.weight_tag].operator int();
	}
	if (request.variation.has(request.width_tag)) {
		request.stretch = request.variation[request.width_tag].operator int();
	}
	if (request.variation.has(request.italic_tag) && request.variation[request.italic_tag].operator int() == 1) {
		request.italic = true;
	}
	return request;
}

// Takes a face that scores at least as well. True once a face matches exactly.
bool TextSystemFallback::BestFace::offer(int in_index, int in_score) {
	if (in_score >= score) {
		score = in_score;
		index = in_index;
	}
	return score == EXACT;
}

int TextSystemFallback::_style_score(const RID &in_face, const SystemFontRequest &in_request) const {
	int score = (20 - Math::abs(_font_get_weight(in_face) - in_request.weight) / 50);
	score += (20 - Math::abs(_font_get_stretch(in_face) - in_request.stretch) / 10);
	if (BitField<FontStyle>(_font_get_style(in_face)).has_flag(TextSystem::FONT_ITALIC) == in_request.italic) {
		score += 30;
	}
	return score;
}

RID TextSystemFallback::_find_cached_face(const SystemFontKey &in_key, const SystemFontRequest &in_request, char32_t in_char) const {
	if (!system_fonts.has(in_key)) {
		return RID();
	}
	const SystemFontCache &cache = system_fonts[in_key];
	BestFace best;
	for (int i = 0; i < cache.var.size(); i++) {
		const RID &face = cache.var[i].rid;
		if (_font_has_char(face, in_char) && best.offer(i, _style_score(face, in_request))) {
			break;
		}
	}
	return best.index == -1 ? RID() : cache.var[best.index].rid;
}

// Picks the closest face of a font collection.
TextSystemFallback::BestFace TextSystemFallback::_best_collection_face(const RID &in_font, const SystemFontRequest &in_request, char32_t in_char) {
	BestFace best;
	for (int i = 0; i < _font_get_face_count(in_font); i++) {
		_font_set_face_index(in_font, i);
		if (_font_has_char(in_font, in_char) && best.offer(i, _style_score(in_font, in_request))) {
			break;
		}
	}
	return best;
}

// Moves a variable font's axes towards the requested style.
void TextSystemFallback::_match_variation_axes(const RID &in_font, const SystemFontRequest &in_request, Dictionary &io_variation) {
	const Dictionary axes = _font_supported_variation_list(in_font);
	if (axes.has(in_request.width_tag)) {
		io_variation[in_request.width_tag] = in_request.stretch;
		_font_set_stretch(in_font, in_request.stretch);
	}
	if (axes.has(in_request.weight_tag)) {
		io_variation[in_request.weight_tag] = in_request.weight;
		_font_set_weight(in_font, in_request.weight);
	}
	if (in_request.italic && axes.has(in_request.italic_tag)) {
		io_variation[in_request.italic_tag] = 1;
		_font_set_style(in_font, _font_get_style(in_font) | TextSystem::FONT_ITALIC);
	}
}

// Color and bitmap fonts cannot be drawn from a distance field.
bool TextSystemFallback::_suits_msdf(const RID &in_font) const {
#ifdef MODULE_FREETYPE_ENABLED
	FontFallback *fd = _get_font_data(in_font);
	if (fd) {
		MutexLock lock(fd->mutex);
		FontForSizeFallback *cache = nullptr;
		if (_ensure_cache_for_size(fd, _get_size(fd, 16), cache) && cache && (FT_HAS_COLOR(fd->face) || !FT_IS_SCALABLE(fd->face))) {
			return false;
		}
	}
#endif
	return true;
}

// Gives a system font the settings of the font it stands in for.
void TextSystemFallback::_configure_system_font(const RID &in_font, const SystemFontKey &in_key, const Dictionary &in_variation) {
	const bool msdf = in_key.msdf && _suits_msdf(in_font);
	_font_set_antialiasing(in_font, in_key.antialiasing);
	_font_set_disable_embedded_bitmaps(in_font, in_key.disable_embedded_bitmaps);
	_font_set_generate_mipmaps(in_font, in_key.mipmaps);
	_font_set_multichannel_signed_distance_field(in_font, msdf);
	_font_set_msdf_pixel_range(in_font, in_key.msdf_range);
	_font_set_msdf_size(in_font, in_key.msdf_source_size);
	_font_set_fixed_size(in_font, in_key.fixed_size);
	_font_set_force_autohinter(in_font, in_key.force_autohinter);
	_font_set_hinting(in_font, in_key.hinting);
	_font_set_subpixel_positioning(in_font, in_key.subpixel_positioning);
	_font_set_keep_rounding_remainders(in_font, in_key.keep_rounding_remainders);
	_font_set_variation_coordinates(in_font, in_variation);
	_font_set_embolden(in_font, in_key.embolden);
	_font_set_transform(in_font, in_key.transform);
	for (const SpacingType spacing : { SPACING_TOP, SPACING_BOTTOM, SPACING_SPACE, SPACING_GLYPH }) {
		_font_set_spacing(in_font, spacing, in_key.extra_spacing[spacing]);
	}
}

// Loads a font file and picks its face. Invalid when no face has the character.
RID TextSystemFallback::_load_system_face(const SystemFontKey &in_key, const SystemFontRequest &in_request, char32_t in_char) {
	const String &path = in_key.font_name;
	if (!system_font_data.has(path)) {
		system_font_data[path] = FileAccess::get_file_as_bytes(path);
	}
	const PackedByteArray &data = system_font_data[path];

	SystemFontCacheRec record;
	record.rid = _create_font();
	_font_set_data_ptr(record.rid, data.ptr(), data.size());
	if (!_font_validate(record.rid)) {
		_free_rid(record.rid);
		return RID();
	}
	const BestFace best = _best_collection_face(record.rid, in_request, in_char);
	if (best.index == -1) {
		_free_rid(record.rid);
		return RID();
	}
	_font_set_face_index(record.rid, best.index);
	record.index = best.index;

	Dictionary variation = in_request.variation;
	if (best.score != BestFace::EXACT) {
		_match_variation_axes(record.rid, in_request, variation);
	}
	_configure_system_font(record.rid, in_key, variation);

	if (!system_fonts.has(in_key)) {
		system_fonts[in_key].max_var = _font_get_face_count(record.rid);
	}
	system_fonts[in_key].var.push_back(record);
	return record.rid;
}

RID TextSystemFallback::_find_sys_font_for_text(const RID &in_fdef, const String &in_script_code, const String &in_language, const String &in_text) {
	if (!_font_is_allow_system_fallback(in_fdef)) {
		return RID();
	}
	const SystemFontRequest request = _system_font_request(in_fdef);
	const String locale = in_language.is_empty() ? TranslationSystem::get_singleton()->get_tool_locale() : in_language;
	const PackedStringArray paths = OS::get_singleton()->get_system_font_path_for_text(request.name, in_text, locale, in_script_code, request.weight, request.stretch, request.italic);
	for (const String &path : paths) {
		const SystemFontKey key({ path, request.italic, request.weight, request.stretch }, in_fdef, *this);
		const RID cached = _find_cached_face(key, request, in_text[0]);
		if (cached.is_valid()) {
			return cached;
		}
		// Every face of this file has been loaded already.
		if (system_fonts.has(key) && system_fonts[key].max_var == system_fonts[key].var.size()) {
			continue;
		}
		const RID loaded = _load_system_face(key, request, in_text[0]);
		if (loaded.is_valid()) {
			return loaded;
		}
	}
	return RID();
}

namespace {

constexpr int MIN_CHARACTERS_BEFORE_ELLIPSIS = 6;

// Walks back from the end of a line until what is left fits.
class TrimSearch {
	const double max_width;
	const bool add_ellipsis;
	const bool forces_ellipsis;
	const bool per_word;
	int last_cut = -1; // Last place the line could end with an ellipsis.
	int last_bare_cut = -1; // Last place it could end without one.
	double bare_width = 0;

	// True when this glyph settles where the line ends.
	bool _try_cut(const Glyph &in_glyph, int in_index) {
		const bool long_enough = in_index >= MIN_CHARACTERS_BEFORE_ELLIPSIS;
		if (!long_enough && last_bare_cut != -1) {
			trim_pos = last_bare_cut;
			ellipsis_pos = -1;
			width = bare_width;
			return true;
		}
		const bool may_cut = !(per_word && long_enough) || (in_glyph.flags & TextSystem::GRAPHEME_IS_BREAK_SOFT) == TextSystem::GRAPHEME_IS_BREAK_SOFT;
		if (!forces_ellipsis && width <= max_width && last_bare_cut == -1 && may_cut) {
			last_bare_cut = in_index;
			bare_width = width;
		}
		const bool shows_ellipsis = (long_enough && add_ellipsis) || forces_ellipsis;
		if (!(width + (shows_ellipsis ? ellipsis_width : 0) <= max_width)) {
			return false;
		}
		if (may_cut) {
			last_cut = in_index;
		}
		if (last_cut == -1) {
			return false;
		}
		trim_pos = last_cut;
		if (add_ellipsis && (long_enough || forces_ellipsis) && width - ellipsis_width <= max_width) {
			ellipsis_pos = trim_pos;
		}
		return true;
	}

public:
	int ellipsis_width = 0;
	double width = 0;
	int trim_pos = 0;
	int ellipsis_pos = -1;

	TrimSearch(double in_max_width, bool in_add_ellipsis, bool in_forces_ellipsis, bool in_per_word) :
			max_width(in_max_width), add_ellipsis(in_add_ellipsis), forces_ellipsis(in_forces_ellipsis), per_word(in_per_word) {}

	void run(const Vector<Glyph> &in_glyphs) {
		bare_width = width;
		for (int i = in_glyphs.size() - 1; i >= 0; i--) {
			const Glyph &glyph = in_glyphs[i];
			width -= glyph.advance * glyph.repeat;
			if (glyph.count > 0 && _try_cut(glyph, i)) {
				return;
			}
		}
	}
};

Glyph make_virtual_glyph(const RID &in_font, int in_font_size, int32_t in_index, float in_advance) {
	Glyph glyph;
	glyph.count = 1;
	glyph.advance = in_advance;
	glyph.index = in_index;
	glyph.font_rid = in_font;
	glyph.font_size = in_font_size;
	return glyph;
}

} // namespace

// The span's first font that can draw the character, or else a system font.
RID TextSystemFallback::_find_fallback_font(const ShapedTextDataFallback::Span &in_span, char32_t in_char) {
	const Array &fonts = in_span.fonts;
	for (int i = 0; i < fonts.size(); i++) {
		if (_font_has_char(fonts[i], in_char)) {
			return fonts[i];
		}
	}
	if (!OS::get_singleton()->has_feature("system_fonts") || fonts.is_empty() || !_font_is_allow_system_fallback(fonts[0])) {
		return RID();
	}
	const char32_t text[] = { in_char, 0 };
	return _find_sys_font_for_text(fonts[0], String(), in_span.language, text);
}

// Takes the ellipsis character where a font has it, and three dots where none does.
void TextSystemFallback::_choose_dot_font(const ShapedTextDataFallback::Span &in_span, char32_t in_ellipsis, EllipsisGlyphs &io_glyphs) {
	const RID last_font = io_glyphs.dot_font;
	if (_font_has_char(last_font, in_ellipsis)) {
		io_glyphs.dot_repeat = 1;
		return;
	}
	const RID ellipsis_font = _find_fallback_font(in_span, in_ellipsis);
	if (ellipsis_font.is_valid()) {
		io_glyphs.dot_font = ellipsis_font;
		io_glyphs.dot_repeat = 1;
		return;
	}
	if (_font_has_char(last_font, '.')) {
		return;
	}
	const RID dot_font = _find_fallback_font(in_span, '.');
	if (dot_font.is_valid()) {
		io_glyphs.dot_font = dot_font;
	}
}

// Fonts follow the line's last glyph where they can.
TextSystemFallback::EllipsisGlyphs TextSystemFallback::_choose_ellipsis(const ShapedTextDataFallback *in_sd, const TrimRequest &in_request) {
	const Glyph &last = in_sd->glyphs[in_sd->glyphs.size() - 1];
	const ShapedTextDataFallback::Span &span = in_sd->spans[in_sd->spans.size() - 1];
	const bool wanted = in_request.add_ellipsis || in_request.forces_ellipsis();

	EllipsisGlyphs glyphs;
	glyphs.font_size = last.font_size;
	glyphs.dot_font = last.font_rid;
	if (wanted) {
		_choose_dot_font(span, in_sd->el_char, glyphs);
	}
	glyphs.space_font = last.font_rid;
	if (!_font_has_char(glyphs.space_font, ' ')) {
		for (int i = 0; i < span.fonts.size(); i++) {
			if (_font_has_char(span.fonts[i], ' ')) {
				glyphs.space_font = span.fonts[i];
				break;
			}
		}
	}

	if (wanted && glyphs.dot_font.is_valid()) {
		glyphs.dot_index = _font_get_glyph_index(glyphs.dot_font, glyphs.font_size, glyphs.dot_repeat == 1 ? in_sd->el_char : U'.', 0);
		glyphs.dot_advance = _font_get_glyph_advance(glyphs.dot_font, glyphs.font_size, glyphs.dot_index);
	}
	if (glyphs.space_font.is_valid()) {
		glyphs.space_index = _font_get_glyph_index(glyphs.space_font, glyphs.font_size, ' ', 0);
		glyphs.space_advance = _font_get_glyph_advance(glyphs.space_font, glyphs.font_size, glyphs.space_index);
	}
	return glyphs;
}

int TextSystemFallback::_measure_ellipsis(const ShapedTextDataFallback *in_sd, const EllipsisGlyphs &in_glyphs, const TrimRequest &in_request) const {
	if (!in_request.add_ellipsis || !in_glyphs.space_font.is_valid()) {
		return 0;
	}
	return in_glyphs.dot_repeat * in_glyphs.dot_advance.x + in_sd->extra_spacing[SPACING_GLYPH] + _font_get_spacing(in_glyphs.dot_font, SPACING_GLYPH) + (in_request.per_word ? in_glyphs.space_advance.x : 0);
}

// Sets the ellipsis off from the word it follows.
void TextSystemFallback::_append_ellipsis_space(ShapedTextDataFallback *in_sd, const EllipsisGlyphs &in_glyphs) const {
	Glyph glyph = make_virtual_glyph(in_glyphs.space_font, in_glyphs.font_size, in_glyphs.space_index, in_glyphs.space_advance.x);
	glyph.flags = GRAPHEME_IS_SPACE | GRAPHEME_IS_BREAK_SOFT | GRAPHEME_IS_VIRTUAL;
	in_sd->overrun_trim_data.ellipsis_glyph_buf.append(glyph);
}

void TextSystemFallback::_append_ellipsis_dots(ShapedTextDataFallback *in_sd, const EllipsisGlyphs &in_glyphs) const {
	Glyph glyph = make_virtual_glyph(in_glyphs.dot_font, in_glyphs.font_size, in_glyphs.dot_index, in_glyphs.dot_advance.x);
	glyph.repeat = in_glyphs.dot_repeat;
	glyph.flags = GRAPHEME_IS_PUNCTUATION | GRAPHEME_IS_VIRTUAL;
	in_sd->overrun_trim_data.ellipsis_glyph_buf.append(glyph);
}

// Finds where the line ends and stores what to draw after it.
void TextSystemFallback::_trim_line(ShapedTextDataFallback *in_sd, const TrimRequest &in_request) {
	const EllipsisGlyphs ellipsis = _choose_ellipsis(in_sd, in_request);
	const bool forced = in_request.forces_ellipsis();

	TrimSearch search(in_request.max_width, in_request.add_ellipsis, forced, in_request.per_word);
	search.ellipsis_width = _measure_ellipsis(in_sd, ellipsis, in_request);
	search.width = in_sd->width;
	search.ellipsis_pos = forced ? 0 : -1;
	if (forced && search.width + search.ellipsis_width <= in_request.max_width) {
		search.trim_pos = -1;
		search.ellipsis_pos = in_sd->glyphs.size();
	} else {
		search.run(in_sd->glyphs);
	}

	TrimData &trim = in_sd->overrun_trim_data;
	trim.trim_pos = search.trim_pos;
	trim.ellipsis_pos = search.ellipsis_pos;
	if (search.trim_pos == 0 && forced && in_request.add_ellipsis) {
		trim.ellipsis_pos = 0;
	}
	if (!(search.trim_pos >= 0 && in_sd->width > in_request.max_width) && !forced) {
		return;
	}
	if (in_request.add_ellipsis && (search.ellipsis_pos > 0 || forced)) {
		if (in_request.per_word && search.ellipsis_pos > 0) {
			_append_ellipsis_space(in_sd, ellipsis);
		}
		if (ellipsis.dot_index != 0) {
			_append_ellipsis_dots(in_sd, ellipsis);
		}
	}
	in_sd->text_trimmed = true;
	in_sd->width_trimmed = search.width + ((search.ellipsis_pos != -1) ? search.ellipsis_width : 0);
}

void TextSystemFallback::_shaped_text_overrun_trim_to_width(const RID &in_shaped_line, double in_width_arg, BitField<TextSystem::TextOverrunFlag> in_trim_flags) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped_line);
	RETURN_IF_NULL_MSG(sd, "ShapedTextDataFallback invalid.");

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		_shaped_text_shape(in_shaped_line);
	}

	sd->text_trimmed = false;
	sd->overrun_trim_data.ellipsis_glyph_buf.clear();

	const TrimRequest request = {
		in_width_arg,
		in_trim_flags.has_flag(OVERRUN_ADD_ELLIPSIS),
		in_trim_flags.has_flag(OVERRUN_TRIM_WORD_ONLY),
		in_trim_flags.has_flag(OVERRUN_ENFORCE_ELLIPSIS),
		in_trim_flags.has_flag(OVERRUN_SHORT_STRING_ELLIPSIS),
	};
	const bool trims = (in_trim_flags & OVERRUN_TRIM) != OVERRUN_NO_TRIM;
	const bool overruns = sd->width > in_width_arg || request.enforce_ellipsis;
	if (!trims || !overruns || sd->glyphs.is_empty() || in_width_arg <= 0) {
		sd->overrun_trim_data.trim_pos = -1;
		sd->overrun_trim_data.ellipsis_pos = -1;
		return;
	}
	if (in_trim_flags.has_flag(OVERRUN_JUSTIFICATION_AWARE) && !sd->fit_width_minimum_reached) {
		return;
	}

	// A substring takes its parent's spans to choose fonts from.
	if (sd->parent != RID()) {
		const ShapedTextDataFallback *parent = shaped_owner.get_or_null(sd->parent);
		RETURN_IF(!parent || !parent->valid.is_set());
		sd->spans = parent->spans;
	}
	if (!sd->spans.is_empty()) {
		_trim_line(sd, request);
	}
}

int64_t TextSystemFallback::_shaped_text_get_trim_pos(const RID &in_shaped) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL_MSG(sd, -1, "ShapedTextDataFallback invalid.");

	MutexLock lock(sd->mutex);
	return sd->overrun_trim_data.trim_pos;
}

int64_t TextSystemFallback::_shaped_text_get_ellipsis_pos(const RID &in_shaped) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL_MSG(sd, -1, "ShapedTextDataFallback invalid.");

	MutexLock lock(sd->mutex);
	return sd->overrun_trim_data.ellipsis_pos;
}

const Glyph *TextSystemFallback::_shaped_text_get_ellipsis_glyphs(const RID &in_shaped) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL_MSG(sd, nullptr, "ShapedTextDataFallback invalid.");

	MutexLock lock(sd->mutex);
	return sd->overrun_trim_data.ellipsis_glyph_buf.ptr();
}

int64_t TextSystemFallback::_shaped_text_get_ellipsis_glyph_count(const RID &in_shaped) const {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL_MSG(sd, 0, "ShapedTextDataFallback invalid.");

	MutexLock lock(sd->mutex);
	return sd->overrun_trim_data.ellipsis_glyph_buf.size();
}

// Characters that take no room. Preserving controls keeps the joiners visible.
static bool is_zero_width(uint32_t in_char, bool in_preserve_control) {
	if (in_preserve_control) {
		return in_char == 0x200B || in_char == 0xFEFF;
	}
	return (in_char >= 0x200B && in_char <= 0x200D) || in_char == 0x2060 || in_char == 0xFEFF;
}

// No spacing is added after the last visible character of the text.
int TextSystemFallback::_spacing_end(const ShapedTextDataFallback *in_sd, int in_span) const {
	int end = in_sd->end - 1;
	if (in_span != in_sd->spans.size() - 1) {
		return end;
	}
	const ShapedTextDataFallback::Span &span = in_sd->spans[in_span];
	for (int i = span.end - 1; i >= span.start; i--) {
		end = i;
		const uint32_t c = (int32_t)in_sd->text[i - in_sd->start];
		if (!is_control(c) && !is_zero_width(c, in_sd->preserve_control)) {
			break;
		}
	}
	return end;
}

// The span's first font with the character, else the previous one, else a system font.
RID TextSystemFallback::_pick_font(const ShapedTextDataFallback *in_sd, const Glyph &in_glyph, const RID &in_previous) {
	const ShapedTextDataFallback::Span &span = in_sd->spans[in_glyph.span_index];
	for (int i = 0; i < span.fonts.size(); i++) {
		if (_font_has_char(span.fonts[i], in_glyph.index)) {
			return span.fonts[i];
		}
	}
	if (in_previous.is_valid() && _font_has_char(in_previous, in_glyph.index)) {
		return in_previous;
	}
	if (!OS::get_singleton()->has_feature("system_fonts") || span.fonts.is_empty()) {
		return RID();
	}
	const RID first = span.fonts[0];
	if (!_font_is_allow_system_fallback(first)) {
		return RID();
	}
	return _find_sys_font_for_text(first, String(), span.language, in_sd->text.substr(in_glyph.start, 1));
}

// Makes the line tall enough for a glyph drawn with its font.
void TextSystemFallback::_grow_for_font_glyph(ShapedTextDataFallback *in_sd, const Glyph &in_glyph) const {
	if (in_sd->orientation == ORIENTATION_HORIZONTAL) {
		in_sd->ascent = MAX(in_sd->ascent, _font_get_ascent(in_glyph.font_rid, in_glyph.font_size) + _font_get_spacing(in_glyph.font_rid, SPACING_TOP));
		in_sd->descent = MAX(in_sd->descent, _font_get_descent(in_glyph.font_rid, in_glyph.font_size) + _font_get_spacing(in_glyph.font_rid, SPACING_BOTTOM));
	} else {
		const double half = Math::round(_font_get_glyph_advance(in_glyph.font_rid, in_glyph.font_size, in_glyph.index).x * 0.5);
		in_sd->ascent = MAX(in_sd->ascent, half);
		in_sd->descent = MAX(in_sd->descent, half);
	}
}

// Makes the line tall enough for the box that shows a missing character.
void TextSystemFallback::_grow_for_hex_box(ShapedTextDataFallback *in_sd, const Glyph &in_glyph) const {
	const Vector2 box = get_hex_code_box_size(in_glyph.font_size, in_glyph.index);
	if (in_sd->orientation == ORIENTATION_HORIZONTAL) {
		in_sd->ascent = MAX(in_sd->ascent, box.y * 0.85);
		in_sd->descent = MAX(in_sd->descent, box.y * 0.15);
	} else {
		in_sd->ascent = MAX(in_sd->ascent, Math::round(box.x * 0.5));
		in_sd->descent = MAX(in_sd->descent, Math::round(box.x * 0.5));
	}
}

void TextSystemFallback::_grow_line_height(ShapedTextDataFallback *in_sd, const Glyph &in_glyph) const {
	if (in_glyph.font_rid.is_valid()) {
		_grow_for_font_glyph(in_sd, in_glyph);
	} else if (in_sd->preserve_invalid || (in_sd->preserve_control && is_control(in_glyph.index))) {
		_grow_for_hex_box(in_sd, in_glyph);
	}
}

// Reads the advance and offsets of a glyph along the line's direction.
void TextSystemFallback::_set_glyph_metrics(ShapedTextDataFallback *in_sd, Glyph &io_glyph) const {
	const RID &font = io_glyph.font_rid;
	const Vector2 advance = _font_get_glyph_advance(font, io_glyph.font_size, io_glyph.index);
	const double baseline = _font_get_baseline_offset(font) * (double)(_font_get_ascent(font, io_glyph.font_size) + _font_get_descent(font, io_glyph.font_size));
	if (in_sd->orientation == ORIENTATION_HORIZONTAL) {
		io_glyph.advance = advance.x;
		io_glyph.x_off = 0;
		io_glyph.y_off = baseline;
	} else {
		io_glyph.advance = advance.y;
		io_glyph.x_off = -Math::round(advance.x * 0.5) + baseline;
		io_glyph.y_off = _font_get_ascent(font, io_glyph.font_size);
	}
	_grow_for_font_glyph(in_sd, io_glyph);
}

// Kerning belongs to the advance of the glyph before the pair.
void TextSystemFallback::_kern_previous(ShapedTextDataFallback *in_sd, const Glyph &in_glyph) const {
	if (in_sd->glyphs.is_empty()) {
		return;
	}
	Glyph &previous = in_sd->glyphs.write[in_sd->glyphs.size() - 1];
	if (previous.font_rid != in_glyph.font_rid || previous.font_size != in_glyph.font_size) {
		return;
	}
	const Vector2 kerning = _font_get_kerning(in_glyph.font_rid, in_glyph.font_size, Vector2i(previous.index, in_glyph.index));
	previous.advance += in_sd->orientation == ORIENTATION_HORIZONTAL ? kerning.x : kerning.y;
}

void TextSystemFallback::_place_font_glyph(ShapedTextDataFallback *in_sd, Glyph &io_glyph, const SpanRun &in_run) const {
	const RID &font = io_glyph.font_rid;
	const double scale = _font_get_scale(font, io_glyph.font_size);
	const SubpixelPositioning mode = _font_get_subpixel_positioning(font);
	const bool subpixel = scale != 1.0 || mode == SUBPIXEL_POSITIONING_ONE_HALF || mode == SUBPIXEL_POSITIONING_ONE_QUARTER || (mode == SUBPIXEL_POSITIONING_AUTO && io_glyph.font_size <= SUBPIXEL_POSITIONING_ONE_HALF_MAX_SIZE);
	const char32_t c = in_sd->text[io_glyph.start - in_sd->start];
	if (c != 0 && !is_linebreak(c)) {
		_set_glyph_metrics(in_sd, io_glyph);
	}
	if (in_run.zero_width) {
		io_glyph.advance = 0.0;
	}
	if (io_glyph.start < in_run.spacing_end && !Math::is_zero_approx(io_glyph.advance)) {
		const SpacingType spacing = is_whitespace(c) ? SPACING_SPACE : SPACING_GLYPH;
		io_glyph.advance += in_sd->extra_spacing[spacing] + _font_get_spacing(font, spacing);
	}
	in_sd->upos = MAX(in_sd->upos, _font_get_underline_position(font, io_glyph.font_size));
	in_sd->uthk = MAX(in_sd->uthk, _font_get_underline_thickness(font, io_glyph.font_size));
	_kern_previous(in_sd, io_glyph);
	if (in_sd->orientation == ORIENTATION_HORIZONTAL && !subpixel) {
		io_glyph.advance = Math::round(io_glyph.advance);
	}
}

// Appends the glyph of one character. This shaper has no ligatures or reordering.
void TextSystemFallback::_shape_character(ShapedTextDataFallback *in_sd, int in_position, SpanRun &io_run) {
	Glyph glyph;
	glyph.span_index = io_run.span;
	glyph.start = in_position;
	glyph.end = in_position + 1;
	glyph.count = 1;
	glyph.font_size = in_sd->spans[io_run.span].font_size;
	glyph.index = (int32_t)in_sd->text[in_position - in_sd->start]; // Use codepoint.
	io_run.zero_width = is_zero_width(glyph.index, in_sd->preserve_control);
	if (glyph.index == 0x0009 || glyph.index == 0x000b || io_run.zero_width || (!in_sd->preserve_control && is_control(glyph.index))) {
		glyph.index = 0x0020;
	}
	glyph.font_rid = _pick_font(in_sd, glyph, io_run.previous_font);
	io_run.previous_font = glyph.font_rid;

	if (glyph.font_rid.is_valid()) {
		_place_font_glyph(in_sd, glyph, io_run);
	} else if (in_sd->preserve_invalid || (in_sd->preserve_control && is_control(glyph.index))) {
		const Vector2 box = get_hex_code_box_size(glyph.font_size, glyph.index);
		glyph.advance = in_sd->orientation == ORIENTATION_HORIZONTAL ? box.x : box.y;
		_grow_for_hex_box(in_sd, glyph);
	}
	if (io_run.zero_width) {
		glyph.index = 0;
		glyph.advance = 0.0;
	}
	in_sd->width += glyph.advance;
	in_sd->glyphs.push_back(glyph);
}

// Puts an inline object at the pen and returns the room it takes.
double TextSystemFallback::_place_object(ShapedTextDataFallback *in_sd, ShapedTextDataFallback::EmbeddedObject &io_object) const {
	const int axis = in_sd->orientation == ORIENTATION_HORIZONTAL ? 0 : 1;
	io_object.rect.position[axis] = in_sd->width;
	in_sd->width += io_object.rect.size[axis];
	return io_object.rect.size[axis];
}

void TextSystemFallback::_append_object_glyph(ShapedTextDataFallback *in_sd, int in_span) const {
	const ShapedTextDataFallback::Span &span = in_sd->spans[in_span];
	Glyph glyph;
	glyph.span_index = in_span;
	glyph.start = span.start;
	glyph.end = span.end;
	glyph.count = 1;
	glyph.index = 0;
	glyph.flags = GRAPHEME_IS_VALID | GRAPHEME_IS_EMBEDDED_OBJECT;
	glyph.advance = _place_object(in_sd, in_sd->objects[span.embedded_key]);
	in_sd->glyphs.push_back(glyph);
}

bool TextSystemFallback::_shaped_text_shape(const RID &in_shaped) {
	ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	if (sd->valid.is_set()) {
		return true;
	}
	if (sd->parent != RID()) {
		full_copy(sd);
	}

	sd->justification_ops_valid = false;
	sd->line_breaks_valid = false;
	sd->ascent = 0.0;
	sd->descent = 0.0;
	sd->width = 0.0;
	sd->glyphs.clear();
	sd->runs.clear();
	sd->runs_dirty = true;
	if (sd->text.is_empty()) {
		sd->valid.set();
		return true;
	}

	for (int i = 0; i < sd->spans.size(); i++) {
		const ShapedTextDataFallback::Span &span = sd->spans[i];
		if (span.embedded_key != Variant()) {
			_append_object_glyph(sd, i);
			continue;
		}
		SpanRun run;
		run.span = i;
		run.spacing_end = _spacing_end(sd, i);
		for (int j = span.start; j < span.end; j++) {
			_shape_character(sd, j, run);
		}
	}
	_realign(sd);

	sd->valid.set();
	return true;
}

bool TextSystemFallback::_shaped_text_is_ready(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	return sd->valid.is_set();
}

const Glyph *TextSystemFallback::_shaped_text_get_glyphs(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, nullptr);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	return sd->glyphs.ptr();
}

int64_t TextSystemFallback::_shaped_text_get_glyph_count(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	return sd->glyphs.size();
}

const Glyph *TextSystemFallback::_shaped_text_sort_logical(const RID &in_shaped) {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, nullptr);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		_shaped_text_shape(in_shaped);
	}

	return sd->glyphs.ptr(); // Already in the logical order, return as is.
}

Vector2i TextSystemFallback::_shaped_text_get_range(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Vector2i());

	MutexLock lock(sd->mutex);
	return Vector2(sd->start, sd->end);
}

Array TextSystemFallback::_shaped_text_get_objects(const RID &in_shaped) const {
	Array ret;
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, ret);

	MutexLock lock(sd->mutex);
	for (const KeyValue<Variant, ShapedTextDataFallback::EmbeddedObject> &E : sd->objects) {
		ret.push_back(E.key);
	}

	return ret;
}

Rect2 TextSystemFallback::_shaped_text_get_object_rect(const RID &in_shaped, const Variant &in_key) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Rect2());

	MutexLock lock(sd->mutex);
	RETURN_VALUE_IF(!sd->objects.has(in_key), Rect2());
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	return sd->objects[in_key].rect;
}

Vector2i TextSystemFallback::_shaped_text_get_object_range(const RID &in_shaped, const Variant &in_key) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Vector2i());

	MutexLock lock(sd->mutex);
	RETURN_VALUE_IF(!sd->objects.has(in_key), Vector2i());
	return Vector2i(sd->objects[in_key].start, sd->objects[in_key].end);
}

int64_t TextSystemFallback::_shaped_text_get_object_glyph(const RID &in_shaped, const Variant &in_key) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, -1);

	MutexLock lock(sd->mutex);
	RETURN_VALUE_IF(!sd->objects.has(in_key), -1);
	const ShapedTextDataFallback::EmbeddedObject &obj = sd->objects[in_key];
	int sd_size = sd->glyphs.size();
	const Glyph *sd_glyphs = sd->glyphs.ptr();
	for (int i = 0; i < sd_size; i++) {
		if (obj.start == sd_glyphs[i].start) {
			return i;
		}
	}
	return -1;
}

Size2 TextSystemFallback::_shaped_text_get_size(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Size2());

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->orientation == TextSystem::ORIENTATION_HORIZONTAL) {
		return Size2(sd->width, sd->ascent + sd->descent + sd->extra_spacing[SPACING_TOP] + sd->extra_spacing[SPACING_BOTTOM]).ceil();
	} else {
		return Size2(sd->ascent + sd->descent + sd->extra_spacing[SPACING_TOP] + sd->extra_spacing[SPACING_BOTTOM], sd->width).ceil();
	}
}

double TextSystemFallback::_shaped_text_get_ascent(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	return sd->ascent + sd->extra_spacing[SPACING_TOP];
}

double TextSystemFallback::_shaped_text_get_descent(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	return sd->descent + sd->extra_spacing[SPACING_BOTTOM];
}

double TextSystemFallback::_shaped_text_get_width(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}
	return Math::ceil(sd->width);
}

double TextSystemFallback::_shaped_text_get_underline_position(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}

	return sd->upos;
}

double TextSystemFallback::_shaped_text_get_underline_thickness(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}

	return sd->uthk;
}

PackedInt32Array TextSystemFallback::_shaped_text_get_character_breaks(const RID &in_shaped) const {
	const ShapedTextDataFallback *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, PackedInt32Array());

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemFallback *>(this)->_shaped_text_shape(in_shaped);
	}

	PackedInt32Array ret;
	int size = sd->end - sd->start;
	if (size > 0) {
		ret.resize(size);
		for (int i = 0; i < size; i++) {
			ret.write[i] = i + 1 + sd->start;
		}
	}
	return ret;
}

String TextSystemFallback::_string_to_upper(const String &in_string_arg, const String &in_language) const {
	return in_string_arg.to_upper();
}

String TextSystemFallback::_string_to_lower(const String &in_string_arg, const String &in_language) const {
	return in_string_arg.to_lower();
}

String TextSystemFallback::_string_to_title(const String &in_string_arg, const String &in_language) const {
	return in_string_arg.capitalize();
}

static bool is_word_separator(char32_t in_char) {
	return is_whitespace(in_char) || (is_punct(in_char) && in_char != 0x005F) || is_underscore(in_char) || in_char == '\t' || in_char == 0xfffc;
}

static void append_range(int in_from, int in_to, PackedInt32Array &io_ranges) {
	io_ranges.push_back(in_from);
	io_ranges.push_back(in_to);
}

// Ends a full line before the spaces at its last break. Returns where the next line starts.
static int cut_at_break(const String &in_text, const Vector2i &in_line, PackedInt32Array &io_ranges) {
	int end = in_line.y;
	while (end > in_line.x && is_whitespace(in_text[end - 1])) {
		end--;
	}
	if (end != in_line.x) {
		append_range(in_line.x, end, io_ranges);
	}
	int next = in_line.y;
	while (next < in_text.length() && is_whitespace(in_text[next])) {
		next++;
	}
	return next;
}

static PackedInt32Array wrap_by_length(const String &in_text, int64_t in_limit) {
	PackedInt32Array ranges;
	int line_start = 0;
	int last_break = -1;
	int line_length = 0;
	for (int i = 0; i < in_text.length(); i++) {
		const char32_t c = in_text[i];
		if (is_linebreak(c)) {
			if (line_length > 0) {
				append_range(line_start, i, ranges);
			}
			line_start = i;
			line_length = 0;
			last_break = -1;
			continue;
		}
		if (is_word_separator(c)) {
			last_break = i;
		}
		if (line_length == in_limit) {
			if (last_break == -1) {
				append_range(line_start, i, ranges);
				line_start = i;
				line_length = 0;
			} else {
				line_start = cut_at_break(in_text, Vector2i(line_start, last_break), ranges);
				line_length = MAX(i - line_start, 0);
				i = MAX(i, line_start);
			}
			last_break = -1;
		}
		line_length++;
	}
	if (line_length > 0) {
		append_range(line_start, in_text.length(), ranges);
	}
	return ranges;
}

static PackedInt32Array split_words(const String &in_text) {
	PackedInt32Array ranges;
	int word_start = 0; // -1 between words.
	for (int i = 0; i < in_text.length(); i++) {
		const char32_t c = in_text[i];
		if (!is_linebreak(c) && !is_word_separator(c)) {
			word_start = word_start == -1 ? i : word_start;
			continue;
		}
		if (word_start != -1 && i > word_start) {
			append_range(word_start, i, ranges);
		}
		word_start = -1;
	}
	if (word_start != -1 && in_text.length() > word_start) {
		append_range(word_start, in_text.length(), ranges);
	}
	return ranges;
}

PackedInt32Array TextSystemFallback::_string_get_word_breaks(const String &in_string_arg, const String &in_language, int64_t in_chars_per_line) const {
	return in_chars_per_line > 0 ? wrap_by_length(in_string_arg, in_chars_per_line) : split_words(in_string_arg);
}

void TextSystemFallback::_update_settings() {
	lcd_subpixel_layout.set((TextSystem::FontLCDSubpixelLayout)(int)GET_PROJECT_SETTING("gui/theme/lcd_subpixel_layout"));
}

TextSystemFallback::TextSystemFallback() {
	_insert_feature_sets();
	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &TextSystemFallback::_update_settings));
}

void TextSystemFallback::_font_clear_system_fallback_cache() {
	for (const KeyValue<SystemFontKey, SystemFontCache> &E : system_fonts) {
		const Vector<SystemFontCacheRec> &sysf_cache = E.value.var;
		for (const SystemFontCacheRec &F : sysf_cache) {
			_free_rid(F.rid);
		}
	}
	system_fonts.clear();
	system_font_data.clear();
}

void TextSystemFallback::_cleanup() {
	font_clear_system_fallback_cache();
}

TextSystemFallback::~TextSystemFallback() {
#ifdef MODULE_FREETYPE_ENABLED
	if (ft_library != nullptr) {
		FT_Done_FreeType(ft_library);
	}
#endif
}
