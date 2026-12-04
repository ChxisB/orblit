/**************************************************************************/
/*  visual_shader_language_plugin.cpp                                     */

#include "visual_shader_language_plugin.h"

#include "../visual_shader.h"

Ref<Shader> VisualShaderLanguagePlugin::create_new_shader(int in_variation_index, Shader::Mode in_shader_mode, int in_template_index) {
	Ref<VisualShader> shader;
	shader.instantiate();
	shader->set_mode(in_shader_mode);
	return shader;
}
