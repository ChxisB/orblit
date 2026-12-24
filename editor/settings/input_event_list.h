/**************************************************************************/
/*  input_event_list.h                                                    */

#pragma once

#include "core/input/input_event.h"
#include "scene/resources/texture.h"

class Window;
class Tree;
class TreeItem;

// The tree of every input that can be picked without pressing it.
namespace InputEventList {

constexpr int MOUSE_BUTTON_COUNT = 9;

struct Icons {
	Ref<Texture2D> keyboard;
	Ref<Texture2D> mouse;
	Ref<Texture2D> mouse_buttons[MOUSE_BUTTON_COUNT];
	Ref<Texture2D> joypad_button;
	Ref<Texture2D> joypad_axis;

	void load(const Window *p_owner);
};

// What the tree shows. Types outside the mask get no category.
struct Filter {
	int types = 0;
	String search;
};

void fill(Tree *p_tree, const Filter &p_filter, const Icons &p_icons);
// Selects the entry for the event and folds the categories before it.
void reveal(Tree *p_tree, const Ref<InputEvent> &p_event);
// Builds the plain event an entry stands for, without device or modifiers.
[[nodiscard]] Ref<InputEvent> event_of(const TreeItem *p_entry);

} // namespace InputEventList
