/**************************************************************************/
/*  new_project_page.h                                                    */

#pragma once

#include "scene/ui/container.h"

class Button;
class Label;
class MarginContainer;
class PanelContainer;
class ProjectForm;
class ProjectStepper;
class ScrollContainer;

// The screen for a new project. It takes the place of the project list in the project manager
// window, so making a project never opens a window of its own.
// The footer follows the content. On a window too short for both, the content scrolls and the
// footer stays in view, so the buttons are never out of reach.
class NewProjectPage final : public Container {
	ORBLIT_CLASS(NewProjectPage, Container);
	friend class TestNewProjectPageAccessor;

	ScrollContainer *scroll = nullptr;
	MarginContainer *content = nullptr;
	MarginContainer *footer_bar = nullptr;
	Button *wordmark = nullptr;
	ProjectStepper *stepper = nullptr;
	Label *heading = nullptr;
	Label *lead = nullptr;
	PanelContainer *form_card = nullptr;
	ProjectForm *form = nullptr;
	Button *left_button = nullptr;
	Button *next_button = nullptr;

	void _update();
	void _update_side_margins();
	void _content_resized();
	void _left_pressed();
	void _next_pressed();

	void shortcut_input(const Ref<InputEvent> &in_event) override;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	virtual Size2 get_minimum_size() const override;

	ProjectForm *get_form() const;

	// Starts a new project. A template id pre-chooses that template on the first step.
	void open(const String &in_template_id = String());
	void close();

	NewProjectPage();
};
