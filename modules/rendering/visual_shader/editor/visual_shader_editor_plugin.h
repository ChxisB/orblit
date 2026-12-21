/**************************************************************************/
/*  visual_shader_editor_plugin.h                                         */

#pragma once

#include "../visual_shader.h"
#include "../visual_shader_group.h"

#include "core/object/undo_redo.h"
#include "editor/inspector/editor_properties.h"
#include "editor/plugins/editor_resource_conversion_plugin.h"
#include "editor/script/script_editor_base.h"
#include "scene/ui/control.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/graph_edit.h"

class Button;
class CodeEdit;
class CodeHighlighter;
class ColorPicker;
class ConfigFile;
class CurveEditor;
class Environment;
class FilterLineEdit;
class GraphElement;
class GraphFrame;
class HSplitContainer;
class HFlowContainer;
class ItemList;
class LineEdit;
class MenuButton;
class OptionButton;
class PopupPanel;
class RichTextLabel;
class ShaderMaterial;
class Tree;
class TreeItem;

class VisualShaderEditor;
class MaterialEditor;

class VisualShaderNodePlugin : public RefCounted {
	ORBLIT_CLASS(VisualShaderNodePlugin, RefCounted);

protected:
	VisualShaderEditor *vseditor = nullptr;

protected:
	static void register_members();

	ORBLIT_VIRTUAL2RC(Object *, _create_editor, Ref<Resource>, Ref<VisualShaderNode>)

public:
	void set_editor(VisualShaderEditor *in_editor_arg);
	virtual Control *create_editor(const Ref<Resource> &in_parent_resource, const Ref<VisualShaderNode> &in_node_arg);
};

class VSGraphNode : public GraphNode {
	ORBLIT_CLASS(VSGraphNode, GraphNode);

protected:
	void _draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color, const Color &in_rim_color);
	virtual void draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color) override;
};

class VSRerouteNode : public VSGraphNode {
	ORBLIT_CLASS(VSRerouteNode, GraphNode);

	const float FADE_ANIMATION_LENGTH_SEC = 0.3;

	float icon_opacity = 0.0;

protected:
	void _notification(int in_what);

	virtual void draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color) override;

public:
	VSRerouteNode();
	void set_icon_opacity(float in_opacity);

	void _on_mouse_entered();
	void _on_mouse_exited();
};

class VisualShaderGraphPlugin : public RefCounted {
	ORBLIT_CLASS(VisualShaderGraphPlugin, RefCounted);

private:
	VisualShaderEditor *editor = nullptr;

	struct InputPort {
		Button *default_input_button = nullptr;
	};

	struct Port {
		VisualShaderNode::PortType type = VisualShaderNode::PORT_TYPE_SCALAR;
		TextureButton *preview_button = nullptr;
	};

	struct Link {
		VisualShader::Type type = VisualShader::Type::TYPE_MAX;
		VisualShaderNode *visual_node = nullptr;
		GraphElement *graph_element = nullptr;
		bool preview_visible = false;
		int preview_pos = 0;
		HashMap<int, InputPort> input_ports;
		HashMap<int, Port> output_ports;
		VBoxContainer *preview_box = nullptr;
		LineEdit *parameter_name = nullptr;
		CodeEdit *expression_edit = nullptr;
		CurveEditor *curve_editors[3] = { nullptr, nullptr, nullptr };
	};

	Ref<VisualShader> visual_shader;

	HashMap<int, Link> links;
	List<ShaderGraph::Connection> connections;

	Color vector_expanded_color[4];

	// Visual shader specific theme for using MSDF fonts (on GraphNodes) which reduce aliasing at higher zoom levels.
	Ref<Theme> vs_msdf_fonts_theme;

	struct NodeBuild;
	struct PortRow;
	struct Expansion;

	void _create_element(NodeBuild &io_build);
	void _add_group_titlebar(const NodeBuild &in_build, VSGraphNode *in_graph_node);
	void _place_element(NodeBuild &io_build, bool in_just_update);
	void _fill_frame(const NodeBuild &in_build, bool in_update_frames);
	void _add_node_header(NodeBuild &io_build);
	void _add_parameter_name_editor(NodeBuild &io_build, const Ref<VisualShaderNodeParameter> &in_parameter);
	void _add_custom_widgets(NodeBuild &io_build);
	void _add_dropdown_properties(NodeBuild &io_build);
	void _add_curve_editors(NodeBuild &io_build);
	void _add_expression_port_buttons(const NodeBuild &in_build);
	void _add_port_rows(NodeBuild &io_build);
	PortRow _describe_port_row(const NodeBuild &in_build, int in_out_index, int in_in_index, Expansion &io_expansion) const;
	void _prepare_row(const NodeBuild &in_build, PortRow &io_port);
	Button *_new_remove_port_button(const String &in_port_name) const;
	Label *_new_port_label(const String &in_text) const;
	void _add_row_content(NodeBuild &io_build, PortRow &io_port);
	void _add_editable_input(const NodeBuild &in_build, const PortRow &in_port);
	void _add_editable_output(const NodeBuild &in_build, const PortRow &in_port);
	void _add_row_toggles(const NodeBuild &in_build, const PortRow &in_port, const Expansion &in_expansion);
	void _assign_slots(NodeBuild &io_build, const PortRow &in_port, Expansion &io_expansion);
	void _add_node_footer(const NodeBuild &in_build);
	void _add_expression_editor(const NodeBuild &in_build);
	void _add_group_ports_button(const NodeBuild &in_build);

protected:
	static void register_members();

public:
	static Vector<Color> get_connection_type_colors();

	void set_editor(VisualShaderEditor *in_editor_arg);
	void register_shader(VisualShader *in_visual_shader);
	void set_connections(const List<ShaderGraph::Connection> &in_connections);
	void register_link(VisualShader::Type in_type_arg, int in_id_arg, VisualShaderNode *in_visual_node, GraphElement *in_graph_element);
	void register_output_port(int in_id_arg, int in_port_arg, VisualShaderNode::PortType in_port_type, TextureButton *in_button);
	void register_parameter_name(int in_id_arg, LineEdit *in_parameter_name);
	void register_default_input_button(int in_node_id, int in_port_id, Button *in_button);
	void register_expression_edit(int in_node_id, CodeEdit *in_expression_edit);
	void register_curve_editor(int in_node_id, int in_index, CurveEditor *in_curve_editor);
	void clear_links();
	void set_shader_type(VisualShader::Type in_type_arg);
	bool is_preview_visible(int in_id_arg) const;
	void update_node(VisualShader::Type in_type_arg, int in_id_arg);
	void update_node_deferred(VisualShader::Type in_type_arg, int in_node_id);
	void add_node(VisualShader::Type in_type_arg, int in_id_arg, bool in_just_update, bool in_update_frames);
	void remove_node(VisualShader::Type in_type_arg, int in_id_arg, bool in_just_update);
	void connect_nodes(VisualShader::Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	void disconnect_nodes(VisualShader::Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	void show_port_preview(VisualShader::Type in_type_arg, int in_node_id, int in_port_id, bool in_is_valid);
	void update_frames(VisualShader::Type in_type_arg, int in_node_arg);
	void set_node_position(VisualShader::Type in_type_arg, int in_id_arg, const Vector2 &in_position);
	void refresh_node_ports(VisualShader::Type in_type_arg, int in_node_arg);
	void set_input_port_default_value(VisualShader::Type in_type_arg, int in_node_id, int in_port_id, const Variant &in_value);
	void update_parameter_refs();
	void set_parameter_name(VisualShader::Type in_type_arg, int in_node_id, const String &in_name_arg);
	void update_curve(int in_node_id);
	void update_curve_xyz(int in_node_id);
	void set_expression(VisualShader::Type in_type_arg, int in_node_id, const String &in_expression);
	void attach_node_to_frame(VisualShader::Type in_type_arg, int in_node_id, int in_frame_id);
	void detach_node_from_frame(VisualShader::Type in_type_arg, int in_node_id);
	void set_frame_color_enabled(VisualShader::Type in_type_arg, int in_node_id, bool in_enable);
	void set_frame_color(VisualShader::Type in_type_arg, int in_node_id, const Color &in_color);
	void set_frame_autoshrink_enabled(VisualShader::Type in_type_arg, int in_node_id, bool in_enable);
	void update_reroute_nodes();
	int get_constant_index(float in_constant) const;
	Ref<Script> get_node_script(int in_node_id) const;
	void update_theme();

	VisualShaderGraphPlugin();
};

class VisualShaderEditedProperty : public RefCounted {
	ORBLIT_CLASS(VisualShaderEditedProperty, RefCounted);

private:
	Variant edited_property;

protected:
	static void register_members();

public:
	void set_edited_property(const Variant &in_variant);
	Variant get_edited_property() const;
};

class VisualShaderGroupPortsDialog : public AcceptDialog {
	ORBLIT_CLASS(VisualShaderGroupPortsDialog, AcceptDialog);

	VisualShaderEditor *vs_editor = nullptr;
	VisualShaderGroup *group = nullptr;
	bool edit_inputs = false; // Determines whether the dialog is used for input or output ports.

	Button *add_port_btn = nullptr;
	Button *remove_port_btn = nullptr;
	Button *move_up_btn = nullptr;
	Button *move_down_btn = nullptr;

	ItemList *port_item_list = nullptr;

	LineEdit *name_edit = nullptr;
	OptionButton *port_type_optbtn = nullptr;

	int _get_port_count() const;
	String _get_port_name(int in_idx_arg) const;
	VisualShaderNode::PortType _get_port_type(int in_idx_arg) const;
	int _get_selected_port() const;

	void _add_port();
	void _remove_port();
	void _move_selected_port(int in_offset_arg);
	void _move_port(int in_from, int in_to);
	void _commit_port_name();
	void _on_port_type_changed(int in_idx_arg);

	// Rebuilds the item list from the group and selects the respective item.
	// A negative index results in no selection.
	void _update_port_list(int in_selected_idx);
	void _update_dialog_for_port(int in_idx_arg);

protected:
	void _notification(int in_what);
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

public:
	void set_editor(VisualShaderEditor *in_editor_arg);
	void set_dialog_mode(bool in_edit_inputs);
	void set_group(VisualShaderGroup *in_group_arg);

	VisualShaderGroupPortsDialog();
};

class VisualShaderEditor : public ScriptEditorBase {
	ORBLIT_CLASS(VisualShaderEditor, ScriptEditorBase);
	friend class VisualShaderGraphPlugin;
	friend class VisualShaderGroupPortsDialog;
	friend class VisualShaderNodePluginDefaultEditor;
	friend class EditorPropertyVisualShaderMode;

	Ref<ShaderGraph> edited_shader_graph;
	Ref<VisualShader> visual_shader; // Could be null (editing just a VisualShaderGroup).
	Ref<VisualShaderGroup> visual_shader_group; // Could be null.

	Ref<ShaderMaterial> preview_material;
	Ref<Environment> preview_environment;

	Ref<ConfigFile> vs_editor_cache; // Keeps the graph offsets and zoom levels for each VisualShader that has been edited.

	PopupPanel *property_editor_popup = nullptr;
	EditorProperty *property_editor = nullptr;
	int editing_node = -1;
	int editing_port = -1;
	Ref<VisualShaderEditedProperty> edited_property_holder;

	MaterialEditor *material_editor = nullptr;
	String param_filter_name;
	EditorProperty *current_prop = nullptr;
	VBoxContainer *shader_preview_vbox = nullptr;
	Button *site_search = nullptr;
	GraphEdit *graph = nullptr;
	Button *add_node = nullptr;
	MenuButton *varying_button = nullptr;
	Button *code_preview_button = nullptr;
	Button *shader_preview_button = nullptr;
	Button *exit_group_button = nullptr;
	HFlowContainer *toolbar_hflow = nullptr;

	int last_to_node = -1;
	int last_to_port = -1;
	Label *info_label = nullptr;

	OptionButton *edit_type = nullptr;
	OptionButton *edit_type_standard = nullptr;
	OptionButton *edit_type_particles = nullptr;
	OptionButton *edit_type_sky = nullptr;
	OptionButton *edit_type_fog = nullptr;
	OptionButton *edit_type_texture_blit = nullptr;
	CheckBox *custom_mode_box = nullptr;
	bool custom_mode_enabled = false;

	bool theme_dirty = false;
	bool pending_update_preview = false;
	bool shader_error = false;
	AcceptDialog *code_preview_window = nullptr;
	VBoxContainer *code_preview_vbox = nullptr;
	CodeEdit *preview_text = nullptr;
	Ref<CodeHighlighter> syntax_highlighter = nullptr;
	PanelContainer *error_panel = nullptr;
	Label *error_label = nullptr;

	bool pending_custom_scripts_to_delete = false;
	List<Ref<Script>> custom_scripts_to_delete;

	bool _block_update_options_menu = false;
	bool _block_rebuild_shader = false;

	Point2 saved_node_pos;
	bool saved_node_pos_dirty = false;

	ConfirmationDialog *members_dialog = nullptr;
	VisualShaderNode::PortType members_input_port_type = VisualShaderNode::PORT_TYPE_MAX;
	VisualShaderNode::PortType members_output_port_type = VisualShaderNode::PORT_TYPE_MAX;
	PopupMenu *popup_menu = nullptr;
	PopupMenu *connection_popup_menu = nullptr;
	PopupMenu *constants_submenu = nullptr;
	MenuButton *tools = nullptr;

	ConfirmationDialog *add_varying_dialog = nullptr;
	OptionButton *varying_type = nullptr;
	LineEdit *varying_name = nullptr;
	OptionButton *varying_mode = nullptr;
	Label *varying_error_label = nullptr;

	ConfirmationDialog *remove_varying_dialog = nullptr;
	Tree *varyings = nullptr;

	PopupPanel *frame_title_change_popup = nullptr;
	LineEdit *frame_title_change_edit = nullptr;

	PopupPanel *frame_tint_color_pick_popup = nullptr;
	ColorPicker *frame_tint_color_picker = nullptr;

	bool code_preview_first = true;
	bool code_preview_showed = false;

	bool shader_preview_showed = true;

	LineEdit *param_filter = nullptr;
	MenuButton *preview_tools = nullptr;
	String selected_param_id;
	Tree *parameters = nullptr;
	HashMap<String, PropertyInfo> parameter_props;
	VBoxContainer *param_vbox = nullptr;
	VBoxContainer *param_vbox2 = nullptr;

	VisualShaderGroupPortsDialog *group_ports_dialog = nullptr;
	List<Ref<VisualShaderGroup>> group_edit_stack;

	float cached_theme_base_scale = 1.0f;

	enum ShaderModeFlags {
		MODE_FLAGS_SPATIAL_CANVASITEM = 1,
		MODE_FLAGS_SKY = 2,
		MODE_FLAGS_PARTICLES = 4,
		MODE_FLAGS_FOG = 8,
		MODE_FLAGS_TEXTURE_BLIT = 16,
	};

	int mode = MODE_FLAGS_SPATIAL_CANVASITEM;
	VisualShader::Type current_type = VisualShader::Type::TYPE_VERTEX; // The type of the currently edited VisualShader.

	enum TypeFlags {
		TYPE_FLAGS_VERTEX = 1,
		TYPE_FLAGS_FRAGMENT = 2,
		TYPE_FLAGS_LIGHT = 4,
	};

	enum ParticlesTypeFlags {
		TYPE_FLAGS_EMIT = 1,
		TYPE_FLAGS_PROCESS = 2,
		TYPE_FLAGS_COLLIDE = 4,
		TYPE_FLAGS_EMIT_CUSTOM = 8,
		TYPE_FLAGS_PROCESS_CUSTOM = 16,
	};

	enum SkyTypeFlags {
		TYPE_FLAGS_SKY = 1,
	};

	enum FogTypeFlags {
		TYPE_FLAGS_FOG = 1,
	};

	enum TextureBlitTypeFlags {
		TYPE_FLAGS_BLIT = 1,
	};

	enum ToolsMenuOptions {
		EXPAND_ALL,
		COLLAPSE_ALL
	};

	enum PreviewToolsMenuOptions {
		COPY_PARAMS_FROM_MATERIAL,
		PASTE_PARAMS_TO_MATERIAL,
	};

	enum class NodeMenuOptions {
		ADD,
		MAKE_GROUP,
		CUT,
		COPY,
		PASTE,
		DELETE_, // Conflict with WinAPI.
		DUPLICATE,
		CLEAR_COPY_BUFFER,
		SEPARATOR2, // ignore
		FLOAT_CONSTANTS,
		CONVERT_CONSTANTS_TO_PARAMETERS,
		CONVERT_PARAMETERS_TO_CONSTANTS,
		UNLINK_FROM_PARENT_FRAME,
		SEPARATOR3, // ignore
		SET_FRAME_TITLE,
		ENABLE_FRAME_COLOR,
		SET_FRAME_COLOR,
		ENABLE_FRAME_AUTOSHRINK,
	};

	enum class ConnectionMenuOptions {
		INSERT_NEW_NODE,
		INSERT_NEW_REROUTE,
		DISCONNECT,
		MAKE_GROUP,
	};

	enum class VaryingMenuOptions {
		ADD,
		REMOVE,
	};

	Tree *members = nullptr;
	AcceptDialog *alert = nullptr;
	FilterLineEdit *node_filter = nullptr;
	RichTextLabel *node_desc = nullptr;
	Label *highend_label = nullptr;

	void _vs_create_action(const String &in_name_arg, UndoRedo::MergeMode in_merge_mode = UndoRedo::MERGE_DISABLE);
	void _restore_graph_context(int in_shader_type, TypedArray<VisualShaderGroup> in_group_stack);

	int _get_default_shader_type() const;
	void _select_shader_type(VisualShader::Type in_type_arg);

	void _tools_menu_option(int in_idx_arg);
	void _show_members_dialog(bool at_mouse_pos, VisualShaderNode::PortType in_input_port_type = VisualShaderNode::PORT_TYPE_MAX, VisualShaderNode::PortType in_output_port_type = VisualShaderNode::PORT_TYPE_MAX);

	void _varying_menu_id_pressed(int in_idx_arg);
	void _show_add_varying_dialog();
	void _show_remove_varying_dialog();

	void _preview_tools_menu_option(int in_idx_arg);
	void _clear_preview_param();
	void _update_preview_parameter_list();
	bool _update_preview_parameter_tree();

	void _update_available_nodes();
	void _update_graph();

	void _restore_editor_state();

	String _get_cache_id_string() const;
	String _get_cache_key(const String &in_prop_name) const;

	// TODO: This would benefit from an extensive refactor.
	struct AddOption {
		String name;
		String category;
		String type;
		String description;
		Vector<Variant> ops;
		Ref<Script> script;
		int mode = 0;
		int return_type = 0;
		int func = 0;
		bool highend = false;
		bool is_custom = false;
		bool is_native = false;
		mutable int temp_idx = 0;

		AddOption(const String &in_name_arg = String(), const String &in_category = String(), const String &in_type_arg = String(), const String &in_description = String(), const Vector<Variant> &in_ops = Vector<Variant>(), int in_return_type = -1, int in_mode = -1, int in_func_arg = -1, bool in_highend = false) {
			name = in_name_arg;
			type = in_type_arg;
			category = in_category;
			description = in_description;
			ops = in_ops;
			return_type = in_return_type;
			mode = in_mode;
			func = in_func_arg;
			highend = in_highend;
		}
	};
	struct _OptionComparator {
		_FORCE_INLINE_ bool operator()(const AddOption &a, const AddOption &b) const {
			return a.category.count("/") > b.category.count("/") || (a.category + "/" + a.name).naturalnocasecmp_to(b.category + "/" + b.name) < 0;
		}
	};

	Vector<AddOption> add_options;
	void _build_node_catalogue();
	int _preview_port_verdict(const AddOption &in_option, Ref<VisualShaderNode> &out_node);
	bool _option_fits_dragged_ports(const AddOption &in_option);
	Vector<AddOption> _gather_listed_options(const String &in_filter);
	TreeItem *_member_folder(TreeItem *in_root, const String &in_path, HashMap<String, TreeItem *> &io_folders, bool in_collapsed);
	struct GraphSelection;
	void _highlight_drop_connection();
	void _collect_graph_selection(GraphSelection &out_selection);
	void _popup_node_menu(const GraphSelection &in_selection, const Point2 &in_screen_position);
	void _add_conversion_items();
	void _add_frame_items(const Ref<VisualShaderNode> &in_frame_node);
	struct NewNodeInfo;
	Ref<VisualShaderNode> _instantiate_option(const AddOption &in_option, const Vector<Variant> &in_ops);
	Ref<VisualShaderNode> _instantiate_stock_node(const AddOption &in_option, const Vector<Variant> &in_ops);
	void _pick_parameter_for_target(VisualShaderNodeParameterRef *in_parameter_ref);
	void _attach_edited_group(const Ref<VisualShaderNode> &in_vsnode);
	Point2 _new_node_position() const;
	void _queue_node_insert(const NewNodeInfo &in_node, const Point2 &in_position);
	void _queue_connection(VisualShader::Type in_type, const ShaderGraph::Connection &in_link, bool in_connect);
	void _queue_link_from_existing(NewNodeInfo &io_node);
	void _queue_link_to_existing(NewNodeInfo &io_node);
	void _queue_post_add(const NewNodeInfo &in_node, const String &in_resource_path);
	int _option_for_dropped_type(const String &in_type) const;
	void _build_graph(HSplitContainer *in_main_box);
	void _build_toolbar();
	void _build_type_selectors();
	void _build_toolbar_buttons();
	void _build_code_preview();
	void _build_context_menus();
	void _build_preview_pane(HSplitContainer *in_main_box);
	void _build_members_dialog();
	void _build_varying_dialogs();
	void _build_frame_popups();
	void _build_support_objects();
	void _catalogue_row(const AddOption &in_option);
	void _catalogue_color();
	void _catalogue_common();
	void _catalogue_conditional();
	void _catalogue_inputs();
	void _catalogue_particles();
	void _catalogue_scalar();
	void _catalogue_sdf();
	void _catalogue_textures();
	void _catalogue_transform();
	void _catalogue_utility();
	void _catalogue_vector();
	void _catalogue_special();
	int cubemap_node_option_idx;
	int texture2d_node_option_idx;
	int texture2d_array_node_option_idx;
	int texture3d_node_option_idx;
	int custom_node_option_idx;
	int curve_node_option_idx;
	int curve_xyz_node_option_idx;
	int mesh_emitter_option_idx;
	List<String> keyword_list;

	List<VisualShaderNodeParameterRef> uniform_refs;

	void _draw_color_over_button(Object *in_obj, Color in_color);

	void _setup_node(VisualShaderNode *in_node_arg, const Vector<Variant> &in_ops);
	void _add_node(int in_idx_arg, const Vector<Variant> &in_ops, const String &in_resource_path = "", int in_node_idx = -1);
	void _add_varying(const String &in_name_arg, VisualShader::VaryingMode in_mode, VisualShader::VaryingType in_type_arg);
	void _remove_varying(const String &in_name_arg);
	void _update_options_menu();
	void _set_mode(int in_which);

	void _edit_group_in_graph(int in_idx_arg);
	void _exit_group();
	void _update_group_related_nodes();
	void _edit_group_ports_pressed(int in_group_input_node_id, Button *in_button);

	void _show_preview_text();
	void _preview_close_requested();
	void _preview_size_changed();
	void _update_preview();
	void _update_next_previews(int in_node_id);
	// TODO: Move to ShaderGraph!
	void _get_next_nodes_recursively(VisualShader::Type in_type_arg, int in_node_id, LocalVector<int> &out_nodes) const;
	String _get_description(int in_idx_arg);

	void _show_shader_preview();

	Vector<int> nodes_link_to_frame_buffer; // Contains the nodes that are requested to be linked to a frame. This is used to perform one Undo/Redo operation for dragging nodes.
	int frame_node_id_to_link_to = -1;

	struct DragOp {
		VisualShader::Type type = VisualShader::Type::TYPE_MAX;
		int node = 0;
		Vector2 from;
		Vector2 to;
	};
	List<DragOp> drag_buffer;

	Timer *panning_debounce_timer = nullptr;
	bool shader_fully_loaded = false;

	bool drag_dirty = false;
	void _node_dragged(const Vector2 &in_from, const Vector2 &in_to, int in_node_arg);
	void _nodes_dragged();

	void _connection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index);
	void _disconnection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index);

	void _scroll_offset_changed(const Vector2 &in_scroll);
	void _node_selected(Object *in_node_arg);

	void _delete_nodes(int in_type_arg, const LocalVector<int> &in_nodes);
	void _delete_node_request(int in_type_arg, int in_node_arg);
	void _delete_nodes_request(const TypedArray<StringName> &in_nodes);

	void _node_changed(int in_id_arg);

	void _nodes_linked_to_frame_request(const TypedArray<StringName> &in_nodes, const StringName &in_frame_arg);
	void _frame_rect_changed(const GraphFrame *in_frame_arg, const Rect2 &in_new_rect);

	void _edit_port_default_input(Object *in_button, int in_node_arg, int in_port_arg);
	void _port_edited(const StringName &in_property, const Variant &in_value, const String &in_field, bool in_changing);

	int to_node = -1;
	int to_slot = -1;
	int from_node = -1;
	int from_slot = -1;

	Ref<GraphEdit::Connection> clicked_connection;
	bool connection_node_insert_requested = false;

	HashSet<int> selected_constants;
	HashSet<int> selected_parameters;
	int selected_frame = -1;
	int selected_float_constant = -1;

	void _convert_constants_to_parameters(bool in_vice_versa);
	void _detach_nodes_from_frame_request();
	void _detach_nodes_from_frame(int in_type_arg, const List<int> &in_nodes);
	void _replace_node(VisualShader::Type in_type_id, int in_node_id, const StringName &in_from, const StringName &in_to);
	void _update_constant(VisualShader::Type in_type_id, int in_node_id, const Variant &in_var_arg, int in_preview_port);
	void _update_parameter(VisualShader::Type in_type_id, int in_node_id, const Variant &in_var_arg, int in_preview_port);

	void _unlink_node_from_parent_frame(int in_node_id);

	void _connection_drag_ended();
	void _connection_to_empty(const String &in_from, int in_from_slot, const Vector2 &in_release_position);
	void _connection_from_empty(const String &in_to, int in_to_slot, const Vector2 &in_release_position);
	bool _check_node_drop_on_connection(const Vector2 &in_position, Ref<GraphEdit::Connection> *out_closest_connection, int *out_node_id = nullptr, int *out_to_port = nullptr);
	void _handle_node_drop_on_connection();

	void _frame_title_popup_show(const Point2 &in_position, int in_node_id);
	void _frame_title_popup_hide();
	void _frame_title_popup_focus_out();
	void _frame_title_text_changed(const String &in_new_text);
	void _frame_title_text_submitted(const String &in_new_text);

	void _frame_color_enabled_changed(int in_node_id);
	void _frame_color_popup_show(const Point2 &in_position, int in_node_id);
	void _frame_color_popup_hide();
	void _frame_color_confirm();
	void _frame_color_changed(const Color &in_color);

	void _frame_autoshrink_enabled_changed(int in_node_id);

	void _parameter_line_edit_changed(const String &in_text, int in_node_id);
	void _parameter_line_edit_focus_out(Object *in_line_edit, int in_node_id);

	void _port_name_focus_out(Object *in_line_edit, int in_node_id, int in_port_id, bool in_output);

	struct CopyItem {
		int id;
		Ref<VisualShaderNode> node;
		Vector2 position;
		Vector2 size;
		String group_inputs;
		String group_outputs;
		String expression;
		bool disabled = false;
	};

	static bool _is_type_disallowed_in_group_context(const StringName &in_type_name, bool in_is_inside_group);
	static bool _group_would_create_cycle(const Ref<VisualShaderGroup> &in_pasted_group, const Ref<VisualShaderGroup> &in_target_group);
	bool _is_node_disallowed_in_context(const Ref<VisualShaderNode> &in_node_arg) const;

	void _dup_copy_nodes(int in_type_arg, List<CopyItem> &out_nodes, List<ShaderGraph::Connection> &out_connections);
	void _dup_paste_nodes(int in_type_arg, List<CopyItem> &out_items, const List<ShaderGraph::Connection> &in_connections, const Vector2 &in_offset_arg, bool in_duplicate);

	void _duplicate_nodes();

	struct GroupPort {
		int source_node = 0;
		int source_port = 0;
		VisualShaderNode::PortType type = VisualShaderNode::PORT_TYPE_SCALAR;
		String name;

		Vector2 source_position; // Cached for sorting.
	};

	struct GroupBuildData {
		LocalVector<int> node_ids;
		LocalVector<ShaderGraph::Connection> inner_connections;
		LocalVector<ShaderGraph::Connection> incoming_connections;
		LocalVector<ShaderGraph::Connection> outgoing_connections;
		LocalVector<GroupPort> input_ports;
		LocalVector<GroupPort> output_ports;
	};

	static int _find_group_port(const LocalVector<GroupPort> &in_ports, int in_source_node, int in_source_port);
	static bool _is_type_groupable(const StringName &in_type_name);
	bool _creates_group_cycle(const HashSet<int> &in_selection) const;
	String _gather_group_build_data(GroupBuildData &out_data_arg);
	Rect2 _get_node_rect(int in_node_id) const;
	Ref<VisualShaderGroup> _build_group(const GroupBuildData &in_data_arg) const;
	void _make_group_from_selection();

	static Vector2 selection_center;
	static List<CopyItem> copy_items_buffer;
	static List<ShaderGraph::Connection> copy_connections_buffer;

	void _clear_copy_buffer();
	void _copy_nodes(bool in_cut);
	void _paste_nodes(bool in_use_custom_position = false, const Vector2 &in_custom_position = Vector2());

	Vector<Ref<VisualShaderNodePlugin>> plugins;
	Ref<VisualShaderGraphPlugin> graph_plugin;

	void _type_selected(int in_id_arg);
	void _custom_mode_toggled(bool in_enabled);

	void _input_select_item(Ref<VisualShaderNodeInput> in_input, const String &in_name_arg);
	void _parameter_ref_select_item(Ref<VisualShaderNodeParameterRef> in_parameter_ref, const String &in_name_arg);
	void _varying_select_item(Ref<VisualShaderNodeVarying> in_varying, const String &in_name_arg);

	void _float_constant_selected(int in_which);

	void _add_input_port(int in_node_arg, int in_port_arg, int in_port_type, const String &in_name_arg);
	void _remove_input_port(int in_node_arg, int in_port_arg);
	void _change_input_port_type(int in_type_arg, int in_node_arg, int in_port_arg);
	void _change_input_port_name(const String &in_text, Object *in_line_edit, int in_node_arg, int in_port_arg);

	void _add_output_port(int in_node_arg, int in_port_arg, int in_port_type, const String &in_name_arg);
	void _remove_output_port(int in_node_arg, int in_port_arg);
	void _change_output_port_type(int in_type_arg, int in_node_arg, int in_port_arg);
	void _change_output_port_name(const String &in_text, Object *in_line_edit, int in_node_arg, int in_port_arg);
	void _expand_output_port(int in_node_arg, int in_port_arg, bool in_expand);

	void _expression_focus_out(Object *in_code_edit, int in_node_arg);

	void _set_node_size(int in_type_arg, int in_node_arg, const Size2 &in_size_arg);
	void _node_resized(const Vector2 &in_new_size, int in_type_arg, int in_node_arg);

	void _preview_select_port(int in_node_arg, int in_port_arg);
	void _graph_gui_input(const Ref<InputEvent> &in_event);

	void _member_filter_changed(const String &in_text);
	void _member_selected();
	void _member_create();
	void _member_cancel();

	void _varying_create();
	void _varying_validate();
	void _varying_type_changed(int in_index);
	void _varying_mode_changed(int in_index);
	void _varying_name_changed(const String &in_name_arg);
	void _varying_deleted();
	void _varying_selected();
	void _varying_unselected();
	void _update_varying_tree();

	void _set_custom_node_option(int in_index, int in_node_arg, int in_op);

	Vector2 menu_point;
	void _node_menu_id_pressed(int in_idx_arg);
	void _connection_menu_id_pressed(int in_idx_arg);

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	bool _is_available(int in_mode) const;

	bool _is_editing_group() const;
	Shader::Mode _get_validation_shader_mode() const;
	VisualShader::Type _get_validation_shader_type() const;
	bool _is_node_available_in_context(const Ref<VisualShaderNode> &in_node_arg) const;
	bool _is_add_option_available_in_context(const AddOption &in_option) const;

	void _update_parameters(bool in_update_refs);
	void _update_parameter_refs(HashSet<String> &in_names);
	void _update_varyings();

	void _update_options_menu_deferred();
	void _rebuild_shader_deferred();

	void _visibility_changed();

	void _get_current_mode_limits(int &out_begin_type, int &out_end_type) const;
	void _update_custom_script(const Ref<Script> &in_script);
	void _script_created(const Ref<Script> &in_script);
	void _resource_saved(const Ref<Resource> &in_resource);
	void _save_nested_groups();
	void _resource_removed(const Ref<Resource> &in_resource);
	void _resources_removed();

	void _param_property_changed(const String &in_property, const Variant &in_value, const String &in_field = "", bool in_changing = false);
	void _update_current_param();
	void _param_filter_changed(const String &in_text);
	void _param_selected();
	void _param_unselected();

	static ScriptEditorBase *create_editor(const Ref<Resource> &in_resource);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	virtual String get_doc_url_path() override { return "/tutorials/shaders/visual_shaders.html"; }

	virtual void set_edited_resource(const Ref<Resource> &in_shader) override;
	virtual void apply_code() override;
	virtual bool is_unsaved() override;
	virtual void validate_script() override;

	virtual void ensure_focus() override { graph->grab_focus(true); }

	void save_editor_layout();

	void set_current_shader_type(VisualShader::Type in_type_arg);
	VisualShader::Type get_current_shader_type() const;

	void add_plugin(const Ref<VisualShaderNodePlugin> &in_plugin);
	void remove_plugin(const Ref<VisualShaderNodePlugin> &in_plugin);

	VisualShaderGraphPlugin *get_graph_plugin() { return graph_plugin.ptr(); }

	void clear_custom_types();
	void add_custom_type(const String &in_name_arg, const String &in_type_arg, const Ref<Script> &in_script, const String &in_description, int in_return_icon_type, const String &in_category, bool in_highend);

	Dictionary get_custom_node_data(Ref<VisualShaderNodeCustom> &in_custom_node);
	void update_custom_type(const Ref<Resource> &in_resource);

	Ref<VisualShader> get_visual_shader() const { return visual_shader; }
	Ref<ShaderGraph> get_shader_graph() const { return edited_shader_graph; }

	static void register_editor();

	VisualShaderEditor();
	~VisualShaderEditor();
};

class VisualShaderNodePluginDefault : public VisualShaderNodePlugin {
	ORBLIT_CLASS(VisualShaderNodePluginDefault, VisualShaderNodePlugin);

public:
	virtual Control *create_editor(const Ref<Resource> &in_parent_resource, const Ref<VisualShaderNode> &in_node_arg) override;
};

class EditorPropertyVisualShaderMode : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyVisualShaderMode, EditorProperty);
	OptionButton *options = nullptr;

	void _option_selected(int in_which);

public:
	void setup(const Vector<String> &in_options);
	virtual void update_property() override;
	void set_option_button_clip(bool in_enable);
	EditorPropertyVisualShaderMode();
};

class EditorInspectorVisualShaderModePlugin : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorVisualShaderModePlugin, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};

class VisualShaderNodePortPreview : public Control {
	ORBLIT_CLASS(VisualShaderNodePortPreview, Control);
	TextureRect *checkerboard = nullptr;
	Ref<ShaderGraph> shader_graph;
	Ref<ShaderMaterial> preview_mat;
	int node = 0;
	int port = 0;
	bool is_valid = false;
	void _shader_changed(); //must regen
protected:
	void _notification(int in_what);

public:
	virtual Size2 get_minimum_size() const override;
	void setup(const Ref<ShaderGraph> &in_shader_graph, Ref<ShaderMaterial> &in_preview_material, bool in_has_transparency, int in_node_arg, int in_port_arg, bool in_is_valid);
};

class VisualShaderConversionPlugin : public EditorResourceConversionPlugin {
	ORBLIT_CLASS(VisualShaderConversionPlugin, EditorResourceConversionPlugin);

public:
	virtual String converts_to() const override;
	virtual bool handles(const Ref<Resource> &in_resource) const override;
	virtual Ref<Resource> convert(const Ref<Resource> &in_resource) const override;
};
