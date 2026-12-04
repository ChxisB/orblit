/**************************************************************************/
/*  editor_resource_tooltip_plugins.cpp                                   */

#include "editor_resource_tooltip_plugins.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_rect.h"

void EditorResourceTooltipPlugin::_thumbnail_ready(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, ObjectID in_trect_id) {
	TextureRect *tr = ObjectRegistry::get_instance<TextureRect>(in_trect_id);
	if (tr) {
		tr->set_texture(in_preview);
	}
}

void EditorResourceTooltipPlugin::register_members() {
	ClassRegistry::bind_method(D_METHOD("request_thumbnail", "path", "control"), &EditorResourceTooltipPlugin::request_thumbnail);

	ORBLIT_VIRTUAL_BIND(_handles, "type");
	ORBLIT_VIRTUAL_BIND(_make_tooltip_for_path, "path", "metadata", "base");
}

VBoxContainer *EditorResourceTooltipPlugin::make_default_tooltip(const String &in_resource_path) {
	VBoxContainer *vb = heap_new(VBoxContainer);
	vb->add_theme_constant_override("separation", EditorNode::get_singleton()->get_gui_base()->get_theme_constant(CACHED_NAME("separation"), CACHED_NAME("Label")));

	{
		Label *label = heap_new(Label(in_resource_path.get_file()));
		label->set_theme_type_variation(CACHED_NAME("TooltipLabel"));
		vb->add_child(label);
	}

	ResourceUID::ID id = EditorFileSystem::get_singleton()->get_file_uid(in_resource_path);
	if (id != ResourceUID::INVALID_ID) {
		Label *label = heap_new(Label(ResourceUID::get_singleton()->id_to_text(id)));
		label->set_theme_type_variation(CACHED_NAME("TooltipLabel"));
		vb->add_child(label);
	}

	{
		Ref<FileAccess> f = FileAccess::open(in_resource_path, FileAccess::READ);
		if (f.is_valid()) {
			Label *label = heap_new(Label(vformat(TTR("Size: %s"), String::humanize_size(f->get_length()))));
			label->set_theme_type_variation(CACHED_NAME("TooltipLabel"));
			vb->add_child(label);
		} else {
			Label *label = heap_new(Label(TTR("Invalid file or broken link.")));
			label->set_theme_type_variation(CACHED_NAME("TooltipLabel"));
			label->add_theme_color_override(SCENE_NAME(font_color), EditorNode::get_singleton()->get_gui_base()->get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
			vb->add_child(label);
			return vb;
		}
	}

	if (ResourceLoader::exists(in_resource_path)) {
		String type = ResourceLoader::get_resource_type(in_resource_path);
		Label *label = heap_new(Label(vformat(TTR("Type: %s"), type)));
		label->set_theme_type_variation(CACHED_NAME("TooltipLabel"));
		vb->add_child(label);
	}

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	if (da->is_link(in_resource_path)) {
		Label *link = heap_new(Label(vformat(TTR("Link to: %s"), da->read_link(in_resource_path))));
		link->set_theme_type_variation(CACHED_NAME("TooltipLabel"));
		vb->add_child(link);
	}

	return vb;
}

void EditorResourceTooltipPlugin::request_thumbnail(const String &in_path, TextureRect *in_for_control) const {
	RETURN_IF_NULL(in_for_control);
	EditorResourcePreview::get_singleton()->queue_resource_preview(in_path, member_callable(const_cast<EditorResourceTooltipPlugin *>(this), &EditorResourceTooltipPlugin::_thumbnail_ready).bind(in_for_control->get_instance_id()));
}

bool EditorResourceTooltipPlugin::handles(const String &in_resource_type) const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_handles, in_resource_type, ret);
	return ret;
}

Control *EditorResourceTooltipPlugin::make_tooltip_for_path(const String &in_resource_path, const Dictionary &in_metadata, Control *in_base) const {
	Control *ret = nullptr;
	ORBLIT_VIRTUAL_CALL(_make_tooltip_for_path, in_resource_path, in_metadata, in_base, ret);
	return ret;
}

// EditorTextureTooltipPlugin

bool EditorTextureTooltipPlugin::handles(const String &in_resource_type) const {
	return ClassRegistry::is_parent_class(in_resource_type, "Texture2D") || ClassRegistry::is_parent_class(in_resource_type, "Image");
}

Control *EditorTextureTooltipPlugin::make_tooltip_for_path(const String &in_resource_path, const Dictionary &in_metadata, Control *in_base) const {
	HBoxContainer *hb = heap_new(HBoxContainer);
	VBoxContainer *vb = Object::cast_to<VBoxContainer>(in_base);
	ASSERT_IN_DEV_BUILD(vb);
	vb->set_alignment(BoxContainer::ALIGNMENT_CENTER);

	Vector2 dimensions = in_metadata.get("dimensions", Vector2());
	Label *label = heap_new(Label(vformat(TTR(U"Dimensions: %d × %d"), dimensions.x, dimensions.y)));
	label->set_theme_type_variation(CACHED_NAME("TooltipLabel"));
	vb->add_child(label);

	TextureRect *tr = heap_new(TextureRect);
	tr->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	hb->add_child(tr);
	request_thumbnail(in_resource_path, tr);

	hb->add_child(vb);
	hb->add_theme_constant_override(CACHED_NAME("separation"), 8 * EDSCALE);

	return hb;
}

// EditorAudioStreamTooltipPlugin

bool EditorAudioStreamTooltipPlugin::handles(const String &in_resource_type) const {
	return ClassRegistry::is_parent_class(in_resource_type, "AudioStream");
}

Control *EditorAudioStreamTooltipPlugin::make_tooltip_for_path(const String &in_resource_path, const Dictionary &in_metadata, Control *in_base) const {
	VBoxContainer *vb = Object::cast_to<VBoxContainer>(in_base);
	ASSERT_IN_DEV_BUILD(vb);

	Label *label = heap_new(Label);
	label->set_theme_type_variation(CACHED_NAME("TooltipLabel"));
	vb->add_child(label);

	double length = in_metadata.get("length", 0.0);
	if (length >= 60.0) {
		label->set_text(vformat(TTR("Length: %0dm %0ds"), int(length / 60.0), int(std::fmod(length, 60))));
	} else if (length >= 1.0) {
		label->set_text(vformat(TTR("Length: %0.1fs"), length));
	} else {
		label->set_text(vformat(TTR("Length: %0.3fs"), length));
	}

	TextureRect *tr = heap_new(TextureRect);
	vb->add_child(tr);
	request_thumbnail(in_resource_path, tr);

	return vb;
}
