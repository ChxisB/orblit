/**************************************************************************/
/*  text_system_extension.cpp                                             */

#include "text_system_extension.h"

#include "core/object/class_registry.h" // IWYU pragma: keep. `ORBLIT_VIRTUAL_BIND` macro.

void TextSystemExtension::register_members() {
	ORBLIT_VIRTUAL_BIND(_has_feature, "feature");
	ORBLIT_VIRTUAL_BIND(_get_name);
	ORBLIT_VIRTUAL_BIND(_get_short_name);
	ORBLIT_VIRTUAL_BIND(_get_features);

	ORBLIT_VIRTUAL_BIND(_free_rid, "rid");
	ORBLIT_VIRTUAL_BIND(_has, "rid");
	ORBLIT_VIRTUAL_BIND(_load_support_data, "filename");

	ORBLIT_VIRTUAL_BIND(_get_support_data_filename);
	ORBLIT_VIRTUAL_BIND(_get_support_data_info);
	ORBLIT_VIRTUAL_BIND(_save_support_data, "filename");
	ORBLIT_VIRTUAL_BIND(_get_support_data);
	ORBLIT_VIRTUAL_BIND(_is_locale_using_support_data, "locale");

	ORBLIT_VIRTUAL_BIND(_is_locale_right_to_left, "locale");

	ORBLIT_VIRTUAL_BIND(_name_to_tag, "name");
	ORBLIT_VIRTUAL_BIND(_tag_to_name, "tag");

	/* Font interface */

	ORBLIT_VIRTUAL_BIND(_create_font);
	ORBLIT_VIRTUAL_BIND(_create_font_linked_variation, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_data, "font_rid", "data");
	ORBLIT_VIRTUAL_BIND(_font_set_data_ptr, "font_rid", "data_ptr", "data_size");

	ORBLIT_VIRTUAL_BIND(_font_set_face_index, "font_rid", "face_index");
	ORBLIT_VIRTUAL_BIND(_font_get_face_index, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_get_face_count, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_style, "font_rid", "style");
	ORBLIT_VIRTUAL_BIND(_font_get_style, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_name, "font_rid", "name");
	ORBLIT_VIRTUAL_BIND(_font_get_name, "font_rid");
	ORBLIT_VIRTUAL_BIND(_font_get_ot_name_strings, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_style_name, "font_rid", "name_style");
	ORBLIT_VIRTUAL_BIND(_font_get_style_name, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_weight, "font_rid", "weight");
	ORBLIT_VIRTUAL_BIND(_font_get_weight, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_stretch, "font_rid", "stretch");
	ORBLIT_VIRTUAL_BIND(_font_get_stretch, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_antialiasing, "font_rid", "antialiasing");
	ORBLIT_VIRTUAL_BIND(_font_get_antialiasing, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_disable_embedded_bitmaps, "font_rid", "disable_embedded_bitmaps");
	ORBLIT_VIRTUAL_BIND(_font_get_disable_embedded_bitmaps, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_generate_mipmaps, "font_rid", "generate_mipmaps");
	ORBLIT_VIRTUAL_BIND(_font_get_generate_mipmaps, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_multichannel_signed_distance_field, "font_rid", "msdf");
	ORBLIT_VIRTUAL_BIND(_font_is_multichannel_signed_distance_field, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_msdf_pixel_range, "font_rid", "msdf_pixel_range");
	ORBLIT_VIRTUAL_BIND(_font_get_msdf_pixel_range, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_msdf_size, "font_rid", "msdf_size");
	ORBLIT_VIRTUAL_BIND(_font_get_msdf_size, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_fixed_size, "font_rid", "fixed_size");
	ORBLIT_VIRTUAL_BIND(_font_get_fixed_size, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_fixed_size_scale_mode, "font_rid", "fixed_size_scale_mode");
	ORBLIT_VIRTUAL_BIND(_font_get_fixed_size_scale_mode, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_allow_system_fallback, "font_rid", "allow_system_fallback");
	ORBLIT_VIRTUAL_BIND(_font_is_allow_system_fallback, "font_rid");
	ORBLIT_VIRTUAL_BIND(_font_clear_system_fallback_cache);

	ORBLIT_VIRTUAL_BIND(_font_set_force_autohinter, "font_rid", "force_autohinter");
	ORBLIT_VIRTUAL_BIND(_font_is_force_autohinter, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_modulate_color_glyphs, "font_rid", "modulate");
	ORBLIT_VIRTUAL_BIND(_font_is_modulate_color_glyphs, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_get_palette_count, "font_rid");
	ORBLIT_VIRTUAL_BIND(_font_get_palette_name, "font_rid", "index");
	ORBLIT_VIRTUAL_BIND(_font_get_palette_colors, "font_rid", "index");
	ORBLIT_VIRTUAL_BIND(_font_set_palette_custom_colors, "font_rid", "colors");
	ORBLIT_VIRTUAL_BIND(_font_get_palette_custom_colors, "font_rid");
	ORBLIT_VIRTUAL_BIND(_font_get_used_palette, "font_rid");
	ORBLIT_VIRTUAL_BIND(_font_set_used_palette, "font_rid", "index");

	ORBLIT_VIRTUAL_BIND(_font_set_hinting, "font_rid", "hinting");
	ORBLIT_VIRTUAL_BIND(_font_get_hinting, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_subpixel_positioning, "font_rid", "subpixel_positioning");
	ORBLIT_VIRTUAL_BIND(_font_get_subpixel_positioning, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_keep_rounding_remainders, "font_rid", "keep_rounding_remainders");
	ORBLIT_VIRTUAL_BIND(_font_get_keep_rounding_remainders, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_embolden, "font_rid", "strength");
	ORBLIT_VIRTUAL_BIND(_font_get_embolden, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_spacing, "font_rid", "spacing", "value");
	ORBLIT_VIRTUAL_BIND(_font_get_spacing, "font_rid", "spacing");

	ORBLIT_VIRTUAL_BIND(_font_set_baseline_offset, "font_rid", "baseline_offset");
	ORBLIT_VIRTUAL_BIND(_font_get_baseline_offset, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_transform, "font_rid", "transform");
	ORBLIT_VIRTUAL_BIND(_font_get_transform, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_variation_coordinates, "font_rid", "variation_coordinates");
	ORBLIT_VIRTUAL_BIND(_font_get_variation_coordinates, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_get_size_cache_list, "font_rid");
	ORBLIT_VIRTUAL_BIND(_font_clear_size_cache, "font_rid");
	ORBLIT_VIRTUAL_BIND(_font_remove_size_cache, "font_rid", "size");
	ORBLIT_VIRTUAL_BIND(_font_get_size_cache_info, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_ascent, "font_rid", "size", "ascent");
	ORBLIT_VIRTUAL_BIND(_font_get_ascent, "font_rid", "size");

	ORBLIT_VIRTUAL_BIND(_font_set_descent, "font_rid", "size", "descent");
	ORBLIT_VIRTUAL_BIND(_font_get_descent, "font_rid", "size");

	ORBLIT_VIRTUAL_BIND(_font_set_underline_position, "font_rid", "size", "underline_position");
	ORBLIT_VIRTUAL_BIND(_font_get_underline_position, "font_rid", "size");

	ORBLIT_VIRTUAL_BIND(_font_set_underline_thickness, "font_rid", "size", "underline_thickness");
	ORBLIT_VIRTUAL_BIND(_font_get_underline_thickness, "font_rid", "size");

	ORBLIT_VIRTUAL_BIND(_font_set_scale, "font_rid", "size", "scale");
	ORBLIT_VIRTUAL_BIND(_font_get_scale, "font_rid", "size");

	ORBLIT_VIRTUAL_BIND(_font_get_texture_count, "font_rid", "size");
	ORBLIT_VIRTUAL_BIND(_font_clear_textures, "font_rid", "size");
	ORBLIT_VIRTUAL_BIND(_font_remove_texture, "font_rid", "size", "texture_index");

	ORBLIT_VIRTUAL_BIND(_font_set_texture_image, "font_rid", "size", "texture_index", "image");
	ORBLIT_VIRTUAL_BIND(_font_get_texture_image, "font_rid", "size", "texture_index");

	ORBLIT_VIRTUAL_BIND(_font_set_texture_offsets, "font_rid", "size", "texture_index", "offset");
	ORBLIT_VIRTUAL_BIND(_font_get_texture_offsets, "font_rid", "size", "texture_index");

	ORBLIT_VIRTUAL_BIND(_font_get_glyph_list, "font_rid", "size");
	ORBLIT_VIRTUAL_BIND(_font_clear_glyphs, "font_rid", "size");
	ORBLIT_VIRTUAL_BIND(_font_remove_glyph, "font_rid", "size", "glyph");

	ORBLIT_VIRTUAL_BIND(_font_get_glyph_advance, "font_rid", "size", "glyph");
	ORBLIT_VIRTUAL_BIND(_font_set_glyph_advance, "font_rid", "size", "glyph", "advance");

	ORBLIT_VIRTUAL_BIND(_font_get_glyph_offset, "font_rid", "size", "glyph");
	ORBLIT_VIRTUAL_BIND(_font_set_glyph_offset, "font_rid", "size", "glyph", "offset");

	ORBLIT_VIRTUAL_BIND(_font_get_glyph_size, "font_rid", "size", "glyph");
	ORBLIT_VIRTUAL_BIND(_font_set_glyph_size, "font_rid", "size", "glyph", "gl_size");

	ORBLIT_VIRTUAL_BIND(_font_get_glyph_uv_rect, "font_rid", "size", "glyph");
	ORBLIT_VIRTUAL_BIND(_font_set_glyph_uv_rect, "font_rid", "size", "glyph", "uv_rect");

	ORBLIT_VIRTUAL_BIND(_font_get_glyph_texture_idx, "font_rid", "size", "glyph");
	ORBLIT_VIRTUAL_BIND(_font_set_glyph_texture_idx, "font_rid", "size", "glyph", "texture_idx");

	ORBLIT_VIRTUAL_BIND(_font_get_glyph_texture_rid, "font_rid", "size", "glyph");
	ORBLIT_VIRTUAL_BIND(_font_get_glyph_texture_size, "font_rid", "size", "glyph");

	ORBLIT_VIRTUAL_BIND(_font_get_glyph_contours, "font_rid", "size", "index");

	ORBLIT_VIRTUAL_BIND(_font_get_kerning_list, "font_rid", "size");
	ORBLIT_VIRTUAL_BIND(_font_clear_kerning_map, "font_rid", "size");
	ORBLIT_VIRTUAL_BIND(_font_remove_kerning, "font_rid", "size", "glyph_pair");

	ORBLIT_VIRTUAL_BIND(_font_set_kerning, "font_rid", "size", "glyph_pair", "kerning");
	ORBLIT_VIRTUAL_BIND(_font_get_kerning, "font_rid", "size", "glyph_pair");

	ORBLIT_VIRTUAL_BIND(_font_get_glyph_index, "font_rid", "size", "char", "variation_selector");
	ORBLIT_VIRTUAL_BIND(_font_get_char_from_glyph_index, "font_rid", "size", "glyph_index");

	ORBLIT_VIRTUAL_BIND(_font_has_char, "font_rid", "char");
	ORBLIT_VIRTUAL_BIND(_font_get_supported_chars, "font_rid");
	ORBLIT_VIRTUAL_BIND(_font_get_supported_glyphs, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_render_range, "font_rid", "size", "start", "end");
	ORBLIT_VIRTUAL_BIND(_font_render_glyph, "font_rid", "size", "index");

	ORBLIT_VIRTUAL_BIND(_font_draw_glyph, "font_rid", "canvas", "size", "pos", "index", "color", "oversampling");
	ORBLIT_VIRTUAL_BIND(_font_draw_glyph_outline, "font_rid", "canvas", "size", "outline_size", "pos", "index", "color", "oversampling");

	ORBLIT_VIRTUAL_BIND(_font_is_language_supported, "font_rid", "language");
	ORBLIT_VIRTUAL_BIND(_font_set_language_support_override, "font_rid", "language", "supported");
	ORBLIT_VIRTUAL_BIND(_font_get_language_support_override, "font_rid", "language");
	ORBLIT_VIRTUAL_BIND(_font_remove_language_support_override, "font_rid", "language");
	ORBLIT_VIRTUAL_BIND(_font_get_language_support_overrides, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_is_script_supported, "font_rid", "script");
	ORBLIT_VIRTUAL_BIND(_font_set_script_support_override, "font_rid", "script", "supported");
	ORBLIT_VIRTUAL_BIND(_font_get_script_support_override, "font_rid", "script");
	ORBLIT_VIRTUAL_BIND(_font_remove_script_support_override, "font_rid", "script");
	ORBLIT_VIRTUAL_BIND(_font_get_script_support_overrides, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_set_opentype_feature_overrides, "font_rid", "overrides");
	ORBLIT_VIRTUAL_BIND(_font_get_opentype_feature_overrides, "font_rid");

	ORBLIT_VIRTUAL_BIND(_font_supported_feature_list, "font_rid");
	ORBLIT_VIRTUAL_BIND(_font_supported_variation_list, "font_rid");

	ORBLIT_VIRTUAL_BIND(_reference_oversampling_level, "oversampling");
	ORBLIT_VIRTUAL_BIND(_unreference_oversampling_level, "oversampling");

	ORBLIT_VIRTUAL_BIND(_get_hex_code_box_size, "size", "index");
	ORBLIT_VIRTUAL_BIND(_draw_hex_code_box, "canvas", "size", "pos", "index", "color");

	/* Shaped text buffer interface */

	ORBLIT_VIRTUAL_BIND(_create_shaped_text, "direction", "orientation");

	ORBLIT_VIRTUAL_BIND(_shaped_text_clear, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_duplicate, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_set_direction, "shaped", "direction");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_direction, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_inferred_direction, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_set_bidi_override, "shaped", "override");

	ORBLIT_VIRTUAL_BIND(_shaped_text_set_custom_punctuation, "shaped", "punct");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_custom_punctuation, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_set_custom_ellipsis, "shaped", "char");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_custom_ellipsis, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_set_orientation, "shaped", "orientation");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_orientation, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_set_preserve_invalid, "shaped", "enabled");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_preserve_invalid, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_set_preserve_control, "shaped", "enabled");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_preserve_control, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_set_spacing, "shaped", "spacing", "value");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_spacing, "shaped", "spacing");

	ORBLIT_VIRTUAL_BIND(_shaped_text_add_string, "shaped", "text", "fonts", "size", "opentype_features", "language", "meta");
	ORBLIT_VIRTUAL_BIND(_shaped_text_add_object, "shaped", "key", "size", "inline_align", "length", "baseline");
	ORBLIT_VIRTUAL_BIND(_shaped_text_resize_object, "shaped", "key", "size", "inline_align", "baseline");
	ORBLIT_VIRTUAL_BIND(_shaped_text_has_object, "shaped", "key");
	ORBLIT_VIRTUAL_BIND(_shaped_get_text, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_get_span_count, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_get_span_meta, "shaped", "index");
	ORBLIT_VIRTUAL_BIND(_shaped_get_span_embedded_object, "shaped", "index");
	ORBLIT_VIRTUAL_BIND(_shaped_get_span_text, "shaped", "index");
	ORBLIT_VIRTUAL_BIND(_shaped_get_span_object, "shaped", "index");
	ORBLIT_VIRTUAL_BIND(_shaped_set_span_update_font, "shaped", "index", "fonts", "size", "opentype_features");

	ORBLIT_VIRTUAL_BIND(_shaped_get_run_count, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_get_run_text, "shaped", "index");
	ORBLIT_VIRTUAL_BIND(_shaped_get_run_range, "shaped", "index");
	ORBLIT_VIRTUAL_BIND(_shaped_get_run_glyph_range, "shaped", "index");
	ORBLIT_VIRTUAL_BIND(_shaped_get_run_font_rid, "shaped", "index");
	ORBLIT_VIRTUAL_BIND(_shaped_get_run_font_size, "shaped", "index");
	ORBLIT_VIRTUAL_BIND(_shaped_get_run_language, "shaped", "index");
	ORBLIT_VIRTUAL_BIND(_shaped_get_run_direction, "shaped", "index");
	ORBLIT_VIRTUAL_BIND(_shaped_get_run_object, "shaped", "index");

	ORBLIT_VIRTUAL_BIND(_shaped_text_substr, "shaped", "start", "length");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_parent, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_fit_to_width, "shaped", "width", "justification_flags");
	ORBLIT_VIRTUAL_BIND(_shaped_text_tab_align, "shaped", "tab_stops");

	ORBLIT_VIRTUAL_BIND(_shaped_text_shape, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_update_breaks, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_update_justification_ops, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_is_ready, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_get_glyphs, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_sort_logical, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_glyph_count, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_get_range, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_get_line_breaks_adv, "shaped", "width", "start", "once", "break_flags");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_line_breaks, "shaped", "width", "start", "break_flags");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_word_breaks, "shaped", "grapheme_flags", "skip_grapheme_flags");

	ORBLIT_VIRTUAL_BIND(_shaped_text_get_trim_pos, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_ellipsis_pos, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_ellipsis_glyph_count, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_ellipsis_glyphs, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_overrun_trim_to_width, "shaped", "width", "trim_flags");

	ORBLIT_VIRTUAL_BIND(_shaped_text_get_objects, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_object_rect, "shaped", "key");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_object_range, "shaped", "key");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_object_glyph, "shaped", "key");

	ORBLIT_VIRTUAL_BIND(_shaped_text_get_size, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_ascent, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_descent, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_width, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_underline_position, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_underline_thickness, "shaped");

	ORBLIT_VIRTUAL_BIND(_shaped_text_get_dominant_direction_in_range, "shaped", "start", "end");

	ORBLIT_VIRTUAL_BIND(_shaped_text_get_carets, "shaped", "position", "r_caret");
	ORBLIT_VIRTUAL_BIND(_shaped_text_get_selection, "shaped", "start", "end");

	ORBLIT_VIRTUAL_BIND(_shaped_text_hit_test_grapheme, "shaped", "coord");
	ORBLIT_VIRTUAL_BIND(_shaped_text_hit_test_position, "shaped", "coord");

	ORBLIT_VIRTUAL_BIND(_shaped_text_draw, "shaped", "canvas", "pos", "clip_l", "clip_r", "color", "oversampling");
	ORBLIT_VIRTUAL_BIND(_shaped_text_draw_outline, "shaped", "canvas", "pos", "clip_l", "clip_r", "outline_size", "color", "oversampling");

	ORBLIT_VIRTUAL_BIND(_shaped_text_get_grapheme_bounds, "shaped", "pos");
	ORBLIT_VIRTUAL_BIND(_shaped_text_next_grapheme_pos, "shaped", "pos");
	ORBLIT_VIRTUAL_BIND(_shaped_text_prev_grapheme_pos, "shaped", "pos");

	ORBLIT_VIRTUAL_BIND(_shaped_text_get_character_breaks, "shaped");
	ORBLIT_VIRTUAL_BIND(_shaped_text_next_character_pos, "shaped", "pos");
	ORBLIT_VIRTUAL_BIND(_shaped_text_prev_character_pos, "shaped", "pos");
	ORBLIT_VIRTUAL_BIND(_shaped_text_closest_character_pos, "shaped", "pos");

	ORBLIT_VIRTUAL_BIND(_strip_diacritics, "string");
	ORBLIT_VIRTUAL_BIND(_is_valid_identifier, "string");
	ORBLIT_VIRTUAL_BIND(_is_valid_letter, "unicode");

	ORBLIT_VIRTUAL_BIND(_string_get_word_breaks, "string", "language", "chars_per_line");
	ORBLIT_VIRTUAL_BIND(_string_get_character_breaks, "string", "language");

	ORBLIT_VIRTUAL_BIND(_is_confusable, "string", "dict");
	ORBLIT_VIRTUAL_BIND(_spoof_check, "string");

	ORBLIT_VIRTUAL_BIND(_string_to_upper, "string", "language");
	ORBLIT_VIRTUAL_BIND(_string_to_lower, "string", "language");
	ORBLIT_VIRTUAL_BIND(_string_to_title, "string", "language");

	ORBLIT_VIRTUAL_BIND(_parse_structured_text, "parser_type", "args", "text");

	ORBLIT_VIRTUAL_BIND(_cleanup);
}

bool TextSystemExtension::has_feature(Feature in_feature) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_has_feature, in_feature, ret);
	return ret;
}

String TextSystemExtension::get_name() const {
	String ret = "Unknown";
	ORBLIT_VIRTUAL_CALL(_get_name, ret);
	return ret;
}

String TextSystemExtension::get_short_name() const {
	String ret = "unknown";
	ORBLIT_VIRTUAL_CALL(_get_short_name, ret);
	if (ret == "unknown") {
		// Fall back to a simplified version of the full name if not overridden.
		ret = get_name().to_lower().replace_char(' ', '_');
	}
	return ret;
}

int64_t TextSystemExtension::get_features() const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_features, ret);
	return ret;
}

void TextSystemExtension::free_rid(const RID &in_rid) {
	ORBLIT_VIRTUAL_CALL(_free_rid, in_rid);
}

bool TextSystemExtension::has(const RID &in_rid) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_has, in_rid, ret);
	return ret;
}

bool TextSystemExtension::load_support_data(const String &in_filename) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_load_support_data, in_filename, ret);
	return ret;
}

String TextSystemExtension::get_support_data_filename() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_support_data_filename, ret);
	return ret;
}

String TextSystemExtension::get_support_data_info() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_support_data_info, ret);
	return ret;
}

bool TextSystemExtension::save_support_data(const String &in_filename) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_save_support_data, in_filename, ret);
	return ret;
}

PackedByteArray TextSystemExtension::get_support_data() const {
	PackedByteArray ret;
	ORBLIT_VIRTUAL_CALL(_get_support_data, ret);
	return ret;
}

bool TextSystemExtension::is_locale_using_support_data(const String &in_locale) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_is_locale_using_support_data, in_locale, ret);
	return ret;
}

bool TextSystemExtension::is_locale_right_to_left(const String &in_locale) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_is_locale_right_to_left, in_locale, ret);
	return ret;
}

int64_t TextSystemExtension::name_to_tag(const String &in_name_arg) const {
	int64_t ret = 0;
	if (ORBLIT_VIRTUAL_CALL(_name_to_tag, in_name_arg, ret)) {
		return ret;
	}
	return TextSystem::name_to_tag(in_name_arg);
}

String TextSystemExtension::tag_to_name(int64_t in_tag) const {
	String ret;
	if (ORBLIT_VIRTUAL_CALL(_tag_to_name, in_tag, ret)) {
		return ret;
	}
	return TextSystem::tag_to_name(in_tag);
}

/*************************************************************************/
/* Font                                                                  */
/*************************************************************************/

RID TextSystemExtension::create_font() {
	RID ret;
	ORBLIT_VIRTUAL_CALL(_create_font, ret);
	return ret;
}

RID TextSystemExtension::create_font_linked_variation(const RID &in_font_rid) {
	RID ret;
	ORBLIT_VIRTUAL_CALL(_create_font_linked_variation, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_data(const RID &in_font_rid, const PackedByteArray &in_data_arg) {
	ORBLIT_VIRTUAL_CALL(_font_set_data, in_font_rid, in_data_arg);
}

void TextSystemExtension::font_set_data_ptr(const RID &in_font_rid, const uint8_t *in_data_ptr, int64_t in_data_size) {
	ORBLIT_VIRTUAL_CALL(_font_set_data_ptr, in_font_rid, in_data_ptr, in_data_size);
}

void TextSystemExtension::font_set_face_index(const RID &in_font_rid, int64_t in_index) {
	ORBLIT_VIRTUAL_CALL(_font_set_face_index, in_font_rid, in_index);
}

int64_t TextSystemExtension::font_get_face_index(const RID &in_font_rid) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_face_index, in_font_rid, ret);
	return ret;
}

int64_t TextSystemExtension::font_get_face_count(const RID &in_font_rid) const {
	int64_t ret = 1;
	ORBLIT_VIRTUAL_CALL(_font_get_face_count, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_style(const RID &in_font_rid, BitField<TextSystem::FontStyle> in_style) {
	ORBLIT_VIRTUAL_CALL(_font_set_style, in_font_rid, in_style);
}

BitField<TextSystem::FontStyle> TextSystemExtension::font_get_style(const RID &in_font_rid) const {
	BitField<TextSystem::FontStyle> ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_style, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_style_name(const RID &in_font_rid, const String &in_name_arg) {
	ORBLIT_VIRTUAL_CALL(_font_set_style_name, in_font_rid, in_name_arg);
}

String TextSystemExtension::font_get_style_name(const RID &in_font_rid) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_font_get_style_name, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_weight(const RID &in_font_rid, int64_t in_weight) {
	ORBLIT_VIRTUAL_CALL(_font_set_weight, in_font_rid, in_weight);
}

int64_t TextSystemExtension::font_get_weight(const RID &in_font_rid) const {
	int64_t ret = 400;
	ORBLIT_VIRTUAL_CALL(_font_get_weight, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_stretch(const RID &in_font_rid, int64_t in_stretch) {
	ORBLIT_VIRTUAL_CALL(_font_set_stretch, in_font_rid, in_stretch);
}

int64_t TextSystemExtension::font_get_stretch(const RID &in_font_rid) const {
	int64_t ret = 100;
	ORBLIT_VIRTUAL_CALL(_font_get_stretch, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_name(const RID &in_font_rid, const String &in_name_arg) {
	ORBLIT_VIRTUAL_CALL(_font_set_name, in_font_rid, in_name_arg);
}

String TextSystemExtension::font_get_name(const RID &in_font_rid) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_font_get_name, in_font_rid, ret);
	return ret;
}

Dictionary TextSystemExtension::font_get_ot_name_strings(const RID &in_font_rid) const {
	Dictionary ret;
	ORBLIT_VIRTUAL_CALL(_font_get_ot_name_strings, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_antialiasing(const RID &in_font_rid, TextSystem::FontAntialiasing in_antialiasing) {
	ORBLIT_VIRTUAL_CALL(_font_set_antialiasing, in_font_rid, in_antialiasing);
}

TextSystem::FontAntialiasing TextSystemExtension::font_get_antialiasing(const RID &in_font_rid) const {
	TextSystem::FontAntialiasing ret = TextSystem::FONT_ANTIALIASING_NONE;
	ORBLIT_VIRTUAL_CALL(_font_get_antialiasing, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_disable_embedded_bitmaps(const RID &in_font_rid, bool in_disable_embedded_bitmaps) {
	ORBLIT_VIRTUAL_CALL(_font_set_disable_embedded_bitmaps, in_font_rid, in_disable_embedded_bitmaps);
}

bool TextSystemExtension::font_get_disable_embedded_bitmaps(const RID &in_font_rid) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_font_get_disable_embedded_bitmaps, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_generate_mipmaps(const RID &in_font_rid, bool in_generate_mipmaps) {
	ORBLIT_VIRTUAL_CALL(_font_set_generate_mipmaps, in_font_rid, in_generate_mipmaps);
}

bool TextSystemExtension::font_get_generate_mipmaps(const RID &in_font_rid) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_font_get_generate_mipmaps, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_multichannel_signed_distance_field(const RID &in_font_rid, bool in_msdf) {
	ORBLIT_VIRTUAL_CALL(_font_set_multichannel_signed_distance_field, in_font_rid, in_msdf);
}

bool TextSystemExtension::font_is_multichannel_signed_distance_field(const RID &in_font_rid) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_font_is_multichannel_signed_distance_field, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_msdf_pixel_range(const RID &in_font_rid, int64_t in_msdf_pixel_range) {
	ORBLIT_VIRTUAL_CALL(_font_set_msdf_pixel_range, in_font_rid, in_msdf_pixel_range);
}

int64_t TextSystemExtension::font_get_msdf_pixel_range(const RID &in_font_rid) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_msdf_pixel_range, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_msdf_size(const RID &in_font_rid, int64_t in_msdf_size) {
	ORBLIT_VIRTUAL_CALL(_font_set_msdf_size, in_font_rid, in_msdf_size);
}

int64_t TextSystemExtension::font_get_msdf_size(const RID &in_font_rid) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_msdf_size, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_fixed_size(const RID &in_font_rid, int64_t in_fixed_size) {
	ORBLIT_VIRTUAL_CALL(_font_set_fixed_size, in_font_rid, in_fixed_size);
}

int64_t TextSystemExtension::font_get_fixed_size(const RID &in_font_rid) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_fixed_size, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_fixed_size_scale_mode(const RID &in_font_rid, TextSystem::FixedSizeScaleMode in_fixed_size_scale_mode) {
	ORBLIT_VIRTUAL_CALL(_font_set_fixed_size_scale_mode, in_font_rid, in_fixed_size_scale_mode);
}

TextSystem::FixedSizeScaleMode TextSystemExtension::font_get_fixed_size_scale_mode(const RID &in_font_rid) const {
	FixedSizeScaleMode ret = FIXED_SIZE_SCALE_DISABLE;
	ORBLIT_VIRTUAL_CALL(_font_get_fixed_size_scale_mode, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_allow_system_fallback(const RID &in_font_rid, bool in_allow_system_fallback) {
	ORBLIT_VIRTUAL_CALL(_font_set_allow_system_fallback, in_font_rid, in_allow_system_fallback);
}

bool TextSystemExtension::font_is_allow_system_fallback(const RID &in_font_rid) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_font_is_allow_system_fallback, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_clear_system_fallback_cache() {
	ORBLIT_VIRTUAL_CALL(_font_clear_system_fallback_cache);
}

void TextSystemExtension::font_set_force_autohinter(const RID &in_font_rid, bool in_force_autohinter) {
	ORBLIT_VIRTUAL_CALL(_font_set_force_autohinter, in_font_rid, in_force_autohinter);
}

bool TextSystemExtension::font_is_force_autohinter(const RID &in_font_rid) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_font_is_force_autohinter, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_modulate_color_glyphs(const RID &in_font_rid, bool in_modulate) {
	ORBLIT_VIRTUAL_CALL(_font_set_modulate_color_glyphs, in_font_rid, in_modulate);
}

bool TextSystemExtension::font_is_modulate_color_glyphs(const RID &in_font_rid) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_font_is_modulate_color_glyphs, in_font_rid, ret);
	return ret;
}

int64_t TextSystemExtension::font_get_palette_count(const RID &in_font_rid) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_palette_count, in_font_rid, ret);
	return ret;
}

String TextSystemExtension::font_get_palette_name(const RID &in_font_rid, int64_t in_index) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_font_get_palette_name, in_font_rid, in_index, ret);
	return ret;
}
Vector<Color> TextSystemExtension::font_get_palette_colors(const RID &in_font_rid, int64_t in_index) const {
	Vector<Color> ret;
	ORBLIT_VIRTUAL_CALL(_font_get_palette_colors, in_font_rid, in_index, ret);
	return ret;
}

void TextSystemExtension::font_set_palette_custom_colors(const RID &in_font_rid, const Vector<Color> &in_colors) {
	ORBLIT_VIRTUAL_CALL(_font_set_palette_custom_colors, in_font_rid, in_colors);
}

Vector<Color> TextSystemExtension::font_get_palette_custom_colors(const RID &in_font_rid) const {
	Vector<Color> ret;
	ORBLIT_VIRTUAL_CALL(_font_get_palette_custom_colors, in_font_rid, ret);
	return ret;
}

int64_t TextSystemExtension::font_get_used_palette(const RID &in_font_rid) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_used_palette, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_used_palette(const RID &in_font_rid, int64_t in_index) {
	ORBLIT_VIRTUAL_CALL(_font_set_used_palette, in_font_rid, in_index);
}

void TextSystemExtension::font_set_hinting(const RID &in_font_rid, TextSystem::Hinting in_hinting) {
	ORBLIT_VIRTUAL_CALL(_font_set_hinting, in_font_rid, in_hinting);
}

TextSystem::Hinting TextSystemExtension::font_get_hinting(const RID &in_font_rid) const {
	TextSystem::Hinting ret = TextSystem::HINTING_NONE;
	ORBLIT_VIRTUAL_CALL(_font_get_hinting, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_subpixel_positioning(const RID &in_font_rid, TextSystem::SubpixelPositioning in_subpixel) {
	ORBLIT_VIRTUAL_CALL(_font_set_subpixel_positioning, in_font_rid, in_subpixel);
}

TextSystem::SubpixelPositioning TextSystemExtension::font_get_subpixel_positioning(const RID &in_font_rid) const {
	TextSystem::SubpixelPositioning ret = TextSystem::SUBPIXEL_POSITIONING_DISABLED;
	ORBLIT_VIRTUAL_CALL(_font_get_subpixel_positioning, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_keep_rounding_remainders(const RID &in_font_rid, bool in_keep_rounding_remainders) {
	ORBLIT_VIRTUAL_CALL(_font_set_keep_rounding_remainders, in_font_rid, in_keep_rounding_remainders);
}

bool TextSystemExtension::font_get_keep_rounding_remainders(const RID &in_font_rid) const {
	bool ret = true;
	ORBLIT_VIRTUAL_CALL(_font_get_keep_rounding_remainders, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_embolden(const RID &in_font_rid, double in_strength) {
	ORBLIT_VIRTUAL_CALL(_font_set_embolden, in_font_rid, in_strength);
}

double TextSystemExtension::font_get_embolden(const RID &in_font_rid) const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_embolden, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_spacing(const RID &in_font_rid, SpacingType in_spacing, int64_t in_value) {
	ORBLIT_VIRTUAL_CALL(_font_set_spacing, in_font_rid, in_spacing, in_value);
}

int64_t TextSystemExtension::font_get_spacing(const RID &in_font_rid, SpacingType in_spacing) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_spacing, in_font_rid, in_spacing, ret);
	return ret;
}

void TextSystemExtension::font_set_baseline_offset(const RID &in_font_rid, double in_baseline_offset) {
	ORBLIT_VIRTUAL_CALL(_font_set_baseline_offset, in_font_rid, in_baseline_offset);
}

double TextSystemExtension::font_get_baseline_offset(const RID &in_font_rid) const {
	double ret = 0.0;
	ORBLIT_VIRTUAL_CALL(_font_get_baseline_offset, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_transform(const RID &in_font_rid, const Transform2D &in_transform) {
	ORBLIT_VIRTUAL_CALL(_font_set_transform, in_font_rid, in_transform);
}

Transform2D TextSystemExtension::font_get_transform(const RID &in_font_rid) const {
	Transform2D ret;
	ORBLIT_VIRTUAL_CALL(_font_get_transform, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_variation_coordinates(const RID &in_font_rid, const Dictionary &in_variation_coordinates) {
	ORBLIT_VIRTUAL_CALL(_font_set_variation_coordinates, in_font_rid, in_variation_coordinates);
}

Dictionary TextSystemExtension::font_get_variation_coordinates(const RID &in_font_rid) const {
	Dictionary ret;
	ORBLIT_VIRTUAL_CALL(_font_get_variation_coordinates, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_oversampling(const RID &in_font_rid, double in_oversampling) {
	ORBLIT_VIRTUAL_CALL(_font_set_oversampling, in_font_rid, in_oversampling);
}

double TextSystemExtension::font_get_oversampling(const RID &in_font_rid) const {
	double ret = -1.0;
	ORBLIT_VIRTUAL_CALL(_font_get_oversampling, in_font_rid, ret);
	return ret;
}

TypedArray<Vector2i> TextSystemExtension::font_get_size_cache_list(const RID &in_font_rid) const {
	TypedArray<Vector2i> ret;
	ORBLIT_VIRTUAL_CALL(_font_get_size_cache_list, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_clear_size_cache(const RID &in_font_rid) {
	ORBLIT_VIRTUAL_CALL(_font_clear_size_cache, in_font_rid);
}

void TextSystemExtension::font_remove_size_cache(const RID &in_font_rid, const Vector2i &in_size_arg) {
	ORBLIT_VIRTUAL_CALL(_font_remove_size_cache, in_font_rid, in_size_arg);
}

TypedArray<Dictionary> TextSystemExtension::font_get_size_cache_info(const RID &in_font_rid) const {
	TypedArray<Dictionary> ret;
	ORBLIT_VIRTUAL_CALL(_font_get_size_cache_info, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_ascent(const RID &in_font_rid, int64_t in_size_arg, double in_ascent) {
	ORBLIT_VIRTUAL_CALL(_font_set_ascent, in_font_rid, in_size_arg, in_ascent);
}

double TextSystemExtension::font_get_ascent(const RID &in_font_rid, int64_t in_size_arg) const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_ascent, in_font_rid, in_size_arg, ret);
	return ret;
}

void TextSystemExtension::font_set_descent(const RID &in_font_rid, int64_t in_size_arg, double in_descent) {
	ORBLIT_VIRTUAL_CALL(_font_set_descent, in_font_rid, in_size_arg, in_descent);
}

double TextSystemExtension::font_get_descent(const RID &in_font_rid, int64_t in_size_arg) const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_descent, in_font_rid, in_size_arg, ret);
	return ret;
}

void TextSystemExtension::font_set_underline_position(const RID &in_font_rid, int64_t in_size_arg, double in_underline_position) {
	ORBLIT_VIRTUAL_CALL(_font_set_underline_position, in_font_rid, in_size_arg, in_underline_position);
}

double TextSystemExtension::font_get_underline_position(const RID &in_font_rid, int64_t in_size_arg) const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_underline_position, in_font_rid, in_size_arg, ret);
	return ret;
}

void TextSystemExtension::font_set_underline_thickness(const RID &in_font_rid, int64_t in_size_arg, double in_underline_thickness) {
	ORBLIT_VIRTUAL_CALL(_font_set_underline_thickness, in_font_rid, in_size_arg, in_underline_thickness);
}

double TextSystemExtension::font_get_underline_thickness(const RID &in_font_rid, int64_t in_size_arg) const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_underline_thickness, in_font_rid, in_size_arg, ret);
	return ret;
}

void TextSystemExtension::font_set_scale(const RID &in_font_rid, int64_t in_size_arg, double in_scale) {
	ORBLIT_VIRTUAL_CALL(_font_set_scale, in_font_rid, in_size_arg, in_scale);
}

double TextSystemExtension::font_get_scale(const RID &in_font_rid, int64_t in_size_arg) const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_scale, in_font_rid, in_size_arg, ret);
	return ret;
}

int64_t TextSystemExtension::font_get_texture_count(const RID &in_font_rid, const Vector2i &in_size_arg) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_texture_count, in_font_rid, in_size_arg, ret);
	return ret;
}

void TextSystemExtension::font_clear_textures(const RID &in_font_rid, const Vector2i &in_size_arg) {
	ORBLIT_VIRTUAL_CALL(_font_clear_textures, in_font_rid, in_size_arg);
}

void TextSystemExtension::font_remove_texture(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) {
	ORBLIT_VIRTUAL_CALL(_font_remove_texture, in_font_rid, in_size_arg, in_texture_index);
}

void TextSystemExtension::font_set_texture_image(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index, const Ref<Image> &in_image_arg) {
	ORBLIT_VIRTUAL_CALL(_font_set_texture_image, in_font_rid, in_size_arg, in_texture_index, in_image_arg);
}

Ref<Image> TextSystemExtension::font_get_texture_image(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) const {
	Ref<Image> ret;
	ORBLIT_VIRTUAL_CALL(_font_get_texture_image, in_font_rid, in_size_arg, in_texture_index, ret);
	return ret;
}

void TextSystemExtension::font_set_texture_offsets(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index, const PackedInt32Array &in_offset_arg) {
	ORBLIT_VIRTUAL_CALL(_font_set_texture_offsets, in_font_rid, in_size_arg, in_texture_index, in_offset_arg);
}

PackedInt32Array TextSystemExtension::font_get_texture_offsets(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) const {
	PackedInt32Array ret;
	ORBLIT_VIRTUAL_CALL(_font_get_texture_offsets, in_font_rid, in_size_arg, in_texture_index, ret);
	return ret;
}

PackedInt32Array TextSystemExtension::font_get_glyph_list(const RID &in_font_rid, const Vector2i &in_size_arg) const {
	PackedInt32Array ret;
	ORBLIT_VIRTUAL_CALL(_font_get_glyph_list, in_font_rid, in_size_arg, ret);
	return ret;
}

void TextSystemExtension::font_clear_glyphs(const RID &in_font_rid, const Vector2i &in_size_arg) {
	ORBLIT_VIRTUAL_CALL(_font_clear_glyphs, in_font_rid, in_size_arg);
}

void TextSystemExtension::font_remove_glyph(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) {
	ORBLIT_VIRTUAL_CALL(_font_remove_glyph, in_font_rid, in_size_arg, in_glyph);
}

Vector2 TextSystemExtension::font_get_glyph_advance(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph) const {
	Vector2 ret;
	ORBLIT_VIRTUAL_CALL(_font_get_glyph_advance, in_font_rid, in_size_arg, in_glyph, ret);
	return ret;
}

void TextSystemExtension::font_set_glyph_advance(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph, const Vector2 &in_advance) {
	ORBLIT_VIRTUAL_CALL(_font_set_glyph_advance, in_font_rid, in_size_arg, in_glyph, in_advance);
}

Vector2 TextSystemExtension::font_get_glyph_offset(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	Vector2 ret;
	ORBLIT_VIRTUAL_CALL(_font_get_glyph_offset, in_font_rid, in_size_arg, in_glyph, ret);
	return ret;
}

void TextSystemExtension::font_set_glyph_offset(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Vector2 &in_offset_arg) {
	ORBLIT_VIRTUAL_CALL(_font_set_glyph_offset, in_font_rid, in_size_arg, in_glyph, in_offset_arg);
}

Vector2 TextSystemExtension::font_get_glyph_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	Vector2 ret;
	ORBLIT_VIRTUAL_CALL(_font_get_glyph_size, in_font_rid, in_size_arg, in_glyph, ret);
	return ret;
}

void TextSystemExtension::font_set_glyph_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Vector2 &in_gl_size) {
	ORBLIT_VIRTUAL_CALL(_font_set_glyph_size, in_font_rid, in_size_arg, in_glyph, in_gl_size);
}

Rect2 TextSystemExtension::font_get_glyph_uv_rect(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	Rect2 ret;
	ORBLIT_VIRTUAL_CALL(_font_get_glyph_uv_rect, in_font_rid, in_size_arg, in_glyph, ret);
	return ret;
}

void TextSystemExtension::font_set_glyph_uv_rect(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Rect2 &in_uv_rect) {
	ORBLIT_VIRTUAL_CALL(_font_set_glyph_uv_rect, in_font_rid, in_size_arg, in_glyph, in_uv_rect);
}

int64_t TextSystemExtension::font_get_glyph_texture_idx(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_glyph_texture_idx, in_font_rid, in_size_arg, in_glyph, ret);
	return ret;
}

void TextSystemExtension::font_set_glyph_texture_idx(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, int64_t in_texture_idx) {
	ORBLIT_VIRTUAL_CALL(_font_set_glyph_texture_idx, in_font_rid, in_size_arg, in_glyph, in_texture_idx);
}

RID TextSystemExtension::font_get_glyph_texture_rid(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	RID ret;
	ORBLIT_VIRTUAL_CALL(_font_get_glyph_texture_rid, in_font_rid, in_size_arg, in_glyph, ret);
	return ret;
}

Size2 TextSystemExtension::font_get_glyph_texture_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	Size2 ret;
	ORBLIT_VIRTUAL_CALL(_font_get_glyph_texture_size, in_font_rid, in_size_arg, in_glyph, ret);
	return ret;
}

Dictionary TextSystemExtension::font_get_glyph_contours(const RID &in_font_rid, int64_t in_size_arg, int64_t in_index) const {
	Dictionary ret;
	ORBLIT_VIRTUAL_CALL(_font_get_glyph_contours, in_font_rid, in_size_arg, in_index, ret);
	return ret;
}

TypedArray<Vector2i> TextSystemExtension::font_get_kerning_list(const RID &in_font_rid, int64_t in_size_arg) const {
	TypedArray<Vector2i> ret;
	ORBLIT_VIRTUAL_CALL(_font_get_kerning_list, in_font_rid, in_size_arg, ret);
	return ret;
}

void TextSystemExtension::font_clear_kerning_map(const RID &in_font_rid, int64_t in_size_arg) {
	ORBLIT_VIRTUAL_CALL(_font_clear_kerning_map, in_font_rid, in_size_arg);
}

void TextSystemExtension::font_remove_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair) {
	ORBLIT_VIRTUAL_CALL(_font_remove_kerning, in_font_rid, in_size_arg, in_glyph_pair);
}

void TextSystemExtension::font_set_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair, const Vector2 &in_kerning) {
	ORBLIT_VIRTUAL_CALL(_font_set_kerning, in_font_rid, in_size_arg, in_glyph_pair, in_kerning);
}

Vector2 TextSystemExtension::font_get_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair) const {
	Vector2 ret;
	ORBLIT_VIRTUAL_CALL(_font_get_kerning, in_font_rid, in_size_arg, in_glyph_pair, ret);
	return ret;
}

int64_t TextSystemExtension::font_get_glyph_index(const RID &in_font_rid, int64_t in_size_arg, int64_t in_char, int64_t in_variation_selector) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_glyph_index, in_font_rid, in_size_arg, in_char, in_variation_selector, ret);
	return ret;
}

int64_t TextSystemExtension::font_get_char_from_glyph_index(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph_index) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_font_get_char_from_glyph_index, in_font_rid, in_size_arg, in_glyph_index, ret);
	return ret;
}

bool TextSystemExtension::font_has_char(const RID &in_font_rid, int64_t in_char) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_font_has_char, in_font_rid, in_char, ret);
	return ret;
}

String TextSystemExtension::font_get_supported_chars(const RID &in_font_rid) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_font_get_supported_chars, in_font_rid, ret);
	return ret;
}

PackedInt32Array TextSystemExtension::font_get_supported_glyphs(const RID &in_font_rid) const {
	PackedInt32Array ret;
	ORBLIT_VIRTUAL_CALL(_font_get_supported_glyphs, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_render_range(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_start, int64_t in_end_arg) {
	ORBLIT_VIRTUAL_CALL(_font_render_range, in_font_rid, in_size_arg, in_start, in_end_arg);
}

void TextSystemExtension::font_render_glyph(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_index) {
	ORBLIT_VIRTUAL_CALL(_font_render_glyph, in_font_rid, in_size_arg, in_index);
}

void TextSystemExtension::font_draw_glyph(const RID &in_font_rid, const RID &in_canvas, int64_t in_size_arg, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color, float in_oversampling) const {
	ORBLIT_VIRTUAL_CALL(_font_draw_glyph, in_font_rid, in_canvas, in_size_arg, in_pos_arg, in_index, in_color, in_oversampling);
}

void TextSystemExtension::font_draw_glyph_outline(const RID &in_font_rid, const RID &in_canvas, int64_t in_size_arg, int64_t in_outline_size, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color, float in_oversampling) const {
	ORBLIT_VIRTUAL_CALL(_font_draw_glyph_outline, in_font_rid, in_canvas, in_size_arg, in_outline_size, in_pos_arg, in_index, in_color, in_oversampling);
}

bool TextSystemExtension::font_is_language_supported(const RID &in_font_rid, const String &in_language) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_font_is_language_supported, in_font_rid, in_language, ret);
	return ret;
}

void TextSystemExtension::font_set_language_support_override(const RID &in_font_rid, const String &in_language, bool in_supported) {
	ORBLIT_VIRTUAL_CALL(_font_set_language_support_override, in_font_rid, in_language, in_supported);
}

bool TextSystemExtension::font_get_language_support_override(const RID &in_font_rid, const String &in_language) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_font_get_language_support_override, in_font_rid, in_language, ret);
	return ret;
}

void TextSystemExtension::font_remove_language_support_override(const RID &in_font_rid, const String &in_language) {
	ORBLIT_VIRTUAL_CALL(_font_remove_language_support_override, in_font_rid, in_language);
}

PackedStringArray TextSystemExtension::font_get_language_support_overrides(const RID &in_font_rid) {
	PackedStringArray ret;
	ORBLIT_VIRTUAL_CALL(_font_get_language_support_overrides, in_font_rid, ret);
	return ret;
}

bool TextSystemExtension::font_is_script_supported(const RID &in_font_rid, const String &in_script) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_font_is_script_supported, in_font_rid, in_script, ret);
	return ret;
}

void TextSystemExtension::font_set_script_support_override(const RID &in_font_rid, const String &in_script, bool in_supported) {
	ORBLIT_VIRTUAL_CALL(_font_set_script_support_override, in_font_rid, in_script, in_supported);
}

bool TextSystemExtension::font_get_script_support_override(const RID &in_font_rid, const String &in_script) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_font_get_script_support_override, in_font_rid, in_script, ret);
	return ret;
}

void TextSystemExtension::font_remove_script_support_override(const RID &in_font_rid, const String &in_script) {
	ORBLIT_VIRTUAL_CALL(_font_remove_script_support_override, in_font_rid, in_script);
}

PackedStringArray TextSystemExtension::font_get_script_support_overrides(const RID &in_font_rid) {
	PackedStringArray ret;
	ORBLIT_VIRTUAL_CALL(_font_get_script_support_overrides, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::font_set_opentype_feature_overrides(const RID &in_font_rid, const Dictionary &in_overrides) {
	ORBLIT_VIRTUAL_CALL(_font_set_opentype_feature_overrides, in_font_rid, in_overrides);
}

Dictionary TextSystemExtension::font_get_opentype_feature_overrides(const RID &in_font_rid) const {
	Dictionary ret;
	ORBLIT_VIRTUAL_CALL(_font_get_opentype_feature_overrides, in_font_rid, ret);
	return ret;
}

Dictionary TextSystemExtension::font_supported_feature_list(const RID &in_font_rid) const {
	Dictionary ret;
	ORBLIT_VIRTUAL_CALL(_font_supported_feature_list, in_font_rid, ret);
	return ret;
}

Dictionary TextSystemExtension::font_supported_variation_list(const RID &in_font_rid) const {
	Dictionary ret;
	ORBLIT_VIRTUAL_CALL(_font_supported_variation_list, in_font_rid, ret);
	return ret;
}

void TextSystemExtension::reference_oversampling_level(double in_oversampling) {
	ORBLIT_VIRTUAL_CALL(_reference_oversampling_level, in_oversampling);
}

void TextSystemExtension::unreference_oversampling_level(double in_oversampling) {
	ORBLIT_VIRTUAL_CALL(_unreference_oversampling_level, in_oversampling);
}

Vector2 TextSystemExtension::get_hex_code_box_size(int64_t in_size_arg, int64_t in_index) const {
	Vector2 ret;
	if (ORBLIT_VIRTUAL_CALL(_get_hex_code_box_size, in_size_arg, in_index, ret)) {
		return ret;
	}
	return TextSystem::get_hex_code_box_size(in_size_arg, in_index);
}

void TextSystemExtension::draw_hex_code_box(const RID &in_canvas, int64_t in_size_arg, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color) const {
	if (!ORBLIT_VIRTUAL_CALL(_draw_hex_code_box, in_canvas, in_size_arg, in_pos_arg, in_index, in_color)) {
		TextSystem::draw_hex_code_box(in_canvas, in_size_arg, in_pos_arg, in_index, in_color);
	}
}

/*************************************************************************/
/* Shaped text buffer interface                                          */
/*************************************************************************/

RID TextSystemExtension::create_shaped_text(TextSystem::Direction in_direction, TextSystem::Orientation in_orientation) {
	RID ret;
	ORBLIT_VIRTUAL_CALL(_create_shaped_text, in_direction, in_orientation, ret);
	return ret;
}

void TextSystemExtension::shaped_text_clear(const RID &in_shaped) {
	ORBLIT_VIRTUAL_CALL(_shaped_text_clear, in_shaped);
}

RID TextSystemExtension::shaped_text_duplicate(const RID &in_shaped) {
	RID ret;
	ORBLIT_VIRTUAL_CALL(_shaped_text_duplicate, in_shaped, ret);
	return ret;
}

void TextSystemExtension::shaped_text_set_direction(const RID &in_shaped, TextSystem::Direction in_direction) {
	ORBLIT_VIRTUAL_CALL(_shaped_text_set_direction, in_shaped, in_direction);
}

TextSystem::Direction TextSystemExtension::shaped_text_get_direction(const RID &in_shaped) const {
	TextSystem::Direction ret = TextSystem::DIRECTION_AUTO;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_direction, in_shaped, ret);
	return ret;
}

TextSystem::Direction TextSystemExtension::shaped_text_get_inferred_direction(const RID &in_shaped) const {
	TextSystem::Direction ret = TextSystem::DIRECTION_LTR;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_inferred_direction, in_shaped, ret);
	return ret;
}

void TextSystemExtension::shaped_text_set_orientation(const RID &in_shaped, TextSystem::Orientation in_orientation) {
	ORBLIT_VIRTUAL_CALL(_shaped_text_set_orientation, in_shaped, in_orientation);
}

TextSystem::Orientation TextSystemExtension::shaped_text_get_orientation(const RID &in_shaped) const {
	TextSystem::Orientation ret = TextSystem::ORIENTATION_HORIZONTAL;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_orientation, in_shaped, ret);
	return ret;
}

void TextSystemExtension::shaped_text_set_bidi_override(const RID &in_shaped, const Array &in_override) {
	ORBLIT_VIRTUAL_CALL(_shaped_text_set_bidi_override, in_shaped, in_override);
}

void TextSystemExtension::shaped_text_set_custom_punctuation(const RID &in_shaped, const String &in_punct) {
	ORBLIT_VIRTUAL_CALL(_shaped_text_set_custom_punctuation, in_shaped, in_punct);
}

String TextSystemExtension::shaped_text_get_custom_punctuation(const RID &in_shaped) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_custom_punctuation, in_shaped, ret);
	return ret;
}

void TextSystemExtension::shaped_text_set_custom_ellipsis(const RID &in_shaped, int64_t in_char) {
	ORBLIT_VIRTUAL_CALL(_shaped_text_set_custom_ellipsis, in_shaped, in_char);
}

int64_t TextSystemExtension::shaped_text_get_custom_ellipsis(const RID &in_shaped) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_custom_ellipsis, in_shaped, ret);
	return ret;
}

void TextSystemExtension::shaped_text_set_preserve_invalid(const RID &in_shaped, bool in_enabled) {
	ORBLIT_VIRTUAL_CALL(_shaped_text_set_preserve_invalid, in_shaped, in_enabled);
}

bool TextSystemExtension::shaped_text_get_preserve_invalid(const RID &in_shaped) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_preserve_invalid, in_shaped, ret);
	return ret;
}

void TextSystemExtension::shaped_text_set_preserve_control(const RID &in_shaped, bool in_enabled) {
	ORBLIT_VIRTUAL_CALL(_shaped_text_set_preserve_control, in_shaped, in_enabled);
}

bool TextSystemExtension::shaped_text_get_preserve_control(const RID &in_shaped) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_preserve_control, in_shaped, ret);
	return ret;
}

void TextSystemExtension::shaped_text_set_spacing(const RID &in_shaped, TextSystem::SpacingType in_spacing, int64_t in_value) {
	ORBLIT_VIRTUAL_CALL(_shaped_text_set_spacing, in_shaped, in_spacing, in_value);
}

int64_t TextSystemExtension::shaped_text_get_spacing(const RID &in_shaped, TextSystem::SpacingType in_spacing) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_spacing, in_shaped, in_spacing, ret);
	return ret;
}

bool TextSystemExtension::shaped_text_add_string(const RID &in_shaped, const String &in_text, const TypedArray<RID> &in_fonts, int64_t in_size_arg, const Dictionary &in_opentype_features, const String &in_language, const Variant &in_meta) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_shaped_text_add_string, in_shaped, in_text, in_fonts, in_size_arg, in_opentype_features, in_language, in_meta, ret);
	return ret;
}

bool TextSystemExtension::shaped_text_add_object(const RID &in_shaped, const Variant &in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align, int64_t in_length_arg, double in_baseline) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_shaped_text_add_object, in_shaped, in_key, in_size_arg, in_inline_align, in_length_arg, in_baseline, ret);
	return ret;
}

bool TextSystemExtension::shaped_text_resize_object(const RID &in_shaped, const Variant &in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align, double in_baseline) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_shaped_text_resize_object, in_shaped, in_key, in_size_arg, in_inline_align, in_baseline, ret);
	return ret;
}

bool TextSystemExtension::shaped_text_has_object(const RID &in_shaped, const Variant &in_key) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_shaped_text_has_object, in_shaped, in_key, ret);
	return ret;
}

String TextSystemExtension::shaped_get_text(const RID &in_shaped) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_shaped_get_text, in_shaped, ret);
	return ret;
}

int64_t TextSystemExtension::shaped_get_span_count(const RID &in_shaped) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_get_span_count, in_shaped, ret);
	return ret;
}

Variant TextSystemExtension::shaped_get_span_meta(const RID &in_shaped, int64_t in_index) const {
	Variant ret;
	ORBLIT_VIRTUAL_CALL(_shaped_get_span_meta, in_shaped, in_index, ret);
	return ret;
}

Variant TextSystemExtension::shaped_get_span_embedded_object(const RID &in_shaped, int64_t in_index) const {
	Variant ret;
	ORBLIT_VIRTUAL_CALL(_shaped_get_span_embedded_object, in_shaped, in_index, ret);
	return ret;
}

String TextSystemExtension::shaped_get_span_text(const RID &in_shaped, int64_t in_index) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_shaped_get_span_text, in_shaped, in_index, ret);
	return ret;
}

Variant TextSystemExtension::shaped_get_span_object(const RID &in_shaped, int64_t in_index) const {
	Variant ret = false;
	ORBLIT_VIRTUAL_CALL(_shaped_get_span_object, in_shaped, in_index, ret);
	return ret;
}

void TextSystemExtension::shaped_set_span_update_font(const RID &in_shaped, int64_t in_index, const TypedArray<RID> &in_fonts, int64_t in_size_arg, const Dictionary &in_opentype_features) {
	ORBLIT_VIRTUAL_CALL(_shaped_set_span_update_font, in_shaped, in_index, in_fonts, in_size_arg, in_opentype_features);
}

int64_t TextSystemExtension::shaped_get_run_count(const RID &in_shaped) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_get_run_count, in_shaped, ret);
	return ret;
}

String TextSystemExtension::shaped_get_run_text(const RID &in_shaped, int64_t in_index) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_shaped_get_run_text, in_shaped, in_index, ret);
	return ret;
}

Vector2i TextSystemExtension::shaped_get_run_range(const RID &in_shaped, int64_t in_index) const {
	Vector2i ret;
	ORBLIT_VIRTUAL_CALL(_shaped_get_run_range, in_shaped, in_index, ret);
	return ret;
}

Vector2i TextSystemExtension::shaped_get_run_glyph_range(const RID &in_shaped, int64_t in_index) const {
	Vector2i ret;
	ORBLIT_VIRTUAL_CALL(_shaped_get_run_glyph_range, in_shaped, in_index, ret);
	return ret;
}

RID TextSystemExtension::shaped_get_run_font_rid(const RID &in_shaped, int64_t in_index) const {
	RID ret;
	ORBLIT_VIRTUAL_CALL(_shaped_get_run_font_rid, in_shaped, in_index, ret);
	return ret;
}

int TextSystemExtension::shaped_get_run_font_size(const RID &in_shaped, int64_t in_index) const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_get_run_font_size, in_shaped, in_index, ret);
	return ret;
}

String TextSystemExtension::shaped_get_run_language(const RID &in_shaped, int64_t in_index) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_shaped_get_run_language, in_shaped, in_index, ret);
	return ret;
}

TextSystem::Direction TextSystemExtension::shaped_get_run_direction(const RID &in_shaped, int64_t in_index) const {
	TextSystem::Direction ret = TextSystem::DIRECTION_LTR;
	ORBLIT_VIRTUAL_CALL(_shaped_get_run_direction, in_shaped, in_index, ret);
	return ret;
}

Variant TextSystemExtension::shaped_get_run_object(const RID &in_shaped, int64_t in_index) const {
	Variant ret;
	ORBLIT_VIRTUAL_CALL(_shaped_get_run_object, in_shaped, in_index, ret);
	return ret;
}

RID TextSystemExtension::shaped_text_substr(const RID &in_shaped, int64_t in_start, int64_t in_length_arg) const {
	RID ret;
	ORBLIT_VIRTUAL_CALL(_shaped_text_substr, in_shaped, in_start, in_length_arg, ret);
	return ret;
}

RID TextSystemExtension::shaped_text_get_parent(const RID &in_shaped) const {
	RID ret;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_parent, in_shaped, ret);
	return ret;
}

double TextSystemExtension::shaped_text_fit_to_width(const RID &in_shaped, double in_width_arg, BitField<TextSystem::JustificationFlag> in_jst_flags) {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_text_fit_to_width, in_shaped, in_width_arg, in_jst_flags, ret);
	return ret;
}

double TextSystemExtension::shaped_text_tab_align(const RID &in_shaped, const PackedFloat32Array &in_tab_stops) {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_text_tab_align, in_shaped, in_tab_stops, ret);
	return ret;
}

bool TextSystemExtension::shaped_text_shape(const RID &in_shaped) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_shaped_text_shape, in_shaped, ret);
	return ret;
}

bool TextSystemExtension::shaped_text_update_breaks(const RID &in_shaped) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_shaped_text_update_breaks, in_shaped, ret);
	return ret;
}

bool TextSystemExtension::shaped_text_update_justification_ops(const RID &in_shaped) {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_shaped_text_update_justification_ops, in_shaped, ret);
	return ret;
}

bool TextSystemExtension::shaped_text_is_ready(const RID &in_shaped) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_shaped_text_is_ready, in_shaped, ret);
	return ret;
}

const Glyph *TextSystemExtension::shaped_text_get_glyphs(const RID &in_shaped) const {
	NativeExtensionPtr<const Glyph> ret;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_glyphs, in_shaped, ret);
	return ret;
}

const Glyph *TextSystemExtension::shaped_text_sort_logical(const RID &in_shaped) {
	NativeExtensionPtr<const Glyph> ret;
	ORBLIT_VIRTUAL_CALL(_shaped_text_sort_logical, in_shaped, ret);
	return ret;
}

int64_t TextSystemExtension::shaped_text_get_glyph_count(const RID &in_shaped) const {
	int64_t ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_glyph_count, in_shaped, ret);
	return ret;
}

Vector2i TextSystemExtension::shaped_text_get_range(const RID &in_shaped) const {
	Vector2i ret;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_range, in_shaped, ret);
	return ret;
}

PackedInt32Array TextSystemExtension::shaped_text_get_line_breaks_adv(const RID &in_shaped, const PackedFloat32Array &in_width_arg, int64_t in_start, bool in_once, BitField<TextSystem::LineBreakFlag> in_break_flags) const {
	PackedInt32Array ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_get_line_breaks_adv, in_shaped, in_width_arg, in_start, in_once, in_break_flags, ret)) {
		return ret;
	}
	return TextSystem::shaped_text_get_line_breaks_adv(in_shaped, in_width_arg, in_start, in_once, in_break_flags);
}

PackedInt32Array TextSystemExtension::shaped_text_get_line_breaks(const RID &in_shaped, double in_width_arg, int64_t in_start, BitField<TextSystem::LineBreakFlag> in_break_flags) const {
	PackedInt32Array ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_get_line_breaks, in_shaped, in_width_arg, in_start, in_break_flags, ret)) {
		return ret;
	}
	return TextSystem::shaped_text_get_line_breaks(in_shaped, in_width_arg, in_start, in_break_flags);
}

PackedInt32Array TextSystemExtension::shaped_text_get_word_breaks(const RID &in_shaped, BitField<TextSystem::GraphemeFlag> in_grapheme_flags, BitField<TextSystem::GraphemeFlag> in_skip_grapheme_flags) const {
	PackedInt32Array ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_get_word_breaks, in_shaped, in_grapheme_flags, in_skip_grapheme_flags, ret)) {
		return ret;
	}
	return TextSystem::shaped_text_get_word_breaks(in_shaped, in_grapheme_flags, in_skip_grapheme_flags);
}

int64_t TextSystemExtension::shaped_text_get_trim_pos(const RID &in_shaped) const {
	int64_t ret = -1;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_trim_pos, in_shaped, ret);
	return ret;
}

int64_t TextSystemExtension::shaped_text_get_ellipsis_pos(const RID &in_shaped) const {
	int64_t ret = -1;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_ellipsis_pos, in_shaped, ret);
	return ret;
}

const Glyph *TextSystemExtension::shaped_text_get_ellipsis_glyphs(const RID &in_shaped) const {
	NativeExtensionPtr<const Glyph> ret;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_ellipsis_glyphs, in_shaped, ret);
	return ret;
}

int64_t TextSystemExtension::shaped_text_get_ellipsis_glyph_count(const RID &in_shaped) const {
	int64_t ret = -1;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_ellipsis_glyph_count, in_shaped, ret);
	return ret;
}

void TextSystemExtension::shaped_text_overrun_trim_to_width(const RID &in_shaped_line, double in_width_arg, BitField<TextSystem::TextOverrunFlag> in_trim_flags) {
	ORBLIT_VIRTUAL_CALL(_shaped_text_overrun_trim_to_width, in_shaped_line, in_width_arg, in_trim_flags);
}

Array TextSystemExtension::shaped_text_get_objects(const RID &in_shaped) const {
	Array ret;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_objects, in_shaped, ret);
	return ret;
}

Rect2 TextSystemExtension::shaped_text_get_object_rect(const RID &in_shaped, const Variant &in_key) const {
	Rect2 ret;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_object_rect, in_shaped, in_key, ret);
	return ret;
}

Vector2i TextSystemExtension::shaped_text_get_object_range(const RID &in_shaped, const Variant &in_key) const {
	Vector2i ret;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_object_range, in_shaped, in_key, ret);
	return ret;
}

int64_t TextSystemExtension::shaped_text_get_object_glyph(const RID &in_shaped, const Variant &in_key) const {
	int64_t ret = -1;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_object_glyph, in_shaped, in_key, ret);
	return ret;
}

Size2 TextSystemExtension::shaped_text_get_size(const RID &in_shaped) const {
	Size2 ret;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_size, in_shaped, ret);
	return ret;
}

double TextSystemExtension::shaped_text_get_ascent(const RID &in_shaped) const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_ascent, in_shaped, ret);
	return ret;
}

double TextSystemExtension::shaped_text_get_descent(const RID &in_shaped) const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_descent, in_shaped, ret);
	return ret;
}

double TextSystemExtension::shaped_text_get_width(const RID &in_shaped) const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_width, in_shaped, ret);
	return ret;
}

double TextSystemExtension::shaped_text_get_underline_position(const RID &in_shaped) const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_underline_position, in_shaped, ret);
	return ret;
}

double TextSystemExtension::shaped_text_get_underline_thickness(const RID &in_shaped) const {
	double ret = 0;
	ORBLIT_VIRTUAL_CALL(_shaped_text_get_underline_thickness, in_shaped, ret);
	return ret;
}

TextSystem::Direction TextSystemExtension::shaped_text_get_dominant_direction_in_range(const RID &in_shaped, int64_t in_start, int64_t in_end_arg) const {
	int64_t ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_get_dominant_direction_in_range, in_shaped, in_start, in_end_arg, ret)) {
		return (TextSystem::Direction)ret;
	}
	return TextSystem::shaped_text_get_dominant_direction_in_range(in_shaped, in_start, in_end_arg);
}

CaretInfo TextSystemExtension::shaped_text_get_carets(const RID &in_shaped, int64_t in_position) const {
	CaretInfo ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_get_carets, in_shaped, in_position, &ret)) {
		return ret;
	}
	return TextSystem::shaped_text_get_carets(in_shaped, in_position);
}

Vector<Vector2> TextSystemExtension::shaped_text_get_selection(const RID &in_shaped, int64_t in_start, int64_t in_end_arg) const {
	Vector<Vector2> ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_get_selection, in_shaped, in_start, in_end_arg, ret)) {
		return ret;
	}
	return TextSystem::shaped_text_get_selection(in_shaped, in_start, in_end_arg);
}

int64_t TextSystemExtension::shaped_text_hit_test_grapheme(const RID &in_shaped, double in_coords) const {
	int64_t ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_hit_test_grapheme, in_shaped, in_coords, ret)) {
		return ret;
	}
	return TextSystem::shaped_text_hit_test_grapheme(in_shaped, in_coords);
}

int64_t TextSystemExtension::shaped_text_hit_test_position(const RID &in_shaped, double in_coords) const {
	int64_t ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_hit_test_position, in_shaped, in_coords, ret)) {
		return ret;
	}
	return TextSystem::shaped_text_hit_test_position(in_shaped, in_coords);
}

void TextSystemExtension::shaped_text_draw(const RID &in_shaped, const RID &in_canvas, const Vector2 &in_pos_arg, double in_clip_l, double in_clip_r, const Color &in_color, float in_oversampling) const {
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_draw, in_shaped, in_canvas, in_pos_arg, in_clip_l, in_clip_r, in_color, in_oversampling)) {
		return;
	}
	TextSystem::shaped_text_draw(in_shaped, in_canvas, in_pos_arg, in_clip_l, in_clip_r, in_color, in_oversampling);
}

void TextSystemExtension::shaped_text_draw_outline(const RID &in_shaped, const RID &in_canvas, const Vector2 &in_pos_arg, double in_clip_l, double in_clip_r, int64_t in_outline_size, const Color &in_color, float in_oversampling) const {
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_draw_outline, in_shaped, in_canvas, in_pos_arg, in_clip_l, in_clip_r, in_outline_size, in_color, in_oversampling)) {
		return;
	}
	TextSystem::shaped_text_draw_outline(in_shaped, in_canvas, in_pos_arg, in_clip_l, in_clip_r, in_outline_size, in_color, in_oversampling);
}

Vector2 TextSystemExtension::shaped_text_get_grapheme_bounds(const RID &in_shaped, int64_t in_pos_arg) const {
	Vector2 ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_get_grapheme_bounds, in_shaped, in_pos_arg, ret)) {
		return ret;
	}
	return TextSystem::shaped_text_get_grapheme_bounds(in_shaped, in_pos_arg);
}

int64_t TextSystemExtension::shaped_text_next_grapheme_pos(const RID &in_shaped, int64_t in_pos_arg) const {
	int64_t ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_next_grapheme_pos, in_shaped, in_pos_arg, ret)) {
		return ret;
	}
	return TextSystem::shaped_text_next_grapheme_pos(in_shaped, in_pos_arg);
}

int64_t TextSystemExtension::shaped_text_prev_grapheme_pos(const RID &in_shaped, int64_t in_pos_arg) const {
	int64_t ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_prev_grapheme_pos, in_shaped, in_pos_arg, ret)) {
		return ret;
	}
	return TextSystem::shaped_text_prev_grapheme_pos(in_shaped, in_pos_arg);
}

PackedInt32Array TextSystemExtension::shaped_text_get_character_breaks(const RID &in_shaped) const {
	PackedInt32Array ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_get_character_breaks, in_shaped, ret)) {
		return ret;
	}
	return PackedInt32Array();
}

int64_t TextSystemExtension::shaped_text_next_character_pos(const RID &in_shaped, int64_t in_pos_arg) const {
	int64_t ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_next_character_pos, in_shaped, in_pos_arg, ret)) {
		return ret;
	}
	return TextSystem::shaped_text_next_character_pos(in_shaped, in_pos_arg);
}

int64_t TextSystemExtension::shaped_text_prev_character_pos(const RID &in_shaped, int64_t in_pos_arg) const {
	int64_t ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_prev_character_pos, in_shaped, in_pos_arg, ret)) {
		return ret;
	}
	return TextSystem::shaped_text_prev_character_pos(in_shaped, in_pos_arg);
}

int64_t TextSystemExtension::shaped_text_closest_character_pos(const RID &in_shaped, int64_t in_pos_arg) const {
	int64_t ret;
	if (ORBLIT_VIRTUAL_CALL(_shaped_text_closest_character_pos, in_shaped, in_pos_arg, ret)) {
		return ret;
	}
	return TextSystem::shaped_text_closest_character_pos(in_shaped, in_pos_arg);
}

bool TextSystemExtension::is_valid_identifier(const String &in_string_arg) const {
	bool ret;
	if (ORBLIT_VIRTUAL_CALL(_is_valid_identifier, in_string_arg, ret)) {
		return ret;
	}
	return TextSystem::is_valid_identifier(in_string_arg);
}

bool TextSystemExtension::is_valid_letter(uint64_t in_unicode) const {
	bool ret;
	if (ORBLIT_VIRTUAL_CALL(_is_valid_letter, in_unicode, ret)) {
		return ret;
	}
	return TextSystem::is_valid_letter(in_unicode);
}

String TextSystemExtension::strip_diacritics(const String &in_string_arg) const {
	String ret;
	if (ORBLIT_VIRTUAL_CALL(_strip_diacritics, in_string_arg, ret)) {
		return ret;
	}
	return TextSystem::strip_diacritics(in_string_arg);
}

String TextSystemExtension::string_to_upper(const String &in_string_arg, const String &in_language) const {
	String ret;
	if (ORBLIT_VIRTUAL_CALL(_string_to_upper, in_string_arg, in_language, ret)) {
		return ret;
	}
	return in_string_arg;
}

String TextSystemExtension::string_to_title(const String &in_string_arg, const String &in_language) const {
	String ret;
	if (ORBLIT_VIRTUAL_CALL(_string_to_title, in_string_arg, in_language, ret)) {
		return ret;
	}
	return in_string_arg;
}

String TextSystemExtension::string_to_lower(const String &in_string_arg, const String &in_language) const {
	String ret;
	if (ORBLIT_VIRTUAL_CALL(_string_to_lower, in_string_arg, in_language, ret)) {
		return ret;
	}
	return in_string_arg;
}

TypedArray<Vector3i> TextSystemExtension::parse_structured_text(StructuredTextParser in_parser_type, const Array &in_args, const String &in_text) const {
	TypedArray<Vector3i> ret;
	if (ORBLIT_VIRTUAL_CALL(_parse_structured_text, in_parser_type, in_args, in_text, ret)) {
		return ret;
	}
	return TextSystem::parse_structured_text(in_parser_type, in_args, in_text);
}

PackedInt32Array TextSystemExtension::string_get_word_breaks(const String &in_string_arg, const String &in_language, int64_t in_chars_per_line) const {
	PackedInt32Array ret;
	ORBLIT_VIRTUAL_CALL(_string_get_word_breaks, in_string_arg, in_language, in_chars_per_line, ret);
	return ret;
}

PackedInt32Array TextSystemExtension::string_get_character_breaks(const String &in_string_arg, const String &in_language) const {
	PackedInt32Array ret;
	if (ORBLIT_VIRTUAL_CALL(_string_get_character_breaks, in_string_arg, in_language, ret)) {
		return ret;
	}
	return TextSystem::string_get_character_breaks(in_string_arg, in_language);
}

int64_t TextSystemExtension::is_confusable(const String &in_string_arg, const PackedStringArray &in_dict_arg) const {
	int64_t ret;
	if (ORBLIT_VIRTUAL_CALL(_is_confusable, in_string_arg, in_dict_arg, ret)) {
		return ret;
	}
	return TextSystem::is_confusable(in_string_arg, in_dict_arg);
}

bool TextSystemExtension::spoof_check(const String &in_string_arg) const {
	bool ret;
	if (ORBLIT_VIRTUAL_CALL(_spoof_check, in_string_arg, ret)) {
		return ret;
	}
	return TextSystem::spoof_check(in_string_arg);
}

void TextSystemExtension::cleanup() {
	ORBLIT_VIRTUAL_CALL(_cleanup);
}

TextSystemExtension::TextSystemExtension() {
	//NOP
}

TextSystemExtension::~TextSystemExtension() {
	//NOP
}
