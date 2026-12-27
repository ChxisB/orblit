/**************************************************************************/
/*  shader_workbench.h                                                    */
/**************************************************************************/

#pragma once

#include "editor/shader/shader_looks.h"
#include "scene/ui/box_container.h"

class Button;
class DocumentEditorContainer;
class EditorCard;
class EditorEmptyState;
class Label;
class Shader;
class ShaderMaterial;
class ShaderPreviewViewport;
class SubViewportContainer;

// The Shader Editor's panel. A gallery of looks to start from, then a picture and sliders
// beside the code.
class ShaderWorkbench final : public VBoxContainer {
	ORBLIT_CLASS(ShaderWorkbench, VBoxContainer);

	DocumentEditorContainer *container = nullptr;
	Label *title = nullptr;
	Label *shown_on = nullptr;
	Button *ball = nullptr;
	Button *open = nullptr;
	Button *back = nullptr;
	EditorEmptyState *gallery = nullptr;
	ShaderPreviewViewport *looks[ShaderLooks::COUNT] = {};
	HBoxContainer *editing = nullptr;
	SubViewportContainer *frame = nullptr;
	ShaderPreviewViewport *preview = nullptr;
	EditorCard *settings = nullptr;
	VBoxContainer *sliders = nullptr;

	Ref<Resource> shown; // what the code editor has up
	Ref<Shader> shader; // the same, when it is a shader written as text
	Ref<ShaderMaterial> material; // what the sliders change
	Ref<ShaderMaterial> scratch; // used when the selection does not wear the shader
	bool choosing = false; // the gallery is up over an open file

	void _build_header();
	void _build_gallery();
	void _build_editing();
	void _follow();
	void _show(const Ref<Resource> &in_resource);
	void _refresh();
	void _refresh_page();
	void _rebuild_settings();
	void _update_settings();
	void _set_choosing(bool in_choosing);
	void _use_look(int in_index);
	void _open_file();
	void _setting_changed(const StringName &in_property, const Variant &in_value, const StringName &in_field, bool in_changing);

protected:
	void _notification(int in_what);
	static void register_members() {}

public:
	explicit ShaderWorkbench(DocumentEditorContainer *in_container);
};
