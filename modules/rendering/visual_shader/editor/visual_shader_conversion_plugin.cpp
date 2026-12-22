/**************************************************************************/
/*  visual_shader_conversion_plugin.cpp                                   */

#include "visual_shader_editor_plugin.h"

#include "editor/widgets/editor_toaster.h"
#include "scene/resources/shader.h"

namespace {
// Value of VisualShader::has_node_embeds(): 1 means nodes point at external resources, 2 means they own embedded ones.
constexpr int EXTERNAL_DEPENDENCIES = 1;
constexpr int EMBEDDED_SUBRESOURCES = 2;

// Returns true when the conversion may go on.
bool report_embeds_in_toast(EditorToaster *in_toaster, int in_embeds) {
	if (in_embeds == EMBEDDED_SUBRESOURCES) {
		in_toaster->popup_str(TTR("Cannot convert VisualShader to GDShader because VisualShader has embedded subresources."), EditorToaster::SEVERITY_ERROR);
		return false;
	}
	if (in_embeds == EXTERNAL_DEPENDENCIES) {
		in_toaster->popup_str(TTR("Visual Shader conversion cannot convert external dependencies. Resource references from Nodes will have to be rebound as ShaderParameters on a Material."), EditorToaster::SEVERITY_WARNING);
	}
	return true;
}
} //namespace

String VisualShaderConversionPlugin::converts_to() const {
	return "Shader";
}

bool VisualShaderConversionPlugin::handles(const Ref<Resource> &in_resource) const {
	const Ref<VisualShader> source = in_resource;
	return source.is_valid();
}

Ref<Resource> VisualShaderConversionPlugin::convert(const Ref<Resource> &in_resource) const {
	const Ref<VisualShader> source = in_resource;
	if (source.is_null()) {
		return Ref<Resource>();
	}

	const int embeds = source->has_node_embeds();
	EditorToaster *toaster = EditorToaster::get_singleton();
	if (toaster == nullptr) {
		// Without the editor UI the console is the only place to say why.
		RETURN_VALUE_IF_MSG(embeds == EMBEDDED_SUBRESOURCES, Ref<Resource>(), "Cannot convert VisualShader to GDShader because VisualShader has embedded subresources.");
		if (embeds == EXTERNAL_DEPENDENCIES) {
			PRINT_WARNING("Visual Shader conversion cannot convert external dependencies. Resource references from Nodes will have to be rebound as ShaderParameters on a Material.");
		}
	} else if (!report_embeds_in_toast(toaster, embeds)) {
		return Ref<Resource>();
	}

	Ref<Shader> converted;
	converted.instantiate();
	converted->set_code(source->get_code());
	return converted;
}
