/**************************************************************************/
/*  editor_quick_open_items.h                                             */

#pragma once

#include "core/io/resource_uid.h"
#include "core/string/fuzzy_search.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/margin_container.h"

class StyleBox;
class Texture2D;
class TextureRect;

enum class QuickOpenDisplayMode {
	GRID,
	LIST,
};

// What one result row or tile shows. The match is null when no search found it.
struct QuickOpenResultCandidate {
	ResourceUID::ID uid = ResourceUID::INVALID_ID;
	Ref<Texture2D> thumbnail;
	Ref<FuzzySearchMatch> result;
};

// A label that boxes the runs of characters a search matched.
class HighlightedLabel : public Label {
	ORBLIT_CLASS(HighlightedLabel, Label)

public:
	void add_highlight(const Vector2i &in_interval);
	void reset_highlights();

protected:
	void _notification(int in_what);

private:
	Vector<Vector2i> highlights; // Start and length, in characters.

	void _draw_highlights();
	void _draw_highlight(const Vector2i &in_characters, Vector2 in_line_origin, int in_line_limit, int in_line_spacing);
};

class QuickOpenResultListItem : public MarginContainer {
	ORBLIT_CLASS(QuickOpenResultListItem, MarginContainer)

public:
	QuickOpenResultListItem();

	void set_content(const QuickOpenResultCandidate &in_candidate, bool in_highlight);
	void reset();
	[[nodiscard]] HighlightedLabel *get_name_label() const { return name; }

protected:
	void _notification(int in_what);

private:
	TextureRect *thumbnail = nullptr;
	HighlightedLabel *name = nullptr;
	HighlightedLabel *path = nullptr;
};

class QuickOpenResultGridItem : public MarginContainer {
	ORBLIT_CLASS(QuickOpenResultGridItem, MarginContainer)

public:
	QuickOpenResultGridItem();

	void set_content(const QuickOpenResultCandidate &in_candidate, bool in_highlight);
	void reset();
	[[nodiscard]] HighlightedLabel *get_name_label() const { return name; }

private:
	TextureRect *thumbnail = nullptr;
	HighlightedLabel *name = nullptr;

	void _fit_thumbnail(const Ref<Texture2D> &in_texture);
};

// One result, drawn either as a list row or as a grid tile.
class QuickOpenResultItem : public HBoxContainer {
	ORBLIT_CLASS(QuickOpenResultItem, HBoxContainer)

public:
	bool enable_highlights = true;

	QuickOpenResultItem();

	void set_display_mode(QuickOpenDisplayMode in_display_mode);
	void set_content(const QuickOpenResultCandidate &in_candidate);
	void highlight_item(bool in_enabled);
	// Blanks and hides the item.
	void reset();

protected:
	void _notification(int in_what);

private:
	QuickOpenResultListItem *list_item = nullptr;
	QuickOpenResultGridItem *grid_item = nullptr;

	bool is_selected = false;
	bool is_hovering = false;

	Color highlighted_font_color;
	Ref<StyleBox> selected_stylebox;
	Ref<StyleBox> hovering_stylebox;

	void _set_enabled(bool in_enabled);
};
