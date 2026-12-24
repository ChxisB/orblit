/**************************************************************************/
/*  system_font_cache.h                                                   */

#pragma once

#include "core/containers/hashfuncs.h"
#include "systems/text/text_system.h"

// The bookkeeping both text systems keep for fonts borrowed from the operating
// system when the chosen font lacks a character.

// The style a system font is matched against.
struct SystemFontRequest {
	String name;
	int weight = 400;
	int stretch = 100;
	bool italic = false;
	Dictionary variation;
	int64_t weight_tag = 0;
	int64_t width_tag = 0;
	int64_t italic_tag = 0;
};

// One font file the system offered for a request.
struct SystemFontFace {
	String path;
	bool italic = false;
	int weight = 400;
	int stretch = 100;
};

// What a system font was loaded with. Requests with equal keys share the loaded
// faces. The rendering settings are copied from the font that asked, so that
// borrowed characters look like the text around them.
struct SystemFontKey {
	// The file and the style that was asked of it.
	String font_name;
	bool italic = false;
	int weight = 400;
	int stretch = 100;

	// How glyphs are rasterized.
	TextSystem::FontAntialiasing antialiasing = TextSystem::FONT_ANTIALIASING_GRAY;
	TextSystem::Hinting hinting = TextSystem::HINTING_LIGHT;
	TextSystem::SubpixelPositioning subpixel_positioning = TextSystem::SUBPIXEL_POSITIONING_AUTO;
	bool keep_rounding_remainders = true;
	bool disable_embedded_bitmaps = true;
	bool force_autohinter = false;
	bool mipmaps = false;
	bool msdf = false;
	int msdf_range = 14;
	int msdf_source_size = 48;
	int fixed_size = 0;

	// How the outlines and their layout are altered.
	Dictionary variation_coordinates;
	double embolden = 0.0;
	Transform2D transform;
	int extra_spacing[TextSystem::SPACING_MAX] = {};
	double baseline_offset = 0.0;

	// The backend is the text system that owns the asking font. Its getters are
	// called directly, without the virtual calls of the public interface.
	template <class Backend>
	SystemFontKey(const SystemFontFace &in_face, const RID &in_base_font, const Backend &in_backend) :
			font_name(in_face.path), italic(in_face.italic), weight(in_face.weight), stretch(in_face.stretch) {
		antialiasing = in_backend._font_get_antialiasing(in_base_font);
		hinting = in_backend._font_get_hinting(in_base_font);
		subpixel_positioning = in_backend._font_get_subpixel_positioning(in_base_font);
		keep_rounding_remainders = in_backend._font_get_keep_rounding_remainders(in_base_font);
		disable_embedded_bitmaps = in_backend._font_get_disable_embedded_bitmaps(in_base_font);
		force_autohinter = in_backend._font_is_force_autohinter(in_base_font);
		mipmaps = in_backend._font_get_generate_mipmaps(in_base_font);
		msdf = in_backend._font_is_multichannel_signed_distance_field(in_base_font);
		msdf_range = in_backend._font_get_msdf_pixel_range(in_base_font);
		msdf_source_size = in_backend._font_get_msdf_size(in_base_font);
		fixed_size = in_backend._font_get_fixed_size(in_base_font);
		variation_coordinates = in_backend._font_get_variation_coordinates(in_base_font);
		embolden = in_backend._font_get_embolden(in_base_font);
		transform = in_backend._font_get_transform(in_base_font);
		for (int i = 0; i < TextSystem::SPACING_MAX; i++) {
			extra_spacing[i] = in_backend._font_get_spacing(in_base_font, TextSystem::SpacingType(i));
		}
		baseline_offset = in_backend._font_get_baseline_offset(in_base_font);
	}

	bool operator==(const SystemFontKey &in_other) const {
		return _same_face(in_other) && _same_rasterizing(in_other) && _same_shaping(in_other);
	}

	[[nodiscard]] uint32_t hash() const {
		uint32_t result = font_name.hash();
		result = hash_murmur3_one_32(variation_coordinates.hash(), result);
		for (const int value : { weight, stretch, msdf_range, msdf_source_size, fixed_size }) {
			result = hash_murmur3_one_32(value, result);
		}
		for (const int spacing : extra_spacing) {
			result = hash_murmur3_one_32(spacing, result);
		}
		for (const real_t value : { transform[0].x, transform[0].y, transform[1].x, transform[1].y }) {
			result = hash_murmur3_one_real(value, result);
		}
		result = hash_murmur3_one_double(embolden, result);
		result = hash_murmur3_one_double(baseline_offset, result);
		const int flags = int(mipmaps) | (int(msdf) << 1) | (int(italic) << 2) | (int(force_autohinter) << 3) | (int(hinting) << 4) | (int(subpixel_positioning) << 8) | (int(antialiasing) << 12) | (int(disable_embedded_bitmaps) << 14) | (int(keep_rounding_remainders) << 15);
		return hash_fmix32(hash_murmur3_one_32(flags, result));
	}

private:
	bool _same_face(const SystemFontKey &in_other) const {
		return font_name == in_other.font_name && italic == in_other.italic && weight == in_other.weight && stretch == in_other.stretch;
	}

	bool _same_rasterizing(const SystemFontKey &in_other) const {
		return antialiasing == in_other.antialiasing && hinting == in_other.hinting && subpixel_positioning == in_other.subpixel_positioning &&
				keep_rounding_remainders == in_other.keep_rounding_remainders && disable_embedded_bitmaps == in_other.disable_embedded_bitmaps &&
				force_autohinter == in_other.force_autohinter && mipmaps == in_other.mipmaps && msdf == in_other.msdf &&
				msdf_range == in_other.msdf_range && msdf_source_size == in_other.msdf_source_size && fixed_size == in_other.fixed_size;
	}

	bool _same_shaping(const SystemFontKey &in_other) const {
		for (int i = 0; i < TextSystem::SPACING_MAX; i++) {
			if (extra_spacing[i] != in_other.extra_spacing[i]) {
				return false;
			}
		}
		return variation_coordinates == in_other.variation_coordinates && embolden == in_other.embolden &&
				transform == in_other.transform && baseline_offset == in_other.baseline_offset;
	}
};

struct SystemFontKeyHasher {
	static uint32_t hash(const SystemFontKey &in_key) {
		return in_key.hash();
	}
};

struct SystemFontCacheRec {
	RID rid;
	int index = 0;
};

// The faces loaded so far for one key. A font collection is complete once
// all of its faces are here.
struct SystemFontCache {
	Vector<SystemFontCacheRec> var;
	int max_var = 0;
};
