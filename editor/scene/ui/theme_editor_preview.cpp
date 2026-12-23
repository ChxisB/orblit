/**************************************************************************/
/*  theme_editor_preview.cpp                                              */

#include "theme_editor_preview.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/prefab.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/check_button.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/color_rect.h"
#include "scene/ui/label.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel.h"
#include "scene/ui/progress_bar.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/separator.h"
#include "scene/ui/slider.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/text_edit.h"
#include "scene/ui/tree.h"

void ScalableContainer::_notification(int in_what) {
	if (EDSCALE == 1 || in_what != NOTIFICATION_SORT_CHILDREN) {
		return;
	}

	Size2 size = get_size() / EDSCALE;
	size.width -= get_margin_size(SIDE_LEFT) + get_margin_size(SIDE_RIGHT);
	size.height -= get_margin_size(SIDE_TOP) + get_margin_size(SIDE_BOTTOM);

	for (Entity *child : iterate_children()) {
		Control *control = as_sortable_control(child);
		if (control) {
			fit_child_in_rect(control, Rect2(control->get_position(), size));
		}
	}
}

static void _get_occupied_area(Entity *in_node_arg, Rect2 *out_rect_arg) {
	if (Control *c = Object::cast_to<Control>(in_node_arg)) {
		out_rect_arg->expand_to(c->get_rect().position + c->get_bound_minimum_size());
	}
	for (Entity *child : in_node_arg->iterate_children<false>()) {
		_get_occupied_area(child, out_rect_arg);
	}
}

Size2 ScalableContainer::get_minimum_size() const {
	// Custom content could have a non Container root.
	// This custom iteration intends to more reliably calculate the space occupied by the scene.
	Rect2 rect;
	rect.position = get_rect().position;
	for (Entity *child : iterate_children()) {
		_get_occupied_area(child, &rect);
	}

	Size2 size = rect.size;
	// Left and Top margin are already considered, add Bottom and Right margins.
	size.width += get_margin_size(SIDE_RIGHT);
	size.height += get_margin_size(SIDE_BOTTOM);

	return size * EDSCALE;
}

ScalableContainer::ScalableContainer() {
	set_offset_transform_enabled(true);
	set_offset_transform_pivot_ratio(Point2());
	set_offset_transform_visual_only(false);
	set_offset_transform_scale(Size2(EDSCALE, EDSCALE));
}

void ThemeEditorPreview::set_preview_theme(const Ref<Theme> &in_theme) {
	preview_content->set_theme(in_theme);
}

void ThemeEditorPreview::add_preview_overlay(Control *in_overlay) {
	preview_overlay->add_child(in_overlay);
	in_overlay->hide();
}

void ThemeEditorPreview::_picker_button_cbk() {
	picker_overlay->set_visible(picker_button->is_pressed());
	if (picker_button->is_pressed()) {
		_reset_picker_overlay();
	}
}

Control *ThemeEditorPreview::_find_hovered_control(Control *in_parent, Vector2 in_mouse_position) {
	Control *found = nullptr;

	for (int i = in_parent->get_child_count() - 1; i >= 0; i--) {
		Control *cc = Object::cast_to<Control>(in_parent->get_child(i));
		if (!cc || !cc->is_visible()) {
			continue;
		}

		Rect2 crect = cc->get_rect();
		if (crect.has_point(in_mouse_position)) {
			// Check if there is a child control under mouse.
			if (cc->get_child_count() > 0) {
				found = _find_hovered_control(cc, in_mouse_position - cc->get_position());
			}

			// If there are no applicable children, use the control itself.
			if (!found) {
				found = cc;
			}
			break;
		}
	}

	return found;
}

void ThemeEditorPreview::_draw_picker_overlay() {
	if (!picker_button->is_pressed()) {
		return;
	}

	picker_overlay->draw_rect(Rect2(Vector2(0.0, 0.0), picker_overlay->get_size()), theme_cache.preview_picker_overlay_color);
	if (hovered_control) {
		Rect2 highlight_rect = hovered_control->get_global_rect();
		highlight_rect.position = picker_overlay->get_global_transform().affine_inverse().xform(highlight_rect.position);
		picker_overlay->draw_style_box(theme_cache.preview_picker_overlay, highlight_rect);

		String highlight_name = hovered_control->get_theme_type_variation();
		if (highlight_name == StringName()) {
			highlight_name = hovered_control->get_class_name();
		}

		Rect2 highlight_label_rect = highlight_rect;
		highlight_label_rect.size = theme_cache.preview_picker_font->get_string_size(highlight_name, HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.font_size);

		int margin_top = theme_cache.preview_picker_label->get_margin(SIDE_TOP);
		int margin_left = theme_cache.preview_picker_label->get_margin(SIDE_LEFT);
		int margin_bottom = theme_cache.preview_picker_label->get_margin(SIDE_BOTTOM);
		int margin_right = theme_cache.preview_picker_label->get_margin(SIDE_RIGHT);
		highlight_label_rect.size.x += margin_left + margin_right;
		highlight_label_rect.size.y += margin_top + margin_bottom;

		highlight_label_rect.position = highlight_label_rect.position.clamp(Vector2(), picker_overlay->get_size());

		picker_overlay->draw_style_box(theme_cache.preview_picker_label, highlight_label_rect);

		Point2 label_pos = highlight_label_rect.position;
		label_pos.y += highlight_label_rect.size.y - margin_bottom;
		label_pos.x += margin_left;
		picker_overlay->draw_string(theme_cache.preview_picker_font, label_pos, highlight_name, HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.font_size);
	}
}

void ThemeEditorPreview::_gui_input_picker_overlay(const Ref<InputEvent> &in_event) {
	if (!picker_button->is_pressed()) {
		return;
	}

	Ref<InputEventMouseButton> mb = in_event;

	if (mb.is_valid() && mb->is_pressed() && mb->get_button_index() == MouseButton::LEFT) {
		if (hovered_control) {
			StringName theme_type = hovered_control->get_theme_type_variation();
			if (theme_type == StringName()) {
				theme_type = hovered_control->get_class_name();
			}

			emit_signal(CACHED_NAME("control_picked"), theme_type);
			picker_button->set_pressed(false);
			picker_overlay->set_visible(false);
			return;
		}
	}

	Ref<InputEventMouseMotion> mm = in_event;

	if (mm.is_valid()) {
		Vector2 mp = preview_content->get_local_mouse_position();
		hovered_control = _find_hovered_control(preview_content, mp);
		picker_overlay->queue_redraw();
	}

	// Forward input to the scroll container underneath to allow scrolling.
	preview_container->gui_input(in_event);
}

void ThemeEditorPreview::_reset_picker_overlay() {
	hovered_control = nullptr;
	picker_overlay->queue_redraw();
}

void ThemeEditorPreview::_update_preview_bg() {
	if (ProjectSettings::get_singleton()->check_changed_settings_in_group("rendering/environment/defaults/default_clear_color")) {
		preview_bg->set_color(GET_PROJECT_SETTING("rendering/environment/defaults/default_clear_color"));
	}
}

void ThemeEditorPreview::_notification(int in_what) {
	switch (in_what) {
		// Due to NOTIFICATION_START being called only once, and theme contexts being destroyed on node removal,
		// this is the notification needed, as it can be triggered indefinitely.
		case NOTIFICATION_POST_ENTER_STAGE: {
			Vector<Ref<Theme>> preview_themes;
			preview_themes.push_back(ThemeDB::get_singleton()->get_default_theme());
			ThemeDB::get_singleton()->create_theme_context(preview_root, preview_themes);
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			picker_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ColorPick")));

			theme_cache.preview_picker_overlay = get_theme_stylebox(CACHED_NAME("preview_picker_overlay"), CACHED_NAME("ThemeEditor"));
			theme_cache.preview_picker_overlay_color = get_theme_color(CACHED_NAME("preview_picker_overlay_color"), CACHED_NAME("ThemeEditor"));
			theme_cache.preview_picker_label = get_theme_stylebox(CACHED_NAME("preview_picker_label"), CACHED_NAME("ThemeEditor"));
			theme_cache.preview_picker_font = get_theme_font(CACHED_NAME("status_source"), EditorStringName(EditorFonts));
			theme_cache.font_size = get_theme_default_font_size();
		} break;
	}
}

void ThemeEditorPreview::register_members() {
	ADD_SIGNAL(MethodInfo("control_picked", PropertyInfo(Variant::STRING, "class_name")));
}

ThemeEditorPreview::ThemeEditorPreview() {
	preview_toolbar = heap_new(HBoxContainer);
	add_child(preview_toolbar);

	picker_button = heap_new(Button);
	preview_toolbar->add_child(picker_button);
	picker_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	picker_button->set_toggle_mode(true);
	picker_button->set_tooltip_text(TTRC("Toggle the control picker, allowing to visually select control types for edit."));
	picker_button->connect(SCENE_NAME(pressed), member_callable(this, &ThemeEditorPreview::_picker_button_cbk));

	MarginContainer *preview_body = heap_new(MarginContainer);
	preview_body->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(preview_body);

	preview_container = heap_new(ScrollContainer);
	preview_body->add_child(preview_container);

	preview_root = heap_new(MarginContainer);
	preview_container->add_child(preview_root);
	preview_root->set_clip_contents(true);
	preview_root->set_custom_minimum_size(Size2(450, 0) * EDSCALE);
	preview_root->set_v_size_flags(SIZE_EXPAND_FILL);
	preview_root->set_h_size_flags(SIZE_EXPAND_FILL);

	preview_bg = heap_new(ColorRect);
	preview_bg->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	preview_bg->set_color(GET_PROJECT_SETTING("rendering/environment/defaults/default_clear_color"));
	preview_root->add_child(preview_bg);

	preview_content = heap_new(ScalableContainer);
	preview_content->add_theme_constant_override("margin_right", 4 * EDSCALE);
	preview_content->add_theme_constant_override("margin_top", 4 * EDSCALE);
	preview_content->add_theme_constant_override("margin_left", 4 * EDSCALE);
	preview_content->add_theme_constant_override("margin_bottom", 4 * EDSCALE);
	preview_root->add_child(preview_content);

	preview_overlay = heap_new(MarginContainer);
	preview_overlay->set_mouse_filter(MOUSE_FILTER_IGNORE);
	preview_overlay->set_clip_contents(true);
	preview_body->add_child(preview_overlay);

	picker_overlay = heap_new(Control);
	add_preview_overlay(picker_overlay);
	picker_overlay->connect(SCENE_NAME(draw), member_callable(this, &ThemeEditorPreview::_draw_picker_overlay));
	picker_overlay->connect(SCENE_NAME(gui_input), member_callable(this, &ThemeEditorPreview::_gui_input_picker_overlay));
	picker_overlay->connect(SCENE_NAME(mouse_exited), member_callable(this, &ThemeEditorPreview::_reset_picker_overlay));

	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &ThemeEditorPreview::_update_preview_bg));
}

void DefaultThemeEditorPreview::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			test_color_picker_button->set_custom_minimum_size(Size2(0, get_theme_constant(CACHED_NAME("inspector_property_height"), EditorStringName(Editor))) / EDSCALE);
		} break;
	}
}

DefaultThemeEditorPreview::DefaultThemeEditorPreview() {
	set_oversampling_with_scale(OVERSAMPLING_WITH_SCALE_ENABLED);

	Panel *main_panel = heap_new(Panel);
	preview_content->add_child(main_panel);

	MarginContainer *main_mc = heap_new(MarginContainer);
	main_mc->add_theme_constant_override("margin_right", 4);
	main_mc->add_theme_constant_override("margin_top", 4);
	main_mc->add_theme_constant_override("margin_left", 4);
	main_mc->add_theme_constant_override("margin_bottom", 4);
	preview_content->add_child(main_mc);

	HBoxContainer *main_hb = heap_new(HBoxContainer);
	main_mc->add_child(main_hb);
	main_hb->add_theme_constant_override("separation", 20);

	VBoxContainer *first_vb = heap_new(VBoxContainer);
	main_hb->add_child(first_vb);
	first_vb->set_h_size_flags(SIZE_EXPAND_FILL);
	first_vb->add_theme_constant_override("separation", 12);

	first_vb->add_child(heap_new(Label("Label")));

	first_vb->add_child(heap_new(Button("Button")));
	Button *bt = heap_new(Button);
	bt->set_text(TTRC("Toggle Button"));
	bt->set_toggle_mode(true);
	bt->set_pressed(true);
	first_vb->add_child(bt);
	bt = heap_new(Button);
	bt->set_text(TTRC("Disabled Button"));
	bt->set_disabled(true);
	first_vb->add_child(bt);
	Button *tb = heap_new(Button);
	tb->set_flat(true);
	tb->set_text("Flat Button");
	first_vb->add_child(tb);

	CheckButton *cb = heap_new(CheckButton);
	cb->set_text("CheckButton");
	first_vb->add_child(cb);
	CheckBox *cbx = heap_new(CheckBox);
	cbx->set_text("CheckBox");
	first_vb->add_child(cbx);

	MenuButton *test_menu_button = heap_new(MenuButton);
	test_menu_button->set_text("MenuButton");
	test_menu_button->get_popup()->add_item(TTRC("Item"));
	test_menu_button->get_popup()->add_item(TTRC("Disabled Item"));
	test_menu_button->get_popup()->set_item_disabled(1, true);
	test_menu_button->get_popup()->add_separator();
	test_menu_button->get_popup()->add_check_item(TTRC("Check Item"));
	test_menu_button->get_popup()->add_check_item(TTRC("Checked Item"));
	test_menu_button->get_popup()->set_item_checked(4, true);
	test_menu_button->get_popup()->add_separator();
	test_menu_button->get_popup()->add_radio_check_item(TTRC("Radio Item"));
	test_menu_button->get_popup()->add_radio_check_item(TTRC("Checked Radio Item"));
	test_menu_button->get_popup()->set_item_checked(7, true);
	test_menu_button->get_popup()->add_separator(TTRC("Named Separator"));

	PopupMenu *test_submenu = heap_new(PopupMenu);
	test_menu_button->get_popup()->add_submenu_entity_item(TTRC("Submenu"), test_submenu);
	test_submenu->add_item(TTRC("Subitem 1"));
	test_submenu->add_item(TTRC("Subitem 2"));
	first_vb->add_child(test_menu_button);

	OptionButton *test_option_button = heap_new(OptionButton);
	test_option_button->add_item("OptionButton");
	test_option_button->add_separator();
	test_option_button->add_item(TTRC("Has"));
	test_option_button->add_item(TTRC("Many"));
	test_option_button->add_item(TTRC("Options"));
	first_vb->add_child(test_option_button);
	test_color_picker_button = heap_new(ColorPickerButton);
	first_vb->add_child(test_color_picker_button);

	VBoxContainer *second_vb = heap_new(VBoxContainer);
	second_vb->set_h_size_flags(SIZE_EXPAND_FILL);
	main_hb->add_child(second_vb);
	second_vb->add_theme_constant_override("separation", 12);
	LineEdit *le = heap_new(LineEdit);
	le->set_text("LineEdit");
	second_vb->add_child(le);
	le = heap_new(LineEdit);
	le->set_text(TTRC("Disabled LineEdit"));
	le->set_editable(false);
	second_vb->add_child(le);
	TextEdit *te = heap_new(TextEdit);
	te->set_text("TextEdit");
	te->set_custom_minimum_size(Size2(0, 100));
	second_vb->add_child(te);
	second_vb->add_child(heap_new(SpinBox));

	HBoxContainer *vhb = heap_new(HBoxContainer);
	second_vb->add_child(vhb);
	vhb->set_custom_minimum_size(Size2(0, 100));
	vhb->add_child(heap_new(VSlider));
	VScrollBar *vsb = heap_new(VScrollBar);
	vsb->set_page(25);
	vhb->add_child(vsb);
	vhb->add_child(heap_new(VSeparator));
	VBoxContainer *hvb = heap_new(VBoxContainer);
	vhb->add_child(hvb);
	hvb->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	hvb->set_h_size_flags(SIZE_EXPAND_FILL);
	hvb->add_child(heap_new(HSlider));
	HScrollBar *hsb = heap_new(HScrollBar);
	hsb->set_page(25);
	hvb->add_child(hsb);
	HSlider *hs = heap_new(HSlider);
	hs->set_editable(false);
	hvb->add_child(hs);
	hvb->add_child(heap_new(HSeparator));
	ProgressBar *pb = heap_new(ProgressBar);
	pb->set_value(50);
	hvb->add_child(pb);

	VBoxContainer *third_vb = heap_new(VBoxContainer);
	third_vb->set_h_size_flags(SIZE_EXPAND_FILL);
	third_vb->add_theme_constant_override("separation", 12);
	main_hb->add_child(third_vb);

	TabContainer *tc = heap_new(TabContainer);
	third_vb->add_child(tc);
	tc->set_custom_minimum_size(Size2(0, 135));
	Control *tcc = heap_new(Control);
	tcc->set_name(TTRC("Tab 1"));
	tc->add_child(tcc);
	tcc = heap_new(Control);
	tcc->set_name(TTRC("Tab 2"));
	tc->add_child(tcc);
	tcc = heap_new(Control);
	tcc->set_name(TTRC("Tab 3"));
	tc->add_child(tcc);
	tc->set_tab_disabled(2, true);

	Tree *test_tree = heap_new(Tree);
	third_vb->add_child(test_tree);
	test_tree->set_custom_minimum_size(Size2(0, 175));

	TreeItem *item = test_tree->create_item();
	item->set_text(0, "Tree");
	item = test_tree->create_item(test_tree->get_root());
	item->set_text(0, "Item");
	item = test_tree->create_item(test_tree->get_root());
	item->set_editable(0, true);
	item->set_text(0, TTRC("Editable Item"));
	TreeItem *sub_tree = test_tree->create_item(test_tree->get_root());
	sub_tree->set_text(0, TTRC("Subtree"));
	item = test_tree->create_item(sub_tree);
	item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
	item->set_editable(0, true);
	item->set_text(0, "Check Item");
	item = test_tree->create_item(sub_tree);
	item->set_cell_mode(0, TreeItem::CELL_MODE_RANGE);
	item->set_editable(0, true);
	item->set_range_config(0, 0, 20, 0.1);
	item->set_range(0, 2);
	item = test_tree->create_item(sub_tree);
	item->set_cell_mode(0, TreeItem::CELL_MODE_RANGE);
	item->set_editable(0, true);
	item->set_text(0, TTRC("Has,Many,Options"));
	item->set_range(0, 2);
}

void SceneThemeEditorPreview::_reload_scene() {
	if (loaded_scene.is_null()) {
		return;
	}

	if (loaded_scene->get_path().is_empty() || !ResourceLoader::exists(loaded_scene->get_path())) {
		EditorNode::get_singleton()->show_warning(TTRC("Invalid path, the PackedScene resource was probably moved or removed."));
		emit_signal(CACHED_NAME("scene_invalidated"));
		return;
	}

	for (int i = preview_content->get_child_count() - 1; i >= 0; i--) {
		Entity *node = preview_content->get_child(i);
		node->queue_destroy();
		preview_content->remove_child(node);
	}

	Entity *instance = loaded_scene->instantiate();
	if (!instance || !Object::cast_to<Control>(instance)) {
		EditorNode::get_singleton()->show_warning(TTRC("Invalid PackedScene resource, must have a Control node at its root."));
		emit_signal(CACHED_NAME("scene_invalidated"));
		return;
	}

	preview_content->add_child(instance);
	emit_signal(CACHED_NAME("scene_reloaded"));
}

void SceneThemeEditorPreview::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			reload_scene_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Reload")));
		} break;
	}
}

void SceneThemeEditorPreview::register_members() {
	ADD_SIGNAL(MethodInfo("scene_invalidated"));
	ADD_SIGNAL(MethodInfo("scene_reloaded"));
}

bool SceneThemeEditorPreview::set_preview_scene(const String &in_path) {
	loaded_scene = ResourceLoader::load(in_path);
	if (loaded_scene.is_null()) {
		EditorNode::get_singleton()->show_warning(TTRC("Invalid file, not a PackedScene resource."));
		return false;
	}

	Entity *instance = loaded_scene->instantiate();

	if (!instance) {
		EditorNode::get_singleton()->show_warning(TTRC("Invalid PackedScene resource, could not instantiate it."));
		return false;
	}

	if (!Object::cast_to<Control>(instance)) {
		EditorNode::get_singleton()->show_warning(TTRC("Invalid PackedScene resource, must have a Control node at its root."));
		heap_delete(instance);
		return false;
	}

	preview_content->add_child(instance);
	return true;
}

String SceneThemeEditorPreview::get_preview_scene_path() const {
	if (loaded_scene.is_null()) {
		return "";
	}

	return loaded_scene->get_path();
}

SceneThemeEditorPreview::SceneThemeEditorPreview() {
	preview_toolbar->add_child(heap_new(VSeparator));

	reload_scene_button = heap_new(Button);
	reload_scene_button->set_flat(true);
	reload_scene_button->set_tooltip_text(TTRC("Reload the scene to reflect its most actual state."));
	preview_toolbar->add_child(reload_scene_button);
	reload_scene_button->connect(SCENE_NAME(pressed), member_callable(this, &SceneThemeEditorPreview::_reload_scene));
}
