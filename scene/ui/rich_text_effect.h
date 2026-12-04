/**************************************************************************/
/*  rich_text_effect.h                                                    */

#pragma once

#include "core/io/resource.h"
#include "core/object/orblit_virtual.gen.h"

class CharFXTransform : public RefCounted {
	ORBLIT_CLASS(CharFXTransform, RefCounted);

protected:
	static void register_members();

public:
	Transform2D transform;
	Vector2i range;
	bool visibility = true;
	bool outline = false;
	Point2 offset;
	Color color;
	double elapsed_time = 0.0f;
	Dictionary environment;
	uint32_t glyph_index = 0;
	uint16_t glyph_flags = 0;
	uint8_t glyph_count = 0;
	int32_t relative_index = 0;
	RID font;

	CharFXTransform();
	~CharFXTransform();

	void set_transform(const Transform2D &in_transform) { transform = in_transform; }
	const Transform2D &get_transform() { return transform; }

	Vector2i get_range() { return range; }
	void set_range(const Vector2i &in_range_arg) { range = in_range_arg; }

	double get_elapsed_time() { return elapsed_time; }
	void set_elapsed_time(double in_elapsed_time) { elapsed_time = in_elapsed_time; }

	bool is_visible() { return visibility; }
	void set_visibility(bool in_visibility) { visibility = in_visibility; }

	bool is_outline() { return outline; }
	void set_outline(bool in_outline) { outline = in_outline; }

	Point2 get_offset() { return offset; }
	void set_offset(Point2 in_offset_arg) { offset = in_offset_arg; }

	Color get_color() { return color; }
	void set_color(Color in_color) { color = in_color; }

	uint32_t get_glyph_index() const { return glyph_index; }
	void set_glyph_index(uint32_t in_glyph_index) { glyph_index = in_glyph_index; }

	uint16_t get_glyph_flags() const { return glyph_flags; }
	void set_glyph_flags(uint16_t in_glyph_flags) { glyph_flags = in_glyph_flags; }

	uint8_t get_glyph_count() const { return glyph_count; }
	void set_glyph_count(uint8_t in_glyph_count) { glyph_count = in_glyph_count; }

	int32_t get_relative_index() const { return relative_index; }
	void set_relative_index(int32_t in_relative_index) { relative_index = in_relative_index; }

	RID get_font() const { return font; }
	void set_font(RID in_font) { font = in_font; }

	Dictionary get_environment() { return environment; }
	void set_environment(Dictionary in_environment) { environment = in_environment; }
};

class RichTextEffect : public Resource {
	ORBLIT_CLASS(RichTextEffect, Resource);
	OBJ_SAVE_TYPE(RichTextEffect);

protected:
	static void register_members();

	ORBLIT_VIRTUAL1RC(bool, _process_custom_fx, Ref<CharFXTransform>)

public:
	Variant get_bbcode() const;
	bool _process_effect_impl(Ref<class CharFXTransform> in_cfx);

	RichTextEffect();
};
