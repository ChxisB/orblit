/**************************************************************************/
/*  game_view_floating_placement.cpp                                      */

#include "game_view_floating_placement.h"

#include "editor/run/editor_run_bar.h"
#include "editor/run/embedded_process.h"
#include "editor/widgets/window_wrapper.h"

// How the floating window differs from the game inside it.
struct GameViewFrame {
	Point2 game_offset;
	Point2 size_around_game;
};

static GameViewFrame game_view_measure_frame(const Control *in_view, EmbeddedProcessBase *in_process, WindowWrapper *in_wrapper) {
	// A hidden control that was never shown has no size yet, so measure the
	// parts around it while it asks for none.
	const Size2 kept_min_size = in_process->get_custom_minimum_size();
	in_process->set_custom_minimum_size(Size2i());

	const Size2 view_min_size = in_view->get_minimum_size();
	Point2 offset = in_process->get_global_position() - in_view->get_global_position();
	// Before the first layout the position is zero, so assume the wrapper's bars.
	if (offset == Point2()) {
		offset.y = in_wrapper->get_minimum_size().y;
	}
	offset.x += in_process->get_margin_size(SIDE_LEFT);
	offset.y += in_process->get_margin_size(SIDE_TOP);
	offset += in_wrapper->get_margins_top_left();

	in_process->set_custom_minimum_size(kept_min_size);

	return { offset, Point2(0, view_min_size.y) + in_process->get_margins_size() };
}

void GameViewFloatingPlacement::load(const Ref<ConfigFile> &in_layout) {
	rect = in_layout->get_value("GameView", "floating_window_rect", Rect2i());
	screen = in_layout->get_value("GameView", "floating_window_screen", -1);
}

void GameViewFloatingPlacement::save(const Ref<ConfigFile> &in_layout) const {
	in_layout->set_value("GameView", "floating_window_rect", rect);
	in_layout->set_value("GameView", "floating_window_screen", screen);
}

void GameViewFloatingPlacement::capture(const WindowWrapper *in_wrapper) {
	if (in_wrapper->get_window_enabled()) {
		rect = in_wrapper->get_window_rect();
		screen = in_wrapper->get_window_screen();
	}
}

void GameViewFloatingPlacement::restore(const Control *in_view, EmbeddedProcessBase *in_process, WindowWrapper *in_wrapper) const {
	const EditorRun::WindowPlacement placement = EditorRun::get_window_placement();
	const GameViewFrame frame = game_view_measure_frame(in_view, in_process, in_wrapper);

	Point2 position = rect.position;
	Size2i size = rect.size;
	int target_screen = screen;
	if (placement.position != Point2i(INT_MAX, INT_MAX)) {
		position = placement.position - frame.game_offset;
		target_screen = placement.screen;
	}
	if (placement.size != Size2i()) {
		size = placement.size + frame.size_around_game + in_wrapper->get_margins_size();
	}
	in_wrapper->restore_window_from_saved_position(Rect2(position, size), target_screen, Rect2i());
}
