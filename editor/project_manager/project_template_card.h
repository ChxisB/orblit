/**************************************************************************/
/*  project_template_card.h                                               */

#pragma once

#include "editor/project_manager/project_template.h"
#include "scene/ui/margin_container.h"

class Button;
class ButtonGroup;
class Label;

// The picture on top of a template card: a diagonal wash of the template's tone with its icon in the middle.
// The top corners are round to match the card, and the bottom is square where the text starts.
class ProjectTemplateArt final : public Control {
	ORBLIT_CLASS(ProjectTemplateArt, Control);

	Color wash_from;
	Color wash_to;
	Color icon_color;
	Ref<Texture2D> icon;

	void _draw_wash(float in_radius);

protected:
	void _notification(int in_what);

public:
	void set_look(const Color &in_from, const Color &in_to, const Color &in_icon_color);
	void set_icon(const Ref<Texture2D> &in_icon);
};

// A template to pick. The button under the card draws the box and takes the click, and the art and
// the text lie over it and let the click through.
class ProjectTemplateCard final : public MarginContainer {
	ORBLIT_CLASS(ProjectTemplateCard, MarginContainer);

	ProjectTemplates::Entry entry;
	Button *button = nullptr;
	ProjectTemplateArt *art = nullptr;

	Color _get_tone_color() const;

protected:
	void _notification(int in_what);

public:
	Button *get_button() const;
	const char *get_id() const;

	ProjectTemplateCard(const ProjectTemplates::Entry &in_entry, const Ref<ButtonGroup> &in_group_arg);
};
