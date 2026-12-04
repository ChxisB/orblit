/**************************************************************************/
/*  label_spatial.cpp                                                          */

#include "label_spatial.h"

#include "core/config/engine.h"
#include "core/math/triangle_mesh.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/theme.h"
#include "scene/stage/window.h"
#include "scene/theme/theme_db.h"
#include "systems/rendering/rendering_system.h"

void Label3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_horizontal_alignment", "alignment"), &Label3D::set_horizontal_alignment);
	ClassRegistry::bind_method(D_METHOD("get_horizontal_alignment"), &Label3D::get_horizontal_alignment);

	ClassRegistry::bind_method(D_METHOD("set_vertical_alignment", "alignment"), &Label3D::set_vertical_alignment);
	ClassRegistry::bind_method(D_METHOD("get_vertical_alignment"), &Label3D::get_vertical_alignment);

	ClassRegistry::bind_method(D_METHOD("set_modulate", "modulate"), &Label3D::set_modulate);
	ClassRegistry::bind_method(D_METHOD("get_modulate"), &Label3D::get_modulate);

	ClassRegistry::bind_method(D_METHOD("set_outline_modulate", "modulate"), &Label3D::set_outline_modulate);
	ClassRegistry::bind_method(D_METHOD("get_outline_modulate"), &Label3D::get_outline_modulate);

	ClassRegistry::bind_method(D_METHOD("set_text", "text"), &Label3D::set_text);
	ClassRegistry::bind_method(D_METHOD("get_text"), &Label3D::get_text);

	ClassRegistry::bind_method(D_METHOD("set_text_direction", "direction"), &Label3D::set_text_direction);
	ClassRegistry::bind_method(D_METHOD("get_text_direction"), &Label3D::get_text_direction);

	ClassRegistry::bind_method(D_METHOD("set_language", "language"), &Label3D::set_language);
	ClassRegistry::bind_method(D_METHOD("get_language"), &Label3D::get_language);

	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override", "parser"), &Label3D::set_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override"), &Label3D::get_structured_text_bidi_override);

	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override_options", "args"), &Label3D::set_structured_text_bidi_override_options);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override_options"), &Label3D::get_structured_text_bidi_override_options);

	ClassRegistry::bind_method(D_METHOD("set_uppercase", "enable"), &Label3D::set_uppercase);
	ClassRegistry::bind_method(D_METHOD("is_uppercase"), &Label3D::is_uppercase);

	ClassRegistry::bind_method(D_METHOD("set_render_priority", "priority"), &Label3D::set_render_priority);
	ClassRegistry::bind_method(D_METHOD("get_render_priority"), &Label3D::get_render_priority);

	ClassRegistry::bind_method(D_METHOD("set_outline_render_priority", "priority"), &Label3D::set_outline_render_priority);
	ClassRegistry::bind_method(D_METHOD("get_outline_render_priority"), &Label3D::get_outline_render_priority);

	ClassRegistry::bind_method(D_METHOD("set_font", "font"), &Label3D::set_font);
	ClassRegistry::bind_method(D_METHOD("get_font"), &Label3D::get_font);

	ClassRegistry::bind_method(D_METHOD("set_font_size", "size"), &Label3D::set_font_size);
	ClassRegistry::bind_method(D_METHOD("get_font_size"), &Label3D::get_font_size);

	ClassRegistry::bind_method(D_METHOD("set_outline_size", "outline_size"), &Label3D::set_outline_size);
	ClassRegistry::bind_method(D_METHOD("get_outline_size"), &Label3D::get_outline_size);

	ClassRegistry::bind_method(D_METHOD("set_line_spacing", "line_spacing"), &Label3D::set_line_spacing);
	ClassRegistry::bind_method(D_METHOD("get_line_spacing"), &Label3D::get_line_spacing);

	ClassRegistry::bind_method(D_METHOD("set_autowrap_mode", "autowrap_mode"), &Label3D::set_autowrap_mode);
	ClassRegistry::bind_method(D_METHOD("get_autowrap_mode"), &Label3D::get_autowrap_mode);

	ClassRegistry::bind_method(D_METHOD("set_autowrap_trim_flags", "autowrap_trim_flags"), &Label3D::set_autowrap_trim_flags);
	ClassRegistry::bind_method(D_METHOD("get_autowrap_trim_flags"), &Label3D::get_autowrap_trim_flags);

	ClassRegistry::bind_method(D_METHOD("set_justification_flags", "justification_flags"), &Label3D::set_justification_flags);
	ClassRegistry::bind_method(D_METHOD("get_justification_flags"), &Label3D::get_justification_flags);

	ClassRegistry::bind_method(D_METHOD("set_width", "width"), &Label3D::set_width);
	ClassRegistry::bind_method(D_METHOD("get_width"), &Label3D::get_width);

	ClassRegistry::bind_method(D_METHOD("set_pixel_size", "pixel_size"), &Label3D::set_pixel_size);
	ClassRegistry::bind_method(D_METHOD("get_pixel_size"), &Label3D::get_pixel_size);

	ClassRegistry::bind_method(D_METHOD("set_offset", "offset"), &Label3D::set_offset);
	ClassRegistry::bind_method(D_METHOD("get_offset"), &Label3D::get_offset);

	ClassRegistry::bind_method(D_METHOD("set_draw_flag", "flag", "enabled"), &Label3D::set_draw_flag);
	ClassRegistry::bind_method(D_METHOD("get_draw_flag", "flag"), &Label3D::get_draw_flag);

	ClassRegistry::bind_method(D_METHOD("set_billboard_mode", "mode"), &Label3D::set_billboard_mode);
	ClassRegistry::bind_method(D_METHOD("get_billboard_mode"), &Label3D::get_billboard_mode);

	ClassRegistry::bind_method(D_METHOD("set_alpha_cut_mode", "mode"), &Label3D::set_alpha_cut_mode);
	ClassRegistry::bind_method(D_METHOD("get_alpha_cut_mode"), &Label3D::get_alpha_cut_mode);

	ClassRegistry::bind_method(D_METHOD("set_alpha_scissor_threshold", "threshold"), &Label3D::set_alpha_scissor_threshold);
	ClassRegistry::bind_method(D_METHOD("get_alpha_scissor_threshold"), &Label3D::get_alpha_scissor_threshold);

	ClassRegistry::bind_method(D_METHOD("set_alpha_hash_scale", "threshold"), &Label3D::set_alpha_hash_scale);
	ClassRegistry::bind_method(D_METHOD("get_alpha_hash_scale"), &Label3D::get_alpha_hash_scale);

	ClassRegistry::bind_method(D_METHOD("set_alpha_antialiasing", "alpha_aa"), &Label3D::set_alpha_antialiasing);
	ClassRegistry::bind_method(D_METHOD("get_alpha_antialiasing"), &Label3D::get_alpha_antialiasing);

	ClassRegistry::bind_method(D_METHOD("set_alpha_antialiasing_edge", "edge"), &Label3D::set_alpha_antialiasing_edge);
	ClassRegistry::bind_method(D_METHOD("get_alpha_antialiasing_edge"), &Label3D::get_alpha_antialiasing_edge);

	ClassRegistry::bind_method(D_METHOD("set_texture_filter", "mode"), &Label3D::set_texture_filter);
	ClassRegistry::bind_method(D_METHOD("get_texture_filter"), &Label3D::get_texture_filter);

	ClassRegistry::bind_method(D_METHOD("generate_triangle_mesh"), &Label3D::generate_triangle_mesh);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "pixel_size", PROPERTY_HINT_RANGE, "0.0001,128,0.0001,suffix:m"), "set_pixel_size", "get_pixel_size");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset", PROPERTY_HINT_NONE, "suffix:px"), "set_offset", "get_offset");

	ADD_GROUP("Flags", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "billboard", PROPERTY_HINT_ENUM, "Disabled,Enabled,Y-Billboard"), "set_billboard_mode", "get_billboard_mode");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "shaded"), "set_draw_flag", "get_draw_flag", FLAG_SHADED);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "double_sided"), "set_draw_flag", "get_draw_flag", FLAG_DOUBLE_SIDED);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "no_depth_test"), "set_draw_flag", "get_draw_flag", FLAG_DISABLE_DEPTH_TEST);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "fixed_size"), "set_draw_flag", "get_draw_flag", FLAG_FIXED_SIZE);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "alpha_cut", PROPERTY_HINT_ENUM, "Disabled,Discard,Opaque Pre-Pass,Alpha Hash"), "set_alpha_cut_mode", "get_alpha_cut_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "alpha_scissor_threshold", PROPERTY_HINT_RANGE, "0,1,0.001"), "set_alpha_scissor_threshold", "get_alpha_scissor_threshold");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "alpha_hash_scale", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_alpha_hash_scale", "get_alpha_hash_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "alpha_antialiasing_mode", PROPERTY_HINT_ENUM, "Disabled,Alpha Edge Blend,Alpha Edge Clip"), "set_alpha_antialiasing", "get_alpha_antialiasing");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "alpha_antialiasing_edge", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_alpha_antialiasing_edge", "get_alpha_antialiasing_edge");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_filter", PROPERTY_HINT_ENUM, "Nearest,Linear,Nearest Mipmap,Linear Mipmap,Nearest Mipmap Anisotropic,Linear Mipmap Anisotropic"), "set_texture_filter", "get_texture_filter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "render_priority", PROPERTY_HINT_RANGE, itos(RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MIN) + "," + itos(RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MAX) + ",1"), "set_render_priority", "get_render_priority");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "outline_render_priority", PROPERTY_HINT_RANGE, itos(RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MIN) + "," + itos(RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MAX) + ",1"), "set_outline_render_priority", "get_outline_render_priority");

	ADD_GROUP("Text", "");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "modulate"), "set_modulate", "get_modulate");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "outline_modulate"), "set_outline_modulate", "get_outline_modulate");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "text", PROPERTY_HINT_MULTILINE_TEXT, ""), "set_text", "get_text");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "font", PROPERTY_HINT_RESOURCE_TYPE, Font::get_static_class_name()), "set_font", "get_font");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "font_size", PROPERTY_HINT_RANGE, "1,256,1,or_greater,suffix:px"), "set_font_size", "get_font_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "outline_size", PROPERTY_HINT_RANGE, "0,127,1,suffix:px"), "set_outline_size", "get_outline_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "horizontal_alignment", PROPERTY_HINT_ENUM, "Left,Center,Right,Fill"), "set_horizontal_alignment", "get_horizontal_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "vertical_alignment", PROPERTY_HINT_ENUM, "Top,Center,Bottom"), "set_vertical_alignment", "get_vertical_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "uppercase"), "set_uppercase", "is_uppercase");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "line_spacing", PROPERTY_HINT_NONE, "suffix:px"), "set_line_spacing", "get_line_spacing");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "autowrap_mode", PROPERTY_HINT_ENUM, "Off,Arbitrary,Word,Word (Smart)"), "set_autowrap_mode", "get_autowrap_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "autowrap_trim_flags", PROPERTY_HINT_FLAGS, vformat("Trim Spaces After Break:%d,Trim Spaces Before Break:%d", TextSystem::BREAK_TRIM_START_EDGE_SPACES, TextSystem::BREAK_TRIM_END_EDGE_SPACES)), "set_autowrap_trim_flags", "get_autowrap_trim_flags");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "justification_flags", PROPERTY_HINT_FLAGS, "Kashida Justification:1,Word Justification:2,Justify Only After Last Tab:8,Skip Last Line:32,Skip Last Line With Visible Characters:64,Do Not Skip Single Line:128"), "set_justification_flags", "get_justification_flags");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "width", PROPERTY_HINT_NONE, "suffix:px"), "set_width", "get_width");

	ADD_GROUP("BiDi", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_direction", PROPERTY_HINT_ENUM, "Auto,Left-to-Right,Right-to-Left"), "set_text_direction", "get_text_direction");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "language", PROPERTY_HINT_LOCALE_ID, ""), "set_language", "get_language");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "structured_text_bidi_override", PROPERTY_HINT_ENUM, "Default,URI,File,Email,List,None,Custom"), "set_structured_text_bidi_override", "get_structured_text_bidi_override");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "structured_text_bidi_override_options"), "set_structured_text_bidi_override_options", "get_structured_text_bidi_override_options");

	BIND_ENUM_VALUE(FLAG_SHADED);
	BIND_ENUM_VALUE(FLAG_DOUBLE_SIDED);
	BIND_ENUM_VALUE(FLAG_DISABLE_DEPTH_TEST);
	BIND_ENUM_VALUE(FLAG_FIXED_SIZE);
	BIND_ENUM_VALUE(FLAG_MAX);

	BIND_ENUM_VALUE(ALPHA_CUT_DISABLED);
	BIND_ENUM_VALUE(ALPHA_CUT_DISCARD);
	BIND_ENUM_VALUE(ALPHA_CUT_OPAQUE_PREPASS);
	BIND_ENUM_VALUE(ALPHA_CUT_HASH);
}

void Label3D::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (
			in_property.name == "material_override" ||
			in_property.name == "material_overlay" ||
			in_property.name == "lod_bias" ||
			in_property.name == "gi_mode" ||
			in_property.name == "gi_lightmap_scale") {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	} else if (in_property.name == "cast_shadow" && alpha_cut == ALPHA_CUT_DISABLED) {
		// Alpha-blended materials can't cast shadows.
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

void Label3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (!pending_update) {
				_im_update();
			}
			Window *window = get_window();
			RETURN_IF_NULL(window);
			window->connect("size_changed", member_callable(this, &Label3D::_font_changed));
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			Window *window = get_window();
			RETURN_IF_NULL(window);
			window->disconnect("size_changed", member_callable(this, &Label3D::_font_changed));
		} break;
		case NOTIFICATION_TRANSLATION_CHANGED: {
			// Language update might change the appearance of some characters.
			xl_text = atr(text);
			dirty_text = true;
			_queue_update();
		} break;
	}
}

void Label3D::_im_update() {
	_shape();

	triangle_mesh.unref();
	update_gizmos();

	pending_update = false;
}

void Label3D::_queue_update() {
	if (pending_update) {
		return;
	}

	pending_update = true;
	member_callable(this, &Label3D::_im_update).call_deferred();
}

AABB Label3D::get_aabb() const {
	return aabb;
}

Ref<TriangleMesh> Label3D::generate_triangle_mesh() const {
	if (triangle_mesh.is_valid()) {
		return triangle_mesh;
	}

	Ref<Font> font = _get_font_or_default();
	if (font.is_null()) {
		return Ref<TriangleMesh>();
	}

	Vector<Vector3> faces;
	faces.resize(6);
	Vector3 *facesw = faces.ptrw();

	float total_h = 0.0;
	float max_line_w = 0.0;
	for (int i = 0; i < lines_rid.size(); i++) {
		total_h += TS->shaped_text_get_size(lines_rid[i]).y + line_spacing;
		max_line_w = MAX(max_line_w, TS->shaped_text_get_width(lines_rid[i]));
	}

	float vbegin = 0;
	switch (vertical_alignment) {
		case VERTICAL_ALIGNMENT_FILL:
		case VERTICAL_ALIGNMENT_TOP: {
			// Nothing.
		} break;
		case VERTICAL_ALIGNMENT_CENTER: {
			vbegin = (total_h - line_spacing) / 2.0;
		} break;
		case VERTICAL_ALIGNMENT_BOTTOM: {
			vbegin = (total_h - line_spacing);
		} break;
	}

	Vector2 offset = Vector2(0, vbegin);
	switch (horizontal_alignment) {
		case HORIZONTAL_ALIGNMENT_LEFT:
			break;
		case HORIZONTAL_ALIGNMENT_FILL:
		case HORIZONTAL_ALIGNMENT_CENTER: {
			offset.x = -max_line_w / 2.0;
		} break;
		case HORIZONTAL_ALIGNMENT_RIGHT: {
			offset.x = -max_line_w;
		} break;
	}

	Rect2 final_rect = Rect2(offset + lbl_offset, Size2(max_line_w, total_h));

	if (final_rect.size.x == 0 || final_rect.size.y == 0) {
		return Ref<TriangleMesh>();
	}

	real_t px_size = get_pixel_size();

	Vector2 vertices[4] = {

		(final_rect.position + Vector2(0, -final_rect.size.y)) * px_size,
		(final_rect.position + Vector2(final_rect.size.x, -final_rect.size.y)) * px_size,
		(final_rect.position + Vector2(final_rect.size.x, 0)) * px_size,
		final_rect.position * px_size,

	};

	static const int indices[6] = {
		0, 1, 2,
		0, 2, 3
	};

	for (int j = 0; j < 6; j++) {
		int i = indices[j];
		Vector3 vtx;
		vtx[0] = vertices[i][0];
		vtx[1] = vertices[i][1];
		facesw[j] = vtx;
	}

	triangle_mesh.instantiate();
	triangle_mesh->create(faces);

	return triangle_mesh;
}

void Label3D::_generate_glyph_surfaces(const Glyph &in_glyph, Vector2 &out_offset_arg, const Color &in_modulate, int in_priority, int in_outline_size) {
	if (in_glyph.index == 0) {
		out_offset_arg.x += in_glyph.advance * pixel_size * in_glyph.repeat; // Non visual character, skip.
		return;
	}

	Vector2 gl_of;
	Vector2 gl_sz;
	Rect2 gl_uv;
	Size2 texs;
	RID tex;

	if (in_glyph.font_rid.is_valid()) {
		tex = TS->font_get_glyph_texture_rid(in_glyph.font_rid, Vector2i(in_glyph.font_size, in_outline_size), in_glyph.index);
		if (tex.is_valid()) {
			gl_of = (TS->font_get_glyph_offset(in_glyph.font_rid, Vector2i(in_glyph.font_size, in_outline_size), in_glyph.index) + Vector2(in_glyph.x_off, in_glyph.y_off)) * pixel_size;
			gl_sz = TS->font_get_glyph_size(in_glyph.font_rid, Vector2i(in_glyph.font_size, in_outline_size), in_glyph.index) * pixel_size;
			gl_uv = TS->font_get_glyph_uv_rect(in_glyph.font_rid, Vector2i(in_glyph.font_size, in_outline_size), in_glyph.index);
			texs = TS->font_get_glyph_texture_size(in_glyph.font_rid, Vector2i(in_glyph.font_size, in_outline_size), in_glyph.index);
		}
	} else if (((in_glyph.flags & TextSystem::GRAPHEME_IS_VIRTUAL) != TextSystem::GRAPHEME_IS_VIRTUAL) && ((in_glyph.flags & TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT) != TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT)) {
		gl_sz = TS->get_hex_code_box_size(in_glyph.font_size, in_glyph.index) * pixel_size;
		gl_of = Vector2(0, -gl_sz.y);
	}

	if (in_glyph.font_rid.is_valid() && tex.is_null()) {
		out_offset_arg.x += in_glyph.advance * pixel_size * in_glyph.repeat; // Nothing to draw.
		return;
	}

	bool msdf = TS->font_is_multichannel_signed_distance_field(in_glyph.font_rid);

	for (int j = 0; j < in_glyph.repeat; j++) {
		SurfaceKey key = SurfaceKey(tex.get_id(), in_priority, in_outline_size);
		if (!surfaces.has(key)) {
			SurfaceData surf;
			surf.material = RenderingSystem::get_singleton()->material_create();
			// Set defaults for material, names need to match up those in StandardMaterial3D
			RS::get_singleton()->material_set_param(surf.material, "albedo", Color(1, 1, 1, 1));
			RS::get_singleton()->material_set_param(surf.material, "specular", 0.5);
			RS::get_singleton()->material_set_param(surf.material, "metallic", 0.0);
			RS::get_singleton()->material_set_param(surf.material, "roughness", 1.0);
			RS::get_singleton()->material_set_param(surf.material, "uv1_offset", Vector3(0, 0, 0));
			RS::get_singleton()->material_set_param(surf.material, "uv1_scale", Vector3(1, 1, 1));
			RS::get_singleton()->material_set_param(surf.material, "uv2_offset", Vector3(0, 0, 0));
			RS::get_singleton()->material_set_param(surf.material, "uv2_scale", Vector3(1, 1, 1));
			RS::get_singleton()->material_set_param(surf.material, "alpha_scissor_threshold", alpha_scissor_threshold);
			RS::get_singleton()->material_set_param(surf.material, "alpha_hash_scale", alpha_hash_scale);
			RS::get_singleton()->material_set_param(surf.material, "alpha_antialiasing_edge", alpha_antialiasing_edge);
			if (msdf) {
				RS::get_singleton()->material_set_param(surf.material, "msdf_pixel_range", TS->font_get_msdf_pixel_range(in_glyph.font_rid));
				RS::get_singleton()->material_set_param(surf.material, "msdf_outline_size", in_outline_size);
			}

			BaseMaterial3D::Transparency mat_transparency = BaseMaterial3D::Transparency::TRANSPARENCY_ALPHA;
			if (get_alpha_cut_mode() == ALPHA_CUT_DISCARD) {
				mat_transparency = BaseMaterial3D::Transparency::TRANSPARENCY_ALPHA_SCISSOR;
			} else if (get_alpha_cut_mode() == ALPHA_CUT_OPAQUE_PREPASS) {
				mat_transparency = BaseMaterial3D::Transparency::TRANSPARENCY_ALPHA_DEPTH_PRE_PASS;
			} else if (get_alpha_cut_mode() == ALPHA_CUT_HASH) {
				mat_transparency = BaseMaterial3D::Transparency::TRANSPARENCY_ALPHA_HASH;
			}

			RID shader_rid;
			StandardMaterial3D::get_material_for_2d(get_draw_flag(FLAG_SHADED), mat_transparency, get_draw_flag(FLAG_DOUBLE_SIDED), get_billboard_mode() == StandardMaterial3D::BILLBOARD_ENABLED, get_billboard_mode() == StandardMaterial3D::BILLBOARD_FIXED_Y, msdf, get_draw_flag(FLAG_DISABLE_DEPTH_TEST), get_draw_flag(FLAG_FIXED_SIZE), texture_filter, alpha_antialiasing_mode, false, &shader_rid);

			RS::get_singleton()->material_set_shader(surf.material, shader_rid);
			RS::get_singleton()->material_set_param(surf.material, "texture_albedo", tex);
			RS::get_singleton()->material_set_param(surf.material, "albedo_texture_size", texs);
			if (get_alpha_cut_mode() == ALPHA_CUT_DISABLED) {
				RS::get_singleton()->material_set_render_priority(surf.material, in_priority);
			} else {
				surf.z_shift = in_priority * pixel_size;
			}

			surfaces[key] = surf;
		}
		SurfaceData &s = surfaces[key];

		s.mesh_vertices.resize((s.offset + 1) * 4);
		s.mesh_normals.resize((s.offset + 1) * 4);
		s.mesh_tangents.resize((s.offset + 1) * 16);
		s.mesh_colors.resize((s.offset + 1) * 4);
		s.mesh_uvs.resize((s.offset + 1) * 4);

		s.mesh_vertices.write[(s.offset * 4) + 3] = Vector3(out_offset_arg.x + gl_of.x, out_offset_arg.y - gl_of.y - gl_sz.y, s.z_shift);
		s.mesh_vertices.write[(s.offset * 4) + 2] = Vector3(out_offset_arg.x + gl_of.x + gl_sz.x, out_offset_arg.y - gl_of.y - gl_sz.y, s.z_shift);
		s.mesh_vertices.write[(s.offset * 4) + 1] = Vector3(out_offset_arg.x + gl_of.x + gl_sz.x, out_offset_arg.y - gl_of.y, s.z_shift);
		s.mesh_vertices.write[(s.offset * 4) + 0] = Vector3(out_offset_arg.x + gl_of.x, out_offset_arg.y - gl_of.y, s.z_shift);

		for (int i = 0; i < 4; i++) {
			s.mesh_normals.write[(s.offset * 4) + i] = Vector3(0.0, 0.0, 1.0);
			s.mesh_tangents.write[(s.offset * 16) + (i * 4) + 0] = 1.0;
			s.mesh_tangents.write[(s.offset * 16) + (i * 4) + 1] = 0.0;
			s.mesh_tangents.write[(s.offset * 16) + (i * 4) + 2] = 0.0;
			s.mesh_tangents.write[(s.offset * 16) + (i * 4) + 3] = 1.0;
			s.mesh_colors.write[(s.offset * 4) + i] = in_modulate;
			s.mesh_uvs.write[(s.offset * 4) + i] = Vector2();
		}

		if (tex.is_valid()) {
			s.mesh_uvs.write[(s.offset * 4) + 3] = Vector2(gl_uv.position.x / texs.x, (gl_uv.position.y + gl_uv.size.y) / texs.y);
			s.mesh_uvs.write[(s.offset * 4) + 2] = Vector2((gl_uv.position.x + gl_uv.size.x) / texs.x, (gl_uv.position.y + gl_uv.size.y) / texs.y);
			s.mesh_uvs.write[(s.offset * 4) + 1] = Vector2((gl_uv.position.x + gl_uv.size.x) / texs.x, gl_uv.position.y / texs.y);
			s.mesh_uvs.write[(s.offset * 4) + 0] = Vector2(gl_uv.position.x / texs.x, gl_uv.position.y / texs.y);
		}

		s.indices.resize((s.offset + 1) * 6);
		s.indices.write[(s.offset * 6) + 0] = (s.offset * 4) + 0;
		s.indices.write[(s.offset * 6) + 1] = (s.offset * 4) + 1;
		s.indices.write[(s.offset * 6) + 2] = (s.offset * 4) + 2;
		s.indices.write[(s.offset * 6) + 3] = (s.offset * 4) + 0;
		s.indices.write[(s.offset * 6) + 4] = (s.offset * 4) + 2;
		s.indices.write[(s.offset * 6) + 5] = (s.offset * 4) + 3;

		s.offset++;
		out_offset_arg.x += in_glyph.advance * pixel_size;
	}
}

void Label3D::_shape() {
	// When a shaped text is invalidated by an external source, we want to reshape it.
	if (!TS->shaped_text_is_ready(text_rid)) {
		dirty_text = true;
	}

	for (const RID &line_rid : lines_rid) {
		if (!TS->shaped_text_is_ready(line_rid)) {
			dirty_lines = true;
			break;
		}
	}

	// Clear mesh.
	RS::get_singleton()->mesh_clear(mesh);
	aabb = AABB();

	// Clear materials.
	for (const KeyValue<SurfaceKey, SurfaceData> &E : surfaces) {
		RenderingSystem::get_singleton()->free_rid(E.value.material);
	}
	surfaces.clear();

	Ref<Font> font = _get_font_or_default();
	RETURN_IF(font.is_null());

	// Update text buffer.
	if (dirty_text) {
		TS->shaped_text_clear(text_rid);
		TS->shaped_text_set_direction(text_rid, text_direction);

		const String &lang = language.is_empty() ? _get_locale() : language;
		String txt = uppercase ? TS->string_to_upper(xl_text, lang) : xl_text;
		TS->shaped_text_add_string(text_rid, txt, font->get_rids(), font_size, font->get_opentype_features(), lang);

		TypedArray<Vector3i> stt;
		if (st_parser == TextSystem::STRUCTURED_TEXT_CUSTOM) {
			ORBLIT_VIRTUAL_CALL(_structured_text_parser, st_args, txt, stt);
		} else {
			stt = TS->parse_structured_text(st_parser, st_args, txt);
		}
		TS->shaped_text_set_bidi_override(text_rid, stt);

		dirty_text = false;
		dirty_font = false;
		dirty_lines = true;
	} else if (dirty_font) {
		int spans = TS->shaped_get_span_count(text_rid);
		for (int i = 0; i < spans; i++) {
			TS->shaped_set_span_update_font(text_rid, i, font->get_rids(), font_size, font->get_opentype_features());
		}

		dirty_font = false;
		dirty_lines = true;
	}

	if (dirty_lines) {
		for (int i = 0; i < lines_rid.size(); i++) {
			TS->free_rid(lines_rid[i]);
		}
		lines_rid.clear();

		BitField<TextSystem::LineBreakFlag> autowrap_flags = TextSystem::BREAK_MANDATORY;
		switch (autowrap_mode) {
			case TextSystem::AUTOWRAP_WORD_SMART:
				autowrap_flags = TextSystem::BREAK_WORD_BOUND | TextSystem::BREAK_ADAPTIVE | TextSystem::BREAK_MANDATORY;
				break;
			case TextSystem::AUTOWRAP_WORD:
				autowrap_flags = TextSystem::BREAK_WORD_BOUND | TextSystem::BREAK_MANDATORY;
				break;
			case TextSystem::AUTOWRAP_ARBITRARY:
				autowrap_flags = TextSystem::BREAK_GRAPHEME_BOUND | TextSystem::BREAK_MANDATORY;
				break;
			case TextSystem::AUTOWRAP_OFF:
				break;
		}
		autowrap_flags = autowrap_flags | autowrap_flags_trim;

		PackedInt32Array line_breaks = TS->shaped_text_get_line_breaks(text_rid, width, 0, autowrap_flags);
		float max_line_w = 0.0;
		for (int i = 0; i < line_breaks.size(); i = i + 2) {
			RID line = TS->shaped_text_substr(text_rid, line_breaks[i], line_breaks[i + 1] - line_breaks[i]);
			max_line_w = MAX(max_line_w, TS->shaped_text_get_width(line));
			lines_rid.push_back(line);
		}

		if (horizontal_alignment == HORIZONTAL_ALIGNMENT_FILL) {
			int jst_to_line = lines_rid.size();
			if (lines_rid.size() == 1 && jst_flags.has_flag(TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE)) {
				jst_to_line = lines_rid.size();
			} else {
				if (jst_flags.has_flag(TextSystem::JUSTIFICATION_SKIP_LAST_LINE)) {
					jst_to_line = lines_rid.size() - 1;
				}
				if (jst_flags.has_flag(TextSystem::JUSTIFICATION_SKIP_LAST_LINE_WITH_VISIBLE_CHARS)) {
					for (int i = lines_rid.size() - 1; i >= 0; i--) {
						if (TS->shaped_text_has_visible_chars(lines_rid[i])) {
							jst_to_line = i;
							break;
						}
					}
				}
			}
			for (int i = 0; i < jst_to_line; i++) {
				TS->shaped_text_fit_to_width(lines_rid[i], (width > 0) ? width : max_line_w, jst_flags);
			}
		}
		dirty_lines = false;
	}

	// Generate surfaces and materials.
	float total_h = 0.0;
	for (int i = 0; i < lines_rid.size(); i++) {
		total_h += (TS->shaped_text_get_size(lines_rid[i]).y + line_spacing) * pixel_size;
	}

	float vbegin = 0.0;
	switch (vertical_alignment) {
		case VERTICAL_ALIGNMENT_FILL:
		case VERTICAL_ALIGNMENT_TOP: {
			// Nothing.
		} break;
		case VERTICAL_ALIGNMENT_CENTER: {
			vbegin = (total_h - line_spacing * pixel_size) / 2.0;
		} break;
		case VERTICAL_ALIGNMENT_BOTTOM: {
			vbegin = (total_h - line_spacing * pixel_size);
		} break;
	}

	Vector2 offset = Vector2(0, vbegin + lbl_offset.y * pixel_size);
	for (int i = 0; i < lines_rid.size(); i++) {
		const Glyph *glyphs = TS->shaped_text_get_glyphs(lines_rid[i]);
		int gl_size = TS->shaped_text_get_glyph_count(lines_rid[i]);
		float line_width = TS->shaped_text_get_width(lines_rid[i]) * pixel_size;

		switch (horizontal_alignment) {
			case HORIZONTAL_ALIGNMENT_LEFT:
				offset.x = 0.0;
				break;
			case HORIZONTAL_ALIGNMENT_FILL:
			case HORIZONTAL_ALIGNMENT_CENTER: {
				offset.x = -line_width / 2.0;
			} break;
			case HORIZONTAL_ALIGNMENT_RIGHT: {
				offset.x = -line_width;
			} break;
		}
		offset.x += lbl_offset.x * pixel_size;
		if (aabb == AABB()) {
			aabb.position = Vector3(offset.x, offset.y, 0);
			aabb.expand_to(Vector3(offset.x + line_width, offset.y - (TS->shaped_text_get_size(lines_rid[i]).y + line_spacing) * pixel_size, 0));
		} else {
			aabb.expand_to(Vector3(offset.x, offset.y, 0));
			aabb.expand_to(Vector3(offset.x + line_width, offset.y - (TS->shaped_text_get_size(lines_rid[i]).y + line_spacing) * pixel_size, 0));
		}
		offset.y -= TS->shaped_text_get_ascent(lines_rid[i]) * pixel_size;

		if (outline_modulate.a != 0.0 && outline_size > 0) {
			// Outline surfaces.
			Vector2 ol_offset = offset;
			for (int j = 0; j < gl_size; j++) {
				_generate_glyph_surfaces(glyphs[j], ol_offset, outline_modulate, outline_render_priority, outline_size);
			}
		}

		// Main text surfaces.
		for (int j = 0; j < gl_size; j++) {
			_generate_glyph_surfaces(glyphs[j], offset, modulate, render_priority);
		}
		offset.y -= (TS->shaped_text_get_descent(lines_rid[i]) + line_spacing) * pixel_size;
	}

	switch (get_billboard_mode()) {
		case StandardMaterial3D::BILLBOARD_ENABLED: {
			real_t size_new = MAX(Math::abs(aabb.position.x), (aabb.position.x + aabb.size.x));
			size_new = MAX(size_new, MAX(Math::abs(aabb.position.y), (aabb.position.y + aabb.size.y)));
			aabb.position = Vector3(-size_new, -size_new, -size_new);
			aabb.size = Vector3(size_new * 2.0, size_new * 2.0, size_new * 2.0);
		} break;
		case StandardMaterial3D::BILLBOARD_FIXED_Y: {
			real_t size_new = MAX(Math::abs(aabb.position.x), (aabb.position.x + aabb.size.x));
			aabb.position.x = -size_new;
			aabb.position.z = -size_new;
			aabb.size.x = size_new * 2.0;
			aabb.size.z = size_new * 2.0;
		} break;
		default:
			break;
	}

	for (const KeyValue<SurfaceKey, SurfaceData> &E : surfaces) {
		Array mesh_array;
		mesh_array.resize(RenderingSystemEnums::ARRAY_MAX);
		mesh_array[RenderingSystemEnums::ARRAY_VERTEX] = E.value.mesh_vertices;
		mesh_array[RenderingSystemEnums::ARRAY_NORMAL] = E.value.mesh_normals;
		mesh_array[RenderingSystemEnums::ARRAY_TANGENT] = E.value.mesh_tangents;
		mesh_array[RenderingSystemEnums::ARRAY_COLOR] = E.value.mesh_colors;
		mesh_array[RenderingSystemEnums::ARRAY_TEX_UV] = E.value.mesh_uvs;
		mesh_array[RenderingSystemEnums::ARRAY_INDEX] = E.value.indices;

		RenderingSystemTypes::SurfaceData sd;
		RS::get_singleton()->mesh_create_surface_data_from_arrays(&sd, RenderingSystemEnums::PRIMITIVE_TRIANGLES, mesh_array);

		sd.material = E.value.material;

		RS::get_singleton()->mesh_add_surface(mesh, sd);
	}
}

void Label3D::set_text(const String &in_string_arg) {
	if (text == in_string_arg) {
		return;
	}

	text = in_string_arg;
	xl_text = atr(in_string_arg);
	dirty_text = true;
	_queue_update();
}

String Label3D::get_text() const {
	return text;
}

void Label3D::set_horizontal_alignment(HorizontalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX((int)in_alignment, 4);
	if (horizontal_alignment != in_alignment) {
		if (horizontal_alignment == HORIZONTAL_ALIGNMENT_FILL || in_alignment == HORIZONTAL_ALIGNMENT_FILL) {
			dirty_lines = true; // Reshape lines.
		}
		horizontal_alignment = in_alignment;
		_queue_update();
	}
}

HorizontalAlignment Label3D::get_horizontal_alignment() const {
	return horizontal_alignment;
}

void Label3D::set_vertical_alignment(VerticalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX((int)in_alignment, 4);
	if (vertical_alignment != in_alignment) {
		vertical_alignment = in_alignment;
		_queue_update();
	}
}

VerticalAlignment Label3D::get_vertical_alignment() const {
	return vertical_alignment;
}

void Label3D::set_text_direction(TextSystem::Direction in_text_direction) {
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);
	if (text_direction != in_text_direction) {
		text_direction = in_text_direction;
		dirty_text = true;
		_queue_update();
	}
}

TextSystem::Direction Label3D::get_text_direction() const {
	return text_direction;
}

void Label3D::set_language(const String &in_language) {
	if (language != in_language) {
		language = in_language;
		dirty_text = true;
		_queue_update();
	}
}

String Label3D::get_language() const {
	return language;
}

void Label3D::set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser) {
	if (st_parser != in_parser) {
		st_parser = in_parser;
		dirty_text = true;
		_queue_update();
	}
}

TextSystem::StructuredTextParser Label3D::get_structured_text_bidi_override() const {
	return st_parser;
}

void Label3D::set_structured_text_bidi_override_options(const Array &in_args) {
	if (st_args != in_args) {
		st_args = Array(in_args);
		dirty_text = true;
		_queue_update();
	}
}

Array Label3D::get_structured_text_bidi_override_options() const {
	return Array(st_args);
}

void Label3D::set_uppercase(bool in_uppercase) {
	if (uppercase != in_uppercase) {
		uppercase = in_uppercase;
		dirty_text = true;
		_queue_update();
	}
}

bool Label3D::is_uppercase() const {
	return uppercase;
}

void Label3D::set_render_priority(int in_priority) {
	RETURN_IF(in_priority < RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MIN || in_priority > RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MAX);
	if (render_priority != in_priority) {
		render_priority = in_priority;
		_queue_update();
	}
}

int Label3D::get_render_priority() const {
	return render_priority;
}

void Label3D::set_outline_render_priority(int in_priority) {
	RETURN_IF(in_priority < RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MIN || in_priority > RenderingSystemEnums::MATERIAL_RENDER_PRIORITY_MAX);
	if (outline_render_priority != in_priority) {
		outline_render_priority = in_priority;
		_queue_update();
	}
}

int Label3D::get_outline_render_priority() const {
	return outline_render_priority;
}

void Label3D::_font_changed() {
	dirty_font = true;
	_queue_update();
}

void Label3D::set_font(const Ref<Font> &in_font) {
	if (font_override != in_font) {
		if (font_override.is_valid()) {
			font_override->disconnect_changed(member_callable(this, &Label3D::_font_changed));
		}
		font_override = in_font;
		dirty_font = true;
		if (font_override.is_valid()) {
			font_override->connect_changed(member_callable(this, &Label3D::_font_changed));
		}
		_queue_update();
	}
}

Ref<Font> Label3D::get_font() const {
	return font_override;
}

Ref<Font> Label3D::_get_font_or_default() const {
	// Similar code taken from `FontVariation::_get_base_font_or_default`.

	if (theme_font.is_valid()) {
		theme_font->disconnect_changed(member_callable(const_cast<Label3D *>(this), &Label3D::_font_changed));
		theme_font.unref();
	}

	if (font_override.is_valid()) {
		return font_override;
	}

	const StringName theme_name = SCENE_NAME(font);
	Vector<StringName> theme_types;
	ThemeDB::get_singleton()->get_native_type_dependencies(get_class_name(), theme_types);

	ThemeContext *global_context = ThemeDB::get_singleton()->get_default_theme_context();
	Vector<Ref<Theme>> themes = global_context->get_themes();
	if (Engine::get_singleton()->is_editor_hint()) {
		themes.insert(0, ThemeDB::get_singleton()->get_project_theme());
	}

	for (const Ref<Theme> &theme : themes) {
		if (theme.is_null()) {
			continue;
		}

		for (const StringName &E : theme_types) {
			if (!theme->has_font(theme_name, E)) {
				continue;
			}

			Ref<Font> f = theme->get_font(theme_name, E);
			if (f.is_valid()) {
				theme_font = f;
				theme_font->connect_changed(member_callable(const_cast<Label3D *>(this), &Label3D::_font_changed));
			}
			return f;
		}
	}

	Ref<Font> f = global_context->get_fallback_theme()->get_font(theme_name, StringName());
	if (f.is_valid()) {
		theme_font = f;
		theme_font->connect_changed(member_callable(const_cast<Label3D *>(this), &Label3D::_font_changed));
	}
	return f;
}

void Label3D::set_font_size(int in_size_arg) {
	if (font_size != in_size_arg) {
		font_size = in_size_arg;
		dirty_font = true;
		_queue_update();
	}
}

int Label3D::get_font_size() const {
	return font_size;
}

void Label3D::set_outline_size(int in_size_arg) {
	if (outline_size != in_size_arg) {
		outline_size = in_size_arg;
		_queue_update();
	}
}

int Label3D::get_outline_size() const {
	return outline_size;
}

void Label3D::set_modulate(const Color &in_color) {
	if (modulate != in_color) {
		modulate = in_color;
		_queue_update();
	}
}

Color Label3D::get_modulate() const {
	return modulate;
}

void Label3D::set_outline_modulate(const Color &in_color) {
	if (outline_modulate != in_color) {
		outline_modulate = in_color;
		_queue_update();
	}
}

Color Label3D::get_outline_modulate() const {
	return outline_modulate;
}

void Label3D::set_autowrap_mode(TextSystem::AutowrapMode in_mode) {
	if (autowrap_mode != in_mode) {
		autowrap_mode = in_mode;
		dirty_lines = true;
		_queue_update();
	}
}

TextSystem::AutowrapMode Label3D::get_autowrap_mode() const {
	return autowrap_mode;
}

void Label3D::set_autowrap_trim_flags(BitField<TextSystem::LineBreakFlag> in_flags_arg) {
	if (autowrap_flags_trim != (in_flags_arg & TextSystem::BREAK_TRIM_MASK)) {
		autowrap_flags_trim = (in_flags_arg & TextSystem::BREAK_TRIM_MASK);
		dirty_lines = true;
		_queue_update();
	}
}

BitField<TextSystem::LineBreakFlag> Label3D::get_autowrap_trim_flags() const {
	return autowrap_flags_trim;
}

void Label3D::set_justification_flags(BitField<TextSystem::JustificationFlag> in_flags_arg) {
	if (jst_flags != in_flags_arg) {
		jst_flags = in_flags_arg;
		dirty_lines = true;
		_queue_update();
	}
}

BitField<TextSystem::JustificationFlag> Label3D::get_justification_flags() const {
	return jst_flags;
}

void Label3D::set_width(float in_width_arg) {
	if (width != in_width_arg) {
		width = in_width_arg;
		dirty_lines = true;
		_queue_update();
	}
}

float Label3D::get_width() const {
	return width;
}

void Label3D::set_pixel_size(real_t in_amount) {
	if (pixel_size != in_amount) {
		pixel_size = in_amount;
		_queue_update();
	}
}

real_t Label3D::get_pixel_size() const {
	return pixel_size;
}

void Label3D::set_offset(const Point2 &in_offset_arg) {
	if (lbl_offset != in_offset_arg) {
		lbl_offset = in_offset_arg;
		_queue_update();
	}
}

Point2 Label3D::get_offset() const {
	return lbl_offset;
}

void Label3D::set_line_spacing(float in_line_spacing) {
	if (line_spacing != in_line_spacing) {
		line_spacing = in_line_spacing;
		_queue_update();
	}
}

float Label3D::get_line_spacing() const {
	return line_spacing;
}

void Label3D::set_draw_flag(DrawFlags p_flag, bool in_enable) {
	RETURN_IF_BAD_INDEX(p_flag, FLAG_MAX);
	if (flags[p_flag] != in_enable) {
		flags[p_flag] = in_enable;
		_queue_update();
	}
}

bool Label3D::get_draw_flag(DrawFlags p_flag) const {
	RETURN_VALUE_IF_BAD_INDEX(p_flag, FLAG_MAX, false);
	return flags[p_flag];
}

void Label3D::set_billboard_mode(StandardMaterial3D::BillboardMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, 3);
	if (billboard_mode != in_mode) {
		billboard_mode = in_mode;
		_queue_update();
	}
}

StandardMaterial3D::BillboardMode Label3D::get_billboard_mode() const {
	return billboard_mode;
}

void Label3D::set_alpha_cut_mode(AlphaCutMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, ALPHA_CUT_MAX);
	if (alpha_cut != in_mode) {
		alpha_cut = in_mode;
		_queue_update();
		notify_property_list_changed();
	}
}

void Label3D::set_texture_filter(StandardMaterial3D::TextureFilter in_filter) {
	if (texture_filter != in_filter) {
		texture_filter = in_filter;
		_queue_update();
	}
}

StandardMaterial3D::TextureFilter Label3D::get_texture_filter() const {
	return texture_filter;
}

Label3D::AlphaCutMode Label3D::get_alpha_cut_mode() const {
	return alpha_cut;
}

void Label3D::set_alpha_hash_scale(float in_hash_scale) {
	if (alpha_hash_scale != in_hash_scale) {
		alpha_hash_scale = in_hash_scale;
		_queue_update();
	}
}

float Label3D::get_alpha_hash_scale() const {
	return alpha_hash_scale;
}

void Label3D::set_alpha_scissor_threshold(float in_threshold) {
	if (alpha_scissor_threshold != in_threshold) {
		alpha_scissor_threshold = in_threshold;
		_queue_update();
	}
}

float Label3D::get_alpha_scissor_threshold() const {
	return alpha_scissor_threshold;
}

void Label3D::set_alpha_antialiasing(BaseMaterial3D::AlphaAntiAliasing in_alpha_aa) {
	if (alpha_antialiasing_mode != in_alpha_aa) {
		alpha_antialiasing_mode = in_alpha_aa;
		_queue_update();
	}
}

BaseMaterial3D::AlphaAntiAliasing Label3D::get_alpha_antialiasing() const {
	return alpha_antialiasing_mode;
}

void Label3D::set_alpha_antialiasing_edge(float in_edge) {
	if (alpha_antialiasing_edge != in_edge) {
		alpha_antialiasing_edge = in_edge;
		_queue_update();
	}
}

float Label3D::get_alpha_antialiasing_edge() const {
	return alpha_antialiasing_edge;
}

Label3D::Label3D() {
	for (int i = 0; i < FLAG_MAX; i++) {
		flags[i] = (i == FLAG_DOUBLE_SIDED);
	}

	text_rid = TS->create_shaped_text();

	mesh = RenderingSystem::get_singleton()->mesh_create();

	// Disable shadow casting by default to improve performance and avoid unintended visual artifacts.
	set_cast_shadows_setting(SHADOW_CASTING_SETTING_OFF);

	// Label3D can't contribute to GI in any way, so disable it to improve performance.
	set_gi_mode(GI_MODE_DISABLED);

	set_base(mesh);
}

Label3D::~Label3D() {
	for (int i = 0; i < lines_rid.size(); i++) {
		TS->free_rid(lines_rid[i]);
	}
	lines_rid.clear();

	TS->free_rid(text_rid);

	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RenderingSystem::get_singleton()->free_rid(mesh);
	for (KeyValue<SurfaceKey, SurfaceData> E : surfaces) {
		RenderingSystem::get_singleton()->free_rid(E.value.material);
	}
	surfaces.clear();
}
