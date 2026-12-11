/**************************************************************************/
/*  visual_shader_editor_layout.cpp                                       */

#include "visual_shader_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_properties_vector.h"
#include "editor/scene/material_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/resources/environment.h"
#include "scene/resources/material.h"
#include "scene/resources/sky.h"
#include "scene/resources/syntax_highlighter.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/code_edit.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/popup.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tree.h"

namespace {

struct SignalLink {
	StringName signal;
	Callable target;
	uint32_t flags = 0;
};

// Wires a list of signals in one pass. The list order is the connect order.
void connect_links(Object *in_source, std::initializer_list<SignalLink> in_links) {
	for (const SignalLink &link : in_links) {
		in_source->connect(link.signal, link.target, link.flags);
	}
}

template <typename T>
T *add_new_child(Entity *in_parent) {
	T *created = heap_new(T);
	in_parent->add_child(created);
	return created;
}

Button *new_flat_button() {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	return button;
}

void make_expanding(Control *in_control) {
	in_control->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_control->set_v_size_flags(Control::SIZE_EXPAND_FILL);
}

// Both lists are in the order the ports appear in the shader language docs.
constexpr VisualShaderNode::PortType DISCONNECTABLE_PORTS[] = {
	VisualShaderNode::PORT_TYPE_SCALAR,
	VisualShaderNode::PORT_TYPE_SCALAR_INT,
	VisualShaderNode::PORT_TYPE_SCALAR_UINT,
	VisualShaderNode::PORT_TYPE_BOOLEAN,
	VisualShaderNode::PORT_TYPE_VECTOR_2D,
	VisualShaderNode::PORT_TYPE_VECTOR_3D,
	VisualShaderNode::PORT_TYPE_VECTOR_4D,
	VisualShaderNode::PORT_TYPE_TRANSFORM,
	VisualShaderNode::PORT_TYPE_SAMPLER,
};

// Scalars, vectors and booleans convert into each other. Transforms and samplers only join their own kind.
constexpr VisualShaderNode::PortType CONVERTIBLE_PORTS[] = {
	VisualShaderNode::PORT_TYPE_SCALAR,
	VisualShaderNode::PORT_TYPE_SCALAR_INT,
	VisualShaderNode::PORT_TYPE_SCALAR_UINT,
	VisualShaderNode::PORT_TYPE_VECTOR_2D,
	VisualShaderNode::PORT_TYPE_VECTOR_3D,
	VisualShaderNode::PORT_TYPE_VECTOR_4D,
	VisualShaderNode::PORT_TYPE_BOOLEAN,
};

struct MenuRow {
	String text;
	int id = -1; // A negative id stands for a separator.
};

void fill_menu(PopupMenu *in_menu, std::initializer_list<MenuRow> in_rows) {
	for (const MenuRow &row : in_rows) {
		if (row.id < 0) {
			in_menu->add_separator();
		} else {
			in_menu->add_item(row.text, row.id);
		}
	}
}

void tune_tree(Tree *in_tree, const Size2 &in_min_size) {
	in_tree->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	in_tree->set_hide_root(true);
	in_tree->set_allow_reselect(true);
	in_tree->set_hide_folding(false);
	in_tree->set_custom_minimum_size(in_min_size);
}

} // namespace

void VisualShaderEditor::_build_graph(HSplitContainer *in_main_box) {
	graph = heap_new(GraphEdit);
	make_expanding(graph);
	graph->set_custom_minimum_size(Size2(260, 180) * EDSCALE);
	const int grid_pattern = GET_EDITOR_SETTING("editors/visual_editors/grid_pattern");
	graph->set_grid_pattern(GraphEdit::GridPattern(grid_pattern));
	graph->set_show_zoom_label(true);
	graph->set_snapping_distance_scale(EDSCALE);
	in_main_box->add_child(graph);
	SET_DRAG_FORWARDING_GCD(graph, VisualShaderEditor);

	const float minimap_opacity = GET_EDITOR_SETTING("editors/visual_editors/minimap_opacity");
	graph->set_minimap_opacity(minimap_opacity);
	const float lines_curvature = GET_EDITOR_SETTING("editors/visual_editors/lines_curvature");
	graph->set_connection_lines_curvature(lines_curvature);

	for (const VisualShaderNode::PortType port : DISCONNECTABLE_PORTS) {
		graph->add_valid_right_disconnect_type(port);
	}
	for (const VisualShaderNode::PortType from : CONVERTIBLE_PORTS) {
		for (const VisualShaderNode::PortType to : CONVERTIBLE_PORTS) {
			graph->add_valid_connection_type(from, to);
		}
	}
	graph->add_valid_connection_type(VisualShaderNode::PORT_TYPE_TRANSFORM, VisualShaderNode::PORT_TYPE_TRANSFORM);
	graph->add_valid_connection_type(VisualShaderNode::PORT_TYPE_SAMPLER, VisualShaderNode::PORT_TYPE_SAMPLER);

	connect_links(graph, {
								 { "connection_request", member_callable(this, &VisualShaderEditor::_connection_request), CONNECT_DEFERRED },
								 { "disconnection_request", member_callable(this, &VisualShaderEditor::_disconnection_request), CONNECT_DEFERRED },
								 { "node_selected", member_callable(this, &VisualShaderEditor::_node_selected) },
								 { "scroll_offset_changed", member_callable(this, &VisualShaderEditor::_scroll_offset_changed) },
								 { "duplicate_nodes_request", member_callable(this, &VisualShaderEditor::_duplicate_nodes) },
								 { "copy_nodes_request", member_callable(this, &VisualShaderEditor::_copy_nodes).bind(false) },
								 { "cut_nodes_request", member_callable(this, &VisualShaderEditor::_copy_nodes).bind(true) },
								 { "paste_nodes_request", member_callable(this, &VisualShaderEditor::_paste_nodes).bind(false, Point2()) },
								 { "delete_nodes_request", member_callable(this, &VisualShaderEditor::_delete_nodes_request) },
								 { SCENE_NAME(gui_input), member_callable(this, &VisualShaderEditor::_graph_gui_input) },
								 { "connection_to_empty", member_callable(this, &VisualShaderEditor::_connection_to_empty) },
								 { "connection_from_empty", member_callable(this, &VisualShaderEditor::_connection_from_empty) },
								 { "connection_drag_ended", member_callable(this, &VisualShaderEditor::_connection_drag_ended) },
								 { SCENE_NAME(visibility_changed), member_callable(this, &VisualShaderEditor::_visibility_changed) },
								 { "graph_elements_linked_to_frame_request", member_callable(this, &VisualShaderEditor::_nodes_linked_to_frame_request) },
								 { "frame_rect_changed", member_callable(this, &VisualShaderEditor::_frame_rect_changed) },
						 });
}

void VisualShaderEditor::_build_toolbar() {
	info_label = heap_new(Label);
	info_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	info_label->set_text(vformat(TTR("Hold %s Key To Swap Connections"), keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL)));
	info_label->set_anchors_and_offsets_preset(Control::PRESET_BOTTOM_WIDE, PRESET_MODE_MINSIZE, 20);
	info_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	info_label->hide();
	graph->get_top_layer()->add_child(info_label);

	// The graph's own toolbar is replaced by a flow container so the buttons wrap on narrow panels.
	auto *stock_toolbar = graph->get_menu_hbox();
	PanelContainer *toolbar_panel = static_cast<PanelContainer *>(stock_toolbar->get_parent());
	toolbar_panel->set_anchors_and_offsets_preset(Control::PRESET_TOP_WIDE, PRESET_MODE_MINSIZE, 10);
	toolbar_panel->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);

	toolbar_hflow = heap_new(HFlowContainer);
	LocalVector<Entity *> stock_items;
	for (Entity *child : stock_toolbar->iterate_children()) {
		stock_items.push_back(child);
	}
	for (Entity *item : stock_items) {
		stock_toolbar->remove_child(item);
		toolbar_hflow->add_child(item);
	}
	stock_toolbar->hide();
	toolbar_panel->add_child(toolbar_hflow);

	_build_type_selectors();
	_build_toolbar_buttons();
}

void VisualShaderEditor::_build_type_selectors() {
	const auto make_selector = [this](std::initializer_list<String> in_labels, int in_selected) {
		OptionButton *selector = heap_new(OptionButton);
		for (const String &label : in_labels) {
			selector->add_item(label);
		}
		selector->select(in_selected);
		selector->connect(SCENE_NAME(item_selected), member_callable(this, &VisualShaderEditor::_type_selected));
		return selector;
	};

	custom_mode_box = heap_new(CheckBox);
	custom_mode_box->set_text(TTR("Custom"));
	custom_mode_box->set_pressed(false);
	custom_mode_box->set_visible(false);
	custom_mode_box->connect(SCENE_NAME(toggled), member_callable(this, &VisualShaderEditor::_custom_mode_toggled));

	edit_type_standard = make_selector({ TTR("Vertex"), TTR("Fragment"), TTR("Light") }, 1);
	edit_type_particles = make_selector({ TTR("Start"), TTR("Process"), TTR("Collide") }, 0);
	edit_type_sky = make_selector({ TTR("Sky") }, 0);
	edit_type_fog = make_selector({ TTR("Fog") }, 0);
	edit_type_texture_blit = make_selector({ TTR("Blit") }, 0);
	edit_type = edit_type_standard;

	add_node = new_flat_button();
	add_node->set_text(TTR("Add Node..."));
	add_node->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderEditor::_show_members_dialog).bind(false, VisualShaderNode::PORT_TYPE_MAX, VisualShaderNode::PORT_TYPE_MAX));

	VSeparator *divider = heap_new(VSeparator);

	// Each control goes to the front in turn, so the last entry ends up first on the toolbar.
	const std::initializer_list<Control *> front_controls = {
		divider, custom_mode_box, edit_type_standard, edit_type_particles,
		edit_type_sky, edit_type_fog, edit_type_texture_blit, add_node
	};
	for (Control *control : front_controls) {
		toolbar_hflow->add_child(control);
		toolbar_hflow->move_child(control, 0);
	}
}

void VisualShaderEditor::_build_toolbar_buttons() {
	varying_button = heap_new(MenuButton);
	varying_button->set_flat(false);
	varying_button->set_theme_type_variation("FlatMenuButton");
	varying_button->set_text(TTR("Manage Varyings"));
	varying_button->set_switch_on_hover(true);
	toolbar_hflow->add_child(varying_button);

	PopupMenu *varying_menu = varying_button->get_popup();
	fill_menu(varying_menu, { { TTR("Add Varying"), int(VaryingMenuOptions::ADD) }, { TTR("Remove Varying"), int(VaryingMenuOptions::REMOVE) } });
	varying_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &VisualShaderEditor::_varying_menu_id_pressed));

	code_preview_button = new_flat_button();
	code_preview_button->set_toggle_mode(true);
	code_preview_button->set_tooltip_text(TTR("Show generated shader code."));
	toolbar_hflow->add_child(code_preview_button);
	code_preview_button->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderEditor::_show_preview_text));

	shader_preview_button = new_flat_button();
	shader_preview_button->set_toggle_mode(true);
	shader_preview_button->set_tooltip_text(TTR("Toggle shader preview."));
	shader_preview_button->set_pressed(true);
	toolbar_hflow->add_child(shader_preview_button);
	shader_preview_button->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderEditor::_show_shader_preview));

	exit_group_button = new_flat_button();
	exit_group_button->set_tooltip_text(TTRC("Exit the currently edited group."));
	exit_group_button->set_visible(false);
	toolbar_hflow->add_child(exit_group_button);
	exit_group_button->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderEditor::_exit_group));
}

void VisualShaderEditor::_build_code_preview() {
	code_preview_window = heap_new(AcceptDialog);
	code_preview_window->set_title(TTR("Generated Shader Code"));
	code_preview_window->set_visible(code_preview_showed);
	code_preview_window->set_ok_button_text(TTR("Close"));
	connect_links(code_preview_window, {
											   { SCENE_NAME(confirmed), member_callable(this, &VisualShaderEditor::_preview_close_requested) },
											   { "canceled", member_callable(this, &VisualShaderEditor::_preview_close_requested) },
									   });
	add_child(code_preview_window);

	code_preview_vbox = add_new_child<VBoxContainer>(code_preview_window);
	code_preview_vbox->add_theme_constant_override("separation", 0);

	syntax_highlighter.instantiate();
	preview_text = add_new_child<CodeEdit>(code_preview_vbox);
	preview_text->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	preview_text->set_syntax_highlighter(syntax_highlighter);
	preview_text->set_draw_line_numbers(true);
	preview_text->set_editable(false);

	error_panel = add_new_child<PanelContainer>(code_preview_vbox);
	error_panel->set_visible(false);

	error_label = add_new_child<Label>(error_panel);
	error_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	error_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
}

void VisualShaderEditor::_build_context_menus() {
	popup_menu = add_new_child<PopupMenu>(this);
	popup_menu->set_hide_on_checkable_item_selection(false);
	fill_menu(popup_menu, {
								  { TTR("Add Node"), int(NodeMenuOptions::ADD) },
								  { TTR("Make Group"), int(NodeMenuOptions::MAKE_GROUP) },
								  {},
								  { TTR("Cut"), int(NodeMenuOptions::CUT) },
								  { TTR("Copy"), int(NodeMenuOptions::COPY) },
								  { TTR("Paste"), int(NodeMenuOptions::PASTE) },
								  { TTR("Delete"), int(NodeMenuOptions::DELETE_) },
								  { TTR("Duplicate"), int(NodeMenuOptions::DUPLICATE) },
								  { TTR("Clear Copy Buffer"), int(NodeMenuOptions::CLEAR_COPY_BUFFER) },
						  });
	popup_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &VisualShaderEditor::_node_menu_id_pressed));

	connection_popup_menu = add_new_child<PopupMenu>(this);
	// The group entry acts on the node selection rather than on the clicked connection.
	fill_menu(connection_popup_menu, {
											 { TTR("Disconnect"), int(ConnectionMenuOptions::DISCONNECT) },
											 { TTR("Insert New Node"), int(ConnectionMenuOptions::INSERT_NEW_NODE) },
											 { TTR("Insert New Reroute"), int(ConnectionMenuOptions::INSERT_NEW_REROUTE) },
											 {},
											 { TTR("Make Group"), int(ConnectionMenuOptions::MAKE_GROUP) },
									 });
	connection_popup_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &VisualShaderEditor::_connection_menu_id_pressed));
}

void VisualShaderEditor::_build_preview_pane(HSplitContainer *in_main_box) {
	shader_preview_vbox = add_new_child<VBoxContainer>(in_main_box);
	shader_preview_vbox->set_custom_minimum_size(Size2(200 * EDSCALE, 0));

	VSplitContainer *preview_split = add_new_child<VSplitContainer>(shader_preview_vbox);
	preview_split->set_v_size_flags(SIZE_EXPAND_FILL);

	preview_environment.instantiate();
	Ref<Sky> sky = heap_new(Sky());
	preview_environment->set_sky(sky);
	preview_environment->set_background(Environment::BG_COLOR);
	preview_environment->set_ambient_source(Environment::AMBIENT_SOURCE_SKY);
	preview_environment->set_reflection_source(Environment::REFLECTION_SOURCE_SKY);

	preview_material.instantiate();
	preview_material->connect(CoreStringName(property_list_changed), member_callable(this, &VisualShaderEditor::_update_preview_parameter_list));

	material_editor = add_new_child<MaterialEditor>(preview_split);

	VBoxContainer *params_vbox = add_new_child<VBoxContainer>(preview_split);
	HBoxContainer *filter_row = add_new_child<HBoxContainer>(params_vbox);

	param_filter = add_new_child<LineEdit>(filter_row);
	param_filter->connect(SCENE_NAME(text_changed), member_callable(this, &VisualShaderEditor::_param_filter_changed));
	param_filter->set_h_size_flags(SIZE_EXPAND_FILL);
	param_filter->set_placeholder(TTR("Filter Parameters"));

	preview_tools = add_new_child<MenuButton>(filter_row);
	preview_tools->set_tooltip_text(TTR("Options"));
	PopupMenu *tools_popup = preview_tools->get_popup();
	tools_popup->connect(SCENE_NAME(id_pressed), member_callable(this, &VisualShaderEditor::_preview_tools_menu_option));
	fill_menu(tools_popup, { { TTR("Copy Parameters From Material"), COPY_PARAMS_FROM_MATERIAL }, { TTR("Paste Parameters To Material"), PASTE_PARAMS_TO_MATERIAL } });

	ScrollContainer *parameters_scroll = add_new_child<ScrollContainer>(params_vbox);
	parameters_scroll->set_v_size_flags(SIZE_EXPAND_FILL);

	parameters = heap_new(Tree);
	parameters->set_hide_root(true);
	parameters->set_allow_reselect(true);
	parameters->set_hide_folding(false);
	make_expanding(parameters);
	parameters->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	parameters->set_theme_type_variation("TreeSecondary");
	connect_links(parameters, {
									  { SCENE_NAME(item_selected), member_callable(this, &VisualShaderEditor::_param_selected) },
									  { "nothing_selected", member_callable(this, &VisualShaderEditor::_param_unselected) },
							  });
	parameters_scroll->add_child(parameters);

	param_vbox = add_new_child<VBoxContainer>(params_vbox);
	param_vbox->set_v_size_flags(SIZE_EXPAND_FILL);
	param_vbox->hide();

	ScrollContainer *editors_scroll = add_new_child<ScrollContainer>(param_vbox);
	editors_scroll->set_v_size_flags(SIZE_EXPAND_FILL);

	param_vbox2 = add_new_child<VBoxContainer>(editors_scroll);
	param_vbox2->set_h_size_flags(SIZE_EXPAND_FILL);
}

void VisualShaderEditor::_build_members_dialog() {
	VBoxContainer *members_vb = heap_new(VBoxContainer);
	members_vb->set_v_size_flags(SIZE_EXPAND_FILL);

	HBoxContainer *search_row = add_new_child<HBoxContainer>(members_vb);
	node_filter = add_new_child<FilterLineEdit>(search_row);
	node_filter->connect(SCENE_NAME(text_changed), member_callable(this, &VisualShaderEditor::_member_filter_changed));
	node_filter->set_h_size_flags(SIZE_EXPAND_FILL);
	node_filter->set_placeholder(TTR("Search"));

	tools = add_new_child<MenuButton>(search_row);
	tools->set_tooltip_text(TTR("Options"));
	tools->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &VisualShaderEditor::_tools_menu_option));
	fill_menu(tools->get_popup(), { { TTR("Expand All"), EXPAND_ALL }, { TTR("Collapse All"), COLLAPSE_ALL } });

	members = heap_new(Tree);
	node_filter->set_forward_control(members);
	members_vb->add_child(members);
	SET_DRAG_FORWARDING_GCD(members, VisualShaderEditor);
	members->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED); // Item names are translated by hand.
	tune_tree(members, Size2(180 * EDSCALE, 200 * EDSCALE));
	connect_links(members, {
								   { "item_activated", member_callable(this, &VisualShaderEditor::_member_create) },
								   { SCENE_NAME(item_selected), member_callable(this, &VisualShaderEditor::_member_selected) },
						   });

	HBoxContainer *desc_row = add_new_child<HBoxContainer>(members_vb);
	add_new_child<Label>(desc_row)->set_text(TTR("Description:"));
	desc_row->add_spacer();

	highend_label = add_new_child<Label>(desc_row);
	highend_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	highend_label->set_visible(false);
	highend_label->set_text(TTRC("Forward+/Mobile"));
	highend_label->set_mouse_filter(Control::MOUSE_FILTER_STOP);
	highend_label->set_tooltip_text(TTR("Only supported in the Forward+ and Mobile rendering methods, not Compatibility."));

	node_desc = add_new_child<RichTextLabel>(members_vb);
	node_desc->set_h_size_flags(SIZE_EXPAND_FILL);
	node_desc->set_v_size_flags(SIZE_FILL);
	node_desc->set_custom_minimum_size(Size2(0, 70 * EDSCALE));

	members_dialog = heap_new(ConfirmationDialog);
	members_dialog->set_title(TTR("Create Shader Node"));
	members_dialog->add_child(members_vb);
	members_dialog->set_ok_button_text(TTR("Create"));
	connect_links(members_dialog, {
										  { SCENE_NAME(confirmed), member_callable(this, &VisualShaderEditor::_member_create) },
										  { "canceled", member_callable(this, &VisualShaderEditor::_member_cancel) },
								  });
	members_dialog->get_ok_button()->set_disabled(true);
	members_dialog->register_text_enter(node_filter);
	add_child(members_dialog);
}

void VisualShaderEditor::_build_varying_dialogs() {
	add_varying_dialog = heap_new(ConfirmationDialog);
	add_varying_dialog->set_title(TTR("Create Shader Varying"));
	add_varying_dialog->set_ok_button_text(TTR("Create"));
	add_varying_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &VisualShaderEditor::_varying_create));
	add_varying_dialog->get_ok_button()->set_disabled(true);
	add_child(add_varying_dialog);

	VBoxContainer *add_body = add_new_child<VBoxContainer>(add_varying_dialog);
	HBoxContainer *add_row = add_new_child<HBoxContainer>(add_body);
	add_row->set_h_size_flags(SIZE_EXPAND_FILL);

	varying_type = add_new_child<OptionButton>(add_row);
	for (const char *type_name : { "Float", "Int", "UInt", "Vector2", "Vector3", "Vector4", "Boolean", "Transform" }) {
		varying_type->add_item(type_name);
	}
	varying_type->set_accessibility_name(TTRC("Varying Type"));
	varying_type->connect(SCENE_NAME(item_selected), member_callable(this, &VisualShaderEditor::_varying_type_changed));

	varying_name = add_new_child<LineEdit>(add_row);
	varying_name->set_custom_minimum_size(Size2(150 * EDSCALE, 0));
	varying_name->set_h_size_flags(SIZE_EXPAND_FILL);
	varying_name->connect(SCENE_NAME(text_changed), member_callable(this, &VisualShaderEditor::_varying_name_changed));
	add_varying_dialog->register_text_enter(varying_name);

	varying_mode = add_new_child<OptionButton>(add_row);
	varying_mode->add_item(U"Vertex → [Fragment, Light]");
	varying_mode->add_item(U"Fragment → Light");
	varying_mode->set_accessibility_name(TTRC("Varying Mode"));
	varying_mode->connect(SCENE_NAME(item_selected), member_callable(this, &VisualShaderEditor::_varying_mode_changed));

	varying_error_label = add_new_child<Label>(add_body);
	varying_error_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	varying_error_label->set_h_size_flags(SIZE_EXPAND_FILL);
	varying_error_label->hide();

	remove_varying_dialog = heap_new(ConfirmationDialog);
	remove_varying_dialog->set_title(TTR("Delete Shader Varying"));
	remove_varying_dialog->set_ok_button_text(TTR("Delete"));
	remove_varying_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &VisualShaderEditor::_varying_deleted));
	add_child(remove_varying_dialog);

	varyings = add_new_child<Tree>(add_new_child<VBoxContainer>(remove_varying_dialog));
	varyings->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tune_tree(varyings, Size2(180 * EDSCALE, 200 * EDSCALE));
	connect_links(varyings, {
									{ "item_activated", member_callable(this, &VisualShaderEditor::_varying_deleted) },
									{ SCENE_NAME(item_selected), member_callable(this, &VisualShaderEditor::_varying_selected) },
									{ "nothing_selected", member_callable(this, &VisualShaderEditor::_varying_unselected) },
							});
}

void VisualShaderEditor::_build_frame_popups() {
	alert = heap_new(AcceptDialog);
	Label *alert_label = alert->get_label();
	alert_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
	alert_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	alert_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	alert_label->set_custom_minimum_size(Size2(400, 60) * EDSCALE);
	add_child(alert);

	frame_title_change_popup = heap_new(PopupPanel);
	frame_title_change_edit = heap_new(LineEdit);
	frame_title_change_edit->set_expand_to_text_length_enabled(true);
	frame_title_change_edit->set_select_all_on_focus(true);
	connect_links(frame_title_change_edit, {
												   { SCENE_NAME(text_changed), member_callable(this, &VisualShaderEditor::_frame_title_text_changed) },
												   { SCENE_NAME(text_submitted), member_callable(this, &VisualShaderEditor::_frame_title_text_submitted) },
										   });
	frame_title_change_popup->add_child(frame_title_change_edit);
	frame_title_change_edit->reset_size();
	frame_title_change_popup->reset_size();
	connect_links(frame_title_change_popup, {
													{ SCENE_NAME(focus_exited), member_callable(this, &VisualShaderEditor::_frame_title_popup_focus_out) },
													{ "popup_hide", member_callable(this, &VisualShaderEditor::_frame_title_popup_hide) },
											});
	add_child(frame_title_change_popup);

	frame_tint_color_pick_popup = heap_new(PopupPanel);
	VBoxContainer *tint_body = add_new_child<VBoxContainer>(frame_tint_color_pick_popup);
	frame_tint_color_picker = add_new_child<ColorPicker>(tint_body);
	frame_tint_color_picker->reset_size();
	frame_tint_color_picker->connect("color_changed", member_callable(this, &VisualShaderEditor::_frame_color_changed));
	Button *tint_confirm = add_new_child<Button>(tint_body);
	tint_confirm->set_text(TTR("OK"));
	tint_confirm->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderEditor::_frame_color_confirm));

	frame_tint_color_pick_popup->connect("popup_hide", member_callable(this, &VisualShaderEditor::_frame_color_popup_hide));
	add_child(frame_tint_color_pick_popup);
}

void VisualShaderEditor::_build_support_objects() {
	Ref<VisualShaderNodePluginDefault> default_plugin;
	default_plugin.instantiate();
	default_plugin->set_editor(this);
	add_plugin(default_plugin);

	graph_plugin.instantiate();
	graph_plugin->set_editor(this);

	property_editor_popup = heap_new(PopupPanel);
	property_editor_popup->set_min_size(Size2(360, 0) * EDSCALE);
	add_child(property_editor_popup);

	group_ports_dialog = heap_new(VisualShaderGroupPortsDialog);
	group_ports_dialog->set_editor(this);
	group_ports_dialog->set_min_size(Size2(250, 400));
	add_child(group_ports_dialog);

	edited_property_holder.instantiate();

	panning_debounce_timer = heap_new(Timer);
	panning_debounce_timer->set_one_shot(true);
	panning_debounce_timer->set_wait_time(1.0);
	panning_debounce_timer->connect("timeout", member_callable(this, &VisualShaderEditor::save_editor_layout));
	add_child(panning_debounce_timer);
}
