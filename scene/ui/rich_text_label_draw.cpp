/**************************************************************************/
/*  rich_text_label_draw.cpp                                              */

#include "scene/resources/text_line.h"
#include "scene/resources/text_paragraph.h"
#include "scene/resources/texture.h"
#include "scene/stage/viewport.h"
#include "scene/ui/rich_text_effect.h"
#include "scene/ui/rich_text_label.h"
#include "systems/rendering/rendering_system.h"
#include "systems/text/text_system.h"

namespace rich_text_draw {

/* The visible-characters setting, split into the cut-off rules it can mean. */
struct Visibility {
	int visible_characters = -1;
	bool trims_characters = false;
	bool trims_glyphs_from_start = false;
	bool trims_glyphs_from_end = false;
	int total_glyphs = 0;
	int visible_glyphs = 0;

	bool trims_glyphs() const {
		return trims_glyphs_from_start || trims_glyphs_from_end;
	}

	/* Everything past the last visible character is hidden. */
	bool characters_hidden(int in_char_position) const {
		return trims_characters && in_char_position > visible_characters;
	}

	/* A glyph is placed by its running index over the whole text. */
	bool glyph_hidden(int in_glyph_index) const {
		return (trims_glyphs_from_start && in_glyph_index >= visible_glyphs) || (trims_glyphs_from_end && in_glyph_index < total_glyphs - visible_glyphs);
	}
};

/* An underline or strikethrough that runs over several glyphs. */
struct Decoration {
	bool started = false;
	Vector2 start;
	/* The colour that tells whether the run changed, and the colour drawn. */
	Color key;
	Color color;
};

enum class DecorationKind {
	UNDERLINE,
	DOTTED_UNDERLINE,
	STRIKETHROUGH,
};

/* The shaded box behind or in front of a run of glyphs. */
struct BoxRun {
	float start = 0.0;
	Color color = Color(0, 0, 0, 0);
};

/* What the effects of one glyph leave to draw. */
struct GlyphState {
	Point2 offset;
	Transform2D xform;
	Color color;
	uint32_t glyph_index = 0;
	bool visible = true;
};

/* The colors one glyph has in the current pass. */
struct GlyphLook {
	Color color;
	int outline_size = 0;
	Color outline_color;
};

/* A colour the item gave wins. Otherwise the text colour is dimmed. */
Color decoration_color(const Color &in_item_color, const Color &in_font_color, int in_alpha_percent) {
	if (in_item_color.a != 0.0) {
		return in_item_color;
	}
	Color dimmed = in_font_color;
	dimmed.a *= float(in_alpha_percent) / 100.0;
	return dimmed;
}

Rect2i merge_or_copy(const Rect2i &in_first, const Rect2i &in_second) {
	return in_first.has_area() ? in_first.merge(in_second) : in_second;
}

} // namespace rich_text_draw

/* Draws one paragraph of a RichTextLabel and everything inside it, one wrapped
 * line after another. Each wrapped line runs six passes: boxes behind the
 * text, shadow outline, shadow, outline, text, and boxes in front. */
struct RichTextLabel::LineDrawer final {
	using Visibility = rich_text_draw::Visibility;
	using Decoration = rich_text_draw::Decoration;
	using DecorationKind = rich_text_draw::DecorationKind;
	using BoxRun = rich_text_draw::BoxRun;
	using GlyphState = rich_text_draw::GlyphState;
	using GlyphLook = rich_text_draw::GlyphLook;

	RichTextLabel &label;
	const LinePlacement &place;
	const DrawStyle &style;
	/* Counts glyphs over the whole text so a glyph limit can cut across lines. */
	int &processed_glyphs;
	Line &line;
	RID canvas;
	bool is_rtl = false;
	bool layout_rtl = false;
	Visibility visibility;
	Ref<TextParagraph> text;

	/* The pen of the current wrapped line. */
	Vector2 off;
	bool has_visible_chars = false;

	/* The current wrapped line. */
	RID rid;
	double ascent = 0.0;
	Size2 size;
	double underline_position = 0.0;
	double underline_thickness = 0.0;
	const Glyph *glyphs = nullptr;
	int glyph_count = 0;
	int selection_start = -1;
	int selection_end = -1;

	/* The current pass. */
	int step = DRAW_STEP_BACKGROUND;
	Vector2 cursor;
	int pass_glyphs = 0;
	Item *item = nullptr;
	int span = -1;
	Decoration underline;
	Decoration dotted_underline;
	Decoration strikethrough;
	BoxRun box;

	LineDrawer(RichTextLabel &in_label, const LinePlacement &in_place, const DrawStyle &in_style, int &io_processed_glyphs) :
			label(in_label),
			place(in_place),
			style(in_style),
			processed_glyphs(io_processed_glyphs),
			line(in_place.frame->lines[in_place.line]),
			canvas(in_label.get_canvas_item()) {}

	Visibility make_visibility() const {
		Visibility result;
		result.visible_characters = label.visible_characters;
		if (label.visible_characters < 0) {
			return result;
		}
		const TextSystem::VisibleCharactersBehavior behavior = label.visible_chars_behavior;
		result.trims_characters = behavior == TextSystem::VC_CHARS_AFTER_SHAPING || behavior == TextSystem::VC_CHARS_BEFORE_SHAPING;
		result.trims_glyphs_from_start = behavior == TextSystem::VC_GLYPHS_LTR || (behavior == TextSystem::VC_GLYPHS_AUTO && !layout_rtl);
		result.trims_glyphs_from_end = behavior == TextSystem::VC_GLYPHS_RTL || (behavior == TextSystem::VC_GLYPHS_AUTO && layout_rtl);
		if (result.trims_glyphs()) {
			result.total_glyphs = label.get_total_glyph_count();
			result.visible_glyphs = result.total_glyphs * label.visible_ratio;
		}
		return result;
	}

	/* Returns how many wrapped lines showed at least one glyph. */
	int run() {
		if (line.from == nullptr) {
			return 0;
		}
		/* A paragraph without items must not be asked anything, because its shaping is lazy. */
		is_rtl = line.text_buf->get_direction() == TextSystem::DIRECTION_RTL;
		layout_rtl = label.is_layout_rtl();
		visibility = make_visibility();
		draw_dropcap();
		text = line.text_buf_disp.is_valid() ? line.text_buf_disp : line.text_buf;

		const float bottom_margin = label.theme_cache.normal_style->get_margin(SIDE_BOTTOM);
		const Size2 control_size = label.get_size();
		int shown_lines = 0;
		for (int sub = 0; sub < text->get_line_count(); sub++) {
			if (sub > 0) {
				off.y += (label.theme_cache.line_separation + place.vsep);
			}
			if (place.offset.y + off.y >= control_size.height - bottom_margin) {
				break;
			}
			if (try_skip_above_view(sub)) {
				continue;
			}
			if (draw_subline(sub)) {
				shown_lines++;
			}
		}
		return shown_lines;
	}

	bool paragraph_start_hidden() const {
		return visibility.characters_hidden(line.char_offset) || visibility.glyph_hidden(processed_glyphs);
	}

	void draw_dropcap() {
		if (paragraph_start_hidden()) {
			return;
		}
		const Vector2 origin = place.offset + (is_rtl ? Vector2() : Vector2(line.offset.x, 0));
		if (line.dc_ol_size > 0) {
			line.text_buf->draw_dropcap_outline(canvas, origin, line.dc_ol_size, line.dc_ol_color);
		}
		line.text_buf->draw_dropcap(canvas, origin, line.dc_color);
	}

	/* A wrapped line above the control is not drawn, but its height still counts. */
	bool try_skip_above_view(int in_subline) {
		const double height = text->get_line_ascent(in_subline) + text->get_line_descent(in_subline);
		const bool above_view = place.offset.y + off.y + height <= 0;
		if (!above_view) {
			return false;
		}
		if (place.frame == label.main && label.visible_line_count == 0 && text->get_line_count() > in_subline + 1) {
			const Vector2i range = label.main->lines[label.first_line].text_buf->get_line_range(in_subline + 1);
			label.character_inside_first_drawn_subline = range.x;
		}
		off.y += height;
		return true;
	}

	/* Returns whether any glyph of this wrapped line was drawn. */
	bool draw_subline(int in_subline) {
		const float width = text->get_width();
		const float length = text->get_line_size(in_subline).x;
		off.x = _align_line_x(label._get_line_origin_x(place.frame, line, place.width, width), *text.ptr(), is_rtl, width, length);
		draw_prefix(in_subline, length);
		off.x = _shift_for_dropcap(off.x, *line.text_buf.ptr(), in_subline, is_rtl);

		load_subline(in_subline);
		off.y += ascent;
		for (step = DRAW_STEP_BACKGROUND; step < DRAW_STEP_MAX; step++) {
			if (step == DRAW_STEP_TEXT) {
				draw_inline_objects();
			}
			begin_pass();
			for (int i = 0; i < glyph_count; i++) {
				draw_glyph(i);
			}
			end_pass();
		}
		processed_glyphs = pass_glyphs;
		off.y += TS->shaped_text_get_descent(rid);

		const bool shown = has_visible_chars;
		has_visible_chars = false;
		return shown;
	}

	/* The list bullet or number sits before the first wrapped line. */
	void draw_prefix(int in_subline, float in_length) {
		if (!line.text_prefix.is_valid() || in_subline != 0 || paragraph_start_hidden()) {
			return;
		}
		const Color color = line.prefix_color == Color(0, 0, 0, 0) ? label._find_color(line.from, style.base_color) : line.prefix_color;
		const int outline_size = line.prefix_outline_size == -1 ? label._find_outline_size(line.from, style.outline_size) : line.prefix_outline_size;
		/* A prefix without an outline colour of its own falls back to the base colour. */
		const Color outline_color = line.prefix_outline_color == Color(0, 0, 0, 0) ? label._find_outline_color(line.from, style.base_color) : line.prefix_outline_color;
		const Color shadow_color = style.shadow_color * Color(1, 1, 1, color.a);

		const float x = is_rtl ? off.x + in_length : off.x - line.text_prefix->get_size().x;
		const Vector2 origin = place.offset + Vector2(x, 0);
		if (style.shadow_outline_size > 0 && shadow_color.a != 0.0) {
			line.text_prefix->draw_outline(canvas, origin + style.shadow_offset, style.shadow_outline_size, shadow_color);
		}
		if (outline_size > 0 && outline_color.a != 0.0) {
			line.text_prefix->draw_outline(canvas, origin, outline_size, outline_color);
		}
		line.text_prefix->draw(canvas, origin, color);
	}

	void load_subline(int in_subline) {
		rid = text->get_line_rid(in_subline);
		ascent = TS->shaped_text_get_ascent(rid);
		size = TS->shaped_text_get_size(rid);
		underline_position = TS->shaped_text_get_underline_position(rid);
		underline_thickness = TS->shaped_text_get_underline_thickness(rid);
		glyphs = TS->shaped_text_get_glyphs(rid);
		glyph_count = TS->shaped_text_get_glyph_count(rid);
		find_selection(TS->shaped_text_get_range(rid));
	}

	/* Finds the part of the label selection that falls inside this wrapped line. */
	void find_selection(const Vector2i &in_chars) {
		selection_start = -1;
		selection_end = -1;
		const Selection &selection = label.selection;
		if (!selection.active) {
			return;
		}
		const int from = selection.from_frame->lines[selection.from_line].char_offset + selection.from_char;
		const int to = selection.to_frame->lines[selection.to_line].char_offset + selection.to_char;
		if (from <= line.char_offset + in_chars.y && to >= line.char_offset + in_chars.x) {
			selection_start = MAX(in_chars.x, from - line.char_offset);
			selection_end = MIN(in_chars.y, to - line.char_offset);
		}
	}

	bool is_selected(const Glyph &in_glyph) const {
		return label.selection.active && selection_start != -1 && in_glyph.start >= selection_start && in_glyph.end <= selection_end;
	}

	static bool is_text_step(int in_step) {
		return in_step == DRAW_STEP_SHADOW_OUTLINE || in_step == DRAW_STEP_SHADOW || in_step == DRAW_STEP_OUTLINE || in_step == DRAW_STEP_TEXT;
	}

	static bool is_box_step(int in_step) {
		return in_step == DRAW_STEP_BACKGROUND || in_step == DRAW_STEP_FOREGROUND;
	}

	void begin_pass() {
		cursor = off;
		pass_glyphs = processed_glyphs;
		item = line.from;
		span = -1;
		underline = Decoration();
		dotted_underline = Decoration();
		strikethrough = Decoration();
		box = BoxRun();
	}

	void end_pass() {
		if (is_box_step(step)) {
			flush_box();
		}
		if (step == DRAW_STEP_BACKGROUND) {
			draw_selection();
		}
		if (step == DRAW_STEP_TEXT) {
			finish_decorations();
		}
	}

	void draw_glyph(int in_index) {
		const Glyph &glyph = glyphs[in_index];
		follow_span(glyph);
		if (is_box_step(step)) {
			draw_boxes(glyph);
			return;
		}
		const GlyphLook look = make_look();
		if (draws_nothing(look)) {
			cursor.x += glyph.advance * glyph.repeat;
			pass_glyphs += glyph.repeat;
			return;
		}
		if (step == DRAW_STEP_TEXT) {
			track_decorations(look.color);
		}
		draw_with_effects(in_index, look);
	}

	/* The item that owns a glyph changes at the start of each span of the shaped text. */
	void follow_span(const Glyph &in_glyph) {
		if (in_glyph.span_index == span) {
			return;
		}
		span = in_glyph.span_index;
		if (span < 0) {
			return;
		}
		Item *owner;
		if ((in_glyph.flags & TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT) == TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT) {
			owner = items.get_or_null(TS->shaped_get_span_embedded_object(rid, span));
		} else {
			owner = items.get_or_null(TS->shaped_get_span_meta(rid, span));
		}
		if (owner != nullptr) {
			item = owner;
		}
	}

	GlyphLook make_look() {
		GlyphLook look;
		look.color = label._find_color(item, style.base_color);
		if (step == DRAW_STEP_OUTLINE) {
			look.outline_size = label._find_outline_size(item, style.outline_size);
			look.outline_color = label._find_outline_color(item, style.outline_color);
		}
		return look;
	}

	/* The shadow and outline passes have nothing to draw for a colorless or zero-width glyph. */
	bool draws_nothing(const GlyphLook &in_look) const {
		switch (step) {
			case DRAW_STEP_OUTLINE:
				return in_look.outline_size <= 0 || in_look.outline_color.a == 0;
			case DRAW_STEP_SHADOW_OUTLINE:
				return style.shadow_color.a == 0 || style.shadow_outline_size <= 0;
			case DRAW_STEP_SHADOW:
				return style.shadow_color.a == 0;
			default:
				return false;
		}
	}

	bool glyph_cut_off(const Glyph &in_glyph) const {
		return visibility.characters_hidden(line.char_offset + in_glyph.end) || visibility.glyph_hidden(pass_glyphs);
	}

	void draw_with_effects(int in_index, const GlyphLook &in_look) {
		const Glyph &glyph = glyphs[in_index];
		GlyphState state;
		state.offset = Vector2(glyph.x_off, glyph.y_off);
		state.color = in_look.color;
		state.glyph_index = glyph.index;
		state.visible = in_look.color.a != 0;
		state.xform.set_origin(place.offset + cursor);

		apply_fade(glyph, state);
		apply_effects(in_index, state);
		if (label.is_inside_stage() && label.get_viewport()->is_snap_2d_transforms_to_pixel_enabled()) {
			state.offset = (state.offset + Point2(0.5, 0.5)).floor();
		}
		set_pass_transform(glyph, in_look, state);
		draw_repeats(glyph, in_look, state);
		label.draw_set_transform_matrix(Transform2D());
	}

	/* A fade tag dims the glyphs from its start index on. */
	void apply_fade(const Glyph &in_glyph, GlyphState &io_state) {
		const ItemFade *fade = nullptr;
		for (Item *owner = item; owner != nullptr; owner = owner->parent) {
			if (owner->type == ITEM_FADE) {
				fade = static_cast<ItemFade *>(owner);
				break;
			}
		}
		if (fade == nullptr) {
			return;
		}
		float faded_visibility = 1.0f;
		if (line.char_offset + in_glyph.start >= fade->char_ofs + fade->starting_index) {
			faded_visibility -= (float)((line.char_offset + in_glyph.start) - (fade->char_ofs + fade->starting_index)) / (float)fade->length;
			faded_visibility = faded_visibility < 0.0f ? 0.0f : faded_visibility;
		}
		io_state.color.a = faded_visibility;
	}

	/* A glyph is joined to the one before it when they form a cluster or a cursive connection. */
	bool joins_previous(int in_index) const {
		const Glyph &glyph = glyphs[in_index];
		if (glyph.flags & TextSystem::GRAPHEME_IS_RTL) {
			return in_index > 0 && (glyphs[in_index - 1].flags & TextSystem::GRAPHEME_IS_CONNECTED) != 0;
		}
		return (glyph.flags & TextSystem::GRAPHEME_IS_CONNECTED) != 0;
	}

	void apply_effects(int in_index, GlyphState &io_state) {
		Vector<ItemFX *> stack;
		label._fetch_item_fx_stack(item, stack);
		const Glyph &glyph = glyphs[in_index];
		const bool in_cluster = glyph.count == 0;
		const bool connected = joins_previous(in_index);
		bool custom_effects_ok = true;
		for (int j = 0; j < stack.size(); j++) {
			ItemFX *effect = stack[j];
			const bool continues = in_cluster || (connected && effect->connected);
			switch (effect->type) {
				case ITEM_CUSTOMFX: {
					if (custom_effects_ok) {
						custom_effects_ok = apply_custom_effect(static_cast<ItemCustomFX *>(effect), glyph, io_state);
					}
				} break;
				case ITEM_SHAKE:
					apply_shake(static_cast<ItemShake *>(effect), glyph, continues, io_state);
					break;
				case ITEM_WAVE:
					apply_wave(static_cast<ItemWave *>(effect), continues, io_state);
					break;
				case ITEM_TORNADO:
					apply_tornado(static_cast<ItemTornado *>(effect), continues, io_state);
					break;
				case ITEM_RAINBOW:
					apply_rainbow(static_cast<ItemRainbow *>(effect), io_state);
					break;
				case ITEM_PULSE:
					apply_pulse(static_cast<ItemPulse *>(effect), io_state);
					break;
				default:
					break;
			}
		}
	}

	/* Returns false when the effect asks later custom effects to stop. */
	bool apply_custom_effect(ItemCustomFX *in_effect, const Glyph &in_glyph, GlyphState &io_state) {
		if (!in_effect->custom_effect.is_valid()) {
			return true;
		}
		Ref<CharFXTransform> transform = in_effect->char_fx_transform;
		transform->elapsed_time = in_effect->elapsed_time;
		transform->range = Vector2i(line.char_offset + in_glyph.start, line.char_offset + in_glyph.end);
		transform->relative_index = line.char_offset + in_glyph.start - in_effect->char_ofs;
		transform->visibility = io_state.visible;
		transform->outline = step != DRAW_STEP_TEXT;
		transform->font = in_glyph.font_rid;
		transform->glyph_index = io_state.glyph_index;
		transform->glyph_flags = in_glyph.flags;
		transform->glyph_count = in_glyph.count;
		transform->offset = io_state.offset;
		transform->color = io_state.color;
		transform->transform = io_state.xform;

		const bool keep_going = in_effect->custom_effect->_process_effect_impl(transform);

		io_state.xform = transform->transform;
		io_state.offset = transform->offset;
		io_state.color = transform->color;
		io_state.glyph_index = transform->glyph_index;
		io_state.visible &= transform->visibility;
		return keep_going;
	}

	void apply_shake(ItemShake *in_effect, const Glyph &in_glyph, bool in_continues, GlyphState &io_state) {
		if (!in_continues) {
			const uint64_t max_random = 2147483647;
			const uint64_t current_random = in_effect->offset_random(in_glyph.start);
			const uint64_t previous_random = in_effect->offset_previous_random(in_glyph.start);
			const double current_angle = Math::remap(float(current_random % max_random), 0, float(max_random), 0.0f, 2.f * (float)Math::PI);
			const double previous_angle = Math::remap(float(previous_random % max_random), 0, float(max_random), 0.0f, 2.f * (float)Math::PI);
			double blend = (double)(in_effect->elapsed_time / (0.5f / in_effect->rate));
			blend = (blend > 1.0) ? 1.0 : blend;
			in_effect->prev_off = Point2(Math::lerp(Math::sin(previous_angle), Math::sin(current_angle), blend), Math::lerp(Math::cos(previous_angle), Math::cos(current_angle), blend)) * (float)in_effect->strength / 10.0f;
		}
		io_state.offset += in_effect->prev_off;
	}

	/* Waves and tornados depend on where the glyph sits along the line. */
	double wave_phase(double in_frequency, double in_elapsed_time) const {
		return in_frequency * in_elapsed_time + ((place.offset.x + cursor.x) / 50);
	}

	void apply_wave(ItemWave *in_effect, bool in_continues, GlyphState &io_state) {
		if (!in_continues) {
			const double value = Math::sin(wave_phase(in_effect->frequency, in_effect->elapsed_time)) * (in_effect->amplitude / 10.0f);
			in_effect->prev_off = Point2(0, 1) * value;
		}
		io_state.offset += in_effect->prev_off;
	}

	void apply_tornado(ItemTornado *in_effect, bool in_continues, GlyphState &io_state) {
		if (!in_continues) {
			const double phase = wave_phase(in_effect->frequency, in_effect->elapsed_time);
			in_effect->prev_off = Point2(Math::sin(phase) * in_effect->radius, Math::cos(phase) * in_effect->radius);
		}
		io_state.offset += in_effect->prev_off;
	}

	void apply_rainbow(ItemRainbow *in_effect, GlyphState &io_state) {
		const double hue = MAX(in_effect->frequency, 0) * Math::abs(in_effect->elapsed_time * in_effect->speed + ((place.offset.x + cursor.x) / 50));
		io_state.color = io_state.color.from_ok_hsv(hue, in_effect->saturation, in_effect->value, io_state.color.a);
	}

	void apply_pulse(ItemPulse *in_effect, GlyphState &io_state) {
		const float eased = Math::ease(Math::pingpong(in_effect->elapsed_time, 1.0 / in_effect->frequency) * in_effect->frequency, in_effect->ease);
		io_state.color = io_state.color.lerp(io_state.color * in_effect->color, eased);
	}

	/* Each pass paints its own colour, and moves the drawing origin onto the glyph so the effect transform turns it in place. */
	void set_pass_transform(const Glyph &in_glyph, const GlyphLook &in_look, GlyphState &io_state) {
		const Vector2 char_off = io_state.xform.get_origin();
		Transform2D reverse;
		Transform2D final_xform;
		switch (step) {
			case DRAW_STEP_TEXT: {
				if (is_selected(in_glyph) && label.use_selected_font_color) {
					io_state.color = label.theme_cache.font_selected_color;
				}
				reverse.set_origin(-char_off);
				final_xform = io_state.xform * reverse;
			} break;
			case DRAW_STEP_SHADOW_OUTLINE:
			case DRAW_STEP_SHADOW: {
				io_state.color = style.shadow_color * Color(1, 1, 1, io_state.color.a);
				reverse.set_origin(-char_off - style.shadow_offset);
				final_xform = io_state.xform * reverse;
				final_xform.columns[2] += style.shadow_offset;
			} break;
			case DRAW_STEP_OUTLINE: {
				io_state.color = in_look.outline_color * Color(1, 1, 1, io_state.color.a);
				reverse.set_origin(-char_off);
				final_xform = io_state.xform * reverse;
			} break;
		}
		label.draw_set_transform_matrix(final_xform);
	}

	/* A glyph repeats when the shaper stretched it, for example a tab or a justified space. */
	void draw_repeats(const Glyph &in_glyph, const GlyphLook &in_look, const GlyphState &in_state) {
		const Vector2 char_off = in_state.xform.get_origin();
		for (int j = 0; j < in_glyph.repeat; j++) {
			const bool cut_off = glyph_cut_off(in_glyph);
			if (!cut_off && in_state.visible) {
				draw_one_glyph(in_glyph, in_look, in_state, char_off);
			}
			pass_glyphs++;
			if (step == DRAW_STEP_TEXT && cut_off) {
				/* Decorations end where the visible text ends. */
				finish_decorations();
			}
			cursor.x += in_glyph.advance;
		}
	}

	void draw_one_glyph(const Glyph &in_glyph, const GlyphLook &in_look, const GlyphState &in_state, const Vector2 &in_char_off) {
		has_visible_chars = true;
		const Vector2 at = in_state.offset + in_char_off;
		if (in_glyph.advance < 0) {
			label.visible_rect = rich_text_draw::merge_or_copy(label.visible_rect, Rect2i(at - Vector2i(in_glyph.advance, ascent), Point2i(-in_glyph.advance, size.y)));
		} else {
			label.visible_rect = rich_text_draw::merge_or_copy(label.visible_rect, Rect2i(at - Vector2i(0, ascent), Point2i(in_glyph.advance, size.y)));
		}

		const RID font = in_glyph.font_rid;
		switch (step) {
			case DRAW_STEP_TEXT: {
				if (font != RID()) {
					TS->font_draw_glyph(font, canvas, in_glyph.font_size, at, in_state.glyph_index, in_state.color);
				} else if (((in_glyph.flags & TextSystem::GRAPHEME_IS_VIRTUAL) != TextSystem::GRAPHEME_IS_VIRTUAL) && ((in_glyph.flags & TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT) != TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT)) {
					TS->draw_hex_code_box(canvas, in_glyph.font_size, at, in_state.glyph_index, in_state.color);
				}
			} break;
			case DRAW_STEP_SHADOW_OUTLINE: {
				if (font != RID()) {
					TS->font_draw_glyph_outline(font, canvas, in_glyph.font_size, style.shadow_outline_size, at + style.shadow_offset, in_state.glyph_index, in_state.color);
				}
			} break;
			case DRAW_STEP_SHADOW: {
				if (font != RID()) {
					TS->font_draw_glyph(font, canvas, in_glyph.font_size, at + style.shadow_offset, in_state.glyph_index, in_state.color);
				}
			} break;
			case DRAW_STEP_OUTLINE: {
				if (font != RID()) {
					TS->font_draw_glyph_outline(font, canvas, in_glyph.font_size, in_look.outline_size, at, in_state.glyph_index, in_state.color);
				}
			} break;
		}
	}

	/* Items can ask for an underline, or a meta link can. A meta underline may depend on the hover. */
	bool wants_underline(Color &out_item_color) {
		if (label._find_underline(item, &out_item_color)) {
			return true;
		}
		if (!label.underline_meta) {
			return false;
		}
		ItemMeta *meta = nullptr;
		if (!label._find_meta(item, nullptr, &meta) || meta == nullptr) {
			return false;
		}
		switch (meta->underline) {
			case META_UNDERLINE_ALWAYS:
				return true;
			case META_UNDERLINE_ON_HOVER:
				return meta == label.meta_hovering;
			default:
				return false;
		}
	}

	void track_decorations(const Color &in_font_color) {
		Color underline_item_color(0, 0, 0, 0);
		if (wants_underline(underline_item_color)) {
			const Color color = rich_text_draw::decoration_color(underline_item_color, in_font_color, label.theme_cache.underline_alpha);
			extend_decoration(DecorationKind::UNDERLINE, underline, color, color);
		} else {
			finish_decoration(DecorationKind::UNDERLINE, underline);
		}

		if (label._find_hint(item, nullptr) && label.underline_hint) {
			const Color dimmed = rich_text_draw::decoration_color(Color(0, 0, 0, 0), in_font_color, label.theme_cache.underline_alpha);
			extend_decoration(DecorationKind::DOTTED_UNDERLINE, dotted_underline, in_font_color, dimmed);
		} else {
			finish_decoration(DecorationKind::DOTTED_UNDERLINE, dotted_underline);
		}

		Color strike_item_color(0, 0, 0, 0);
		if (label._find_strikethrough(item, &strike_item_color)) {
			const Color color = rich_text_draw::decoration_color(strike_item_color, in_font_color, label.theme_cache.strikethrough_alpha);
			extend_decoration(DecorationKind::STRIKETHROUGH, strikethrough, color, color);
		} else {
			finish_decoration(DecorationKind::STRIKETHROUGH, strikethrough);
		}
	}

	/* The key colour decides whether the glyph continues the run or starts a new one. */
	void extend_decoration(DecorationKind in_kind, Decoration &io_decoration, const Color &in_key, const Color &in_color) {
		if (io_decoration.started && in_key == io_decoration.key) {
			return;
		}
		if (io_decoration.started) {
			draw_decoration(in_kind, io_decoration);
		}
		io_decoration.started = true;
		io_decoration.start = place.offset + cursor;
		io_decoration.key = in_key;
		io_decoration.color = in_color;
	}

	void finish_decoration(DecorationKind in_kind, Decoration &io_decoration) {
		if (!io_decoration.started) {
			return;
		}
		io_decoration.started = false;
		draw_decoration(in_kind, io_decoration);
	}

	void finish_decorations() {
		finish_decoration(DecorationKind::UNDERLINE, underline);
		finish_decoration(DecorationKind::DOTTED_UNDERLINE, dotted_underline);
		finish_decoration(DecorationKind::STRIKETHROUGH, strikethrough);
	}

	void draw_decoration(DecorationKind in_kind, const Decoration &in_decoration) {
		const float y_off = in_kind == DecorationKind::STRIKETHROUGH ? -ascent + size.y / 2 : underline_position;
		const float width = MAX(1.0, underline_thickness * label.theme_cache.base_scale);
		const Vector2 from = in_decoration.start + Vector2(0, y_off);
		const Vector2 to = place.offset + Vector2(cursor.x, cursor.y + y_off);
		if (in_kind == DecorationKind::DOTTED_UNDERLINE) {
			label.draw_dashed_line(from, to, in_decoration.color, width, MAX(2.0, width * 2));
		} else {
			label.draw_line(from, to, in_decoration.color, width);
		}
	}

	void draw_boxes(const Glyph &in_glyph) {
		for (int j = 0; j < in_glyph.repeat; j++) {
			if (glyph_cut_off(in_glyph)) {
				flush_box();
				box.color = Color(0, 0, 0, 0);
			} else {
				const Color color = step == DRAW_STEP_BACKGROUND ? label._find_bgcolor(item) : label._find_fgcolor(item);
				if (color != box.color) {
					flush_box();
					if (color.a > 0.0) {
						box.start = cursor.x;
					}
				}
				box.color = color;
			}
			pass_glyphs++;
			cursor.x += in_glyph.advance;
		}
	}

	void flush_box() {
		if (box.color.a > 0.0) {
			const int h_padding = label.theme_cache.text_highlight_h_padding;
			const int v_padding = label.theme_cache.text_highlight_v_padding;
			const Vector2 position = place.offset + Vector2(box.start - h_padding, cursor.y - ascent - v_padding);
			const Vector2 extent = Vector2(cursor.x - box.start + 2 * h_padding, size.y + 2 * v_padding);
			RenderingSystem::get_singleton()->canvas_item_add_rect(canvas, Rect2(position, extent), box.color);
		}
	}

	void draw_selection() {
		if (selection_start == -1) {
			return;
		}
		const Vector<Vector2> spans = TS->shaped_text_get_selection(rid, selection_start, selection_end);
		for (int i = 0; i < spans.size(); i++) {
			/* The spans are relative to the start of the line, so they use the pen and not the cursor. */
			const Rect2 rect = Rect2(spans[i].x + place.offset.x + off.x, place.offset.y + off.y - ascent, spans[i].y - spans[i].x, size.y);
			RenderingSystem::get_singleton()->canvas_item_add_rect(canvas, rect, label.theme_cache.selection_color);
		}
	}

	/* Images and tables sit in the line as one object glyph and are drawn before the text. */
	void draw_inline_objects() {
		const Array objects = TS->shaped_text_get_objects(rid);
		for (int i = 0; i < objects.size(); i++) {
			Item *object_item = items.get_or_null(objects[i]);
			if (object_item == nullptr || inline_object_hidden(objects[i])) {
				continue;
			}
			const Rect2 rect = TS->shaped_text_get_object_rect(rid, objects[i]);
			if (object_item->type == ITEM_IMAGE) {
				draw_image(static_cast<ItemImage *>(object_item), rect);
			} else if (object_item->type == ITEM_TABLE) {
				draw_table(static_cast<ItemTable *>(object_item), rect);
			}
		}
	}

	bool inline_object_hidden(const RID &in_object) const {
		const Vector2i range = TS->shaped_text_get_object_range(rid, in_object);
		if (visibility.characters_hidden(line.char_offset + range.y)) {
			return true;
		}
		return visibility.trims_glyphs() && visibility.glyph_hidden(processed_glyphs + TS->shaped_text_get_object_glyph(rid, in_object));
	}

	void draw_image(ItemImage *in_image, const Rect2 &in_rect) {
		const Vector2 origin = place.offset + in_rect.position + off;
		Rect2 target = Rect2(origin, in_rect.size);
		if (in_image->pad) {
			/* A padded image keeps its size and sits in the middle of the room it was given. */
			const Size2 padded_size = in_rect.size.min(in_image->image->get_size());
			target = Rect2(origin + (in_rect.size - padded_size) / 2, padded_size);
		}
		in_image->image->draw_rect(canvas, target, false, in_image->color);
		label.visible_rect = rich_text_draw::merge_or_copy(label.visible_rect, target);
	}

	/* The cell boxes of one table. The cell text is drawn by the cells' own lines. */
	struct TableDrawing {
		ItemTable *table = nullptr;
		Rect2 rect;
		Point2 origin;
		bool right_has_border = false;
	};

	void draw_table(ItemTable *in_table, const Rect2 &in_rect) {
		const Vector2 half_gap = Vector2(label.theme_cache.table_h_separation * 0.5, label.theme_cache.table_v_separation * 0.5);
		TableDrawing drawing;
		drawing.table = in_table;
		drawing.rect = in_rect;
		drawing.origin = place.offset + in_rect.position + off;
		drawing.origin -= is_rtl ? half_gap.ceil() : half_gap.floor();

		int index = 0;
		for (Item *child : in_table->subitems) {
			ItemFrame *cell = static_cast<ItemFrame *>(child);
			draw_cell_box(drawing, cell, index);
			for (int j = 0; j < (int)cell->lines.size(); j++) {
				const Vector2 cell_line_offset = place.offset + in_rect.position + off + Vector2(0, cell->lines[j].offset.y);
				const LinePlacement inner = { cell, j, cell_line_offset, int(in_rect.size.x), 0 };
				label._draw_line(inner, style, processed_glyphs);
			}
			index++;
		}
	}

	void draw_cell_box(TableDrawing &io_drawing, ItemFrame *in_cell, int in_index) {
		ItemTable *table = io_drawing.table;
		const int column_count = table->columns.size();
		const int column = in_index % column_count;
		const int row = in_index / column_count;
		if (in_cell->lines.size() == 0 || row >= (int)table->rows.size()) {
			return;
		}

		Vector2 cell_line_start = in_cell->lines[0].offset - in_cell->padding.position;
		cell_line_start.x -= in_cell->lines[0].indent;
		if (is_rtl) {
			cell_line_start.x = io_drawing.rect.size.width - table->columns[column].width - cell_line_start.x;
		}
		const Size2 cell_size = Size2(table->columns[column].width + label.theme_cache.table_h_separation, table->rows[row]);
		const Rect2 cell_rect = Rect2(io_drawing.origin + cell_line_start, cell_size);

		const Color own_background = row % 2 == 0 ? in_cell->odd_row_bg : in_cell->even_row_bg;
		const Color row_background = own_background != Color(0, 0, 0, 0) ? own_background : (row % 2 == 0 ? label.theme_cache.table_odd_row_bg : label.theme_cache.table_even_row_bg);
		if (row_background.a > 0.0) {
			/* Leave the border of the right neighbor uncovered. */
			Rect2 fill = cell_rect;
			if (io_drawing.right_has_border) {
				fill.size.x -= 1;
			}
			label.draw_rect(fill, row_background, true);
		}

		io_drawing.right_has_border = false;
		const Color border = in_cell->border != Color(0, 0, 0, 0) ? in_cell->border : label.theme_cache.table_border;
		if (border.a > 0.0) {
			io_drawing.right_has_border = is_rtl && column < column_count - 1;
			label.draw_rect(cell_rect, border, false);
		}
	}
};

int RichTextLabel::_draw_line(const LinePlacement &in_place, const DrawStyle &in_style, int &io_processed_glyphs) {
	RETURN_VALUE_IF_NULL(in_place.frame, 0);
	RETURN_VALUE_IF(in_place.line < 0 || in_place.line >= (int)in_place.frame->lines.size(), 0);

	MutexLock lock(in_place.frame->lines[in_place.line].text_buf->get_mutex());
	LineDrawer drawer(*this, in_place, in_style, io_processed_glyphs);
	return drawer.run();
}
