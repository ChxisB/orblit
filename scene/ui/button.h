/**************************************************************************/
/*  button.h                                                              */

#pragma once

#include "scene/resources/text_paragraph.h"
#include "scene/ui/base_button.h"

class Button : public BaseButton {
	ORBLIT_CLASS(Button, BaseButton);

private:
	bool flat = false;
	String text;
	String xl_text;
	Ref<TextParagraph> text_buf;

	String language;
	TextDirection text_direction = TEXT_DIRECTION_AUTO;
	TextSystem::AutowrapMode autowrap_mode = TextSystem::AUTOWRAP_OFF;
	BitField<TextSystem::LineBreakFlag> autowrap_flags_trim = TextSystem::BREAK_TRIM_END_EDGE_SPACES;
	TextSystem::OverrunBehavior overrun_behavior = TextSystem::OVERRUN_NO_TRIMMING;

	Ref<Texture2D> icon;
	bool expand_icon = false;
	bool clip_text = false;
	HorizontalAlignment alignment = HORIZONTAL_ALIGNMENT_CENTER;
	HorizontalAlignment horizontal_icon_alignment = HORIZONTAL_ALIGNMENT_LEFT;
	VerticalAlignment vertical_icon_alignment = VERTICAL_ALIGNMENT_CENTER;
	float _internal_margin[4] = {};

	struct ThemeCache {
		Ref<StyleBox> normal;
		Ref<StyleBox> normal_mirrored;
		Ref<StyleBox> pressed;
		Ref<StyleBox> pressed_mirrored;
		Ref<StyleBox> hover;
		Ref<StyleBox> hover_mirrored;
		Ref<StyleBox> hover_pressed;
		Ref<StyleBox> hover_pressed_mirrored;
		Ref<StyleBox> disabled;
		Ref<StyleBox> disabled_mirrored;
		Ref<StyleBox> focus;

		Size2 max_style_size;
		float style_margin_left = 0;
		float style_margin_right = 0;
		float style_margin_top = 0;
		float style_margin_bottom = 0;

		bool align_to_largest_stylebox = false;

		Color font_color;
		Color font_focus_color;
		Color font_pressed_color;
		Color font_hover_color;
		Color font_hover_pressed_color;
		Color font_disabled_color;

		Ref<Font> font;
		int font_size = 0;
		int outline_size = 0;
		Color font_outline_color;

		Color icon_normal_color;
		Color icon_focus_color;
		Color icon_pressed_color;
		Color icon_hover_color;
		Color icon_hover_pressed_color;
		Color icon_disabled_color;

		Ref<Texture2D> icon;

		int h_separation = 0;
		int icon_max_width = 0;
		int line_spacing = 0;
	} theme_cache;

	void _shape(Ref<TextParagraph> in_paragraph = Ref<TextParagraph>(), String in_text = "") const;
	void _texture_changed();
	void _update_style_margins(const Ref<StyleBox> &in_stylebox);

protected:
	virtual void _update_theme_item_cache() override;

	void _set_internal_margin(Side in_side, float in_value);
	virtual void _queue_update_size_cache();
	virtual String _get_translated_text(const String &in_text) const;

	Size2 _fit_icon_size(const Size2 &in_size_arg) const;
	Ref<StyleBox> _get_current_stylebox() const;
	Size2 _get_largest_stylebox_size() const;
	void _notification(int in_what);
	static void register_members();

	virtual String _get_accessibility_name() const override;

public:
	virtual Size2 get_minimum_size() const override;

	Size2 get_minimum_size_for_text_and_icon(const String &in_text, Ref<Texture2D> in_icon) const;

	void set_text(const String &in_text);
	String get_text() const;

	void set_text_overrun_behavior(TextSystem::OverrunBehavior in_behavior);
	TextSystem::OverrunBehavior get_text_overrun_behavior() const;

	void set_autowrap_mode(TextSystem::AutowrapMode in_mode);
	TextSystem::AutowrapMode get_autowrap_mode() const;

	void set_autowrap_trim_flags(BitField<TextSystem::LineBreakFlag> in_flags_arg);
	BitField<TextSystem::LineBreakFlag> get_autowrap_trim_flags() const;

	void set_text_direction(TextDirection in_text_direction);
	TextDirection get_text_direction() const;

	void set_language(const String &in_language);
	String get_language() const;

	void set_button_icon(const Ref<Texture2D> &in_icon);
	Ref<Texture2D> get_button_icon() const;

	void set_expand_icon(bool in_enabled);
	bool is_expand_icon() const;

	void set_flat(bool in_enabled);
	bool is_flat() const;

	void set_clip_text(bool in_enabled);
	bool get_clip_text() const;

	void set_text_alignment(HorizontalAlignment in_alignment);
	HorizontalAlignment get_text_alignment() const;

	void set_icon_alignment(HorizontalAlignment in_alignment);
	void set_vertical_icon_alignment(VerticalAlignment in_alignment);
	HorizontalAlignment get_icon_alignment() const;
	VerticalAlignment get_vertical_icon_alignment() const;

	Button(const String &in_text = String());
	~Button();
};
