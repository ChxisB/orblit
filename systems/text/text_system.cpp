/**************************************************************************/
/*  text_system.cpp                                                       */

#include "text_system.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"
#include "core/os/main_loop.h"
#include "core/os/os.h"
#include "core/variant/typed_array.h"
#include "systems/rendering/rendering_system.h"

TextSystemManager *TextSystemManager::singleton = nullptr;

void TextSystemManager::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_interface", "interface"), &TextSystemManager::add_interface);
	ClassRegistry::bind_method(D_METHOD("get_interface_count"), &TextSystemManager::get_interface_count);
	ClassRegistry::bind_method(D_METHOD("remove_interface", "interface"), &TextSystemManager::remove_interface);
	ClassRegistry::bind_method(D_METHOD("get_interface", "idx"), &TextSystemManager::get_interface);
	ClassRegistry::bind_method(D_METHOD("get_interfaces"), &TextSystemManager::get_interfaces);
	ClassRegistry::bind_method(D_METHOD("find_interface", "name"), &TextSystemManager::find_interface);

	ClassRegistry::bind_method(D_METHOD("set_primary_interface", "index"), &TextSystemManager::set_primary_interface);
	ClassRegistry::bind_method(D_METHOD("get_primary_interface"), &TextSystemManager::get_primary_interface);

	ADD_SIGNAL(MethodInfo("interface_added", PropertyInfo(Variant::STRING_NAME, "interface_name")));
	ADD_SIGNAL(MethodInfo("interface_removed", PropertyInfo(Variant::STRING_NAME, "interface_name")));
}

void TextSystemManager::add_interface(const Ref<TextSystem> &in_interface) {
	RETURN_IF(in_interface.is_null());

	for (int i = 0; i < interfaces.size(); i++) {
		if (interfaces[i] == in_interface) {
			PRINT_ERROR("TextSystem: Interface was already added.");
			return;
		};
	};

	interfaces.push_back(in_interface);
	print_verbose("TextSystem: Added interface \"" + in_interface->get_name() + "\" (" + in_interface->get_short_name() + ")");
	emit_signal(CACHED_NAME("interface_added"), in_interface->get_name());
}

void TextSystemManager::remove_interface(const Ref<TextSystem> &in_interface) {
	RETURN_IF(in_interface.is_null());
	RETURN_IF_MSG(in_interface == primary_interface, "TextSystem: Can't remove primary interface.");

	int idx = -1;
	for (int i = 0; i < interfaces.size(); i++) {
		if (interfaces[i] == in_interface) {
			idx = i;
			break;
		};
	};

	RETURN_IF_MSG(idx == -1, "Interface not found.");
	print_verbose("TextSystem: Removed interface \"" + in_interface->get_name() + "\" (" + in_interface->get_short_name() + ")");
	emit_signal(CACHED_NAME("interface_removed"), in_interface->get_name());
	interfaces.remove_at(idx);
}

int TextSystemManager::get_interface_count() const {
	return interfaces.size();
}

Ref<TextSystem> TextSystemManager::get_interface(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, interfaces.size(), nullptr);
	return interfaces[in_index];
}

Ref<TextSystem> TextSystemManager::find_interface(const String &in_name_arg) const {
	int idx = -1;
	for (int i = 0; i < interfaces.size(); i++) {
		if (interfaces[i]->get_name() == in_name_arg) {
			idx = i;
			break;
		};
	};

	RETURN_VALUE_IF_MSG(idx == -1, nullptr, "Interface not found.");
	return interfaces[idx];
}

TypedArray<Dictionary> TextSystemManager::get_interfaces() const {
	TypedArray<Dictionary> ret;

	for (int i = 0; i < interfaces.size(); i++) {
		Dictionary iface_info;

		iface_info["id"] = i;
		iface_info["name"] = interfaces[i]->get_name();
		iface_info["short_name"] = interfaces[i]->get_short_name();

		ret.push_back(iface_info);
	};

	return ret;
}

void TextSystemManager::set_primary_interface(const Ref<TextSystem> &in_primary_interface) {
	if (in_primary_interface.is_null()) {
		print_verbose("TextSystem: Clearing primary interface");
		primary_interface.unref();
	} else {
		primary_interface = in_primary_interface;
		print_verbose("TextSystem: Primary interface set to: \"" + primary_interface->get_name() + "\" (" + primary_interface->get_short_name() + ").");

		if (OS::get_singleton()->get_main_loop()) {
			OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_TEXT_SYSTEM_CHANGED);
		}
	}
}

TextSystemManager::TextSystemManager() {
	singleton = this;
}

TextSystemManager::~TextSystemManager() {
	if (primary_interface.is_valid()) {
		primary_interface.unref();
	}
	while (interfaces.size() > 0) {
		interfaces.remove_at(0);
	}
	singleton = nullptr;
}

/*************************************************************************/

bool Glyph::operator==(const Glyph &in_a_arg) const {
	return (in_a_arg.index == index) && (in_a_arg.font_rid == font_rid) && (in_a_arg.font_size == font_size) && (in_a_arg.start == start);
}

bool Glyph::operator!=(const Glyph &in_a_arg) const {
	return (in_a_arg.index != index) || (in_a_arg.font_rid != font_rid) || (in_a_arg.font_size != font_size) || (in_a_arg.start != start);
}

bool Glyph::operator<(const Glyph &in_a_arg) const {
	if (in_a_arg.start == start) {
		if (in_a_arg.count == count) {
			if ((in_a_arg.flags & TextSystem::GRAPHEME_IS_VIRTUAL) == TextSystem::GRAPHEME_IS_VIRTUAL) {
				return true;
			} else {
				return false;
			}
		}
		return in_a_arg.count > count;
	}
	return in_a_arg.start < start;
}

bool Glyph::operator>(const Glyph &in_a_arg) const {
	if (in_a_arg.start == start) {
		if (in_a_arg.count == count) {
			if ((in_a_arg.flags & TextSystem::GRAPHEME_IS_VIRTUAL) == TextSystem::GRAPHEME_IS_VIRTUAL) {
				return false;
			} else {
				return true;
			}
		}
		return in_a_arg.count < count;
	}
	return in_a_arg.start > start;
}

double TextSystem::vp_oversampling = 0.0;

void TextSystem::register_members() {
	ClassRegistry::bind_method(D_METHOD("has_feature", "feature"), &TextSystem::has_feature);
	ClassRegistry::bind_method(D_METHOD("get_name"), &TextSystem::get_name);
	ClassRegistry::bind_method(D_METHOD("get_short_name"), &TextSystem::get_short_name);
	ClassRegistry::bind_method(D_METHOD("get_features"), &TextSystem::get_features);
	ClassRegistry::bind_method(D_METHOD("load_support_data", "filename"), &TextSystem::load_support_data);

	ClassRegistry::bind_method(D_METHOD("get_support_data_filename"), &TextSystem::get_support_data_filename);
	ClassRegistry::bind_method(D_METHOD("get_support_data_info"), &TextSystem::get_support_data_info);
	ClassRegistry::bind_method(D_METHOD("save_support_data", "filename"), &TextSystem::save_support_data);
	ClassRegistry::bind_method(D_METHOD("get_support_data"), &TextSystem::get_support_data);
	ClassRegistry::bind_method(D_METHOD("is_locale_using_support_data", "locale"), &TextSystem::is_locale_using_support_data);

	ClassRegistry::bind_method(D_METHOD("is_locale_right_to_left", "locale"), &TextSystem::is_locale_right_to_left);

	ClassRegistry::bind_method(D_METHOD("name_to_tag", "name"), &TextSystem::name_to_tag);
	ClassRegistry::bind_method(D_METHOD("tag_to_name", "tag"), &TextSystem::tag_to_name);

	ClassRegistry::bind_method(D_METHOD("has", "rid"), &TextSystem::has);
	ClassRegistry::bind_method(D_METHOD("free_rid", "rid"), &TextSystem::free_rid);

	/* Font Interface */

	ClassRegistry::bind_method(D_METHOD("create_font"), &TextSystem::create_font);
	ClassRegistry::bind_method(D_METHOD("create_font_linked_variation", "font_rid"), &TextSystem::create_font_linked_variation);

	ClassRegistry::bind_method(D_METHOD("font_set_data", "font_rid", "data"), &TextSystem::font_set_data);

	ClassRegistry::bind_method(D_METHOD("font_set_face_index", "font_rid", "face_index"), &TextSystem::font_set_face_index);
	ClassRegistry::bind_method(D_METHOD("font_get_face_index", "font_rid"), &TextSystem::font_get_face_index);

	ClassRegistry::bind_method(D_METHOD("font_get_face_count", "font_rid"), &TextSystem::font_get_face_count);

	ClassRegistry::bind_method(D_METHOD("font_set_style", "font_rid", "style"), &TextSystem::font_set_style);
	ClassRegistry::bind_method(D_METHOD("font_get_style", "font_rid"), &TextSystem::font_get_style);

	ClassRegistry::bind_method(D_METHOD("font_set_name", "font_rid", "name"), &TextSystem::font_set_name);
	ClassRegistry::bind_method(D_METHOD("font_get_name", "font_rid"), &TextSystem::font_get_name);
	ClassRegistry::bind_method(D_METHOD("font_get_ot_name_strings", "font_rid"), &TextSystem::font_get_ot_name_strings);

	ClassRegistry::bind_method(D_METHOD("font_set_style_name", "font_rid", "name"), &TextSystem::font_set_style_name);
	ClassRegistry::bind_method(D_METHOD("font_get_style_name", "font_rid"), &TextSystem::font_get_style_name);

	ClassRegistry::bind_method(D_METHOD("font_set_weight", "font_rid", "weight"), &TextSystem::font_set_weight);
	ClassRegistry::bind_method(D_METHOD("font_get_weight", "font_rid"), &TextSystem::font_get_weight);

	ClassRegistry::bind_method(D_METHOD("font_set_stretch", "font_rid", "weight"), &TextSystem::font_set_stretch);
	ClassRegistry::bind_method(D_METHOD("font_get_stretch", "font_rid"), &TextSystem::font_get_stretch);

	ClassRegistry::bind_method(D_METHOD("font_set_antialiasing", "font_rid", "antialiasing"), &TextSystem::font_set_antialiasing);
	ClassRegistry::bind_method(D_METHOD("font_get_antialiasing", "font_rid"), &TextSystem::font_get_antialiasing);

	ClassRegistry::bind_method(D_METHOD("font_set_disable_embedded_bitmaps", "font_rid", "disable_embedded_bitmaps"), &TextSystem::font_set_disable_embedded_bitmaps);
	ClassRegistry::bind_method(D_METHOD("font_get_disable_embedded_bitmaps", "font_rid"), &TextSystem::font_get_disable_embedded_bitmaps);

	ClassRegistry::bind_method(D_METHOD("font_set_generate_mipmaps", "font_rid", "generate_mipmaps"), &TextSystem::font_set_generate_mipmaps);
	ClassRegistry::bind_method(D_METHOD("font_get_generate_mipmaps", "font_rid"), &TextSystem::font_get_generate_mipmaps);

	ClassRegistry::bind_method(D_METHOD("font_set_multichannel_signed_distance_field", "font_rid", "msdf"), &TextSystem::font_set_multichannel_signed_distance_field);
	ClassRegistry::bind_method(D_METHOD("font_is_multichannel_signed_distance_field", "font_rid"), &TextSystem::font_is_multichannel_signed_distance_field);

	ClassRegistry::bind_method(D_METHOD("font_set_msdf_pixel_range", "font_rid", "msdf_pixel_range"), &TextSystem::font_set_msdf_pixel_range);
	ClassRegistry::bind_method(D_METHOD("font_get_msdf_pixel_range", "font_rid"), &TextSystem::font_get_msdf_pixel_range);

	ClassRegistry::bind_method(D_METHOD("font_set_msdf_size", "font_rid", "msdf_size"), &TextSystem::font_set_msdf_size);
	ClassRegistry::bind_method(D_METHOD("font_get_msdf_size", "font_rid"), &TextSystem::font_get_msdf_size);

	ClassRegistry::bind_method(D_METHOD("font_set_fixed_size", "font_rid", "fixed_size"), &TextSystem::font_set_fixed_size);
	ClassRegistry::bind_method(D_METHOD("font_get_fixed_size", "font_rid"), &TextSystem::font_get_fixed_size);

	ClassRegistry::bind_method(D_METHOD("font_set_fixed_size_scale_mode", "font_rid", "fixed_size_scale_mode"), &TextSystem::font_set_fixed_size_scale_mode);
	ClassRegistry::bind_method(D_METHOD("font_get_fixed_size_scale_mode", "font_rid"), &TextSystem::font_get_fixed_size_scale_mode);

	ClassRegistry::bind_method(D_METHOD("font_set_allow_system_fallback", "font_rid", "allow_system_fallback"), &TextSystem::font_set_allow_system_fallback);
	ClassRegistry::bind_method(D_METHOD("font_is_allow_system_fallback", "font_rid"), &TextSystem::font_is_allow_system_fallback);
	ClassRegistry::bind_method(D_METHOD("font_clear_system_fallback_cache"), &TextSystem::font_clear_system_fallback_cache);

	ClassRegistry::bind_method(D_METHOD("font_set_force_autohinter", "font_rid", "force_autohinter"), &TextSystem::font_set_force_autohinter);
	ClassRegistry::bind_method(D_METHOD("font_is_force_autohinter", "font_rid"), &TextSystem::font_is_force_autohinter);

	ClassRegistry::bind_method(D_METHOD("font_set_modulate_color_glyphs", "font_rid", "modulate"), &TextSystem::font_set_modulate_color_glyphs);
	ClassRegistry::bind_method(D_METHOD("font_is_modulate_color_glyphs", "font_rid"), &TextSystem::font_is_modulate_color_glyphs);

	ClassRegistry::bind_method(D_METHOD("font_get_palette_count", "font_rid"), &TextSystem::font_get_palette_count);
	ClassRegistry::bind_method(D_METHOD("font_get_palette_name", "font_rid", "index"), &TextSystem::font_get_palette_name);
	ClassRegistry::bind_method(D_METHOD("font_get_palette_colors", "font_rid", "index"), &TextSystem::font_get_palette_colors);
	ClassRegistry::bind_method(D_METHOD("font_set_palette_custom_colors", "font_rid", "colors"), &TextSystem::font_set_palette_custom_colors);
	ClassRegistry::bind_method(D_METHOD("font_get_palette_custom_colors", "font_rid"), &TextSystem::font_get_palette_custom_colors);
	ClassRegistry::bind_method(D_METHOD("font_get_used_palette", "font_rid"), &TextSystem::font_get_used_palette);
	ClassRegistry::bind_method(D_METHOD("font_set_used_palette", "font_rid", "index"), &TextSystem::font_set_used_palette);

	ClassRegistry::bind_method(D_METHOD("font_set_hinting", "font_rid", "hinting"), &TextSystem::font_set_hinting);
	ClassRegistry::bind_method(D_METHOD("font_get_hinting", "font_rid"), &TextSystem::font_get_hinting);

	ClassRegistry::bind_method(D_METHOD("font_set_subpixel_positioning", "font_rid", "subpixel_positioning"), &TextSystem::font_set_subpixel_positioning);
	ClassRegistry::bind_method(D_METHOD("font_get_subpixel_positioning", "font_rid"), &TextSystem::font_get_subpixel_positioning);

	ClassRegistry::bind_method(D_METHOD("font_set_keep_rounding_remainders", "font_rid", "keep_rounding_remainders"), &TextSystem::font_set_keep_rounding_remainders);
	ClassRegistry::bind_method(D_METHOD("font_get_keep_rounding_remainders", "font_rid"), &TextSystem::font_get_keep_rounding_remainders);

	ClassRegistry::bind_method(D_METHOD("font_set_embolden", "font_rid", "strength"), &TextSystem::font_set_embolden);
	ClassRegistry::bind_method(D_METHOD("font_get_embolden", "font_rid"), &TextSystem::font_get_embolden);

	ClassRegistry::bind_method(D_METHOD("font_set_spacing", "font_rid", "spacing", "value"), &TextSystem::font_set_spacing);
	ClassRegistry::bind_method(D_METHOD("font_get_spacing", "font_rid", "spacing"), &TextSystem::font_get_spacing);

	ClassRegistry::bind_method(D_METHOD("font_set_baseline_offset", "font_rid", "baseline_offset"), &TextSystem::font_set_baseline_offset);
	ClassRegistry::bind_method(D_METHOD("font_get_baseline_offset", "font_rid"), &TextSystem::font_get_baseline_offset);

	ClassRegistry::bind_method(D_METHOD("font_set_transform", "font_rid", "transform"), &TextSystem::font_set_transform);
	ClassRegistry::bind_method(D_METHOD("font_get_transform", "font_rid"), &TextSystem::font_get_transform);

	ClassRegistry::bind_method(D_METHOD("font_set_variation_coordinates", "font_rid", "variation_coordinates"), &TextSystem::font_set_variation_coordinates);
	ClassRegistry::bind_method(D_METHOD("font_get_variation_coordinates", "font_rid"), &TextSystem::font_get_variation_coordinates);

	ClassRegistry::bind_method(D_METHOD("font_set_oversampling", "font_rid", "oversampling"), &TextSystem::font_set_oversampling);
	ClassRegistry::bind_method(D_METHOD("font_get_oversampling", "font_rid"), &TextSystem::font_get_oversampling);

	ClassRegistry::bind_method(D_METHOD("font_get_size_cache_list", "font_rid"), &TextSystem::font_get_size_cache_list);
	ClassRegistry::bind_method(D_METHOD("font_clear_size_cache", "font_rid"), &TextSystem::font_clear_size_cache);
	ClassRegistry::bind_method(D_METHOD("font_remove_size_cache", "font_rid", "size"), &TextSystem::font_remove_size_cache);
	ClassRegistry::bind_method(D_METHOD("font_get_size_cache_info", "font_rid"), &TextSystem::font_get_size_cache_info);

	ClassRegistry::bind_method(D_METHOD("font_set_ascent", "font_rid", "size", "ascent"), &TextSystem::font_set_ascent);
	ClassRegistry::bind_method(D_METHOD("font_get_ascent", "font_rid", "size"), &TextSystem::font_get_ascent);

	ClassRegistry::bind_method(D_METHOD("font_set_descent", "font_rid", "size", "descent"), &TextSystem::font_set_descent);
	ClassRegistry::bind_method(D_METHOD("font_get_descent", "font_rid", "size"), &TextSystem::font_get_descent);

	ClassRegistry::bind_method(D_METHOD("font_set_underline_position", "font_rid", "size", "underline_position"), &TextSystem::font_set_underline_position);
	ClassRegistry::bind_method(D_METHOD("font_get_underline_position", "font_rid", "size"), &TextSystem::font_get_underline_position);

	ClassRegistry::bind_method(D_METHOD("font_set_underline_thickness", "font_rid", "size", "underline_thickness"), &TextSystem::font_set_underline_thickness);
	ClassRegistry::bind_method(D_METHOD("font_get_underline_thickness", "font_rid", "size"), &TextSystem::font_get_underline_thickness);

	ClassRegistry::bind_method(D_METHOD("font_set_scale", "font_rid", "size", "scale"), &TextSystem::font_set_scale);
	ClassRegistry::bind_method(D_METHOD("font_get_scale", "font_rid", "size"), &TextSystem::font_get_scale);

	ClassRegistry::bind_method(D_METHOD("font_get_texture_count", "font_rid", "size"), &TextSystem::font_get_texture_count);
	ClassRegistry::bind_method(D_METHOD("font_clear_textures", "font_rid", "size"), &TextSystem::font_clear_textures);
	ClassRegistry::bind_method(D_METHOD("font_remove_texture", "font_rid", "size", "texture_index"), &TextSystem::font_remove_texture);

	ClassRegistry::bind_method(D_METHOD("font_set_texture_image", "font_rid", "size", "texture_index", "image"), &TextSystem::font_set_texture_image);
	ClassRegistry::bind_method(D_METHOD("font_get_texture_image", "font_rid", "size", "texture_index"), &TextSystem::font_get_texture_image);

	ClassRegistry::bind_method(D_METHOD("font_set_texture_offsets", "font_rid", "size", "texture_index", "offset"), &TextSystem::font_set_texture_offsets);
	ClassRegistry::bind_method(D_METHOD("font_get_texture_offsets", "font_rid", "size", "texture_index"), &TextSystem::font_get_texture_offsets);

	ClassRegistry::bind_method(D_METHOD("font_get_glyph_list", "font_rid", "size"), &TextSystem::font_get_glyph_list);
	ClassRegistry::bind_method(D_METHOD("font_clear_glyphs", "font_rid", "size"), &TextSystem::font_clear_glyphs);
	ClassRegistry::bind_method(D_METHOD("font_remove_glyph", "font_rid", "size", "glyph"), &TextSystem::font_remove_glyph);

	ClassRegistry::bind_method(D_METHOD("font_get_glyph_advance", "font_rid", "size", "glyph"), &TextSystem::font_get_glyph_advance);
	ClassRegistry::bind_method(D_METHOD("font_set_glyph_advance", "font_rid", "size", "glyph", "advance"), &TextSystem::font_set_glyph_advance);

	ClassRegistry::bind_method(D_METHOD("font_get_glyph_offset", "font_rid", "size", "glyph"), &TextSystem::font_get_glyph_offset);
	ClassRegistry::bind_method(D_METHOD("font_set_glyph_offset", "font_rid", "size", "glyph", "offset"), &TextSystem::font_set_glyph_offset);

	ClassRegistry::bind_method(D_METHOD("font_get_glyph_size", "font_rid", "size", "glyph"), &TextSystem::font_get_glyph_size);
	ClassRegistry::bind_method(D_METHOD("font_set_glyph_size", "font_rid", "size", "glyph", "gl_size"), &TextSystem::font_set_glyph_size);

	ClassRegistry::bind_method(D_METHOD("font_get_glyph_uv_rect", "font_rid", "size", "glyph"), &TextSystem::font_get_glyph_uv_rect);
	ClassRegistry::bind_method(D_METHOD("font_set_glyph_uv_rect", "font_rid", "size", "glyph", "uv_rect"), &TextSystem::font_set_glyph_uv_rect);

	ClassRegistry::bind_method(D_METHOD("font_get_glyph_texture_idx", "font_rid", "size", "glyph"), &TextSystem::font_get_glyph_texture_idx);
	ClassRegistry::bind_method(D_METHOD("font_set_glyph_texture_idx", "font_rid", "size", "glyph", "texture_idx"), &TextSystem::font_set_glyph_texture_idx);

	ClassRegistry::bind_method(D_METHOD("font_get_glyph_texture_rid", "font_rid", "size", "glyph"), &TextSystem::font_get_glyph_texture_rid);
	ClassRegistry::bind_method(D_METHOD("font_get_glyph_texture_size", "font_rid", "size", "glyph"), &TextSystem::font_get_glyph_texture_size);

	ClassRegistry::bind_method(D_METHOD("font_get_glyph_contours", "font", "size", "index"), &TextSystem::font_get_glyph_contours);

	ClassRegistry::bind_method(D_METHOD("font_get_kerning_list", "font_rid", "size"), &TextSystem::font_get_kerning_list);
	ClassRegistry::bind_method(D_METHOD("font_clear_kerning_map", "font_rid", "size"), &TextSystem::font_clear_kerning_map);
	ClassRegistry::bind_method(D_METHOD("font_remove_kerning", "font_rid", "size", "glyph_pair"), &TextSystem::font_remove_kerning);

	ClassRegistry::bind_method(D_METHOD("font_set_kerning", "font_rid", "size", "glyph_pair", "kerning"), &TextSystem::font_set_kerning);
	ClassRegistry::bind_method(D_METHOD("font_get_kerning", "font_rid", "size", "glyph_pair"), &TextSystem::font_get_kerning);

	ClassRegistry::bind_method(D_METHOD("font_get_glyph_index", "font_rid", "size", "char", "variation_selector"), &TextSystem::font_get_glyph_index);
	ClassRegistry::bind_method(D_METHOD("font_get_char_from_glyph_index", "font_rid", "size", "glyph_index"), &TextSystem::font_get_char_from_glyph_index);

	ClassRegistry::bind_method(D_METHOD("font_has_char", "font_rid", "char"), &TextSystem::font_has_char);
	ClassRegistry::bind_method(D_METHOD("font_get_supported_chars", "font_rid"), &TextSystem::font_get_supported_chars);
	ClassRegistry::bind_method(D_METHOD("font_get_supported_glyphs", "font_rid"), &TextSystem::font_get_supported_glyphs);

	ClassRegistry::bind_method(D_METHOD("font_render_range", "font_rid", "size", "start", "end"), &TextSystem::font_render_range);
	ClassRegistry::bind_method(D_METHOD("font_render_glyph", "font_rid", "size", "index"), &TextSystem::font_render_glyph);

	ClassRegistry::bind_method(D_METHOD("font_draw_glyph", "font_rid", "canvas", "size", "pos", "index", "color", "oversampling"), &TextSystem::font_draw_glyph, DEFVAL(Color(1, 1, 1)), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("font_draw_glyph_outline", "font_rid", "canvas", "size", "outline_size", "pos", "index", "color", "oversampling"), &TextSystem::font_draw_glyph_outline, DEFVAL(Color(1, 1, 1)), DEFVAL(0.0));

	ClassRegistry::bind_method(D_METHOD("font_is_language_supported", "font_rid", "language"), &TextSystem::font_is_language_supported);
	ClassRegistry::bind_method(D_METHOD("font_set_language_support_override", "font_rid", "language", "supported"), &TextSystem::font_set_language_support_override);
	ClassRegistry::bind_method(D_METHOD("font_get_language_support_override", "font_rid", "language"), &TextSystem::font_get_language_support_override);
	ClassRegistry::bind_method(D_METHOD("font_remove_language_support_override", "font_rid", "language"), &TextSystem::font_remove_language_support_override);
	ClassRegistry::bind_method(D_METHOD("font_get_language_support_overrides", "font_rid"), &TextSystem::font_get_language_support_overrides);

	ClassRegistry::bind_method(D_METHOD("font_is_script_supported", "font_rid", "script"), &TextSystem::font_is_script_supported);
	ClassRegistry::bind_method(D_METHOD("font_set_script_support_override", "font_rid", "script", "supported"), &TextSystem::font_set_script_support_override);
	ClassRegistry::bind_method(D_METHOD("font_get_script_support_override", "font_rid", "script"), &TextSystem::font_get_script_support_override);
	ClassRegistry::bind_method(D_METHOD("font_remove_script_support_override", "font_rid", "script"), &TextSystem::font_remove_script_support_override);
	ClassRegistry::bind_method(D_METHOD("font_get_script_support_overrides", "font_rid"), &TextSystem::font_get_script_support_overrides);

	ClassRegistry::bind_method(D_METHOD("font_set_opentype_feature_overrides", "font_rid", "overrides"), &TextSystem::font_set_opentype_feature_overrides);
	ClassRegistry::bind_method(D_METHOD("font_get_opentype_feature_overrides", "font_rid"), &TextSystem::font_get_opentype_feature_overrides);

	ClassRegistry::bind_method(D_METHOD("font_supported_feature_list", "font_rid"), &TextSystem::font_supported_feature_list);
	ClassRegistry::bind_method(D_METHOD("font_supported_variation_list", "font_rid"), &TextSystem::font_supported_variation_list);

	ClassRegistry::bind_method(D_METHOD("get_hex_code_box_size", "size", "index"), &TextSystem::get_hex_code_box_size);
	ClassRegistry::bind_method(D_METHOD("draw_hex_code_box", "canvas", "size", "pos", "index", "color"), &TextSystem::draw_hex_code_box);

	/* Shaped text buffer interface */

	ClassRegistry::bind_method(D_METHOD("create_shaped_text", "direction", "orientation"), &TextSystem::create_shaped_text, DEFVAL(DIRECTION_AUTO), DEFVAL(ORIENTATION_HORIZONTAL));

	ClassRegistry::bind_method(D_METHOD("shaped_text_clear", "rid"), &TextSystem::shaped_text_clear);
	ClassRegistry::bind_method(D_METHOD("shaped_text_duplicate", "rid"), &TextSystem::shaped_text_duplicate);

	ClassRegistry::bind_method(D_METHOD("shaped_text_set_direction", "shaped", "direction"), &TextSystem::shaped_text_set_direction, DEFVAL(DIRECTION_AUTO));
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_direction", "shaped"), &TextSystem::shaped_text_get_direction);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_inferred_direction", "shaped"), &TextSystem::shaped_text_get_inferred_direction);

	ClassRegistry::bind_method(D_METHOD("shaped_text_set_bidi_override", "shaped", "override"), &TextSystem::shaped_text_set_bidi_override);

	ClassRegistry::bind_method(D_METHOD("shaped_text_set_custom_punctuation", "shaped", "punct"), &TextSystem::shaped_text_set_custom_punctuation);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_custom_punctuation", "shaped"), &TextSystem::shaped_text_get_custom_punctuation);

	ClassRegistry::bind_method(D_METHOD("shaped_text_set_custom_ellipsis", "shaped", "char"), &TextSystem::shaped_text_set_custom_ellipsis);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_custom_ellipsis", "shaped"), &TextSystem::shaped_text_get_custom_ellipsis);

	ClassRegistry::bind_method(D_METHOD("shaped_text_set_orientation", "shaped", "orientation"), &TextSystem::shaped_text_set_orientation, DEFVAL(ORIENTATION_HORIZONTAL));
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_orientation", "shaped"), &TextSystem::shaped_text_get_orientation);

	ClassRegistry::bind_method(D_METHOD("shaped_text_set_preserve_invalid", "shaped", "enabled"), &TextSystem::shaped_text_set_preserve_invalid);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_preserve_invalid", "shaped"), &TextSystem::shaped_text_get_preserve_invalid);

	ClassRegistry::bind_method(D_METHOD("shaped_text_set_preserve_control", "shaped", "enabled"), &TextSystem::shaped_text_set_preserve_control);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_preserve_control", "shaped"), &TextSystem::shaped_text_get_preserve_control);

	ClassRegistry::bind_method(D_METHOD("shaped_text_set_spacing", "shaped", "spacing", "value"), &TextSystem::shaped_text_set_spacing);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_spacing", "shaped", "spacing"), &TextSystem::shaped_text_get_spacing);

	ClassRegistry::bind_method(D_METHOD("shaped_text_add_string", "shaped", "text", "fonts", "size", "opentype_features", "language", "meta"), &TextSystem::shaped_text_add_string, DEFVAL(Dictionary()), DEFVAL(""), DEFVAL(Variant()));
	ClassRegistry::bind_method(D_METHOD("shaped_text_add_object", "shaped", "key", "size", "inline_align", "length", "baseline"), &TextSystem::shaped_text_add_object, DEFVAL(INLINE_ALIGNMENT_CENTER), DEFVAL(1), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("shaped_text_resize_object", "shaped", "key", "size", "inline_align", "baseline"), &TextSystem::shaped_text_resize_object, DEFVAL(INLINE_ALIGNMENT_CENTER), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("shaped_text_has_object", "shaped", "key"), &TextSystem::shaped_text_has_object);
	ClassRegistry::bind_method(D_METHOD("shaped_get_text", "shaped"), &TextSystem::shaped_get_text);

	ClassRegistry::bind_method(D_METHOD("shaped_get_span_count", "shaped"), &TextSystem::shaped_get_span_count);
	ClassRegistry::bind_method(D_METHOD("shaped_get_span_meta", "shaped", "index"), &TextSystem::shaped_get_span_meta);
	ClassRegistry::bind_method(D_METHOD("shaped_get_span_embedded_object", "shaped", "index"), &TextSystem::shaped_get_span_embedded_object);
	ClassRegistry::bind_method(D_METHOD("shaped_get_span_text", "shaped", "index"), &TextSystem::shaped_get_span_text);
	ClassRegistry::bind_method(D_METHOD("shaped_get_span_object", "shaped", "index"), &TextSystem::shaped_get_span_object);
	ClassRegistry::bind_method(D_METHOD("shaped_set_span_update_font", "shaped", "index", "fonts", "size", "opentype_features"), &TextSystem::shaped_set_span_update_font, DEFVAL(Dictionary()));

	ClassRegistry::bind_method(D_METHOD("shaped_get_run_count", "shaped"), &TextSystem::shaped_get_run_count);
	ClassRegistry::bind_method(D_METHOD("shaped_get_run_text", "shaped", "index"), &TextSystem::shaped_get_run_text);
	ClassRegistry::bind_method(D_METHOD("shaped_get_run_range", "shaped", "index"), &TextSystem::shaped_get_run_range);
	ClassRegistry::bind_method(D_METHOD("shaped_get_run_glyph_range", "shaped", "index"), &TextSystem::shaped_get_run_glyph_range);
	ClassRegistry::bind_method(D_METHOD("shaped_get_run_font_rid", "shaped", "index"), &TextSystem::shaped_get_run_font_rid);
	ClassRegistry::bind_method(D_METHOD("shaped_get_run_font_size", "shaped", "index"), &TextSystem::shaped_get_run_font_size);
	ClassRegistry::bind_method(D_METHOD("shaped_get_run_language", "shaped", "index"), &TextSystem::shaped_get_run_language);
	ClassRegistry::bind_method(D_METHOD("shaped_get_run_direction", "shaped", "index"), &TextSystem::shaped_get_run_direction);
	ClassRegistry::bind_method(D_METHOD("shaped_get_run_object", "shaped", "index"), &TextSystem::shaped_get_run_object);

	ClassRegistry::bind_method(D_METHOD("shaped_text_substr", "shaped", "start", "length"), &TextSystem::shaped_text_substr);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_parent", "shaped"), &TextSystem::shaped_text_get_parent);
	ClassRegistry::bind_method(D_METHOD("shaped_text_fit_to_width", "shaped", "width", "justification_flags"), &TextSystem::shaped_text_fit_to_width, DEFVAL(JUSTIFICATION_WORD_BOUND | JUSTIFICATION_KASHIDA));
	ClassRegistry::bind_method(D_METHOD("shaped_text_tab_align", "shaped", "tab_stops"), &TextSystem::shaped_text_tab_align);

	ClassRegistry::bind_method(D_METHOD("shaped_text_shape", "shaped"), &TextSystem::shaped_text_shape);
	ClassRegistry::bind_method(D_METHOD("shaped_text_is_ready", "shaped"), &TextSystem::shaped_text_is_ready);
	ClassRegistry::bind_method(D_METHOD("shaped_text_has_visible_chars", "shaped"), &TextSystem::shaped_text_has_visible_chars);

	ClassRegistry::bind_method(D_METHOD("shaped_text_get_glyphs", "shaped"), &TextSystem::_shaped_text_get_glyphs_wrapper);
	ClassRegistry::bind_method(D_METHOD("shaped_text_sort_logical", "shaped"), &TextSystem::_shaped_text_sort_logical_wrapper);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_glyph_count", "shaped"), &TextSystem::shaped_text_get_glyph_count);

	ClassRegistry::bind_method(D_METHOD("shaped_text_get_range", "shaped"), &TextSystem::shaped_text_get_range);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_line_breaks_adv", "shaped", "width", "start", "once", "break_flags"), &TextSystem::shaped_text_get_line_breaks_adv, DEFVAL(0), DEFVAL(true), DEFVAL(BREAK_MANDATORY | BREAK_WORD_BOUND));
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_line_breaks", "shaped", "width", "start", "break_flags"), &TextSystem::shaped_text_get_line_breaks, DEFVAL(0), DEFVAL(BREAK_MANDATORY | BREAK_WORD_BOUND));
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_word_breaks", "shaped", "grapheme_flags", "skip_grapheme_flags"), &TextSystem::shaped_text_get_word_breaks, DEFVAL(GRAPHEME_IS_SPACE | GRAPHEME_IS_PUNCTUATION), DEFVAL(GRAPHEME_IS_VIRTUAL));

	ClassRegistry::bind_method(D_METHOD("shaped_text_get_trim_pos", "shaped"), &TextSystem::shaped_text_get_trim_pos);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_ellipsis_pos", "shaped"), &TextSystem::shaped_text_get_ellipsis_pos);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_ellipsis_glyphs", "shaped"), &TextSystem::_shaped_text_get_ellipsis_glyphs_wrapper);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_ellipsis_glyph_count", "shaped"), &TextSystem::shaped_text_get_ellipsis_glyph_count);

	ClassRegistry::bind_method(D_METHOD("shaped_text_overrun_trim_to_width", "shaped", "width", "overrun_trim_flags"), &TextSystem::shaped_text_overrun_trim_to_width, DEFVAL(0), DEFVAL(OVERRUN_NO_TRIM));

	ClassRegistry::bind_method(D_METHOD("shaped_text_get_objects", "shaped"), &TextSystem::shaped_text_get_objects);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_object_rect", "shaped", "key"), &TextSystem::shaped_text_get_object_rect);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_object_range", "shaped", "key"), &TextSystem::shaped_text_get_object_range);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_object_glyph", "shaped", "key"), &TextSystem::shaped_text_get_object_glyph);

	ClassRegistry::bind_method(D_METHOD("shaped_text_get_size", "shaped"), &TextSystem::shaped_text_get_size);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_ascent", "shaped"), &TextSystem::shaped_text_get_ascent);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_descent", "shaped"), &TextSystem::shaped_text_get_descent);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_width", "shaped"), &TextSystem::shaped_text_get_width);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_underline_position", "shaped"), &TextSystem::shaped_text_get_underline_position);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_underline_thickness", "shaped"), &TextSystem::shaped_text_get_underline_thickness);

	ClassRegistry::bind_method(D_METHOD("shaped_text_get_carets", "shaped", "position"), &TextSystem::_shaped_text_get_carets_wrapper);
	ClassRegistry::bind_method(D_METHOD("shaped_text_get_selection", "shaped", "start", "end"), &TextSystem::shaped_text_get_selection);

	ClassRegistry::bind_method(D_METHOD("shaped_text_hit_test_grapheme", "shaped", "coords"), &TextSystem::shaped_text_hit_test_grapheme);
	ClassRegistry::bind_method(D_METHOD("shaped_text_hit_test_position", "shaped", "coords"), &TextSystem::shaped_text_hit_test_position);

	ClassRegistry::bind_method(D_METHOD("shaped_text_get_grapheme_bounds", "shaped", "pos"), &TextSystem::shaped_text_get_grapheme_bounds);
	ClassRegistry::bind_method(D_METHOD("shaped_text_next_grapheme_pos", "shaped", "pos"), &TextSystem::shaped_text_next_grapheme_pos);
	ClassRegistry::bind_method(D_METHOD("shaped_text_prev_grapheme_pos", "shaped", "pos"), &TextSystem::shaped_text_prev_grapheme_pos);

	ClassRegistry::bind_method(D_METHOD("shaped_text_get_character_breaks", "shaped"), &TextSystem::shaped_text_get_character_breaks);
	ClassRegistry::bind_method(D_METHOD("shaped_text_next_character_pos", "shaped", "pos"), &TextSystem::shaped_text_next_character_pos);
	ClassRegistry::bind_method(D_METHOD("shaped_text_prev_character_pos", "shaped", "pos"), &TextSystem::shaped_text_prev_character_pos);
	ClassRegistry::bind_method(D_METHOD("shaped_text_closest_character_pos", "shaped", "pos"), &TextSystem::shaped_text_closest_character_pos);

	ClassRegistry::bind_method(D_METHOD("shaped_text_draw", "shaped", "canvas", "pos", "clip_l", "clip_r", "color", "oversampling"), &TextSystem::shaped_text_draw, DEFVAL(-1), DEFVAL(-1), DEFVAL(Color(1, 1, 1)), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("shaped_text_draw_outline", "shaped", "canvas", "pos", "clip_l", "clip_r", "outline_size", "color", "oversampling"), &TextSystem::shaped_text_draw_outline, DEFVAL(-1), DEFVAL(-1), DEFVAL(1), DEFVAL(Color(1, 1, 1)), DEFVAL(0.0));

	ClassRegistry::bind_method(D_METHOD("shaped_text_get_dominant_direction_in_range", "shaped", "start", "end"), &TextSystem::shaped_text_get_dominant_direction_in_range);

	ClassRegistry::bind_method(D_METHOD("string_get_word_breaks", "string", "language", "chars_per_line"), &TextSystem::string_get_word_breaks, DEFVAL(""), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("string_get_character_breaks", "string", "language"), &TextSystem::string_get_character_breaks, DEFVAL(""));

	ClassRegistry::bind_method(D_METHOD("is_confusable", "string", "dict"), &TextSystem::is_confusable);
	ClassRegistry::bind_method(D_METHOD("spoof_check", "string"), &TextSystem::spoof_check);

	ClassRegistry::bind_method(D_METHOD("strip_diacritics", "string"), &TextSystem::strip_diacritics);
	ClassRegistry::bind_method(D_METHOD("is_valid_identifier", "string"), &TextSystem::is_valid_identifier);
	ClassRegistry::bind_method(D_METHOD("is_valid_letter", "unicode"), &TextSystem::is_valid_letter);

	ClassRegistry::bind_method(D_METHOD("string_to_upper", "string", "language"), &TextSystem::string_to_upper, DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("string_to_lower", "string", "language"), &TextSystem::string_to_lower, DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("string_to_title", "string", "language"), &TextSystem::string_to_title, DEFVAL(""));

	ClassRegistry::bind_method(D_METHOD("parse_structured_text", "parser_type", "args", "text"), &TextSystem::parse_structured_text);

	/* Font AA */
	BIND_ENUM_VALUE(FONT_ANTIALIASING_NONE);
	BIND_ENUM_VALUE(FONT_ANTIALIASING_GRAY);
	BIND_ENUM_VALUE(FONT_ANTIALIASING_LCD);

	BIND_ENUM_VALUE(FONT_LCD_SUBPIXEL_LAYOUT_NONE);
	BIND_ENUM_VALUE(FONT_LCD_SUBPIXEL_LAYOUT_HRGB);
	BIND_ENUM_VALUE(FONT_LCD_SUBPIXEL_LAYOUT_HBGR);
	BIND_ENUM_VALUE(FONT_LCD_SUBPIXEL_LAYOUT_VRGB);
	BIND_ENUM_VALUE(FONT_LCD_SUBPIXEL_LAYOUT_VBGR);
	BIND_ENUM_VALUE(FONT_LCD_SUBPIXEL_LAYOUT_MAX);

	/* Direction */
	BIND_ENUM_VALUE(DIRECTION_AUTO);
	BIND_ENUM_VALUE(DIRECTION_LTR);
	BIND_ENUM_VALUE(DIRECTION_RTL);
	BIND_ENUM_VALUE(DIRECTION_INHERITED);

	/* Orientation */
	BIND_ENUM_VALUE(ORIENTATION_HORIZONTAL);
	BIND_ENUM_VALUE(ORIENTATION_VERTICAL);

	/* JustificationFlag */
	BIND_FLAG_VALUE(JUSTIFICATION_NONE);
	BIND_FLAG_VALUE(JUSTIFICATION_KASHIDA);
	BIND_FLAG_VALUE(JUSTIFICATION_WORD_BOUND);
	BIND_FLAG_VALUE(JUSTIFICATION_TRIM_EDGE_SPACES);
	BIND_FLAG_VALUE(JUSTIFICATION_AFTER_LAST_TAB);
	BIND_FLAG_VALUE(JUSTIFICATION_CONSTRAIN_ELLIPSIS);
	BIND_FLAG_VALUE(JUSTIFICATION_SKIP_LAST_LINE);
	BIND_FLAG_VALUE(JUSTIFICATION_SKIP_LAST_LINE_WITH_VISIBLE_CHARS);
	BIND_FLAG_VALUE(JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE);

	/* AutowrapMode */
	BIND_ENUM_VALUE(AUTOWRAP_OFF);
	BIND_ENUM_VALUE(AUTOWRAP_ARBITRARY);
	BIND_ENUM_VALUE(AUTOWRAP_WORD);
	BIND_ENUM_VALUE(AUTOWRAP_WORD_SMART);

	/* LineBreakFlag */
	BIND_FLAG_VALUE(BREAK_NONE);
	BIND_FLAG_VALUE(BREAK_MANDATORY);
	BIND_FLAG_VALUE(BREAK_WORD_BOUND);
	BIND_FLAG_VALUE(BREAK_GRAPHEME_BOUND);
	BIND_FLAG_VALUE(BREAK_ADAPTIVE);
	BIND_FLAG_VALUE(BREAK_TRIM_INDENT);
	BIND_FLAG_VALUE(BREAK_TRIM_START_EDGE_SPACES);
	BIND_FLAG_VALUE(BREAK_TRIM_END_EDGE_SPACES);

	/* VisibleCharactersBehavior */
	BIND_ENUM_VALUE(VC_CHARS_BEFORE_SHAPING);
	BIND_ENUM_VALUE(VC_CHARS_AFTER_SHAPING);
	BIND_ENUM_VALUE(VC_GLYPHS_AUTO);
	BIND_ENUM_VALUE(VC_GLYPHS_LTR);
	BIND_ENUM_VALUE(VC_GLYPHS_RTL);

	/* OverrunBehavior */
	BIND_ENUM_VALUE(OVERRUN_NO_TRIMMING);
	BIND_ENUM_VALUE(OVERRUN_TRIM_CHAR);
	BIND_ENUM_VALUE(OVERRUN_TRIM_WORD);
	BIND_ENUM_VALUE(OVERRUN_TRIM_ELLIPSIS);
	BIND_ENUM_VALUE(OVERRUN_TRIM_WORD_ELLIPSIS);
	BIND_ENUM_VALUE(OVERRUN_TRIM_ELLIPSIS_FORCE);
	BIND_ENUM_VALUE(OVERRUN_TRIM_WORD_ELLIPSIS_FORCE);

	/* TextOverrunFlag */
	BIND_FLAG_VALUE(OVERRUN_NO_TRIM);
	BIND_FLAG_VALUE(OVERRUN_TRIM);
	BIND_FLAG_VALUE(OVERRUN_TRIM_WORD_ONLY);
	BIND_FLAG_VALUE(OVERRUN_ADD_ELLIPSIS);
	BIND_FLAG_VALUE(OVERRUN_ENFORCE_ELLIPSIS);
	BIND_FLAG_VALUE(OVERRUN_JUSTIFICATION_AWARE);
	BIND_FLAG_VALUE(OVERRUN_SHORT_STRING_ELLIPSIS);

	/* GraphemeFlag */
	BIND_FLAG_VALUE(GRAPHEME_IS_VALID);
	BIND_FLAG_VALUE(GRAPHEME_IS_RTL);
	BIND_FLAG_VALUE(GRAPHEME_IS_VIRTUAL);
	BIND_FLAG_VALUE(GRAPHEME_IS_SPACE);
	BIND_FLAG_VALUE(GRAPHEME_IS_BREAK_HARD);
	BIND_FLAG_VALUE(GRAPHEME_IS_BREAK_SOFT);
	BIND_FLAG_VALUE(GRAPHEME_IS_TAB);
	BIND_FLAG_VALUE(GRAPHEME_IS_ELONGATION);
	BIND_FLAG_VALUE(GRAPHEME_IS_PUNCTUATION);
	BIND_FLAG_VALUE(GRAPHEME_IS_UNDERSCORE);
	BIND_FLAG_VALUE(GRAPHEME_IS_CONNECTED);
	BIND_FLAG_VALUE(GRAPHEME_IS_SAFE_TO_INSERT_TATWEEL);
	BIND_FLAG_VALUE(GRAPHEME_IS_EMBEDDED_OBJECT);
	BIND_FLAG_VALUE(GRAPHEME_IS_SOFT_HYPHEN);

	/* Hinting */
	BIND_ENUM_VALUE(HINTING_NONE);
	BIND_ENUM_VALUE(HINTING_LIGHT);
	BIND_ENUM_VALUE(HINTING_NORMAL);

	/* SubpixelPositioning */
	BIND_ENUM_VALUE(SUBPIXEL_POSITIONING_DISABLED);
	BIND_ENUM_VALUE(SUBPIXEL_POSITIONING_AUTO);
	BIND_ENUM_VALUE(SUBPIXEL_POSITIONING_ONE_HALF);
	BIND_ENUM_VALUE(SUBPIXEL_POSITIONING_ONE_QUARTER);
	BIND_ENUM_VALUE(SUBPIXEL_POSITIONING_ONE_HALF_MAX_SIZE);
	BIND_ENUM_VALUE(SUBPIXEL_POSITIONING_ONE_QUARTER_MAX_SIZE);

	/* Feature */
	BIND_ENUM_VALUE(FEATURE_SIMPLE_LAYOUT);
	BIND_ENUM_VALUE(FEATURE_BIDI_LAYOUT);
	BIND_ENUM_VALUE(FEATURE_VERTICAL_LAYOUT);
	BIND_ENUM_VALUE(FEATURE_SHAPING);
	BIND_ENUM_VALUE(FEATURE_KASHIDA_JUSTIFICATION);
	BIND_ENUM_VALUE(FEATURE_BREAK_ITERATORS);
	BIND_ENUM_VALUE(FEATURE_FONT_BITMAP);
	BIND_ENUM_VALUE(FEATURE_FONT_DYNAMIC);
	BIND_ENUM_VALUE(FEATURE_FONT_MSDF);
	BIND_ENUM_VALUE(FEATURE_FONT_SYSTEM);
	BIND_ENUM_VALUE(FEATURE_FONT_VARIABLE);
	BIND_ENUM_VALUE(FEATURE_CONTEXT_SENSITIVE_CASE_CONVERSION);
	BIND_ENUM_VALUE(FEATURE_USE_SUPPORT_DATA);
	BIND_ENUM_VALUE(FEATURE_UNICODE_IDENTIFIERS);
	BIND_ENUM_VALUE(FEATURE_UNICODE_SECURITY);

	/* FT Contour Point Types */
	BIND_ENUM_VALUE(CONTOUR_CURVE_TAG_ON);
	BIND_ENUM_VALUE(CONTOUR_CURVE_TAG_OFF_CONIC);
	BIND_ENUM_VALUE(CONTOUR_CURVE_TAG_OFF_CUBIC);

	/* Font Spacing */
	BIND_ENUM_VALUE(SPACING_GLYPH);
	BIND_ENUM_VALUE(SPACING_SPACE);
	BIND_ENUM_VALUE(SPACING_TOP);
	BIND_ENUM_VALUE(SPACING_BOTTOM);
	BIND_ENUM_VALUE(SPACING_MAX);

	/* Font Style */
	BIND_FLAG_VALUE(FONT_BOLD);
	BIND_FLAG_VALUE(FONT_ITALIC);
	BIND_FLAG_VALUE(FONT_FIXED_WIDTH);

	/* Structured text parser */
	BIND_ENUM_VALUE(STRUCTURED_TEXT_DEFAULT);
	BIND_ENUM_VALUE(STRUCTURED_TEXT_URI);
	BIND_ENUM_VALUE(STRUCTURED_TEXT_FILE);
	BIND_ENUM_VALUE(STRUCTURED_TEXT_EMAIL);
	BIND_ENUM_VALUE(STRUCTURED_TEXT_LIST);
	BIND_ENUM_VALUE(STRUCTURED_TEXT_SOURCE_CODE);
	BIND_ENUM_VALUE(STRUCTURED_TEXT_CUSTOM);

	/* Fixed size scale mode */
	BIND_ENUM_VALUE(FIXED_SIZE_SCALE_DISABLE);
	BIND_ENUM_VALUE(FIXED_SIZE_SCALE_INTEGER_ONLY);
	BIND_ENUM_VALUE(FIXED_SIZE_SCALE_ENABLED);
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

int64_t TextSystem::name_to_tag(const String &in_name_arg) const {
	// No readable name, use tag string.
	return ot_tag_from_string(in_name_arg.replace("custom_", "").ascii().get_data(), -1);
}

_FORCE_INLINE_ void ot_tag_to_string(int32_t in_tag, char *in_buf_arg) {
	in_buf_arg[0] = (char)(uint8_t)(in_tag >> 24);
	in_buf_arg[1] = (char)(uint8_t)(in_tag >> 16);
	in_buf_arg[2] = (char)(uint8_t)(in_tag >> 8);
	in_buf_arg[3] = (char)(uint8_t)(in_tag >> 0);
}

String TextSystem::tag_to_name(int64_t in_tag) const {
	// No readable name, use tag string.
	char name[5];
	memset(name, 0, 5);
	ot_tag_to_string(in_tag, name);
	return String("custom_") + String(name);
}

Vector2 TextSystem::get_hex_code_box_size(int64_t in_size_arg, int64_t in_index) const {
	int w = ((in_index <= 0xFF) ? 1 : ((in_index <= 0xFFFF) ? 2 : 3));
	int sp = MAX(0, w - 1);
	int sz = MAX(1, Math::round(in_size_arg / 15.f));

	return Vector2(4 + 3 * w + sp + 1, 15) * sz;
}

void TextSystem::_draw_hex_code_box_number(const RID &in_canvas, int64_t in_size_arg, const Vector2 &in_pos_arg, uint8_t in_index, const Color &in_color) const {
	static uint8_t chars[] = { 0x7E, 0x30, 0x6D, 0x79, 0x33, 0x5B, 0x5F, 0x70, 0x7F, 0x7B, 0x77, 0x1F, 0x4E, 0x3D, 0x4F, 0x47, 0x00 };
	uint8_t x = chars[in_index];
	if (x & (1 << 6)) {
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas, Rect2(in_pos_arg, Size2(3, 1) * in_size_arg), in_color);
	}
	if (x & (1 << 5)) {
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas, Rect2(in_pos_arg + Point2(2, 0) * in_size_arg, Size2(1, 3) * in_size_arg), in_color);
	}
	if (x & (1 << 4)) {
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas, Rect2(in_pos_arg + Point2(2, 2) * in_size_arg, Size2(1, 3) * in_size_arg), in_color);
	}
	if (x & (1 << 3)) {
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas, Rect2(in_pos_arg + Point2(0, 4) * in_size_arg, Size2(3, 1) * in_size_arg), in_color);
	}
	if (x & (1 << 2)) {
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas, Rect2(in_pos_arg + Point2(0, 2) * in_size_arg, Size2(1, 3) * in_size_arg), in_color);
	}
	if (x & (1 << 1)) {
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas, Rect2(in_pos_arg, Size2(1, 3) * in_size_arg), in_color);
	}
	if (x & (1 << 0)) {
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas, Rect2(in_pos_arg + Point2(0, 2) * in_size_arg, Size2(3, 1) * in_size_arg), in_color);
	}
}

void TextSystem::draw_hex_code_box(const RID &in_canvas, int64_t in_size_arg, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color) const {
	if (in_index == 0) {
		return;
	}

	int w = ((in_index <= 0xFF) ? 1 : ((in_index <= 0xFFFF) ? 2 : 3));
	int sp = MAX(0, w - 1);
	int sz = MAX(1, Math::round(in_size_arg / 15.f));

	Size2 size = Vector2(4 + 3 * w + sp, 15) * sz;
	Point2 pos = in_pos_arg - Point2i(0, size.y * 0.85);

	// Draw frame.
	RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas, Rect2(pos + Point2(0, 0), Size2(sz, size.y)), in_color);
	RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas, Rect2(pos + Point2(size.x - sz, 0), Size2(sz, size.y)), in_color);
	RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas, Rect2(pos + Point2(0, 0), Size2(size.x, sz)), in_color);
	RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas, Rect2(pos + Point2(0, size.y - sz), Size2(size.x, sz)), in_color);

	uint8_t a = in_index & 0x0F;
	uint8_t b = (in_index >> 4) & 0x0F;
	uint8_t c = (in_index >> 8) & 0x0F;
	uint8_t d = (in_index >> 12) & 0x0F;
	uint8_t e = (in_index >> 16) & 0x0F;
	uint8_t f = (in_index >> 20) & 0x0F;

	// Draw hex code.
	if (in_index <= 0xFF) {
		_draw_hex_code_box_number(in_canvas, sz, pos + Point2(2, 2) * sz, b, in_color);
		_draw_hex_code_box_number(in_canvas, sz, pos + Point2(2, 8) * sz, a, in_color);
	} else if (in_index <= 0xFFFF) {
		_draw_hex_code_box_number(in_canvas, sz, pos + Point2(2, 2) * sz, d, in_color);
		_draw_hex_code_box_number(in_canvas, sz, pos + Point2(6, 2) * sz, c, in_color);
		_draw_hex_code_box_number(in_canvas, sz, pos + Point2(2, 8) * sz, b, in_color);
		_draw_hex_code_box_number(in_canvas, sz, pos + Point2(6, 8) * sz, a, in_color);
	} else {
		_draw_hex_code_box_number(in_canvas, sz, pos + Point2(2, 2) * sz, f, in_color);
		_draw_hex_code_box_number(in_canvas, sz, pos + Point2(6, 2) * sz, e, in_color);
		_draw_hex_code_box_number(in_canvas, sz, pos + Point2(10, 2) * sz, d, in_color);
		_draw_hex_code_box_number(in_canvas, sz, pos + Point2(2, 8) * sz, c, in_color);
		_draw_hex_code_box_number(in_canvas, sz, pos + Point2(6, 8) * sz, b, in_color);
		_draw_hex_code_box_number(in_canvas, sz, pos + Point2(10, 8) * sz, a, in_color);
	}
}

bool TextSystem::shaped_text_has_visible_chars(const RID &in_shaped) const {
	int v_size = shaped_text_get_glyph_count(in_shaped);
	if (v_size == 0) {
		return false;
	}

	const Glyph *glyphs = shaped_text_get_glyphs(in_shaped);
	for (int i = 0; i < v_size; i++) {
		if (glyphs[i].index != 0 && (glyphs[i].flags & GRAPHEME_IS_VIRTUAL) != GRAPHEME_IS_VIRTUAL) {
			return true;
		}
	}
	return false;
}

/* Line breaking. */

// Spaces and breaks, which a trimmed line leaves out at its edges.
static bool _is_line_edge_space(const Glyph &in_glyph) {
	return (in_glyph.flags & (TextSystem::GRAPHEME_IS_SPACE | TextSystem::GRAPHEME_IS_BREAK_HARD | TextSystem::GRAPHEME_IS_BREAK_SOFT)) != 0;
}

// A wrapped line keeps its soft hyphen, which is drawn there.
static bool _is_wrapped_edge_space(const Glyph &in_glyph) {
	return (in_glyph.flags & TextSystem::GRAPHEME_IS_SOFT_HYPHEN) == 0 && _is_line_edge_space(in_glyph);
}

// Width of the glyphs that draw the same characters as the first one.
static float _same_characters_width(const Glyph *in_glyphs, int in_count, int in_first) {
	float width = 0.0;
	for (int i = in_first; i < in_count && in_glyphs[i].start == in_glyphs[in_first].start && in_glyphs[i].end == in_glyphs[in_first].end; i++) {
		width += in_glyphs[i].advance * in_glyphs[i].repeat;
	}
	return width;
}

static float _soft_hyphen_width(const TextSystem &in_server, const Glyph &in_glyph, TextSystem::Orientation in_orientation) {
	const int64_t hyphen = in_server.font_get_glyph_index(in_glyph.font_rid, in_glyph.font_size, 0x00AD, 0);
	return in_server.font_get_glyph_advance(in_glyph.font_rid, in_glyph.font_size, hyphen)[in_orientation == TextSystem::ORIENTATION_HORIZONTAL ? 0 : 1];
}

// The tabs and spaces that open a text. Wrapped lines are that much narrower.
struct LineIndent {
	double width = 0.0;
	int end = 0; // Character after the indent.

	// An indent wider than a line wraps, and takes three fifths of it at most.
	void measure(const Glyph *in_glyphs, int in_count, int in_first, double in_line_width) {
		width = 0.0;
		for (int i = in_first; i < in_count && (in_glyphs[i].flags & (TextSystem::GRAPHEME_IS_TAB | TextSystem::GRAPHEME_IS_SPACE)) != 0; i++) {
			const float advance = in_glyphs[i].advance * in_glyphs[i].repeat;
			if (width + advance > in_line_width) {
				width = 0.0;
			}
			width += advance;
			end = in_glyphs[i].end;
		}
		width = MIN(width, 0.6 * in_line_width);
	}

	// Width left for a line that starts after the indent.
	double narrowed(double in_line_width, int in_at) const {
		return in_line_width > width && in_at > end ? in_line_width - width : in_line_width;
	}
};

// The lines cut so far and where the next one may start and end. Glyphs are in
// logical order, and each line is a pair of character positions.
struct LineCutter {
	const TextSystem &server;
	const TextSystem::Orientation orientation;
	const Vector2i range;
	const int64_t start; // First character asked for.
	const bool trim_start;
	const bool trim_end;
	int glyph_count = 0;
	const Glyph *glyphs = nullptr;

	PackedInt32Array lines;
	int line_start = 0;
	int last_end = 0;
	int first_glyph = 0; // Of the line being filled.
	int wrap_glyph = -1; // Last one the line may wrap after.
	bool wrapped = false; // Only lines after the first cut lose leading spaces.

	LineCutter(TextSystem &in_server, const RID &in_shaped, int64_t in_start, BitField<TextSystem::LineBreakFlag> in_flags) :
			server(in_server),
			orientation(in_server.shaped_text_get_orientation(in_shaped)),
			range(in_server.shaped_text_get_range(in_shaped)),
			start(in_start),
			trim_start(in_flags.has_flag(TextSystem::BREAK_TRIM_START_EDGE_SPACES)),
			trim_end(in_flags.has_flag(TextSystem::BREAK_TRIM_END_EDGE_SPACES)) {
		glyph_count = in_server.shaped_text_get_glyph_count(in_shaped);
		glyphs = in_server.shaped_text_sort_logical(in_shaped);
		line_start = MAX(in_start, range.x);
		last_end = line_start;
	}

	// Index of the first glyph at or after the first character asked for.
	int skip_to_start() {
		while (first_glyph < glyph_count && glyphs[first_glyph].start < start) {
			first_glyph++;
		}
		return first_glyph;
	}

	// A soft break ends a word. A soft hyphen only does where the hyphen fits
	// after what the line already holds.
	template <typename Width, typename Limit>
	bool ends_word(int in_at, Width in_used, Limit in_limit, int in_indent_end) const {
		const Glyph &glyph = glyphs[in_at];
		if ((glyph.flags & TextSystem::GRAPHEME_IS_BREAK_SOFT) == 0) {
			return false;
		}
		if ((glyph.flags & TextSystem::GRAPHEME_IS_SOFT_HYPHEN) == 0) {
			return in_at >= in_indent_end;
		}
		const float hyphen = _soft_hyphen_width(server, glyph, orientation);
		return in_used + hyphen <= in_limit || hyphen >= in_limit;
	}

	void add(int in_from, int in_to) {
		lines.push_back(in_from);
		lines.push_back(in_to);
	}

	// First and last glyph of the line without the spaces at its edges.
	Vector2i trimmed_edges(int in_last, bool (*in_is_space)(const Glyph &)) const {
		int first = first_glyph;
		int last = in_last;
		while (trim_start && wrapped && first < last && in_is_space(glyphs[first])) {
			first += glyphs[first].count;
		}
		while (trim_end && first <= last && last > 0 && in_is_space(glyphs[last])) {
			last -= glyphs[last].count;
		}
		return Vector2i(first, last);
	}

	bool try_add_edges(const Vector2i &in_edges) {
		// Long clusters can carry the trim past either end of the glyphs.
		if (in_edges.x >= glyph_count || in_edges.y < 0 || last_end > glyphs[in_edges.x].start || glyphs[in_edges.x].start == glyphs[in_edges.y].end) {
			return false;
		}
		add(glyphs[in_edges.x].start, glyphs[in_edges.y].end);
		return true;
	}

	void add_untrimmed(int in_last) {
		add(line_start, glyphs[in_last].end);
		last_end = glyphs[in_last].end;
	}

	// The next line starts after the glyph and the others that end with it.
	void start_after(int in_glyph) {
		line_start = glyphs[in_glyph].end;
		first_glyph = in_glyph + 1;
		while (first_glyph < glyph_count && glyphs[first_glyph].end == line_start) {
			first_glyph++;
		}
		wrap_glyph = -1;
	}

	// Cuts after the last glyph that allows it. Returns true if it added a line.
	bool try_wrap() {
		const int at = wrap_glyph;
		bool added = true;
		if (trim_start || trim_end) {
			const Vector2i edges = trimmed_edges(at, _is_wrapped_edge_space);
			added = try_add_edges(edges);
			last_end = added ? glyphs[edges.y].end : last_end;
			wrapped = true;
		} else {
			add_untrimmed(at);
		}
		start_after(at);
		return added;
	}

	// Cuts at a hard break. Returns true if it added a line.
	bool try_break(int in_glyph) {
		bool added = true;
		if (trim_start || trim_end) {
			added = try_add_edges(trimmed_edges(in_glyph, _is_line_edge_space));
			last_end = added ? glyphs[in_glyph].end : last_end;
			wrapped = true;
		} else {
			add_untrimmed(in_glyph);
		}
		start_after(in_glyph);
		return added;
	}

	int tail_start() const {
		if (!trim_start) {
			return MAX(last_end, line_start);
		}
		int first = MIN(first_glyph, glyph_count - 1);
		if (last_end > glyphs[first].start) {
			return last_end;
		}
		while (wrapped && first < glyph_count - 1 && _is_line_edge_space(glyphs[first])) {
			first += glyphs[first].count;
		}
		return glyphs[MIN(first, glyph_count - 1)].start;
	}

	// Adds what follows the last cut. A text without glyphs is one empty line.
	void finish() {
		if (glyph_count <= 0) {
			add(0, 0);
			return;
		}
		if (lines.is_empty() || (lines[lines.size() - 1] < range.y && first_glyph < glyph_count)) {
			add(tail_start(), range.y);
		}
	}
};

// Each cut takes the next width of the list, and starts over after the last.
// Both line breakers are one long scan, as every step shares the running width.
PackedInt32Array TextSystem::shaped_text_get_line_breaks_adv(const RID &in_shaped, const PackedFloat32Array &in_width_arg, int64_t in_start, bool in_once, BitField<TextSystem::LineBreakFlag> in_break_flags) const {
	RETURN_VALUE_IF(in_width_arg.is_empty(), PackedInt32Array());

	const_cast<TextSystem *>(this)->shaped_text_update_breaks(in_shaped);
	LineCutter cutter(*const_cast<TextSystem *>(this), in_shaped, in_start, in_break_flags);
	LineIndent indent;
	real_t width = 0.f;
	int word_count = 0;
	int chunk = 0;
	int indented_chunk = -1;
	for (int i = cutter.skip_to_start(); i < cutter.glyph_count; i++) {
		if (in_break_flags.has_flag(BREAK_TRIM_INDENT) && chunk != indented_chunk) {
			indent.measure(cutter.glyphs, cutter.glyph_count, indent.end, in_width_arg[chunk]);
			indented_chunk = chunk;
		}
		const double line_width = indent.narrowed(in_width_arg[chunk], i);
		const Glyph &glyph = cutter.glyphs[i];
		if (glyph.count == 0) {
			width += glyph.advance * glyph.repeat;
			continue;
		}
		const float cluster_width = _same_characters_width(cutter.glyphs, cutter.glyph_count, i);
		if (line_width > 0 && width + cluster_width > line_width && cutter.wrap_glyph >= 0) {
			i = cutter.wrap_glyph;
			cutter.try_wrap();
			width = 0;
			word_count = 0;
			chunk = (chunk + 1) % in_width_arg.size();
			if (chunk == 0 && in_once) {
				return cutter.lines;
			}
			continue;
		}
		if (in_break_flags.has_flag(BREAK_MANDATORY) && (glyph.flags & GRAPHEME_IS_BREAK_HARD) != 0) {
			cutter.try_break(i);
			width = 0;
			chunk = 0;
			if (in_once) {
				return cutter.lines;
			}
			continue;
		}
		const bool ends_word = in_break_flags.has_flag(BREAK_WORD_BOUND) && cutter.ends_word(i, width + cluster_width, in_width_arg[chunk], indent.end);
		word_count += int(ends_word);
		if (ends_word || (in_break_flags.has_flag(BREAK_GRAPHEME_BOUND) && word_count == 0)) {
			cutter.wrap_glyph = i;
		}
		width += glyph.advance * glyph.repeat;
	}

	cutter.finish();
	return cutter.lines;
}

PackedInt32Array TextSystem::shaped_text_get_line_breaks(const RID &in_shaped, double in_width_arg, int64_t in_start, BitField<TextSystem::LineBreakFlag> in_break_flags) const {
	const_cast<TextSystem *>(this)->shaped_text_update_breaks(in_shaped);
	LineCutter cutter(*const_cast<TextSystem *>(this), in_shaped, in_start, in_break_flags);
	LineIndent indent;
	if (in_break_flags.has_flag(BREAK_TRIM_INDENT)) {
		indent.measure(cutter.glyphs, cutter.glyph_count, 0, in_width_arg);
	}
	double line_width = in_width_arg; // Narrower once a line is cut, by the indent.
	double width = 0.0;
	int word_count = 0;
	for (int i = cutter.skip_to_start(); i < cutter.glyph_count; i++) {
		const Glyph &glyph = cutter.glyphs[i];
		if (glyph.count == 0) {
			width += glyph.advance * glyph.repeat;
			continue;
		}
		const float cluster_width = _same_characters_width(cutter.glyphs, cutter.glyph_count, i);
		if (line_width > 0 && width + cluster_width > line_width && cutter.wrap_glyph >= 0) {
			const double next_width = indent.narrowed(in_width_arg, i);
			i = cutter.wrap_glyph;
			if (cutter.try_wrap()) {
				line_width = MIN(line_width, next_width);
			}
			width = 0;
			word_count = 0;
			continue;
		}
		if (in_break_flags.has_flag(BREAK_MANDATORY) && (glyph.flags & GRAPHEME_IS_BREAK_HARD) != 0) {
			if (cutter.try_break(i)) {
				line_width = MIN(line_width, indent.narrowed(in_width_arg, i));
			}
			width = 0;
			continue;
		}
		const bool by_word = in_break_flags.has_flag(BREAK_WORD_BOUND);
		const bool ends_word = by_word && cutter.ends_word(i, width + cluster_width, in_width_arg, indent.end);
		word_count += int(ends_word);
		// A first word too long for the line is cut anywhere in adaptive mode.
		const bool in_long_word = by_word && in_break_flags.has_flag(BREAK_ADAPTIVE) && word_count == 0;
		if (ends_word || in_long_word || in_break_flags.has_flag(BREAK_GRAPHEME_BOUND)) {
			cutter.wrap_glyph = i;
		}
		width += glyph.advance * glyph.repeat;
	}

	cutter.finish();
	return cutter.lines;
}

PackedInt32Array TextSystem::shaped_text_get_word_breaks(const RID &in_shaped, BitField<TextSystem::GraphemeFlag> in_grapheme_flags, BitField<TextSystem::GraphemeFlag> in_skip_grapheme_flags) const {
	const_cast<TextSystem *>(this)->shaped_text_update_justification_ops(in_shaped);
	const Vector2i range = shaped_text_get_range(in_shaped);
	const int glyph_count = shaped_text_get_glyph_count(in_shaped);
	const Glyph *glyphs = const_cast<TextSystem *>(this)->shaped_text_sort_logical(in_shaped);

	PackedInt32Array words;
	int word_start = range.x;
	const auto add_word = [&](int in_end) {
		words.push_back(word_start);
		words.push_back(in_end);
	};
	for (int i = 0; i < glyph_count; i++) {
		const Glyph &glyph = glyphs[i];
		if (glyph.count == 0 || (glyph.flags & in_grapheme_flags) == 0 || (glyph.flags & in_skip_grapheme_flags) != 0) {
			continue;
		}
		const int word_end = i == 0 ? glyph.start : glyphs[i - 1].end;
		if (word_start < word_end) {
			add_word(word_end);
		}
		word_start = glyph.end;
	}
	if (glyph_count > 0 && word_start != range.y) {
		add_word(range.y);
	}
	return words;
}

/* Carets. */

// Width of the cluster that starts at the glyph, with its repeats.
static real_t _cluster_width(const Glyph *in_cluster) {
	real_t width = 0.f;
	for (int i = 0; i < in_cluster->count; i++) {
		width += in_cluster[i].advance * in_cluster[i].repeat;
	}
	return width;
}

// A rect given along the line first and across it second.
static Rect2 _line_rect(bool in_horizontal, const Vector2 &in_position, const Vector2 &in_size) {
	if (in_horizontal) {
		return Rect2(in_position, in_size);
	}
	return Rect2(Vector2(in_position.y, in_position.x), Vector2(in_size.y, in_size.x));
}

// The line being walked and how far along it the walk is.
struct CaretWalk {
	bool horizontal = true;
	Vector2i range;
	real_t ascent = 0.0;
	real_t height = 0.0;
	real_t offset = 0.0;
	real_t object_width = -1.0; // Of an object without characters, still to add.
};

// Caret of the text that starts at this cluster. The first one is taller.
static void _set_caret_before(const Glyph *in_cluster, const CaretWalk &in_walk, CaretInfo &out_caret) {
	const real_t advance = _cluster_width(in_cluster);
	const real_t char_width = advance / (real_t)(in_cluster->end - in_cluster->start);
	const bool rtl = (in_cluster->flags & TextSystem::GRAPHEME_IS_RTL) != 0;
	const real_t thickness = in_cluster->start == in_walk.range.x ? in_walk.height * 2 : in_walk.height;

	out_caret.t_dir = rtl ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR;
	out_caret.t_caret = _line_rect(in_walk.horizontal, Vector2(rtl ? in_walk.offset + advance : in_walk.offset, -in_walk.ascent), Vector2(rtl ? -char_width : char_width, thickness));
}

// Caret of the text that ends at this cluster. It sits lower, except at the
// end of the whole text.
static void _set_caret_after(const Glyph *in_cluster, const CaretWalk &in_walk, CaretInfo &out_caret) {
	const real_t advance = _cluster_width(in_cluster);
	const real_t char_width = advance / (real_t)(in_cluster->end - in_cluster->start);
	const bool rtl = (in_cluster->flags & TextSystem::GRAPHEME_IS_RTL) != 0;
	const bool at_end = in_cluster->end == in_walk.range.y;
	const real_t across = at_end ? -in_walk.ascent : -in_walk.ascent + in_walk.height;
	const real_t thickness = at_end ? in_walk.height * 2 : in_walk.height;

	Rect2 rect = _line_rect(in_walk.horizontal, Vector2(rtl ? in_walk.offset : in_walk.offset + advance, across), Vector2(rtl ? char_width : -char_width, thickness));
	// Vertical right to left text shifts this caret across the line.
	if (rtl && !in_walk.horizontal) {
		rect.position.x += advance;
	}
	rect.position.x += MAX(0.0, in_walk.object_width); // Keeps the caret whole on an inline object.
	out_caret.l_dir = rtl ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR;
	out_caret.l_caret = rect;
}

// Caret between two characters of one cluster, such as inside a ligature.
static Rect2 _caret_inside(const Glyph *in_cluster, const CaretWalk &in_walk, int64_t in_position) {
	const real_t char_width = _cluster_width(in_cluster) / (real_t)(in_cluster->end - in_cluster->start);
	const bool rtl = (in_cluster->flags & TextSystem::GRAPHEME_IS_RTL) != 0;
	const real_t along = in_walk.offset + char_width * (rtl ? in_cluster->end - in_position : in_position - in_cluster->start);
	return _line_rect(in_walk.horizontal, Vector2(along, -in_walk.ascent), Vector2(rtl ? -char_width : char_width, in_walk.height * 2));
}

static void _set_carets_at(const Glyph *in_cluster, const CaretWalk &in_walk, int64_t in_position, CaretInfo &out_caret) {
	if ((in_cluster->flags & TextSystem::GRAPHEME_IS_VIRTUAL) != 0) {
		return;
	}
	if (in_position == in_cluster->start) {
		_set_caret_before(in_cluster, in_walk, out_caret);
	}
	if (in_position == in_cluster->end) {
		_set_caret_after(in_cluster, in_walk, out_caret);
	}
	if (in_position > in_cluster->start && in_position < in_cluster->end) {
		out_caret.t_caret = _caret_inside(in_cluster, in_walk, in_position);
		out_caret.l_caret = out_caret.t_caret;
	}
}

CaretInfo TextSystem::shaped_text_get_carets(const RID &in_shaped, int64_t in_position) const {
	CaretWalk walk;
	walk.horizontal = shaped_text_get_orientation(in_shaped) == ORIENTATION_HORIZONTAL;
	walk.range = shaped_text_get_range(in_shaped);
	walk.ascent = shaped_text_get_ascent(in_shaped);
	const real_t descent = shaped_text_get_descent(in_shaped);
	walk.height = (walk.ascent + descent) / 2;

	CaretInfo caret;
	caret.l_dir = DIRECTION_AUTO;
	caret.t_dir = DIRECTION_AUTO;

	const int glyph_count = shaped_text_get_glyph_count(in_shaped);
	const Glyph *glyphs = shaped_text_get_glyphs(in_shaped);
	for (int i = 0; i < glyph_count; i++) {
		const Glyph &glyph = glyphs[i];
		if (glyph.count > 0) {
			if ((glyph.flags & GRAPHEME_IS_EMBEDDED_OBJECT) != 0 && glyph.start == glyph.end) {
				walk.object_width = glyph.advance;
				continue;
			}
			_set_carets_at(glyphs + i, walk, in_position, caret);
		}
		walk.offset += glyph.advance * glyph.repeat;
		if (walk.object_width >= 0.0) {
			walk.offset += walk.object_width;
			walk.object_width = -1.0;
		}
	}
	return caret;
}

Dictionary TextSystem::_shaped_text_get_carets_wrapper(const RID &in_shaped, int64_t in_position) const {
	Dictionary ret;

	CaretInfo caret = shaped_text_get_carets(in_shaped, in_position);

	ret["leading_rect"] = caret.l_caret;
	ret["leading_direction"] = caret.l_dir;
	ret["trailing_rect"] = caret.t_caret;
	ret["trailing_direction"] = caret.t_dir;

	return ret;
}

TextSystem::Direction TextSystem::shaped_text_get_dominant_direction_in_range(const RID &in_shaped, int64_t in_start, int64_t in_end_arg) const {
	if (in_start == in_end_arg) {
		return DIRECTION_AUTO;
	}
	const int start = MIN(in_start, in_end_arg);
	const int end = MAX(in_start, in_end_arg);

	const int glyph_count = shaped_text_get_glyph_count(in_shaped);
	const Glyph *glyphs = shaped_text_get_glyphs(in_shaped);
	int balance = 0; // Left to right graphemes minus right to left ones.
	for (int i = 0; i < glyph_count; i++) {
		if (glyphs[i].count > 0 && glyphs[i].end > start && glyphs[i].start < end) {
			balance += (glyphs[i].flags & GRAPHEME_IS_RTL) != 0 ? -1 : 1;
		}
	}
	if (balance == 0) {
		return DIRECTION_AUTO;
	}
	return balance > 0 ? DIRECTION_LTR : DIRECTION_RTL;
}

/* Selection. */

// Joins a span to the one before it when they touch.
static void _append_span(Vector<Vector2> &io_spans, real_t in_from, real_t in_to) {
	if (!io_spans.is_empty() && Math::is_equal_approx(io_spans[io_spans.size() - 1].y, in_from, (real_t)UNIT_EPSILON)) {
		io_spans.write[io_spans.size() - 1].y = in_to;
	} else {
		io_spans.push_back(Vector2(in_from, in_to));
	}
}

// Glyphs without an image, spaces aside, cannot be selected.
static bool _is_selectable(const Glyph &in_glyph) {
	return in_glyph.count > 0 && (in_glyph.index != 0 || (in_glyph.flags & TextSystem::GRAPHEME_IS_SPACE) != 0);
}

// Width of the cluster that starts at the glyph, each glyph counted once.
static real_t _cluster_advance(const Glyph *in_cluster) {
	real_t advance = 0.f;
	for (int i = 0; i < in_cluster->count; i++) {
		advance += in_cluster[i].advance;
	}
	return advance;
}

// Where the selected characters of a cluster lie within its width.
static Vector2 _selected_part(const Glyph *in_cluster, const Vector2i &in_selection) {
	const real_t advance = _cluster_advance(in_cluster);
	const real_t char_width = advance / (real_t)(in_cluster->end - in_cluster->start);
	const bool from_start = in_selection.x <= in_cluster->start;
	const bool to_end = in_selection.y >= in_cluster->end;
	if ((in_cluster->flags & TextSystem::GRAPHEME_IS_RTL) != 0) {
		return Vector2(to_end ? 0 : char_width * (in_cluster->end - in_selection.y), from_start ? advance : char_width * (in_cluster->end - in_selection.x));
	}
	return Vector2(from_start ? 0 : char_width * (in_selection.x - in_cluster->start), to_end ? advance : char_width * (in_selection.y - in_cluster->start));
}

Vector<Vector2> TextSystem::shaped_text_get_selection(const RID &in_shaped, int64_t in_start, int64_t in_end_arg) const {
	Vector<Vector2> spans;
	if (in_start == in_end_arg) {
		return spans;
	}
	const int start = MIN(in_start, in_end_arg);
	const int end = MAX(in_start, in_end_arg);

	const int glyph_count = shaped_text_get_glyph_count(in_shaped);
	const Glyph *glyphs = shaped_text_get_glyphs(in_shaped);
	real_t offset = 0.0f;
	for (int i = 0; i < glyph_count; i++) {
		const Glyph &glyph = glyphs[i];
		const bool selected = _is_selectable(glyph) && glyph.start < end && glyph.end > start;
		for (int k = 0; k < glyph.repeat; k++) {
			if (selected) {
				const Vector2 part = _selected_part(glyphs + i, Vector2i(start, end));
				_append_span(spans, offset + part.x, offset + part.y);
			}
			offset += glyph.advance;
		}
	}
	return spans;
}

int64_t TextSystem::shaped_text_hit_test_grapheme(const RID &in_shaped, double in_coords) const {
	// Exact grapheme hit test, return -1 if missed.
	double off = 0.0f;

	int v_size = shaped_text_get_glyph_count(in_shaped);
	const Glyph *glyphs = shaped_text_get_glyphs(in_shaped);

	for (int i = 0; i < v_size; i++) {
		for (int j = 0; j < glyphs[i].repeat; j++) {
			if (in_coords >= off && in_coords < off + glyphs[i].advance) {
				return i;
			}
			off += glyphs[i].advance;
		}
	}
	return -1;
}

/* Hit testing. */

// Caret position at the left side of a grapheme, and at its right side.
static int64_t _left_position(const Glyph &in_glyph) {
	return (in_glyph.flags & TextSystem::GRAPHEME_IS_RTL) != 0 ? in_glyph.end : in_glyph.start;
}

static int64_t _right_position(const Glyph &in_glyph) {
	return (in_glyph.flags & TextSystem::GRAPHEME_IS_RTL) != 0 ? in_glyph.start : in_glyph.end;
}

// A ligature is split evenly between its characters. Takes the left edge and
// width of the cluster. Returns -1 if rounding leaves the point in no part.
static int64_t _hit_ligature(const Glyph &in_glyph, const Vector2 &in_span, double in_coords) {
	const int length = in_glyph.end - in_glyph.start;
	const real_t char_width = in_span.y / (real_t)(length);
	real_t left = in_span.x;
	for (int i = 0; i < length; i++) {
		if (in_coords >= left && in_coords < left + char_width) {
			const int boundary = in_coords < left + char_width / 2 ? i : i + 1;
			return (in_glyph.flags & TextSystem::GRAPHEME_IS_RTL) != 0 ? in_glyph.end - boundary : in_glyph.start + boundary;
		}
		left += char_width;
	}
	return -1;
}

static int64_t _hit_cluster(const Glyph &in_glyph, const Vector2 &in_span, double in_coords) {
	if ((in_glyph.flags & TextSystem::GRAPHEME_IS_VIRTUAL) != 0) {
		return _left_position(in_glyph);
	}
	if (in_glyph.end > in_glyph.start + 1) {
		const int64_t position = _hit_ligature(in_glyph, in_span, in_coords);
		if (position >= 0) {
			return position;
		}
	}
	return in_coords < in_span.x + in_span.y / 2 ? _left_position(in_glyph) : _right_position(in_glyph);
}

// Where the caret goes for a point on the line. Returns -1 in a gap.
int64_t TextSystem::shaped_text_hit_test_position(const RID &in_shaped, double in_coords) const {
	const int glyph_count = shaped_text_get_glyph_count(in_shaped);
	const Glyph *glyphs = shaped_text_get_glyphs(in_shaped);

	if (Math::floor(in_coords) <= 0) {
		return glyph_count > 0 ? _left_position(glyphs[0]) : 0;
	}
	if (Math::ceil(in_coords) >= shaped_text_get_width(in_shaped)) {
		return glyph_count > 0 ? _right_position(glyphs[glyph_count - 1]) : 0;
	}

	real_t offset = 0.0f;
	for (int i = 0; i < glyph_count; i++) {
		if (glyphs[i].count > 0) {
			const real_t width = _cluster_width(glyphs + i);
			if (in_coords >= offset && in_coords < offset + width) {
				return _hit_cluster(glyphs[i], Vector2(offset, width), in_coords);
			}
		}
		offset += glyphs[i].advance * glyphs[i].repeat;
	}
	return -1;
}

Vector2 TextSystem::shaped_text_get_grapheme_bounds(const RID &in_shaped, int64_t in_pos_arg) const {
	const int glyph_count = shaped_text_get_glyph_count(in_shaped);
	const Glyph *glyphs = shaped_text_get_glyphs(in_shaped);

	real_t offset = 0.0f;
	for (int i = 0; i < glyph_count; i++) {
		if (_is_selectable(glyphs[i]) && glyphs[i].start <= in_pos_arg && glyphs[i].end >= in_pos_arg) {
			return Vector2(offset, offset + _cluster_advance(glyphs + i));
		}
		offset += glyphs[i].advance * glyphs[i].repeat;
	}
	return Vector2();
}

int64_t TextSystem::shaped_text_next_grapheme_pos(const RID &in_shaped, int64_t in_pos_arg) const {
	int v_size = shaped_text_get_glyph_count(in_shaped);
	const Glyph *glyphs = shaped_text_get_glyphs(in_shaped);
	for (int i = 0; i < v_size; i++) {
		if (in_pos_arg >= glyphs[i].start && in_pos_arg < glyphs[i].end) {
			return glyphs[i].end;
		}
	}
	return in_pos_arg;
}

int64_t TextSystem::shaped_text_prev_grapheme_pos(const RID &in_shaped, int64_t in_pos_arg) const {
	int v_size = shaped_text_get_glyph_count(in_shaped);
	const Glyph *glyphs = shaped_text_get_glyphs(in_shaped);
	for (int i = 0; i < v_size; i++) {
		if (in_pos_arg > glyphs[i].start && in_pos_arg <= glyphs[i].end) {
			return glyphs[i].start;
		}
	}

	return in_pos_arg;
}

// Character breaks ascend, so they are searched by halves. They hold 32 bits.
static int32_t _as_break(int64_t in_position) {
	return int32_t(CLAMP(in_position, int64_t(INT32_MIN), int64_t(INT32_MAX)));
}

int64_t TextSystem::shaped_text_prev_character_pos(const RID &in_shaped, int64_t in_pos_arg) const {
	const PackedInt32Array &breaks = shaped_text_get_character_breaks(in_shaped);
	const int64_t first = breaks.bsearch(_as_break(in_pos_arg), true);
	return first > 0 ? breaks[first - 1] : shaped_text_get_range(in_shaped).x;
}

int64_t TextSystem::shaped_text_next_character_pos(const RID &in_shaped, int64_t in_pos_arg) const {
	const PackedInt32Array &breaks = shaped_text_get_character_breaks(in_shaped);
	if (breaks.is_empty()) {
		return shaped_text_get_range(in_shaped).x;
	}
	const int64_t after = breaks.bsearch(_as_break(in_pos_arg), false);
	return breaks[MIN(after, breaks.size() - 1)];
}

int64_t TextSystem::shaped_text_closest_character_pos(const RID &in_shaped, int64_t in_pos_arg) const {
	const PackedInt32Array &breaks = shaped_text_get_character_breaks(in_shaped);
	const int64_t first = breaks.bsearch(_as_break(in_pos_arg), true);
	const int64_t previous = first > 0 ? breaks[first - 1] : shaped_text_get_range(in_shaped).x;
	if (first == breaks.size()) {
		return previous;
	}
	const int64_t next = breaks[first];
	return next == in_pos_arg || next - in_pos_arg < in_pos_arg - previous ? next : previous;
}

PackedInt32Array TextSystem::string_get_character_breaks(const String &in_string_arg, const String &in_language) const {
	PackedInt32Array ret;
	if (!in_string_arg.is_empty()) {
		ret.resize(in_string_arg.size() - 1);
		for (int i = 0; i < in_string_arg.size() - 1; i++) {
			ret.write[i] = i + 1;
		}
	}
	return ret;
}

/* Drawing. */

// What is drawn of a shaped text, and where.
struct DrawnLine {
	const Glyph *glyphs = nullptr;
	int glyph_count = 0;
	const Glyph *ellipsis = nullptr;
	int ellipsis_count = 0;
	int ellipsis_pos = -1;
	int trim_pos = -1;
	bool horizontal = true;
	bool rtl = false;
	Vector2 origin;
	double clip_left = 0.0;
	double clip_right = 0.0;
};

// Distance drawn so far, on the axis the text runs along.
struct LinePen {
	Vector2 offset;
	bool horizontal = true;

	real_t along() const { return horizontal ? offset.x : offset.y; }

	void advance(real_t in_width) {
		if (horizontal) {
			offset.x += in_width;
		} else {
			offset.y += in_width;
		}
	}
};

static void _read_drawn_line(const TextSystem &in_server, const RID &in_shaped, DrawnLine &out_line) {
	out_line.horizontal = in_server.shaped_text_get_orientation(in_shaped) == TextSystem::ORIENTATION_HORIZONTAL;
	out_line.ellipsis_pos = in_server.shaped_text_get_ellipsis_pos(in_shaped);
	out_line.trim_pos = in_server.shaped_text_get_trim_pos(in_shaped);
	out_line.ellipsis = in_server.shaped_text_get_ellipsis_glyphs(in_shaped);
	out_line.ellipsis_count = in_server.shaped_text_get_ellipsis_glyph_count(in_shaped);
	out_line.glyph_count = in_server.shaped_text_get_glyph_count(in_shaped);
	out_line.glyphs = in_server.shaped_text_get_glyphs(in_shaped);
}

// The ellipsis is never clipped. Right to left text draws it last glyph first.
template <typename Draw>
static void _draw_ellipsis(const DrawnLine &in_line, LinePen &io_pen, Draw in_draw) {
	for (int i = 0; i < in_line.ellipsis_count; i++) {
		const Glyph &glyph = in_line.ellipsis[in_line.rtl ? in_line.ellipsis_count - 1 - i : i];
		for (int j = 0; j < glyph.repeat; j++) {
			in_draw(glyph, io_pen.offset + in_line.origin + Vector2(glyph.x_off, glyph.y_off));
			io_pen.advance(glyph.advance);
		}
	}
}

// Draws the glyphs that are neither trimmed nor clipped. Returns false once one
// would pass the far clip edge, which ends the line.
template <typename Draw>
static bool _try_draw_glyphs(const DrawnLine &in_line, LinePen &io_pen, Draw in_draw) {
	// Trimming drops the logical end, which is on the left in right to left text.
	const int first = in_line.rtl ? MAX(in_line.trim_pos, 0) : 0;
	const int end = !in_line.rtl && in_line.trim_pos >= 0 ? MIN(in_line.trim_pos, in_line.glyph_count) : in_line.glyph_count;
	for (int i = first; i < end; i++) {
		const Glyph &glyph = in_line.glyphs[i];
		for (int j = 0; j < glyph.repeat; j++) {
			if (in_line.clip_right > 0 && io_pen.along() + glyph.advance > in_line.clip_right) {
				return false;
			}
			if (in_line.clip_left <= 0 || io_pen.along() >= in_line.clip_left) {
				in_draw(glyph, io_pen.offset + in_line.origin + Vector2(glyph.x_off, glyph.y_off));
			}
			io_pen.advance(glyph.advance);
		}
	}
	return true;
}

template <typename Draw, typename DrawEllipsis>
static void _draw_line(const DrawnLine &in_line, Draw in_draw, DrawEllipsis in_draw_ellipsis) {
	LinePen pen{ Vector2(), in_line.horizontal };
	const bool has_ellipsis = in_line.ellipsis_pos >= 0;
	if (has_ellipsis && in_line.rtl) {
		_draw_ellipsis(in_line, pen, in_draw_ellipsis);
	}
	if (_try_draw_glyphs(in_line, pen, in_draw) && has_ellipsis && !in_line.rtl) {
		_draw_ellipsis(in_line, pen, in_draw_ellipsis);
	}
}

void TextSystem::shaped_text_draw(const RID &in_shaped, const RID &in_canvas, const Vector2 &in_pos_arg, double in_clip_l, double in_clip_r, const Color &in_color, float in_oversampling) const {
	const bool hex_codes = shaped_text_get_preserve_control(in_shaped) || shaped_text_get_preserve_invalid(in_shaped);
	DrawnLine line;
	line.rtl = shaped_text_get_direction(in_shaped) == DIRECTION_RTL;
	line.origin = in_pos_arg;
	line.clip_left = in_clip_l;
	line.clip_right = in_clip_r;
	_read_drawn_line(*this, in_shaped, line);

	const auto draw_glyph = [&](const Glyph &in_glyph, const Vector2 &in_at) {
		font_draw_glyph(in_glyph.font_rid, in_canvas, in_glyph.font_size, in_at, in_glyph.index, in_color, in_oversampling);
	};
	// A character no font has shows as a box with its code.
	const auto draw_text_glyph = [&](const Glyph &in_glyph, const Vector2 &in_at) {
		if (in_glyph.font_rid != RID()) {
			draw_glyph(in_glyph, in_at);
		} else if (hex_codes && (in_glyph.flags & (GRAPHEME_IS_VIRTUAL | GRAPHEME_IS_EMBEDDED_OBJECT)) == 0) {
			TextSystem::draw_hex_code_box(in_canvas, in_glyph.font_size, in_at, in_glyph.index, in_color);
		}
	};
	_draw_line(line, draw_text_glyph, draw_glyph);
}

void TextSystem::shaped_text_draw_outline(const RID &in_shaped, const RID &in_canvas, const Vector2 &in_pos_arg, double in_clip_l, double in_clip_r, int64_t in_outline_size, const Color &in_color, float in_oversampling) const {
	DrawnLine line;
	line.rtl = shaped_text_get_inferred_direction(in_shaped) == DIRECTION_RTL;
	line.origin = in_pos_arg;
	line.clip_left = in_clip_l;
	line.clip_right = in_clip_r;
	_read_drawn_line(*this, in_shaped, line);

	const auto draw_outline = [&](const Glyph &in_glyph, const Vector2 &in_at) {
		font_draw_glyph_outline(in_glyph.font_rid, in_canvas, in_glyph.font_size, in_outline_size, in_at, in_glyph.index, in_color, in_oversampling);
	};
	const auto draw_text_outline = [&](const Glyph &in_glyph, const Vector2 &in_at) {
		if (in_glyph.font_rid != RID()) {
			draw_outline(in_glyph, in_at);
		}
	};
	_draw_line(line, draw_text_outline, draw_outline);
}

#ifdef DEBUG_ENABLED

void TextSystem::debug_print_glyph(int in_idx_arg, const Glyph &in_glyph) const {
	static const struct {
		GraphemeFlag flag;
		char32_t letter;
	} flag_letters[] = {
		{ GRAPHEME_IS_VALID, U'v' },
		{ GRAPHEME_IS_RTL, U'R' },
		{ GRAPHEME_IS_VIRTUAL, U'V' },
		{ GRAPHEME_IS_SPACE, U'w' },
		{ GRAPHEME_IS_BREAK_HARD, U'h' },
		{ GRAPHEME_IS_BREAK_SOFT, U's' },
		{ GRAPHEME_IS_TAB, U't' },
		{ GRAPHEME_IS_ELONGATION, U'e' },
		{ GRAPHEME_IS_PUNCTUATION, U'p' },
		{ GRAPHEME_IS_UNDERSCORE, U'u' },
		{ GRAPHEME_IS_CONNECTED, U'C' },
		{ GRAPHEME_IS_SAFE_TO_INSERT_TATWEEL, U'S' },
		{ GRAPHEME_IS_EMBEDDED_OBJECT, U'E' },
		{ GRAPHEME_IS_SOFT_HYPHEN, U'h' },
	};
	String flags;
	for (const auto &entry : flag_letters) {
		if (in_glyph.flags & entry.flag) {
			flags += entry.letter;
		}
	}
	print_line(vformat("   %d => range: %d-%d cnt:%d index:%x font:%x(%d) offset:%fx%f adv:%f rep:%d flags:%s", in_idx_arg, in_glyph.start, in_glyph.end, in_glyph.count, in_glyph.index, in_glyph.font_rid.get_id(), in_glyph.font_size, in_glyph.x_off, in_glyph.y_off, in_glyph.advance, in_glyph.repeat, flags));
}

void TextSystem::shaped_text_debug_print(const RID &in_shaped) const {
	int ellipsis_pos = shaped_text_get_ellipsis_pos(in_shaped);
	int trim_pos = shaped_text_get_trim_pos(in_shaped);
	const Vector2i &range = shaped_text_get_range(in_shaped);
	int v_size = shaped_text_get_glyph_count(in_shaped);
	const Glyph *glyphs = shaped_text_get_glyphs(in_shaped);

	print_line(vformat("%x: range: %d-%d glyps: %d trim: %d ellipsis: %d", in_shaped.get_id(), range.x, range.y, v_size, trim_pos, ellipsis_pos));

	for (int i = 0; i < v_size; i++) {
		debug_print_glyph(i, glyphs[i]);
	}
}

#endif // DEBUG_ENABLED

void TextSystem::_diacritics_map_add(const String &in_from, char32_t in_to) {
	for (int i = 0; i < in_from.size(); i++) {
		diacritics_map[in_from[i]] = in_to;
	}
}

void TextSystem::_init_diacritics_map() {
	diacritics_map.clear();

	// Latin.
	_diacritics_map_add(U"ÀÁÂÃÄÅĀĂĄǍǞǠǺȀȂȦḀẠẢẤẦẨẪẬẮẰẲẴẶ", U'A');
	_diacritics_map_add(U"àáâãäåāăąǎǟǡǻȁȃȧḁẚạảấầẩẫậắằẳẵặ", U'a');
	_diacritics_map_add(U"ǢǼ", U'Æ');
	_diacritics_map_add(U"ǣǽ", U'æ');
	_diacritics_map_add(U"ḂḄḆ", U'B');
	_diacritics_map_add(U"ḃḅḇ", U'b');
	_diacritics_map_add(U"ÇĆĈĊČḈ", U'C');
	_diacritics_map_add(U"çćĉċčḉ", U'c');
	_diacritics_map_add(U"ĎḊḌḎḐḒ", U'D');
	_diacritics_map_add(U"ďḋḍḏḑḓ", U'd');
	_diacritics_map_add(U"ÈÉÊËĒĔĖĘĚȆȨḔḖḘḚḜẸẺẼẾỀỂỄỆ", U'E');
	_diacritics_map_add(U"èéêëēĕėęěȇȩḕḗḙḛḝẹẻẽếềểễệ", U'e');
	_diacritics_map_add(U"Ḟ", U'F');
	_diacritics_map_add(U"ḟ", U'f');
	_diacritics_map_add(U"ĜĞĠĢǦǴḠ", U'G');
	_diacritics_map_add(U"ĝğġģǧǵḡ", U'g');
	_diacritics_map_add(U"ĤȞḢḤḦḨḪ", U'H');
	_diacritics_map_add(U"ĥȟḣḥḧḩḫẖ", U'h');
	_diacritics_map_add(U"ÌÍÎÏĨĪĬĮİǏȈȊḬḮỈỊ", U'I');
	_diacritics_map_add(U"ìíîïĩīĭįıǐȉȋḭḯỉị", U'i');
	_diacritics_map_add(U"Ĵ", U'J');
	_diacritics_map_add(U"ĵ", U'j');
	_diacritics_map_add(U"ĶǨḰḲḴ", U'K');
	_diacritics_map_add(U"ķĸǩḱḳḵ", U'k');
	_diacritics_map_add(U"ĹĻĽĿḶḸḺḼ", U'L');
	_diacritics_map_add(U"ĺļľŀḷḹḻḽ", U'l');
	_diacritics_map_add(U"ḾṀṂ", U'M');
	_diacritics_map_add(U"ḿṁṃ", U'm');
	_diacritics_map_add(U"ÑŃŅŇǸṄṆṈṊ", U'N');
	_diacritics_map_add(U"ñńņňŉǹṅṇṉṋ", U'n');
	_diacritics_map_add(U"ÒÓÔÕÖŌŎŐƠǑǪǬȌȎȪȬȮȰṌṎṐṒỌỎỐỒỔỖỘỚỜỞỠỢ", U'O');
	_diacritics_map_add(U"òóôõöōŏőơǒǫǭȍȏȫȭȯȱṍṏṑṓọỏốồổỗộớờởỡợ", U'o');
	_diacritics_map_add(U"ṔṖ", U'P');
	_diacritics_map_add(U"ṗṕ", U'p');
	_diacritics_map_add(U"ŔŖŘȐȒṘṚṜṞ", U'R');
	_diacritics_map_add(U"ŕŗřȑȓṙṛṝṟ", U'r');
	_diacritics_map_add(U"ŚŜŞŠȘṠṢṤṦṨ", U'S');
	_diacritics_map_add(U"śŝşšſșṡṣṥṧṩẛẜẝ", U's');
	_diacritics_map_add(U"ŢŤȚṪṬṮṰ", U'T');
	_diacritics_map_add(U"ţťțṫṭṯṱẗ", U't');
	_diacritics_map_add(U"ÙÚÛÜŨŪŬŮŰŲƯǓǕǗǙǛȔȖṲṴṶṸṺỤỦỨỪỬỮỰ", U'U');
	_diacritics_map_add(U"ùúûüũūŭůűųưǔǖǘǚǜȕȗṳṵṷṹṻụủứừửữự", U'u');
	_diacritics_map_add(U"ṼṾ", U'V');
	_diacritics_map_add(U"ṽṿ", U'v');
	_diacritics_map_add(U"ŴẀẂẄẆẈ", U'W');
	_diacritics_map_add(U"ŵẁẃẅẇẉẘ", U'w');
	_diacritics_map_add(U"ẊẌ", U'X');
	_diacritics_map_add(U"ẋẍ", U'x');
	_diacritics_map_add(U"ÝŶẎỲỴỶỸỾ", U'Y');
	_diacritics_map_add(U"ýÿŷẏẙỳỵỷỹỿ", U'y');
	_diacritics_map_add(U"ŹŻŽẐẒẔ", U'Z');
	_diacritics_map_add(U"źżžẑẓẕ", U'z');

	// Greek.
	_diacritics_map_add(U"ΆἈἉἊἋἌἍἎἏᾈᾉᾊᾋᾌᾍᾎᾏᾸᾹᾺΆᾼ", U'Α');
	_diacritics_map_add(U"άἀἁἂἃἄἅἆἇὰάᾀᾁᾂᾃᾄᾅᾆᾇᾰᾱᾲᾳᾴᾶᾷ", U'α');
	_diacritics_map_add(U"ΈἘἙἚἛἜἝῈΈ", U'Ε');
	_diacritics_map_add(U"έἐἑἒἓἔἕὲέ", U'ε');
	_diacritics_map_add(U"ΉἨἩἪἫἬἭἮἯᾘᾙᾚᾛᾜᾝᾞᾟῊΉῌ", U'Η');
	_diacritics_map_add(U"ήἠἡἢἣἤἥἦἧὴήᾐᾑᾒᾓᾔᾕᾖᾗῂῃῄῆῇ", U'η');
	_diacritics_map_add(U"ΊΪἸἹἺἻἼἽἾἿῘῙῚΊ", U'Ι');
	_diacritics_map_add(U"ίΐϊἰἱἲἳἴἵἶἷὶίῐῑῒΐῖῗ", U'ι');
	_diacritics_map_add(U"ΌὈὉὊὋὌὍῸΌ", U'Ο');
	_diacritics_map_add(U"όὀὁὂὃὄὅὸό", U'ο');
	_diacritics_map_add(U"Ῥ", U'Ρ');
	_diacritics_map_add(U"ῤῥ", U'ρ');
	_diacritics_map_add(U"ΎΫϓϔὙὛὝὟῨῩῪΎ", U'Υ');
	_diacritics_map_add(U"ΰϋύὐὑὒὓὔὕὖὗὺύῠῡῢΰῦῧ", U'υ');
	_diacritics_map_add(U"ΏὨὩὪὫὬὭὮὯᾨᾩᾪᾫᾬᾭᾮᾯῺΏῼ", U'Ω');
	_diacritics_map_add(U"ώὠὡὢὣὤὥὦὧὼώᾠᾡᾢᾣᾤᾥᾦᾧῲῳῴῶῷ", U'ω');

	// Cyrillic.
	_diacritics_map_add(U"ӐӒ", U'А');
	_diacritics_map_add(U"ӑӓ", U'а');
	_diacritics_map_add(U"ЀЁӖ", U'Е');
	_diacritics_map_add(U"ѐёӗ", U'е');
	_diacritics_map_add(U"Ӛ", U'Ә');
	_diacritics_map_add(U"ӛ", U'ә');
	_diacritics_map_add(U"Ӝ", U'Ж');
	_diacritics_map_add(U"ӝ", U'ж');
	_diacritics_map_add(U"Ӟ", U'З');
	_diacritics_map_add(U"ӟ", U'з');
	_diacritics_map_add(U"Ѓ", U'Г');
	_diacritics_map_add(U"ѓ", U'г');
	_diacritics_map_add(U"Ї", U'І');
	_diacritics_map_add(U"ї", U'і');
	_diacritics_map_add(U"ЍӢӤЙ", U'И');
	_diacritics_map_add(U"ѝӣӥй", U'и');
	_diacritics_map_add(U"Ќ", U'К');
	_diacritics_map_add(U"ќ", U'к');
	_diacritics_map_add(U"Ӧ", U'О');
	_diacritics_map_add(U"ӧ", U'о');
	_diacritics_map_add(U"Ӫ", U'Ө');
	_diacritics_map_add(U"ӫ", U'ө');
	_diacritics_map_add(U"Ӭ", U'Э');
	_diacritics_map_add(U"ӭ", U'э');
	_diacritics_map_add(U"ЎӮӰӲ", U'У');
	_diacritics_map_add(U"ўӯӱӳ", U'у');
	_diacritics_map_add(U"Ӵ", U'Ч');
	_diacritics_map_add(U"ӵ", U'ч');
	_diacritics_map_add(U"Ӹ", U'Ы');
	_diacritics_map_add(U"ӹ", U'ы');
}

String TextSystem::strip_diacritics(const String &in_string_arg) const {
	String result;
	for (int i = 0; i < in_string_arg.length(); i++) {
		if (in_string_arg[i] < 0x02B0 || in_string_arg[i] > 0x036F) { // Skip combining diacritics.
			if (diacritics_map.has(in_string_arg[i])) {
				result += diacritics_map[in_string_arg[i]];
			} else {
				result += in_string_arg[i];
			}
		}
	}
	return result;
}

/* Structured text. Each range keeps its own text direction. */

static void _add_text_range(TypedArray<Vector3i> &io_ranges, int in_from, int in_to) {
	if (in_from != in_to) {
		io_ranges.push_back(Vector3i(in_from, in_to, TextSystem::DIRECTION_AUTO));
	}
}

// A separator or quote is one left to right character.
static void _add_mark_range(TypedArray<Vector3i> &io_ranges, int in_at) {
	io_ranges.push_back(Vector3i(in_at, in_at + 1, TextSystem::DIRECTION_LTR));
}

static bool _is_one_of(char32_t in_char, const char32_t *in_set) {
	for (; *in_set != 0; in_set++) {
		if (*in_set == in_char) {
			return true;
		}
	}
	return false;
}

static void _split_at_marks(const String &in_text, int in_from, const char32_t *in_marks, TypedArray<Vector3i> &io_ranges) {
	int done = in_from;
	for (int i = in_from; i < in_text.length(); i++) {
		if (_is_one_of(in_text[i], in_marks)) {
			_add_text_range(io_ranges, done, i);
			_add_mark_range(io_ranges, i);
			done = i + 1;
		}
	}
	_add_text_range(io_ranges, done, in_text.length());
}

// The part before the @ stays whole. The domain splits at its dots.
static void _split_email(const String &in_text, TypedArray<Vector3i> &io_ranges) {
	const int at = in_text.find_char('@');
	if (at < 0) {
		_add_text_range(io_ranges, 0, in_text.length());
		return;
	}
	io_ranges.push_back(Vector3i(0, at, TextSystem::DIRECTION_AUTO));
	_add_mark_range(io_ranges, at);
	_split_at_marks(in_text, at + 1, U".", io_ranges);
}

static void _split_list(const String &in_text, const String &in_separator, TypedArray<Vector3i> &io_ranges) {
	const Vector<String> items = in_text.split(in_separator);
	int done = 0;
	for (int i = 0; i < items.size(); i++) {
		const int end = done + items[i].length();
		// An offset is matched with an item number, so the first item has no range.
		if (done != i) {
			io_ranges.push_back(Vector3i(done, end, TextSystem::DIRECTION_INHERITED));
		}
		io_ranges.push_back(Vector3i(end, end + 1, TextSystem::DIRECTION_INHERITED));
		done = end + 1;
	}
}

// Index of the quote that closes a string literal, or the length of the text.
static int _closing_quote(const String &in_text, int in_opening) {
	for (int i = in_opening + 1; i < in_text.length(); i++) {
		if (in_text[i] == '\\') {
			i++;
		} else if (in_text[i] == in_text[in_opening]) {
			return i;
		}
	}
	return in_text.length();
}

static int _identifier_end(const String &in_text, int in_first) {
	int end = in_first + 1;
	while (end < in_text.length() && is_unicode_identifier_continue(in_text[end])) {
		end++;
	}
	return end;
}

// Identifiers, string literals and a trailing comment each stand alone. The
// character right after an identifier opens none of them.
static void _split_source_code(const String &in_text, TypedArray<Vector3i> &io_ranges) {
	const int length = in_text.length();
	int done = 0;
	const auto end_text_at = [&](int in_at) {
		_add_text_range(io_ranges, done, in_at);
		done = in_at;
	};
	const auto end_text_with_mark = [&](int in_at) {
		_add_text_range(io_ranges, done, in_at);
		_add_mark_range(io_ranges, in_at);
		done = in_at + 1;
	};
	for (int i = 0; i < length; i++) {
		const char32_t c = in_text[i];
		if (is_unicode_identifier_start(c)) {
			end_text_at(i);
			i = _identifier_end(in_text, i);
			if (i < length) {
				end_text_at(i);
			}
		} else if (c == '\"' || c == '\'') {
			end_text_with_mark(i);
			i = _closing_quote(in_text, i);
			if (i < length) {
				end_text_with_mark(i);
			}
		} else if (c == '#') {
			end_text_at(i);
			_add_text_range(io_ranges, i, length);
			return;
		}
	}
	_add_text_range(io_ranges, done, length);
}

TypedArray<Vector3i> TextSystem::parse_structured_text(StructuredTextParser in_parser_type, const Array &in_args, const String &in_text) const {
	TypedArray<Vector3i> ranges;
	switch (in_parser_type) {
		case STRUCTURED_TEXT_URI: {
			_split_at_marks(in_text, 0, U"\\/.:&=@?#", ranges);
		} break;
		case STRUCTURED_TEXT_FILE: {
			_split_at_marks(in_text, 0, U"\\/:", ranges);
		} break;
		case STRUCTURED_TEXT_EMAIL: {
			_split_email(in_text, ranges);
		} break;
		case STRUCTURED_TEXT_LIST: {
			if (in_args.size() == 1 && in_args[0].is_string()) {
				_split_list(in_text, in_args[0], ranges);
			}
		} break;
		case STRUCTURED_TEXT_SOURCE_CODE: {
			_split_source_code(in_text, ranges);
		} break;
		case STRUCTURED_TEXT_CUSTOM:
		case STRUCTURED_TEXT_DEFAULT:
		default: {
			ranges.push_back(Vector3i(0, in_text.length(), TextSystem::DIRECTION_INHERITED));
		}
	}
	return ranges;
}

// Glyphs in the form scripts read them.
static TypedArray<Dictionary> _glyph_dictionaries(const Glyph *in_glyphs, int in_count) {
	TypedArray<Dictionary> ret;
	for (int i = 0; i < in_count; i++) {
		Dictionary glyph;
		glyph["start"] = in_glyphs[i].start;
		glyph["end"] = in_glyphs[i].end;
		glyph["repeat"] = in_glyphs[i].repeat;
		glyph["count"] = in_glyphs[i].count;
		glyph["flags"] = in_glyphs[i].flags;
		glyph["offset"] = Vector2(in_glyphs[i].x_off, in_glyphs[i].y_off);
		glyph["advance"] = in_glyphs[i].advance;
		glyph["font_rid"] = in_glyphs[i].font_rid;
		glyph["font_size"] = in_glyphs[i].font_size;
		glyph["index"] = in_glyphs[i].index;
		glyph["span_index"] = in_glyphs[i].span_index;
		ret.push_back(glyph);
	}
	return ret;
}

TypedArray<Dictionary> TextSystem::_shaped_text_get_glyphs_wrapper(const RID &in_shaped) const {
	const Glyph *glyphs = shaped_text_get_glyphs(in_shaped);
	return _glyph_dictionaries(glyphs, shaped_text_get_glyph_count(in_shaped));
}

TypedArray<Dictionary> TextSystem::_shaped_text_sort_logical_wrapper(const RID &in_shaped) {
	const Glyph *glyphs = shaped_text_sort_logical(in_shaped);
	return _glyph_dictionaries(glyphs, shaped_text_get_glyph_count(in_shaped));
}

TypedArray<Dictionary> TextSystem::_shaped_text_get_ellipsis_glyphs_wrapper(const RID &in_shaped) const {
	const Glyph *glyphs = shaped_text_get_ellipsis_glyphs(in_shaped);
	return _glyph_dictionaries(glyphs, shaped_text_get_ellipsis_glyph_count(in_shaped));
}

bool TextSystem::is_valid_identifier(const String &in_string_arg) const {
	return in_string_arg.is_valid_unicode_identifier();
}

bool TextSystem::is_valid_letter(uint64_t in_unicode) const {
	return is_unicode_letter(in_unicode);
}

TextSystem::TextSystem() {
	// Default font rendering related project settings.

	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "gui/theme/default_font_antialiasing", PROPERTY_HINT_ENUM, "None,Grayscale,LCD Subpixel", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_RESTART_IF_CHANGED), 1);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "gui/theme/default_font_hinting", PROPERTY_HINT_ENUM, "None,Light,Normal", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_RESTART_IF_CHANGED), TextSystem::HINTING_LIGHT);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "gui/theme/default_font_subpixel_positioning", PROPERTY_HINT_ENUM, "Disabled,Auto,One Half of a Pixel,One Quarter of a Pixel", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_RESTART_IF_CHANGED), TextSystem::SUBPIXEL_POSITIONING_AUTO);

	DEFINE_PROJECT_SETTING_RESTART("gui/theme/default_font_multichannel_signed_distance_field", false);
	DEFINE_PROJECT_SETTING_RESTART("gui/theme/default_font_generate_mipmaps", false);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "gui/theme/lcd_subpixel_layout", PROPERTY_HINT_ENUM, "Disabled,Horizontal RGB,Horizontal BGR,Vertical RGB,Vertical BGR"), 1);

	DEFINE_PROJECT_SETTING_BASIC("internationalization/locale/include_text_system_data", false);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "internationalization/locale/line_breaking_strictness", PROPERTY_HINT_ENUM, "Auto,Loose,Normal,Strict"), 0);

	_init_diacritics_map();
}

TextSystem::~TextSystem() {
}

BitField<TextSystem::TextOverrunFlag> TextSystem::get_overrun_flags_from_behavior(TextSystem::OverrunBehavior in_behavior) {
	switch (in_behavior) {
		case OVERRUN_TRIM_CHAR:
			return OVERRUN_TRIM;
		case OVERRUN_TRIM_WORD:
			return OVERRUN_TRIM | OVERRUN_TRIM_WORD_ONLY;
		case OVERRUN_TRIM_ELLIPSIS:
			return OVERRUN_TRIM | OVERRUN_ADD_ELLIPSIS;
		case OVERRUN_TRIM_WORD_ELLIPSIS:
			return OVERRUN_TRIM | OVERRUN_TRIM_WORD_ONLY | OVERRUN_ADD_ELLIPSIS;
		case OVERRUN_TRIM_ELLIPSIS_FORCE:
			return OVERRUN_TRIM | OVERRUN_ADD_ELLIPSIS | OVERRUN_SHORT_STRING_ELLIPSIS;
		case OVERRUN_TRIM_WORD_ELLIPSIS_FORCE:
			return OVERRUN_TRIM | OVERRUN_TRIM_WORD_ONLY | OVERRUN_ADD_ELLIPSIS | OVERRUN_SHORT_STRING_ELLIPSIS;
		case OVERRUN_NO_TRIMMING:
			break;
	}
	return OVERRUN_NO_TRIM;
}
