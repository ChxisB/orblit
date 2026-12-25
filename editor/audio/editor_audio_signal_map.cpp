/**************************************************************************/
/*  editor_audio_signal_map.cpp                                           */

#include "editor_audio_signal_map.h"

#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/font.h"
#include "systems/audio/audio_system.h"

static constexpr float SIGNAL_GAP_X = 56;
static constexpr float SIGNAL_GAP_Y = 8;
static constexpr float SPEAKERS_WIDTH = 110;
static constexpr float SPEAKERS_HEIGHT = 56;
static constexpr int WIRE_STEPS = 24;

int EditorAudioSignalMap::get_send_index(int in_bus) {
	if (in_bus == 0) {
		return -1;
	}
	const StringName send = AudioSystem::get_singleton()->get_bus_send(in_bus);
	for (int i = 0; i < in_bus; i++) {
		if (AudioSystem::get_singleton()->get_bus_name(i) == send) {
			return i;
		}
	}
	return 0;
}

Color EditorAudioSignalMap::get_bus_color(int in_bus) {
	// Steps around the color wheel far enough that neighbors never look alike.
	return Color::from_hsv(Math::fposmod(0.08f + in_bus * 0.21f, 1.0f), 0.55f, 0.95f);
}

Vector<int> EditorAudioSignalMap::get_depths(const Vector<int> &in_targets) {
	Vector<int> depths;
	for (int i = 0; i < in_targets.size(); i++) {
		depths.push_back(i == 0 ? 0 : depths[in_targets[i]] + 1);
	}
	return depths;
}

Vector<Point2> EditorAudioSignalMap::get_card_positions(const Vector<int> &in_depths, const Vector<Size2> &in_sizes, const Size2 &in_gap) {
	int deepest = 0;
	float width = 0;
	for (int i = 0; i < in_depths.size(); i++) {
		deepest = MAX(deepest, in_depths[i]);
		width = MAX(width, in_sizes[i].width);
	}

	Vector<float> bottoms;
	bottoms.resize_initialized(deepest + 1);
	Vector<Point2> positions;
	float tallest = 0;
	for (int i = 0; i < in_depths.size(); i++) {
		const int column = deepest - in_depths[i];
		positions.push_back(Point2(column * (width + in_gap.x), bottoms[column]));
		tallest = MAX(tallest, bottoms[column] + in_sizes[i].height);
		bottoms.write[column] += in_sizes[i].height + in_gap.y;
	}

	// Master is alone in its column, so it can sit level with the middle.
	if (!positions.is_empty()) {
		positions.write[0].y = Math::floor((tallest - in_sizes[0].height) / 2);
	}
	return positions;
}

bool EditorAudioSignalMap::can_send(int in_from, int in_to, int in_current) {
	return in_from > 0 && in_to >= 0 && in_to < in_from && in_to != in_current;
}

Vector<Control *> EditorAudioSignalMap::_get_cards() const {
	Vector<Control *> cards;
	for (int i = 0; i < get_child_count(); i++) {
		Control *card = Object::cast_to<Control>(get_child(i));
		if (card) {
			cards.push_back(card);
		}
	}
	return cards;
}

Vector<Point2> EditorAudioSignalMap::_get_positions(const Vector<Control *> &in_cards, Vector<Size2> &out_sizes) const {
	const int buses = MIN(in_cards.size(), AudioSystem::get_singleton()->get_bus_count());
	Vector<int> targets;
	for (int i = 0; i < buses; i++) {
		targets.push_back(get_send_index(i));
	}

	Vector<int> depths = get_depths(targets);
	for (int i = 0; i < in_cards.size(); i++) {
		out_sizes.push_back(in_cards[i]->get_combined_minimum_size());
		// The spare card for dropping a bus at the end joins the last bus's column.
		if (i >= depths.size()) {
			depths.push_back(depths.is_empty() ? 0 : depths[depths.size() - 1]);
		}
	}
	return get_card_positions(depths, out_sizes, Size2(SIGNAL_GAP_X, SIGNAL_GAP_Y) * EDSCALE);
}

Rect2 EditorAudioSignalMap::_get_speakers_rect(const Rect2 &in_master) const {
	const Size2 size = Size2(SPEAKERS_WIDTH, SPEAKERS_HEIGHT) * EDSCALE;
	return Rect2(Point2(in_master.get_end().x + SIGNAL_GAP_X * EDSCALE, Math::floor(in_master.get_center().y - size.height / 2)), size);
}

Size2 EditorAudioSignalMap::get_minimum_size() const {
	const Vector<Control *> cards = _get_cards();
	if (cards.is_empty()) {
		return Size2();
	}

	Vector<Size2> sizes;
	const Vector<Point2> positions = _get_positions(cards, sizes);
	Rect2 bounds = _get_speakers_rect(Rect2(positions[0], sizes[0]));
	for (int i = 0; i < cards.size(); i++) {
		bounds = bounds.merge(Rect2(positions[i], sizes[i]));
	}
	return bounds.get_end();
}

void EditorAudioSignalMap::_sort_cards() {
	const Vector<Control *> cards = _get_cards();
	Vector<Size2> sizes;
	const Vector<Point2> positions = _get_positions(cards, sizes);
	for (int i = 0; i < cards.size(); i++) {
		fit_child_in_rect(cards[i], Rect2(positions[i], sizes[i]));
	}
	queue_redraw();
}

void EditorAudioSignalMap::_draw_wires() {
	const Vector<Control *> cards = _get_cards();
	const int buses = MIN(cards.size(), AudioSystem::get_singleton()->get_bus_count());

	for (int i = 1; i < buses; i++) {
		const Rect2 from = cards[i]->get_rect();
		const Rect2 to = cards[get_send_index(i)]->get_rect();
		const Point2 start(from.get_end().x, from.get_center().y);
		const Point2 end(to.position.x, to.get_center().y);
		const Vector2 bend((end.x - start.x) / 2, 0);

		PackedVector2Array points;
		for (int step = 0; step <= WIRE_STEPS; step++) {
			points.push_back(start.bezier_interpolate(start + bend, end - bend, end, float(step) / WIRE_STEPS));
		}
		draw_polyline(points, get_bus_color(i), 2 * EDSCALE, true);
	}
}

void EditorAudioSignalMap::_draw_speakers() {
	const Vector<Control *> cards = _get_cards();
	if (cards.is_empty()) {
		return;
	}

	const Rect2 master = cards[0]->get_rect();
	const Rect2 box = _get_speakers_rect(master);
	const Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	draw_line(Point2(master.get_end().x, master.get_center().y), Point2(box.position.x, box.get_center().y), accent, 3 * EDSCALE, true);

	const Color text = get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label"));
	const Color edge = Color(text, 0.35);
	const Point2 top_right(box.get_end().x, box.position.y);
	const Point2 bottom_left(box.position.x, box.get_end().y);
	const float width = Math::round(EDSCALE);
	draw_dashed_line(box.position, top_right, edge, width, 4 * EDSCALE);
	draw_dashed_line(top_right, box.get_end(), edge, width, 4 * EDSCALE);
	draw_dashed_line(box.get_end(), bottom_left, edge, width, 4 * EDSCALE);
	draw_dashed_line(bottom_left, box.position, edge, width, 4 * EDSCALE);

	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const float baseline = box.get_center().y + (font->get_ascent(font_size) - font->get_descent(font_size)) / 2;
	draw_string(font, Point2(box.position.x, baseline), TTR("Speakers"), HORIZONTAL_ALIGNMENT_CENTER, box.size.width, font_size, text);
}

void EditorAudioSignalMap::refresh() {
	update_minimum_size();
	queue_sort();
}

void EditorAudioSignalMap::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_SORT_CHILDREN: {
			_sort_cards();
		} break;

		case NOTIFICATION_DRAW: {
			_draw_wires();
			_draw_speakers();
		} break;
	}
}

void EditorAudioLevel::show_level(float in_level, const Color &in_color) {
	const float clamped = CLAMP(in_level, 0.0f, 1.0f);
	if (clamped == level && in_color == color) {
		return;
	}
	level = clamped;
	color = in_color;
	queue_redraw();
}

void EditorAudioLevel::_notification(int in_what) {
	if (in_what != NOTIFICATION_DRAW) {
		return;
	}

	const float height = Math::round(6 * EDSCALE);
	const Rect2 area(0, Math::floor((get_size().height - height) / 2), get_size().width, height);
	track->set_bg_color(Color(get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label")), 0.14));
	draw_style_box(track, area);
	if (level > 0) {
		track->set_bg_color(color);
		draw_style_box(track, Rect2(area.position, Size2(area.size.width * level, height)));
	}
}

EditorAudioLevel::EditorAudioLevel() {
	track.instantiate();
	track->set_corner_radius_all(Math::round(3 * EDSCALE));
	set_mouse_filter(MOUSE_FILTER_IGNORE);
	set_draw_behind_parent(true);
}
