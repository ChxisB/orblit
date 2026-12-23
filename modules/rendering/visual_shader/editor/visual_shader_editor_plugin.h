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

// Widgets and resources that the editor holds by pointer, so no definition is needed here.
class Button;
class MenuButton;
class OptionButton;
class ItemList;
class TextureButton;
class Tree;
class TreeItem;
class LineEdit;
class FilterLineEdit;
class RichTextLabel;
class CodeEdit;
class CodeHighlighter;
class PopupPanel;
class ColorPicker;
class HFlowContainer;
class HSplitContainer;
class GraphElement;
class GraphFrame;
class CurveEditor;
class ConfigFile;
class Environment;
class ShaderMaterial;

class MaterialEditor;
class VisualShaderEditor;

// Lets a script or module supply the widget that edits one kind of node.
class VisualShaderNodePlugin : public RefCounted {
	ORBLIT_CLASS(VisualShaderNodePlugin, RefCounted);

protected:
	VisualShaderEditor *vseditor = nullptr;

	static void register_members();

	ORBLIT_VIRTUAL2RC(Object *, _create_editor, Ref<Resource>, Ref<VisualShaderNode>)

public:
	virtual Control *create_editor(const Ref<Resource> &in_parent_resource, const Ref<VisualShaderNode> &in_node_arg);
	void set_editor(VisualShaderEditor *in_editor_arg);
};

class VSGraphNode : public GraphNode {
	ORBLIT_CLASS(VSGraphNode, GraphNode);

protected:
	virtual void draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color) override;
	void _draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color, const Color &in_rim_color);
};

class VSRerouteNode : public VSGraphNode {
	ORBLIT_CLASS(VSRerouteNode, GraphNode);

	float icon_opacity = 0.0;
	const float FADE_ANIMATION_LENGTH_SEC = 0.3;

protected:
	virtual void draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color) override;
	void _notification(int in_what);

public:
	VSRerouteNode();

	void _on_mouse_entered();
	void _on_mouse_exited();
	void set_icon_opacity(float in_opacity);

private:
	void _fade_icon(float in_from, float in_to);
};

// Builds and updates the GraphNode widgets that show a shader graph.
class VisualShaderGraphPlugin : public RefCounted {
	ORBLIT_CLASS(VisualShaderGraphPlugin, RefCounted);

private:
	// A button that edits the default value of an unconnected input.
	struct InputPort {
		Button *default_input_button = nullptr;
	};

	// An output port with the button that shows its preview.
	// Aggregate initialized, so the order of the fields is part of the contract.
	struct Port {
		VisualShaderNode::PortType type = VisualShaderNode::PORT_TYPE_SCALAR;
		TextureButton *preview_button = nullptr;
	};

	// Everything that the plugin knows about the widget of one node.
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

	struct Expansion;
	struct NodeBuild;
	struct PortRow;

	VisualShaderEditor *editor = nullptr;
	List<ShaderGraph::Connection> connections;
	HashMap<int, Link> links;
	Color vector_expanded_color[4];
	Ref<VisualShader> visual_shader;

	// Uses MSDF fonts on the GraphNodes, which reduces aliasing at high zoom levels.
	Ref<Theme> vs_msdf_fonts_theme;

	void _add_curve_editors(NodeBuild &io_build);
	void _add_custom_widgets(NodeBuild &io_build);
	void _add_dropdown_properties(NodeBuild &io_build);
	void _add_editable_input(const NodeBuild &in_build, const PortRow &in_port);
	void _add_editable_output(const NodeBuild &in_build, const PortRow &in_port);
	void _add_expression_editor(const NodeBuild &in_build);
	void _add_expression_port_buttons(const NodeBuild &in_build);
	void _add_group_ports_button(const NodeBuild &in_build);
	void _add_group_titlebar(const NodeBuild &in_build, VSGraphNode *in_graph_node);
	void _add_node_footer(const NodeBuild &in_build);
	void _add_node_header(NodeBuild &io_build);
	void _add_parameter_name_editor(NodeBuild &io_build, const Ref<VisualShaderNodeParameter> &in_parameter);
	void _add_port_rows(NodeBuild &io_build);
	void _add_row_content(NodeBuild &io_build, PortRow &io_port);
	void _add_row_toggles(const NodeBuild &in_build, const PortRow &in_port, const Expansion &in_expansion);
	void _assign_slots(NodeBuild &io_build, const PortRow &in_port, Expansion &io_expansion);
	void _create_element(NodeBuild &io_build);
	PortRow _describe_port_row(const NodeBuild &in_build, int in_out_index, int in_in_index, Expansion &io_expansion) const;
	void _fill_frame(const NodeBuild &in_build, bool in_update_frames);
	Label *_new_port_label(const String &in_text) const;
	Button *_new_remove_port_button(const String &in_port_name) const;
	void _place_element(NodeBuild &io_build, bool in_just_update);
	void _prepare_row(const NodeBuild &in_build, PortRow &io_port);

protected:
	static void register_members();

public:
	VisualShaderGraphPlugin();

	static Vector<Color> get_connection_type_colors();

	// Registration of the widgets that belong to a node.
	void clear_links();
	void register_curve_editor(int in_node_id, int in_index, CurveEditor *in_curve_editor);
	void register_default_input_button(int in_node_id, int in_port_id, Button *in_button);
	void register_expression_edit(int in_node_id, CodeEdit *in_expression_edit);
	void register_link(VisualShader::Type in_type_arg, int in_id_arg, VisualShaderNode *in_visual_node, GraphElement *in_graph_element);
	void register_output_port(int in_id_arg, int in_port_arg, VisualShaderNode::PortType in_port_type, TextureButton *in_button);
	void register_parameter_name(int in_id_arg, LineEdit *in_parameter_name);
	void register_shader(VisualShader *in_visual_shader);
	void set_editor(VisualShaderEditor *in_editor_arg);
	void set_shader_type(VisualShader::Type in_type_arg);

	// Nodes and links.
	void add_node(VisualShader::Type in_type_arg, int in_id_arg, bool in_just_update, bool in_update_frames);
	void connect_nodes(VisualShader::Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	void disconnect_nodes(VisualShader::Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	void refresh_node_ports(VisualShader::Type in_type_arg, int in_node_arg);
	void remove_node(VisualShader::Type in_type_arg, int in_id_arg, bool in_just_update);
	void set_connections(const List<ShaderGraph::Connection> &in_connections);
	void set_node_position(VisualShader::Type in_type_arg, int in_id_arg, const Vector2 &in_position);
	void update_node(VisualShader::Type in_type_arg, int in_id_arg);
	void update_node_deferred(VisualShader::Type in_type_arg, int in_node_id);
	void update_reroute_nodes();
	void update_theme();

	// Frames.
	void attach_node_to_frame(VisualShader::Type in_type_arg, int in_node_id, int in_frame_id);
	void detach_node_from_frame(VisualShader::Type in_type_arg, int in_node_id);
	void set_frame_autoshrink_enabled(VisualShader::Type in_type_arg, int in_node_id, bool in_enable);
	void set_frame_color(VisualShader::Type in_type_arg, int in_node_id, const Color &in_color);
	void set_frame_color_enabled(VisualShader::Type in_type_arg, int in_node_id, bool in_enable);
	void update_frames(VisualShader::Type in_type_arg, int in_node_arg);

	// Values shown inside a node.
	int get_constant_index(float in_constant) const;
	Ref<Script> get_node_script(int in_node_id) const;
	bool is_preview_visible(int in_id_arg) const;
	void set_expression(VisualShader::Type in_type_arg, int in_node_id, const String &in_expression);
	void set_input_port_default_value(VisualShader::Type in_type_arg, int in_node_id, int in_port_id, const Variant &in_value);
	void set_parameter_name(VisualShader::Type in_type_arg, int in_node_id, const String &in_name_arg);
	void show_port_preview(VisualShader::Type in_type_arg, int in_node_id, int in_port_id, bool in_is_valid);
	void update_curve(int in_node_id);
	void update_curve_xyz(int in_node_id);
	void update_parameter_refs();
};

// Carries one value to an inspector property editor.
class VisualShaderEditedProperty : public RefCounted {
	ORBLIT_CLASS(VisualShaderEditedProperty, RefCounted);

	Variant edited_property;

protected:
	static void register_members();

public:
	Variant get_edited_property() const;
	void set_edited_property(const Variant &in_variant);
};

// Edits the input or output ports of a group.
class VisualShaderGroupPortsDialog : public AcceptDialog {
	ORBLIT_CLASS(VisualShaderGroupPortsDialog, AcceptDialog);

	VisualShaderEditor *vs_editor = nullptr;
	VisualShaderGroup *group = nullptr;
	bool edit_inputs = false; // Whether the dialog lists input or output ports.

	Button *add_port_btn = nullptr;
	Button *move_down_btn = nullptr;
	Button *move_up_btn = nullptr;
	Button *remove_port_btn = nullptr;
	LineEdit *name_edit = nullptr;
	OptionButton *port_type_optbtn = nullptr;
	ItemList *port_item_list = nullptr;

	void _add_port();
	void _commit_port_name();
	int _get_port_count() const;
	String _get_port_name(int in_idx_arg) const;
	VisualShaderNode::PortType _get_port_type(int in_idx_arg) const;
	int _get_selected_port() const;
	void _move_port(int in_from, int in_to);
	void _move_selected_port(int in_offset_arg);
	void _on_port_type_changed(int in_idx_arg);
	void _remove_port();
	void _update_dialog_for_port(int in_idx_arg);
	// Fills the list from the group and selects one item. A negative index selects nothing.
	void _update_port_list(int in_selected_idx);

protected:
	void _notification(int in_what);
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

public:
	VisualShaderGroupPortsDialog();

	void set_dialog_mode(bool in_edit_inputs);
	void set_editor(VisualShaderEditor *in_editor_arg);
	void set_group(VisualShaderGroup *in_group_arg);
};

class VisualShaderEditor : public ScriptEditorBase {
	ORBLIT_CLASS(VisualShaderEditor, ScriptEditorBase);
	friend class EditorPropertyVisualShaderMode;
	friend class VisualShaderNodePluginDefaultEditor;
	friend class VisualShaderGroupPortsDialog;
	friend class VisualShaderGraphPlugin;

	// Bit flags. The editor mode says which family of shader stages is shown.
	enum ShaderModeFlags {
		MODE_FLAGS_SPATIAL_CANVASITEM = 1 << 0,
		MODE_FLAGS_SKY = 1 << 1,
		MODE_FLAGS_PARTICLES = 1 << 2,
		MODE_FLAGS_FOG = 1 << 3,
		MODE_FLAGS_TEXTURE_BLIT = 1 << 4,
	};

	enum TypeFlags {
		TYPE_FLAGS_VERTEX = 1 << 0,
		TYPE_FLAGS_FRAGMENT = 1 << 1,
		TYPE_FLAGS_LIGHT = 1 << 2,
	};

	enum ParticlesTypeFlags {
		TYPE_FLAGS_EMIT = 1 << 0,
		TYPE_FLAGS_PROCESS = 1 << 1,
		TYPE_FLAGS_COLLIDE = 1 << 2,
		TYPE_FLAGS_EMIT_CUSTOM = 1 << 3,
		TYPE_FLAGS_PROCESS_CUSTOM = 1 << 4,
	};

	enum SkyTypeFlags { TYPE_FLAGS_SKY = 1 << 0 };
	enum FogTypeFlags { TYPE_FLAGS_FOG = 1 << 0 };
	enum TextureBlitTypeFlags { TYPE_FLAGS_BLIT = 1 << 0 };

	// Ids of menu entries. The popup menus identify an entry by this number.
	enum ToolsMenuOptions {
		EXPAND_ALL,
		COLLAPSE_ALL,
	};

	enum PreviewToolsMenuOptions {
		PASTE_PARAMS_TO_MATERIAL,
		COPY_PARAMS_FROM_MATERIAL,
	};

	enum class NodeMenuOptions {
		ADD,
		DELETE_, // Conflict with WinAPI.
		MAKE_GROUP,
		DUPLICATE,
		PASTE,
		COPY,
		CUT,
		CLEAR_COPY_BUFFER,
		FLOAT_CONSTANTS,
		CONVERT_PARAMETERS_TO_CONSTANTS,
		CONVERT_CONSTANTS_TO_PARAMETERS,
		UNLINK_FROM_PARENT_FRAME,
		SET_FRAME_TITLE,
		SET_FRAME_COLOR,
		ENABLE_FRAME_COLOR,
		ENABLE_FRAME_AUTOSHRINK,
		SEPARATOR2, // Separators carry an id too, but nothing handles it.
		SEPARATOR3,
	};

	enum class ConnectionMenuOptions {
		INSERT_NEW_NODE,
		INSERT_NEW_REROUTE,
		DISCONNECT,
		MAKE_GROUP,
	};

	// The menu lists the entries in this order, and the code also uses the id as the index of the entry.
	enum class VaryingMenuOptions {
		ADD,
		REMOVE,
	};

	// One entry of the node catalog.
	struct AddOption {
		String name;
		String type;
		String description;
		String category;
		Ref<Script> script;
		Vector<Variant> ops;
		int func = 0;
		int mode = 0;
		int return_type = 0;
		bool is_native = false;
		bool is_custom = false;
		bool highend = false;
		mutable int temp_idx = 0; // Scratch slot of the code that fills the tree.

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
			// Deeper categories come first. Equal depths follow the natural order of the full path.
			const bool deeper = a.category.count("/") > b.category.count("/");
			return deeper || (a.category + "/" + a.name).naturalnocasecmp_to(b.category + "/" + b.name) < 0;
		}
	};

	// One node in the copy buffer. The extra text fields carry what the node itself does not store.
	struct CopyItem {
		int id;
		bool disabled = false;
		Ref<VisualShaderNode> node;
		Vector2 size;
		Vector2 position;
		String expression;
		String group_outputs;
		String group_inputs;
	};

	// A node move that waits for the end of the drag to become one undo step.
	struct DragOp {
		VisualShader::Type type = VisualShader::Type::TYPE_MAX;
		int node = 0;
		Vector2 from;
		Vector2 to;
	};

	struct GraphSelection;
	struct NewNodeInfo;

	// The edited resource.
	Ref<ShaderGraph> edited_shader_graph;
	Ref<VisualShader> visual_shader; // Null when only a VisualShaderGroup is edited.
	Ref<VisualShaderGroup> visual_shader_group; // Null when a VisualShader is edited.
	List<Ref<VisualShaderGroup>> group_edit_stack;
	VisualShader::Type current_type = VisualShader::Type::TYPE_VERTEX; // The stage that is shown.
	int mode = MODE_FLAGS_SPATIAL_CANVASITEM;
	Ref<ConfigFile> vs_editor_cache; // Offsets and zoom levels of every VisualShader that was edited.
	bool shader_fully_loaded = false;
	bool theme_dirty = false;
	float cached_theme_base_scale = 1.0f;

	// Scripts and rebuild flags.
	bool pending_custom_scripts_to_delete = false;
	List<Ref<Script>> custom_scripts_to_delete;
	bool _block_rebuild_shader = false;
	bool _block_update_options_menu = false;

	// The graph view and the toolbar above it.
	GraphEdit *graph = nullptr;
	Timer *panning_debounce_timer = nullptr;
	HFlowContainer *toolbar_hflow = nullptr;
	Button *add_node = nullptr;
	Button *exit_group_button = nullptr;
	Button *site_search = nullptr;
	Label *info_label = nullptr;
	Label *highend_label = nullptr;
	MenuButton *tools = nullptr;
	MenuButton *varying_button = nullptr;
	OptionButton *edit_type = nullptr;
	OptionButton *edit_type_fog = nullptr;
	OptionButton *edit_type_particles = nullptr;
	OptionButton *edit_type_sky = nullptr;
	OptionButton *edit_type_standard = nullptr;
	OptionButton *edit_type_texture_blit = nullptr;
	PopupMenu *constants_submenu = nullptr;
	PopupMenu *connection_popup_menu = nullptr;
	PopupMenu *popup_menu = nullptr;
	bool custom_mode_enabled = false;
	CheckBox *custom_mode_box = nullptr;

	// The generated code window.
	Button *code_preview_button = nullptr;
	VBoxContainer *code_preview_vbox = nullptr;
	AcceptDialog *code_preview_window = nullptr;
	CodeEdit *preview_text = nullptr;
	Ref<CodeHighlighter> syntax_highlighter = nullptr;
	Label *error_label = nullptr;
	PanelContainer *error_panel = nullptr;
	bool code_preview_first = true;
	bool code_preview_showed = false;
	bool pending_update_preview = false;
	bool shader_error = false;

	// The material preview and its parameter list.
	Ref<ShaderMaterial> preview_material;
	Ref<Environment> preview_environment;
	MaterialEditor *material_editor = nullptr;
	Button *shader_preview_button = nullptr;
	VBoxContainer *shader_preview_vbox = nullptr;
	bool shader_preview_showed = true;
	LineEdit *param_filter = nullptr;
	String param_filter_name;
	MenuButton *preview_tools = nullptr;
	VBoxContainer *param_vbox2 = nullptr;
	VBoxContainer *param_vbox = nullptr;
	Tree *parameters = nullptr;
	HashMap<String, PropertyInfo> parameter_props;
	String selected_param_id;
	EditorProperty *current_prop = nullptr;

	// Default value editor of an input port.
	PopupPanel *property_editor_popup = nullptr;
	EditorProperty *property_editor = nullptr;
	Ref<VisualShaderEditedProperty> edited_property_holder;
	int editing_node = -1;
	int editing_port = -1;
	int last_to_node = -1;
	int last_to_port = -1;

	// The dialog that adds nodes.
	ConfirmationDialog *members_dialog = nullptr;
	RichTextLabel *node_desc = nullptr;
	FilterLineEdit *node_filter = nullptr;
	AcceptDialog *alert = nullptr;
	Tree *members = nullptr;
	VisualShaderNode::PortType members_input_port_type = VisualShaderNode::PORT_TYPE_MAX;
	VisualShaderNode::PortType members_output_port_type = VisualShaderNode::PORT_TYPE_MAX;
	Point2 saved_node_pos;
	bool saved_node_pos_dirty = false;
	Vector2 menu_point;

	// The dialogs that add and remove varyings.
	ConfirmationDialog *add_varying_dialog = nullptr;
	ConfirmationDialog *remove_varying_dialog = nullptr;
	LineEdit *varying_name = nullptr;
	Label *varying_error_label = nullptr;
	OptionButton *varying_mode = nullptr;
	OptionButton *varying_type = nullptr;
	Tree *varyings = nullptr;

	// The popups that edit a frame.
	PopupPanel *frame_tint_color_pick_popup = nullptr;
	ColorPicker *frame_tint_color_picker = nullptr;
	PopupPanel *frame_title_change_popup = nullptr;
	LineEdit *frame_title_change_edit = nullptr;
	int selected_frame = -1;

	// Selection state of the node menus and drags.
	Ref<GraphEdit::Connection> clicked_connection;
	bool connection_node_insert_requested = false;
	int from_node = -1;
	int from_slot = -1;
	int to_node = -1;
	int to_slot = -1;
	HashSet<int> selected_constants;
	HashSet<int> selected_parameters;
	int selected_float_constant = -1;
	Vector<int> nodes_link_to_frame_buffer; // Nodes asked to join a frame. A drag then makes one undo step.
	int frame_node_id_to_link_to = -1;
	List<DragOp> drag_buffer;
	bool drag_dirty = false;

	// The group ports dialog.
	VisualShaderGroupPortsDialog *group_ports_dialog = nullptr;

	// The node catalog and the plugins that edit nodes.
	Vector<AddOption> add_options;
	int cubemap_node_option_idx;
	int curve_node_option_idx;
	int curve_xyz_node_option_idx;
	int custom_node_option_idx;
	int mesh_emitter_option_idx;
	int texture2d_array_node_option_idx;
	int texture2d_node_option_idx;
	int texture3d_node_option_idx;
	List<String> keyword_list;
	List<VisualShaderNodeParameterRef> uniform_refs;
	Vector<Ref<VisualShaderNodePlugin>> plugins;
	Ref<VisualShaderGraphPlugin> graph_plugin;

	// Shared between editors, so a copy in one shader pastes into another.
	static List<CopyItem> copy_items_buffer;
	static List<ShaderGraph::Connection> copy_connections_buffer;
	static Vector2 selection_center;

	// Resource, stage and cache.
	String _get_cache_id_string() const;
	String _get_cache_key(const String &in_prop_name) const;
	void _get_current_mode_limits(int &out_begin_type, int &out_end_type) const;
	int _get_default_shader_type() const;
	void _restore_editor_state();
	void _restore_graph_context(int in_shader_type, TypedArray<VisualShaderGroup> in_group_stack);
	void _select_shader_type(VisualShader::Type in_type_arg);
	void _set_mode(int in_which);
	void _vs_create_action(const String &in_name_arg, UndoRedo::MergeMode in_merge_mode = UndoRedo::MERGE_DISABLE);

	// Scripts, saving and removal of resources.
	void _gather_native_node_data(Dictionary &io_found);
	void _gather_script_node_data(Dictionary &io_found);
	void _rebuild_shader_deferred();
	void _refresh_copied_item_flags();
	void _resource_removed(const Ref<Resource> &in_resource);
	void _resource_saved(const Ref<Resource> &in_resource);
	void _resources_removed();
	void _save_nested_groups();
	void _script_created(const Ref<Script> &in_script);
	void _update_custom_script(const Ref<Script> &in_script);
	void _update_options_menu_deferred();

	// What may be added in the current context.
	bool _is_add_option_available_in_context(const AddOption &in_option) const;
	bool _is_available(int in_mode) const;
	bool _is_editing_group() const;
	bool _is_node_available_in_context(const Ref<VisualShaderNode> &in_node_arg) const;
	Shader::Mode _get_validation_shader_mode() const;
	VisualShader::Type _get_validation_shader_type() const;
	void _update_available_nodes();
	void _update_options_menu();

	// Building the editor.
	void _build_code_preview();
	void _build_context_menus();
	void _build_frame_popups();
	void _build_graph(HSplitContainer *in_main_box);
	void _build_members_dialog();
	void _build_node_catalogue();
	void _build_preview_pane(HSplitContainer *in_main_box);
	void _build_support_objects();
	void _build_toolbar();
	void _build_toolbar_buttons();
	void _build_type_selectors();
	void _build_varying_dialogs();

	// Filling the node catalog.
	void _catalogue_color();
	void _catalogue_common();
	void _catalogue_conditional();
	void _catalogue_inputs();
	void _catalogue_particles();
	void _catalogue_row(const AddOption &in_option);
	void _catalogue_scalar();
	void _catalogue_sdf();
	void _catalogue_special();
	void _catalogue_textures();
	void _catalogue_transform();
	void _catalogue_utility();
	void _catalogue_vector();

	// The add node dialog.
	void _member_cancel();
	void _member_create();
	void _member_filter_changed(const String &in_text);
	TreeItem *_member_folder(TreeItem *in_root, const String &in_path, HashMap<String, TreeItem *> &io_folders, bool in_collapsed);
	void _member_selected();
	void _set_member_categories_collapsed(bool in_collapsed);
	Vector<AddOption> _gather_listed_options(const String &in_filter);
	bool _option_fits_dragged_ports(const AddOption &in_option);
	int _preview_port_verdict(const AddOption &in_option, Ref<VisualShaderNode> &out_node);
	void _show_members_dialog(bool at_mouse_pos, VisualShaderNode::PortType in_input_port_type = VisualShaderNode::PORT_TYPE_MAX, VisualShaderNode::PortType in_output_port_type = VisualShaderNode::PORT_TYPE_MAX);
	void _tools_menu_option(int in_idx_arg);
	String _get_description(int in_idx_arg);

	// Adding nodes.
	void _add_node(int in_idx_arg, const Vector<Variant> &in_ops, const String &in_resource_path = "", int in_node_idx = -1);
	void _attach_edited_group(const Ref<VisualShaderNode> &in_vsnode);
	Ref<VisualShaderNode> _instantiate_option(const AddOption &in_option, const Vector<Variant> &in_ops);
	Ref<VisualShaderNode> _instantiate_stock_node(const AddOption &in_option, const Vector<Variant> &in_ops);
	Point2 _new_node_position() const;
	int _option_for_dropped_type(const String &in_type) const;
	void _pick_parameter_for_target(VisualShaderNodeParameterRef *in_parameter_ref);
	void _queue_connection(VisualShader::Type in_type, const ShaderGraph::Connection &in_link, bool in_connect);
	void _queue_link_from_existing(NewNodeInfo &io_node);
	void _queue_link_to_existing(NewNodeInfo &io_node);
	void _queue_node_insert(const NewNodeInfo &in_node, const Point2 &in_position);
	void _queue_post_add(const NewNodeInfo &in_node, const String &in_resource_path);
	void _setup_node(VisualShaderNode *in_node_arg, const Vector<Variant> &in_ops);

	// Choices made on a node.
	void _custom_mode_toggled(bool in_enabled);
	void _float_constant_selected(int in_which);
	void _input_select_item(Ref<VisualShaderNodeInput> in_input, const String &in_name_arg);
	void _parameter_ref_select_item(Ref<VisualShaderNodeParameterRef> in_parameter_ref, const String &in_name_arg);
	void _type_selected(int in_id_arg);
	void _varying_select_item(Ref<VisualShaderNodeVarying> in_varying, const String &in_name_arg);

	// Varyings.
	void _add_varying(const String &in_name_arg, VisualShader::VaryingMode in_mode, VisualShader::VaryingType in_type_arg);
	void _remove_varying(const String &in_name_arg);
	void _show_add_varying_dialog();
	void _show_remove_varying_dialog();
	void _update_varying_tree();
	void _update_varyings();
	void _varying_create();
	void _varying_deleted();
	void _varying_menu_id_pressed(int in_idx_arg);
	void _varying_mode_changed(int in_index);
	void _varying_name_changed(const String &in_name_arg);
	void _varying_selected();
	void _varying_type_changed(int in_index);
	void _varying_unselected();
	void _varying_validate();

	// Groups.
	void _edit_group_in_graph(int in_idx_arg);
	void _edit_group_ports_pressed(int in_group_input_node_id, Button *in_button);
	void _exit_group();
	void _make_group_from_selection();
	void _update_group_related_nodes();

	// Parameters and the graph view.
	void _apply_panning_settings();
	void _draw_color_over_button(Object *in_obj, Color in_color);
	void _update_graph();
	void _update_parameter_refs(HashSet<String> &in_names);
	void _update_parameters(bool in_update_refs);

	// The code preview and the material preview.
	void _clear_preview_param();
	void _get_next_nodes_recursively(VisualShader::Type in_type_arg, int in_node_id, LocalVector<int> &out_nodes) const;
	void _param_filter_changed(const String &in_text);
	void _param_property_changed(const String &in_property, const Variant &in_value, const String &in_field = "", bool in_changing = false);
	void _param_selected();
	void _param_unselected();
	void _preview_close_requested();
	void _preview_tools_menu_option(int in_idx_arg);
	void _show_preview_text();
	void _show_shader_preview();
	void _update_current_param();
	void _update_next_previews(int in_node_id);
	void _update_preview();
	void _update_preview_parameter_list();
	bool _update_preview_parameter_tree();
	void _apply_code_preview_theme();
	void _visibility_changed();

	// Ports and sizes of a node.
	void _add_input_port(int in_node_arg, int in_port_arg, int in_port_type, const String &in_name_arg);
	void _add_output_port(int in_node_arg, int in_port_arg, int in_port_type, const String &in_name_arg);
	void _change_input_port_name(const String &in_text, Object *in_line_edit, int in_node_arg, int in_port_arg);
	void _change_input_port_type(int in_type_arg, int in_node_arg, int in_port_arg);
	void _change_output_port_name(const String &in_text, Object *in_line_edit, int in_node_arg, int in_port_arg);
	void _change_output_port_type(int in_type_arg, int in_node_arg, int in_port_arg);
	void _edit_port_default_input(Object *in_button, int in_node_arg, int in_port_arg);
	void _expand_output_port(int in_node_arg, int in_port_arg, bool in_expand);
	void _expression_focus_out(Object *in_code_edit, int in_node_arg);
	void _node_resized(const Vector2 &in_new_size, int in_type_arg, int in_node_arg);
	void _parameter_line_edit_changed(const String &in_text, int in_node_id);
	void _parameter_line_edit_focus_out(Object *in_line_edit, int in_node_id);
	void _port_edited(const StringName &in_property, const Variant &in_value, const String &in_field, bool in_changing);
	void _port_name_focus_out(Object *in_line_edit, int in_node_id, int in_port_id, bool in_output);
	void _preview_select_port(int in_node_arg, int in_port_arg);
	void _remove_input_port(int in_node_arg, int in_port_arg);
	void _remove_output_port(int in_node_arg, int in_port_arg);
	void _rename_group_base_port(const String &in_text, Object *in_line_edit, int in_node_id, int in_port_id, bool in_output);
	void _set_custom_node_option(int in_index, int in_node_arg, int in_op);
	void _set_node_size(int in_type_arg, int in_node_arg, const Size2 &in_size_arg);

	// Frames.
	void _detach_nodes_from_frame(int in_type_arg, const List<int> &in_nodes);
	void _detach_nodes_from_frame_request();
	void _frame_autoshrink_enabled_changed(int in_node_id);
	void _frame_color_changed(const Color &in_color);
	void _frame_color_confirm();
	void _frame_color_enabled_changed(int in_node_id);
	void _frame_color_popup_hide();
	void _frame_color_popup_show(const Point2 &in_position, int in_node_id);
	void _frame_rect_changed(const GraphFrame *in_frame_arg, const Rect2 &in_new_rect);
	void _frame_title_popup_focus_out();
	void _frame_title_popup_hide();
	void _frame_title_popup_show(const Point2 &in_position, int in_node_id);
	void _frame_title_text_changed(const String &in_new_text);
	void _frame_title_text_submitted(const String &in_new_text);
	void _nodes_linked_to_frame_request(const TypedArray<StringName> &in_nodes, const StringName &in_frame_arg);

	// Links, drags and deletions in the graph.
	bool _check_node_drop_on_connection(const Vector2 &in_position, Ref<GraphEdit::Connection> *out_closest_connection, int *out_from_port = nullptr, int *out_to_port = nullptr);
	void _connection_drag_ended();
	void _connection_from_empty(const String &in_to, int in_to_slot, const Vector2 &in_release_position);
	void _connection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index);
	void _connection_to_empty(const String &in_from, int in_from_slot, const Vector2 &in_release_position);
	void _delete_node_request(int in_type_arg, int in_node_arg);
	void _delete_nodes(int in_type_arg, const LocalVector<int> &in_nodes);
	void _delete_nodes_request(const TypedArray<StringName> &in_nodes);
	void _disconnection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index);
	void _graph_gui_input(const Ref<InputEvent> &in_event);
	void _handle_node_drop_on_connection();
	void _highlight_drop_connection();
	void _node_changed(int in_id_arg);
	void _node_dragged(const Vector2 &in_from, const Vector2 &in_to, int in_node_arg);
	void _node_selected(Object *in_node_arg);
	void _nodes_dragged();
	void _scroll_offset_changed(const Vector2 &in_scroll);

	// Menus on nodes and links.
	void _add_conversion_items();
	void _add_frame_items(const Ref<VisualShaderNode> &in_frame_node);
	void _collect_graph_selection(GraphSelection &out_selection);
	void _connection_menu_id_pressed(int in_idx_arg);
	void _convert_constants_to_parameters(bool in_vice_versa);
	void _node_menu_id_pressed(int in_idx_arg);
	void _popup_node_menu(const GraphSelection &in_selection, const Point2 &in_screen_position);
	void _replace_node(VisualShader::Type in_type_id, int in_node_id, const StringName &in_from, const StringName &in_to);
	void _update_constant(VisualShader::Type in_type_id, int in_node_id, const Variant &in_var_arg, int in_preview_port);
	void _update_parameter(VisualShader::Type in_type_id, int in_node_id, const Variant &in_var_arg, int in_preview_port);

	// Copy, paste and duplicate.
	void _clear_copy_buffer();
	Ref<VisualShaderNode> _clone_for_paste(const CopyItem &in_item, EditorUndoRedoManager *in_history);
	void _copy_nodes(bool in_cut);
	void _dup_copy_nodes(int in_type_arg, List<CopyItem> &out_nodes, List<ShaderGraph::Connection> &out_connections);
	void _dup_paste_nodes(int in_type_arg, List<CopyItem> &out_items, const List<ShaderGraph::Connection> &in_connections, const Vector2 &in_offset_arg, bool in_duplicate);
	void _duplicate_nodes();
	bool _is_node_disallowed_in_context(const Ref<VisualShaderNode> &in_node_arg) const;
	void _paste_nodes(bool in_use_custom_position = false, const Vector2 &in_custom_position = Vector2());

	// Drag and drop from the dialog onto the graph.
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);

	static ScriptEditorBase *create_editor(const Ref<Resource> &in_resource);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	VisualShaderEditor();
	~VisualShaderEditor();

	virtual void apply_code() override;
	virtual void ensure_focus() override { graph->grab_focus(true); }
	virtual String get_doc_url_path() override { return "/tutorials/shaders/visual_shaders.html"; }
	virtual bool is_unsaved() override;
	virtual void set_edited_resource(const Ref<Resource> &in_shader) override;
	virtual void validate_script() override;

	void save_editor_layout();
	void set_current_shader_type(VisualShader::Type in_type_arg);
	VisualShader::Type get_current_shader_type() const;

	void add_plugin(const Ref<VisualShaderNodePlugin> &in_plugin);
	void remove_plugin(const Ref<VisualShaderNodePlugin> &in_plugin);

	void add_custom_type(const String &in_name_arg, const String &in_type_arg, const Ref<Script> &in_script, const String &in_description, int in_return_icon_type, const String &in_category, bool in_highend);
	void clear_custom_types();
	Dictionary get_custom_node_data(Ref<VisualShaderNodeCustom> &in_custom_node);

	VisualShaderGraphPlugin *get_graph_plugin() { return graph_plugin.ptr(); }
	Ref<ShaderGraph> get_shader_graph() const { return edited_shader_graph; }
	Ref<VisualShader> get_visual_shader() const { return visual_shader; }

	static void register_editor();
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
	EditorPropertyVisualShaderMode();

	void set_option_button_clip(bool in_enable);
	void setup(const Vector<String> &in_options);
	virtual void update_property() override;
};

class EditorInspectorVisualShaderModePlugin : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorVisualShaderModePlugin, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};

// Draws the preview of one output port inside its node.
class VisualShaderNodePortPreview : public Control {
	ORBLIT_CLASS(VisualShaderNodePortPreview, Control);

	TextureRect *checkerboard = nullptr;
	Ref<ShaderMaterial> preview_mat;
	Ref<ShaderGraph> shader_graph;
	int node = 0;
	int port = 0;
	bool is_valid = false;

	void _shader_changed(); // Regenerates the shader.

protected:
	void _notification(int in_what);

public:
	virtual Size2 get_minimum_size() const override;
	void setup(const Ref<ShaderGraph> &in_shader_graph, Ref<ShaderMaterial> &in_preview_material, bool in_has_transparency, int in_node_arg, int in_port_arg, bool in_is_valid);
};

class VisualShaderConversionPlugin : public EditorResourceConversionPlugin {
	ORBLIT_CLASS(VisualShaderConversionPlugin, EditorResourceConversionPlugin);

public:
	virtual Ref<Resource> convert(const Ref<Resource> &in_resource) const override;
	virtual String converts_to() const override;
	virtual bool handles(const Ref<Resource> &in_resource) const override;
};
