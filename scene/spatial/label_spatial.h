/**************************************************************************/
/*  label_spatial.h                                                            */

#pragma once

#include "scene/resources/font.h"
#include "scene/resources/material.h"
#include "scene/spatial/visual_instance_spatial.h"
#include "systems/text/text_system.h"

class Label3D : public GeometryInstance3D {
	ORBLIT_CLASS(Label3D, GeometryInstance3D);

public:
	enum DrawFlags {
		FLAG_SHADED,
		FLAG_DOUBLE_SIDED,
		FLAG_DISABLE_DEPTH_TEST,
		FLAG_FIXED_SIZE,
		FLAG_MAX
	};

	enum AlphaCutMode {
		ALPHA_CUT_DISABLED,
		ALPHA_CUT_DISCARD,
		ALPHA_CUT_OPAQUE_PREPASS,
		ALPHA_CUT_HASH,
		ALPHA_CUT_MAX
	};

private:
	real_t pixel_size = 0.005;
	bool flags[FLAG_MAX] = {};
	AlphaCutMode alpha_cut = ALPHA_CUT_DISABLED;
	float alpha_scissor_threshold = 0.5;
	float alpha_hash_scale = 1.0;
	StandardMaterial3D::AlphaAntiAliasing alpha_antialiasing_mode = StandardMaterial3D::ALPHA_ANTIALIASING_OFF;
	float alpha_antialiasing_edge = 0.0f;

	AABB aabb;

	mutable Ref<TriangleMesh> triangle_mesh;
	RID mesh;
	struct SurfaceData {
		PackedVector3Array mesh_vertices;
		PackedVector3Array mesh_normals;
		PackedFloat32Array mesh_tangents;
		PackedColorArray mesh_colors;
		PackedVector2Array mesh_uvs;
		PackedInt32Array indices;
		int offset = 0;
		float z_shift = 0.0;
		RID material;
	};

	struct SurfaceKey {
		uint64_t texture_id;
		int32_t priority;
		int32_t outline_size;

		bool operator==(const SurfaceKey &in_b_arg) const {
			return (texture_id == in_b_arg.texture_id) && (priority == in_b_arg.priority) && (outline_size == in_b_arg.outline_size);
		}

		SurfaceKey(uint64_t in_texture_id, int in_priority, int in_outline_size) {
			texture_id = in_texture_id;
			priority = in_priority;
			outline_size = in_outline_size;
		}
	};

	struct SurfaceKeyHasher {
		_FORCE_INLINE_ static uint32_t hash(const SurfaceKey &in_a_arg) {
			return hash_murmur3_buffer(&in_a_arg, sizeof(SurfaceKey));
		}
	};

	HashMap<SurfaceKey, SurfaceData, SurfaceKeyHasher> surfaces;

	HorizontalAlignment horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER;
	VerticalAlignment vertical_alignment = VERTICAL_ALIGNMENT_CENTER;
	String text;
	String xl_text;
	bool uppercase = false;

	TextSystem::AutowrapMode autowrap_mode = TextSystem::AUTOWRAP_OFF;
	BitField<TextSystem::LineBreakFlag> autowrap_flags_trim = TextSystem::BREAK_TRIM_START_EDGE_SPACES | TextSystem::BREAK_TRIM_END_EDGE_SPACES;
	BitField<TextSystem::JustificationFlag> jst_flags = TextSystem::JUSTIFICATION_WORD_BOUND | TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_SKIP_LAST_LINE | TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE;
	float width = 500.0;

	int font_size = 32;
	Ref<Font> font_override;
	mutable Ref<Font> theme_font;
	Color modulate = Color(1, 1, 1, 1);
	Point2 lbl_offset;
	int outline_render_priority = -1;
	int render_priority = 0;

	int outline_size = 12;
	Color outline_modulate = Color(0, 0, 0, 1);

	float line_spacing = 0.f;

	String language;
	TextSystem::Direction text_direction = TextSystem::DIRECTION_AUTO;
	TextSystem::StructuredTextParser st_parser = TextSystem::STRUCTURED_TEXT_DEFAULT;
	Array st_args;

	RID text_rid;
	Vector<RID> lines_rid;

	StandardMaterial3D::BillboardMode billboard_mode = StandardMaterial3D::BILLBOARD_DISABLED;
	StandardMaterial3D::TextureFilter texture_filter = StandardMaterial3D::TEXTURE_FILTER_LINEAR_WITH_MIPMAPS;

	bool pending_update = false;

	bool dirty_lines = true;
	bool dirty_font = true;
	bool dirty_text = true;

	void _generate_glyph_surfaces(const Glyph &in_glyph, Vector2 &out_offset_arg, const Color &in_modulate, int in_priority = 0, int in_outline_size = 0);

protected:
	ORBLIT_VIRTUAL2RC(TypedArray<Vector3i>, _structured_text_parser, Array, String)

	void _notification(int in_what);

	static void register_members();

	void _validate_property(PropertyInfo &in_property) const;

	void _im_update();
	void _font_changed();
	void _queue_update();

	void _shape();

public:
	void set_horizontal_alignment(HorizontalAlignment in_alignment);
	HorizontalAlignment get_horizontal_alignment() const;

	void set_vertical_alignment(VerticalAlignment in_alignment);
	VerticalAlignment get_vertical_alignment() const;

	void set_render_priority(int in_priority);
	int get_render_priority() const;

	void set_outline_render_priority(int in_priority);
	int get_outline_render_priority() const;

	void set_text(const String &in_string_arg);
	String get_text() const;

	void set_text_direction(TextSystem::Direction in_text_direction);
	TextSystem::Direction get_text_direction() const;

	void set_language(const String &in_language);
	String get_language() const;

	void set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser);
	TextSystem::StructuredTextParser get_structured_text_bidi_override() const;

	void set_structured_text_bidi_override_options(const Array &in_args);
	Array get_structured_text_bidi_override_options() const;

	void set_uppercase(bool in_uppercase);
	bool is_uppercase() const;

	void set_font(const Ref<Font> &in_font);
	Ref<Font> get_font() const;
	Ref<Font> _get_font_or_default() const;

	void set_font_size(int in_size_arg);
	int get_font_size() const;

	void set_outline_size(int in_size_arg);
	int get_outline_size() const;

	void set_line_spacing(float in_size_arg);
	float get_line_spacing() const;

	void set_modulate(const Color &in_color);
	Color get_modulate() const;

	void set_outline_modulate(const Color &in_color);
	Color get_outline_modulate() const;

	void set_autowrap_mode(TextSystem::AutowrapMode in_mode);
	TextSystem::AutowrapMode get_autowrap_mode() const;

	void set_autowrap_trim_flags(BitField<TextSystem::LineBreakFlag> in_flags_arg);
	BitField<TextSystem::LineBreakFlag> get_autowrap_trim_flags() const;

	void set_justification_flags(BitField<TextSystem::JustificationFlag> in_flags_arg);
	BitField<TextSystem::JustificationFlag> get_justification_flags() const;

	void set_width(float in_width_arg);
	float get_width() const;

	void set_pixel_size(real_t in_amount);
	real_t get_pixel_size() const;

	void set_offset(const Point2 &in_offset_arg);
	Point2 get_offset() const;

	void set_draw_flag(DrawFlags p_flag, bool in_enable);
	bool get_draw_flag(DrawFlags p_flag) const;

	void set_alpha_cut_mode(AlphaCutMode in_mode);
	AlphaCutMode get_alpha_cut_mode() const;

	void set_alpha_scissor_threshold(float in_threshold);
	float get_alpha_scissor_threshold() const;

	void set_alpha_hash_scale(float in_hash_scale);
	float get_alpha_hash_scale() const;

	void set_alpha_antialiasing(BaseMaterial3D::AlphaAntiAliasing in_alpha_aa);
	BaseMaterial3D::AlphaAntiAliasing get_alpha_antialiasing() const;

	void set_alpha_antialiasing_edge(float in_edge);
	float get_alpha_antialiasing_edge() const;

	void set_billboard_mode(StandardMaterial3D::BillboardMode in_mode);
	StandardMaterial3D::BillboardMode get_billboard_mode() const;

	void set_texture_filter(StandardMaterial3D::TextureFilter in_filter);
	StandardMaterial3D::TextureFilter get_texture_filter() const;

	virtual AABB get_aabb() const override;
	virtual Ref<TriangleMesh> generate_triangle_mesh() const override;

	Label3D();
	~Label3D();
};

DECLARE_VARIANT_ENUM(Label3D::DrawFlags);
DECLARE_VARIANT_ENUM(Label3D::AlphaCutMode);
