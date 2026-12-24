/**************************************************************************/
/*  profiler_parts.h                                                      */

#pragma once

#include "core/math/color.h"
#include "core/string/ustring.h"
#include "core/variant/callable.h"

class Button;
class ColorRect;
class Control;
class Entity;
class FlowContainer;
class HBoxContainer;
class TextureRect;
class Timer;
class Tree;

// The widgets and settings both profiler tabs are built from.
namespace ProfilerParts {

[[nodiscard]] int history_size_setting();
[[nodiscard]] Color signature_color(const Control &in_theme_owner, const StringName &in_signature);
[[nodiscard]] String milliseconds_text(const String &in_digits, const String &in_locale);
// Matches the Start and Stop button to whether it is pressed.
void show_record_state(const Control &in_theme_owner, Button *in_record);

// The row above a graph. The controls wrap and the frame number sits at its end.
struct Toolbar {
	HBoxContainer *row = nullptr;
	FlowContainer *controls = nullptr;
};

Toolbar add_toolbar(Control *in_parent);
Button *add_record_button(Control *in_parent, const Callable &in_pressed);
Button *add_clear_button(Control *in_parent, const Callable &in_pressed);
void add_autostart_toggle(Control *in_parent, const String &in_metadata_key, const Callable &in_toggled);
// Keeps a control beside its caption when the row wraps, and names it.
HBoxContainer *add_captioned(Control *in_parent, const String &in_caption, Control *in_control);

struct TimeColumn {
	String title;
	int width = 0; // Before editor scaling.
};

// A tree with a name column and two columns of numbers.
Tree *add_timing_tree(Control *in_parent, int in_width, const TimeColumn &in_first, const TimeColumn &in_second);

struct GraphView {
	ColorRect *background = nullptr;
	TextureRect *view = nullptr;
};

GraphView add_graph(Control *in_parent);

// A one shot timer that batches redraws.
Timer *add_delay_timer(Entity *in_parent, const Callable &in_timeout);
void start_if_stopped(Timer *in_timer, double in_wait);

} // namespace ProfilerParts
