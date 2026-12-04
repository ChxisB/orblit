/**************************************************************************/
/*  label.h                                                               */

#pragma once

#include "scene/resources/label_settings.h"
#include "scene/ui/control.h"

class Label : public Control {
	ORBLIT_CLASS(Label, Control);

private:
	HorizontalAlignment horizontal_alignment = HORIZONTAL_ALIGNMENT_LEFT;
	VerticalAlignment vertical_alignment = VERTICAL_ALIGNMENT_TOP;
	String text;
	String xl_text;
	TextSystem::AutowrapMode autowrap_mode = TextSystem::AUTOWRAP_OFF;
	BitField<TextSystem::LineBreakFlag> autowrap_flags_trim = TextSystem::BREAK_TRIM_START_EDGE_SPACES | TextSystem::BREAK_TRIM_END_EDGE_SPACES;
	BitField<TextSystem::JustificationFlag> jst_flags = TextSystem::JUSTIFICATION_WORD_BOUND | TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_SKIP_LAST_LINE | TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE;
	bool clip = false;
	String el_char = U"…";
	TextSystem::OverrunBehavior overrun_behavior = TextSystem::OVERRUN_NO_TRIMMING;
	mutable Size2 minsize;
	bool uppercase = false;

	struct Paragraph {
		bool lines_dirty = true;
		bool dirty = true;
		int start = 0;

		String text;
		RID text_rid;
		Vector<RID> lines_rid;
	};
	mutable bool dirty = true;
	mutable bool font_dirty = true;
	mutable bool text_dirty = true;
	mutable Vector<Paragraph> paragraphs;
	mutable int total_line_count = 0;
	String paragraph_separator = "\\n";

	String language;
	TextDirection text_direction = TEXT_DIRECTION_AUTO;
	TextSystem::StructuredTextParser st_parser = TextSystem::STRUCTURED_TEXT_DEFAULT;
	Array st_args;

	TextSystem::VisibleCharactersBehavior visible_chars_behavior = TextSystem::VC_CHARS_BEFORE_SHAPING;
	int visible_chars = -1;
	float visible_ratio = 1.0;
	int lines_skipped = 0;
	int max_lines_visible = -1;
	PackedFloat32Array tab_stops;

	bool resize_font_to_fit = false;
	int minimum_font_size = 10;
	int maximum_font_size = 60;
	mutable int current_fitted_font_size = -1;

	Ref<LabelSettings> settings;

	struct ThemeCache {
		Ref<StyleBox> normal_style;
		Ref<StyleBox> focus_style;
		Ref<Font> font;

		int font_size = 0;
		int line_spacing = 0;
		int paragraph_spacing = 0;
		Color font_color;
		Color font_shadow_color;
		Point2 font_shadow_offset;
		Color font_outline_color;
		int font_outline_size;
		int font_shadow_outline_size;
	} theme_cache;

	// Ascent and descent of a line, grown to at least the height of the font.
	struct LineExtent {
		double ascent = 0;
		double descent = 0;
	};

	// One pass over the glyphs of a line: a shadow, an outline or the text itself.
	struct GlyphLayer {
		Color color;
		int outline_size = 0;
		Vector2 offset;
		bool boxes_missing_glyphs = false;
	};

	Ref<Font> _get_font() const;
	int _get_font_height() const;
	int _get_base_font_size() const;
	int _get_line_spacing() const;
	int _get_paragraph_spacing() const;
	static LineExtent _get_line_extent(const RID &in_line_rid, int in_font_height);
	bool _trims_text() const;

	void _dirty_lines();
	void _dirty_shaping();
	void _dirty_unready_text();
	void _update_trimmed_sizes();
	void _apply_visible_ratio();

	int _get_column_width(int &out_maximum_width) const;
	void _ensure_shaped() const;
	void _shape() const;
	void _shape_internal() const;
	bool _shape_lines(int in_font_size, int in_width_arg, int in_height_arg) const;
	void _free_paragraphs() const;
	void _split_paragraphs(const String &in_language) const;
	bool _try_shape_paragraph(Paragraph &r_paragraph, const String &in_language) const;
	void _break_lines(Paragraph &r_paragraph, int in_width) const;
	int _count_justified_lines(const Paragraph &in_paragraph, BitField<TextSystem::JustificationFlag> in_flags) const;
	void _trim_line(const RID &in_line_rid, int in_width, BitField<TextSystem::TextOverrunFlag> in_flags) const;
	BitField<TextSystem::JustificationFlag> _get_active_justification() const;
	void _fit_wrapped_lines(const Paragraph &in_paragraph, int in_width, int in_last_visible, bool in_lines_hidden) const;
	void _fit_unwrapped_lines(const Paragraph &in_paragraph, int in_width) const;
	void _measure_and_fit(int in_width, int in_maximum_width) const;
	void _update_visible() const;

	bool _try_find_line(int in_line, int &out_paragraph, int &out_paragraph_line) const;
	Rect2 _get_line_rect(int in_para, int in_line) const;
	float _get_line_x(int in_para, float in_line_width) const;
	template <typename OnLine, typename OnParagraphEnd>
	void _for_each_shown_line(int in_last_line, OnLine in_on_line, OnParagraphEnd in_on_paragraph_end) const;

	Vector<GlyphLayer> _get_glyph_layers() const;
	void _append_stacked_layers(Vector<GlyphLayer> &r_layers, int in_outline_size) const;
	void _draw_label();
	static void _draw_glyph(const RID &in_ci, const Glyph &in_glyph, const GlyphLayer &in_layer, const Vector2 &in_pen);

	int _get_largest_outline() const;
	void _append_msdf_warning(PackedStringArray &r_warnings) const;
	void _invalidate();
	void _maximum_size_changed();

protected:
	RID get_line_rid(int in_line) const;
	Rect2 get_line_rect(int in_line) const;
	int get_layout_data(Vector2 &out_offset_arg, int &out_last_line, int &out_line_spacing) const;

	void _notification(int in_what);
	static void register_members();

public:
	virtual Size2 get_minimum_size() const override;
	virtual Size2 get_desired_size() const override;
	virtual PackedStringArray get_configuration_warnings() const override;

	void set_horizontal_alignment(HorizontalAlignment in_alignment);
	HorizontalAlignment get_horizontal_alignment() const;

	void set_vertical_alignment(VerticalAlignment in_alignment);
	VerticalAlignment get_vertical_alignment() const;

	void set_text(const String &in_string_arg);
	String get_text() const;

	void set_label_settings(const Ref<LabelSettings> &in_settings);
	Ref<LabelSettings> get_label_settings() const;

	void set_text_direction(TextDirection in_text_direction);
	TextDirection get_text_direction() const;

	void set_language(const String &in_language);
	String get_language() const;

	void set_paragraph_separator(const String &in_paragraph_separator);
	String get_paragraph_separator() const;

	void set_resize_font_to_fit(bool in_enabled);
	bool is_resize_font_to_fit_enabled() const;

	void set_minimum_font_size(int in_size_arg);
	int get_minimum_font_size() const;

	void set_maximum_font_size(int in_size_arg);
	int get_maximum_font_size() const;

	int get_rendered_font_size() const;

	void set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser);
	TextSystem::StructuredTextParser get_structured_text_bidi_override() const;

	void set_structured_text_bidi_override_options(const Array &in_args);
	Array get_structured_text_bidi_override_options() const;

	void set_autowrap_mode(TextSystem::AutowrapMode in_mode);
	TextSystem::AutowrapMode get_autowrap_mode() const;

	void set_autowrap_trim_flags(BitField<TextSystem::LineBreakFlag> in_flags_arg);
	BitField<TextSystem::LineBreakFlag> get_autowrap_trim_flags() const;

	void set_justification_flags(BitField<TextSystem::JustificationFlag> in_flags_arg);
	BitField<TextSystem::JustificationFlag> get_justification_flags() const;

	void set_uppercase(bool in_uppercase);
	bool is_uppercase() const;

	void set_visible_characters_behavior(TextSystem::VisibleCharactersBehavior in_behavior);
	TextSystem::VisibleCharactersBehavior get_visible_characters_behavior() const;

	void set_visible_characters(int in_amount);
	int get_visible_characters() const;
	int get_total_character_count() const;

	void set_visible_ratio(float in_ratio);
	float get_visible_ratio() const;

	void set_clip_text(bool in_clip);
	bool is_clipping_text() const;

	void set_tab_stops(const PackedFloat32Array &in_tab_stops);
	PackedFloat32Array get_tab_stops() const;

	void set_text_overrun_behavior(TextSystem::OverrunBehavior in_behavior);
	TextSystem::OverrunBehavior get_text_overrun_behavior() const;

	void set_ellipsis_char(const String &in_char);
	String get_ellipsis_char() const;

	void set_lines_skipped(int in_lines);
	int get_lines_skipped() const;

	void set_max_lines_visible(int in_lines);
	int get_max_lines_visible() const;

	int get_line_height(int in_line = -1) const;
	int get_line_count() const;
	int get_visible_line_count() const;

	Rect2 get_character_bounds(int in_pos_arg) const;

	Label(const String &in_text = String());
	~Label();
};
