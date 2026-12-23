/**************************************************************************/
/*  animation_state_machine_editor_link.cpp                               */

#include "editor/animation/animation_state_machine_editor.h"
#include "scene/resources/style_box_flat.h"

Ref<StyleBox> AnimationNodeStateMachineEditor::_faded_style(const Ref<StyleBox> &in_style, float in_opacity) const {
	Ref<StyleBox> faded = in_style->duplicate();
	Ref<StyleBoxFlat> flat = faded;
	if (flat.is_valid()) {
		flat->set_bg_color(StateMachineRules::with_alpha_scaled(flat->get_bg_color(), in_opacity));
		flat->set_border_color(StateMachineRules::with_alpha_scaled(flat->get_border_color(), in_opacity));
		flat->set_shadow_color(StateMachineRules::with_alpha_scaled(flat->get_shadow_color(), in_opacity));
	}
	return faded;
}

void AnimationNodeStateMachineEditor::_draw_link(const Vector2 &in_from, const Vector2 &in_to, const LinkStyle &in_style) {
	const Color base_line = in_style.enabled ? theme_cache.line_color : theme_cache.line_disabled_color;
	const Color base_icon = in_style.enabled ? theme_cache.line_icon_color : theme_cache.line_icon_disabled_color;
	const Color base_glow = in_style.enabled ? theme_cache.glow_color : theme_cache.glow_disabled_color;

	const Color glow = StateMachineRules::with_alpha_scaled(base_glow, in_style.opacity);
	const Color line = in_style.travel ? glow : StateMachineRules::with_alpha_scaled(base_line, in_style.opacity);

	if (in_style.glow) {
		_draw_endpoint_glow(in_from, in_to, in_style, glow);
	}
	if (in_style.selected) {
		canvas.area->draw_line(in_from, in_to, glow, 6, true);
	}
	canvas.area->draw_line(in_from, in_to, line, 2, true);

	if (in_style.fade_ratio > 0.0) {
		Color fade_color = glow;
		fade_color.set_hsv(1.0, fade_color.get_s(), fade_color.get_v());
		canvas.area->draw_line(in_from, in_from.lerp(in_to, in_style.fade_ratio), StateMachineRules::with_alpha_scaled(fade_color, in_style.opacity), 2);
	}

	_draw_link_icon(in_from, in_to, in_style, StateMachineRules::with_alpha_scaled(base_icon, in_style.opacity));
}

void AnimationNodeStateMachineEditor::_draw_endpoint_glow(const Vector2 &in_from, const Vector2 &in_to, const LinkStyle &in_style, const Color &in_color) {
	const StateMachineRules::Glow span = StateMachineRules::endpoint_glow(in_from, in_to, in_style.glow_at_start);

	// The glow fades out toward the middle of the line.
	Color start_color = in_color;
	Color end_color = in_color;
	(in_style.glow_at_start ? end_color : start_color).a = 0.0f;
	if (in_style.selected) {
		start_color = start_color.lightened(0.2f);
		end_color = end_color.lightened(0.2f);
		start_color.a *= 1.5f;
		end_color.a *= 1.5f;
	}

	PackedVector2Array points;
	points.push_back(span.start);
	points.push_back(span.end);
	PackedColorArray colors;
	colors.push_back(start_color);
	colors.push_back(end_color);
	canvas.area->draw_polyline_colors(points, colors, in_style.selected ? 10.0f : 8.0f, true);
}

void AnimationNodeStateMachineEditor::_draw_link_icon(const Vector2 &in_from, const Vector2 &in_to, const LinkStyle &in_style, const Color &in_color) {
	const int icon_count = std_size(theme_cache.arrow_icons);
	const int icon_index = StateMachineRules::arrow_icon_index(in_style.mode, in_style.auto_advance, icon_count);
	RETURN_IF(icon_index >= icon_count);
	const Ref<Texture2D> &icon = theme_cache.arrow_icons[icon_index];

	// The icon sits on the middle of the line and turns with it.
	Transform2D placement;
	placement.columns[0] = (in_to - in_from).normalized();
	placement.columns[1] = placement.columns[0].orthogonal();
	placement.columns[2] = (in_from + in_to) * 0.5 - placement.columns[1] * icon->get_height() * 0.5 - placement.columns[0] * icon->get_height() * 0.5;

	canvas.area->draw_set_transform_matrix(placement);
	if (!in_style.across_group) {
		canvas.area->draw_texture(icon, Vector2(), in_color);
	}
	canvas.area->draw_set_transform_matrix(Transform2D());
}
