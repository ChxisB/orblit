/**************************************************************************/
/*  project_template_card.cpp                                             */

#include "project_template_card.h"

#include "editor/editor_string_names.h"
#include "editor/project_manager/kit_art.gen.h"
#include "editor/themes/editor_metrics.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/image_texture.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"

static const int CARD_WIDTH = 203;
static const int ART_HEIGHT = 82;
// A screenshot is 16 by 9 and fills the width inside the card's edge.
static const int PICTURE_HEIGHT = (CARD_WIDTH - 2) * 9 / 16;
static const int ICON_SIZE = 28;
// Outside the card's 1 pixel edge, so the art does not paint over the border.
static const int EDGE = 1;
static const int CORNER_STEPS = 6;

// The top corners are round and the bottom is square, going round from the bottom left.
Vector<Vector2> ProjectTemplateArt::_get_outline(float in_radius) const {
	const Size2 size = get_size();
	Vector<Vector2> points;
	points.push_back(Vector2(0, size.y));
	for (int i = 0; i <= CORNER_STEPS; i++) {
		const float angle = Math::PI * (1.0f + 0.5f * i / CORNER_STEPS);
		points.push_back(Vector2(in_radius, in_radius) + Vector2(Math::cos(angle), Math::sin(angle)) * in_radius);
	}
	for (int i = 0; i <= CORNER_STEPS; i++) {
		const float angle = Math::PI * (1.5f + 0.5f * i / CORNER_STEPS);
		points.push_back(Vector2(size.x - in_radius, in_radius) + Vector2(Math::cos(angle), Math::sin(angle)) * in_radius);
	}
	points.push_back(size);
	return points;
}

void ProjectTemplateArt::_draw_wash(float in_radius) {
	const Size2 size = get_size();
	const Vector<Vector2> points = _get_outline(in_radius);
	Vector<Color> colors;
	// The wash runs from the top left to the bottom right, so a corner's colour is its place along that diagonal.
	for (const Vector2 &point : points) {
		colors.push_back(wash_from.lerp(wash_to, (point.x / size.x + point.y / size.y) * 0.5f));
	}
	draw_polygon(points, colors);
}

void ProjectTemplateArt::_draw_picture(float in_radius) {
	const Size2 size = get_size();
	const Size2 picture_size = picture->get_size();
	// The part of the picture that fills the art without stretching, centered.
	const float scale = MIN(picture_size.x / size.x, picture_size.y / size.y);
	const Size2 region = size * scale;
	const Vector2 origin = (picture_size - region) / 2;

	const Vector<Vector2> points = _get_outline(in_radius);
	Vector<Vector2> uvs;
	Vector<Color> colors;
	for (const Vector2 &point : points) {
		uvs.push_back((origin + point / size * region) / picture_size);
		colors.push_back(Color(1, 1, 1));
	}
	draw_polygon(points, colors, uvs, picture);
}

void ProjectTemplateArt::_notification(int in_what) {
	if (in_what != NOTIFICATION_DRAW) {
		return;
	}
	// The art sits inside the card's edge, so its corners share the card's center.
	const float radius = MIN(float(EDSCALE_RND(EditorMetrics::ISLAND_RADIUS) - EDGE), get_size().y / 2);
	if (picture.is_valid()) {
		_draw_picture(radius);
		return;
	}
	_draw_wash(radius);
	if (icon.is_valid()) {
		const Size2 icon_size = Size2(ICON_SIZE, ICON_SIZE) * EDSCALE;
		draw_texture_rect(icon, Rect2(((get_size() - icon_size) / 2).round(), icon_size), false, icon_color);
	}
}

void ProjectTemplateArt::set_look(const Color &in_from, const Color &in_to, const Color &in_icon_color) {
	wash_from = in_from;
	wash_to = in_to;
	icon_color = in_icon_color;
	queue_redraw();
}

void ProjectTemplateArt::set_icon(const Ref<Texture2D> &in_icon) {
	icon = in_icon;
	queue_redraw();
}

void ProjectTemplateArt::set_picture(const Ref<Texture2D> &in_picture) {
	picture = in_picture;
	queue_redraw();
}

Color ProjectTemplateCard::_get_tone_color() const {
	switch (entry.tone) {
		case ProjectTemplates::TONE_INFO:
			return get_theme_color(CACHED_NAME("info_color"), EditorStringName(Editor));
		case ProjectTemplates::TONE_SUCCESS:
			return get_theme_color(CACHED_NAME("success_color"), EditorStringName(Editor));
		case ProjectTemplates::TONE_WARNING:
			return get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor));
		case ProjectTemplates::TONE_ACCENT:
			break;
	}
	return get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
}

void ProjectTemplateCard::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	const Color tone = _get_tone_color();
	const Color base = get_theme_color(CACHED_NAME("base_color"), EditorStringName(Editor));
	art->set_look(base.lerp(tone, 0.42f), base.lerp(tone, 0.08f), tone.lightened(0.2f));
	art->set_icon(get_editor_theme_icon(entry.icon));
}

Ref<Image> ProjectTemplateCard::load_picture(const char *in_repo) {
	for (const KitArt &kit : kit_art) {
		if (String(kit.repo) != in_repo) {
			continue;
		}
		// The Image constructor that takes bytes tries PNG first and prints errors for a JPEG.
		Vector<uint8_t> bytes;
		bytes.resize(kit.size);
		memcpy(bytes.ptrw(), kit.bytes, kit.size);
		Ref<Image> image;
		image.instantiate();
		image->load_jpg_from_buffer(bytes);
		return image;
	}
	return Ref<Image>();
}

Button *ProjectTemplateCard::get_button() const {
	return button;
}

const char *ProjectTemplateCard::get_id() const {
	return entry.id;
}

ProjectTemplateCard::ProjectTemplateCard(const ProjectTemplates::Entry &in_entry, const Ref<ButtonGroup> &in_group_arg) :
		entry(in_entry) {
	set_custom_minimum_size(Size2(CARD_WIDTH, 0) * EDSCALE);

	button = heap_new(Button);
	button->set_theme_type_variation("RendererCard");
	button->set_toggle_mode(true);
	button->set_button_group(in_group_arg);
	button->set_accessibility_name(entry.title);
	button->set_tooltip_text(entry.repo == nullptr ? String(entry.blurb) : vformat(TTR("%s\nDownloads from github.com/ChxisB/%s when you create the project."), atr(entry.blurb), entry.repo));
	add_child(button);

	MarginContainer *inset = heap_new(MarginContainer);
	inset->set_mouse_filter(MOUSE_FILTER_IGNORE);
	for (const char *margin : { "margin_left", "margin_top", "margin_right", "margin_bottom" }) {
		inset->add_theme_constant_override(margin, EDGE);
	}
	add_child(inset);

	VBoxContainer *column = heap_new(VBoxContainer);
	column->add_theme_constant_override("separation", 0);
	column->set_mouse_filter(MOUSE_FILTER_IGNORE);
	inset->add_child(column);

	art = heap_new(ProjectTemplateArt);
	art->set_custom_minimum_size(Size2(0, ART_HEIGHT) * EDSCALE);
	art->set_mouse_filter(MOUSE_FILTER_IGNORE);
	const Ref<Image> picture = entry.repo == nullptr ? Ref<Image>() : load_picture(entry.repo);
	if (picture.is_valid() && !picture->is_empty()) {
		// The picture is larger than the card, so it is drawn smaller and needs mipmaps to stay sharp.
		picture->generate_mipmaps();
		art->set_texture_filter(TEXTURE_FILTER_LINEAR_WITH_MIPMAPS);
		art->set_picture(ImageTexture::create_from_image(picture));
		art->set_custom_minimum_size(Size2(0, PICTURE_HEIGHT) * EDSCALE);
	}
	column->add_child(art);

	MarginContainer *text = heap_new(MarginContainer);
	text->set_theme_type_variation("TemplateCardText");
	text->set_mouse_filter(MOUSE_FILTER_IGNORE);
	column->add_child(text);

	VBoxContainer *lines = heap_new(VBoxContainer);
	lines->add_theme_constant_override("separation", 0);
	lines->set_mouse_filter(MOUSE_FILTER_IGNORE);
	text->add_child(lines);

	Label *title = heap_new(Label);
	title->set_theme_type_variation("TemplateCardTitle");
	title->set_text(entry.title);
	title->set_mouse_filter(MOUSE_FILTER_IGNORE);
	lines->add_child(title);

	Label *blurb = heap_new(Label);
	blurb->set_theme_type_variation("TemplateCardBlurb");
	blurb->set_text(entry.blurb);
	blurb->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	blurb->set_mouse_filter(MOUSE_FILTER_IGNORE);
	lines->add_child(blurb);
}
