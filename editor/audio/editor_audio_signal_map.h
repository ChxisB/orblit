/**************************************************************************/
/*  editor_audio_signal_map.h                                             */

#pragma once

#include "scene/resources/style_box_flat.h"
#include "scene/ui/container.h"

// The buses as cards, in columns by how far they play from Master, with a
// line from each one to the bus it goes into. Card order is bus order.
class EditorAudioSignalMap final : public Container {
	ORBLIT_CLASS(EditorAudioSignalMap, Container);

	Vector<Control *> _get_cards() const;
	Vector<Point2> _get_positions(const Vector<Control *> &in_cards, Vector<Size2> &out_sizes) const;
	Rect2 _get_speakers_rect(const Rect2 &in_master) const;
	void _sort_cards();
	void _draw_wires();
	void _draw_speakers();

protected:
	void _notification(int in_what);

public:
	// The bus this one plays into, or -1 for Master.
	[[nodiscard]] static int get_send_index(int in_bus);
	[[nodiscard]] static Color get_bus_color(int in_bus);
	[[nodiscard]] static Vector<int> get_depths(const Vector<int> &in_targets);
	[[nodiscard]] static Vector<Point2> get_card_positions(const Vector<int> &in_depths, const Vector<Size2> &in_sizes, const Size2 &in_gap);
	// The engine only mixes into an earlier bus, and Master goes to the speakers.
	[[nodiscard]] static bool can_send(int in_from, int in_to, int in_current);

	void refresh();
	Size2 get_minimum_size() const override;
};

// The level a bus is playing at, drawn as the track of its volume slider.
class EditorAudioLevel final : public Control {
	ORBLIT_CLASS(EditorAudioLevel, Control);

	Ref<StyleBoxFlat> track;
	float level = 0.0f;
	Color color;

protected:
	void _notification(int in_what);

public:
	void show_level(float in_level, const Color &in_color);

	EditorAudioLevel();
};
