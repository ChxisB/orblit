/**************************************************************************/
/*  tile_data_inspector_plugin.h                                          */

#pragma once

#include "tile_data_editors.h"

#include "editor/inspector/editor_inspector.h"

// Edits the outline lists of a tile, such as the polygons of a physics layer, in one inspector row.
class EditorPropertyTilePolygon : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyTilePolygon, EditorProperty);

	GenericTilePolygonEditor *polygon_editor = nullptr;
	StringName count_property;
	String element_pattern;
	String base_type;

	void _add_focusable_children(Entity *in_node_arg);
	void _polygons_changed();
	void _emit_navigation_polygon();
	void _emit_polygon_list();
	void _show_navigation_polygon();
	void _show_polygon_list();

public:
	virtual void update_property() override;
	void setup_single_mode(const StringName &in_property, const String &in_base_type);
	void setup_multiple_mode(const StringName &in_property, const StringName &in_count_property, const String &in_element_pattern, const String &in_base_type);
	EditorPropertyTilePolygon();
};

// Gives the layer properties of a tile their own editors.
class EditorInspectorPluginTileData : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginTileData, EditorInspectorPlugin);

	struct PolygonListSpec;

	bool _parse_polygon_list(Object *in_object, const String &in_path, int in_layer, const PolygonListSpec &in_spec);
	bool _parse_navigation_layer(const String &in_path, const Vector<String> &in_parts);
	bool _parse_custom_data(Object *in_object, Variant::Type in_type_arg, const String &in_path);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};
