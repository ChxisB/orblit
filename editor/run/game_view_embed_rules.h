/**************************************************************************/
/*  game_view_embed_rules.h                                               */

#pragma once

#include "core/math/vector2i.h"
#include "core/string/ustring.h"

class Entity;

// When the game can run inside the editor, and what the Game view says about it.
namespace GameViewEmbed {

enum class Availability {
	AVAILABLE,
	FEATURE_NOT_SUPPORTED,
	MINIMIZED,
	MAXIMIZED,
	FULLSCREEN,
	SINGLE_WINDOW_MODE,
	PROJECT_DISPLAY_DRIVER,
	HEADLESS,
};

// Where the next run goes: embedded, floating with a toolbar, or neither.
struct Choice {
	bool embed = true;
	bool floating = true;
};

struct Progress {
	bool completed = false;
	bool in_progress = false;
	bool playing = false;
};

[[nodiscard]] Availability query_availability(const Entity *in_view);
// The editor setting may force a choice. Otherwise the project keeps its own.
[[nodiscard]] Choice choice_for_setting(int in_setting, const Choice &in_stored);
[[nodiscard]] String status_text(Availability in_availability, const Choice &in_choice, const Progress &in_progress);

// What the running game last reported about its window.
struct WindowReport {
	Size2i size = Size2i(-1, -1);
	bool hdr = false;
	float max_linear = 1.0f;
	float reference_luminance = 0.0f;
	float max_luminance = 0.0f;

	[[nodiscard]] String size_text() const;
	[[nodiscard]] String label() const;
	[[nodiscard]] String tooltip() const;
};

} // namespace GameViewEmbed
