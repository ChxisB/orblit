/**************************************************************************/
/*  rendering_device_binds.cpp                                            */

#include "rendering_device_binds.h"

#include "modules/modules_enabled.gen.h" // For glslang.
#ifdef MODULE_GLSLANG_ENABLED
#include "modules/rendering/glslang/shader_compile.h"
#endif

#include "systems/rendering/shader_include_db.h"

Error RDShaderFile::parse_versions_from_text(const String &in_text, const String in_defines, OpenIncludeFunction in_include_func, void *in_include_func_userdata) {
	Vector<String> lines = in_text.split("\n");

	bool reading_versions = false;
	bool stage_found[RenderingDevice::SHADER_STAGE_MAX] = {};
	RenderingDevice::ShaderStage stage = RenderingDevice::SHADER_STAGE_MAX;
	static const char *stage_str[RenderingDevice::SHADER_STAGE_MAX] = {
		"vertex",
		"fragment",
		"tesselation_control",
		"tesselation_evaluation",
		"compute",
		"raygen",
		"any_hit",
		"closest_hit",
		"miss",
		"intersection",
	};
	String stage_code[RenderingDevice::SHADER_STAGE_MAX];
	int stages_found = 0;
	HashMap<StringName, String> version_texts;

	versions.clear();
	base_error = "";

	for (int lidx = 0; lidx < lines.size(); lidx++) {
		String line = lines[lidx];

		{
			String ls = line.strip_edges();
			if (ls.begins_with("#[") && ls.ends_with("]")) {
				String section = ls.substr(2, ls.length() - 3).strip_edges();
				if (section == "versions") {
					if (stages_found) {
						base_error = "Invalid shader file, #[versions] must be the first section found.";
						break;
					}
					reading_versions = true;
				} else {
					for (int i = 0; i < RenderingDevice::SHADER_STAGE_MAX; i++) {
						if (section == stage_str[i]) {
							if (stage_found[i]) {
								base_error = "Invalid shader file, stage appears twice: " + section;
								break;
							}

							stage_found[i] = true;
							stages_found++;

							stage = RenderingDevice::ShaderStage(i);
							reading_versions = false;
							break;
						}
					}

					if (!base_error.is_empty()) {
						break;
					}
				}

				continue;
			}
		}

		if (stage == RenderingDevice::SHADER_STAGE_MAX && !line.strip_edges().is_empty()) {
			line = line.strip_edges();
			if (line.begins_with("//") || line.begins_with("/*")) {
				continue; //assuming comment (single line)
			}
		}

		if (reading_versions) {
			String l = line.strip_edges();
			if (!l.is_empty()) {
				if (!l.contains_char('=')) {
					base_error = "Missing `=` in '" + l + "'. Version syntax is `version = \"<defines with C escaping>\";`.";
					break;
				}
				if (!l.contains_char(';')) {
					// We don't require a semicolon per se, but it's needed for clang-format to handle things properly.
					base_error = "Missing `;` in '" + l + "'. Version syntax is `version = \"<defines with C escaping>\";`.";
					break;
				}
				Vector<String> slices = l.get_slicec(';', 0).split("=");
				String version = slices[0].strip_edges();
				if (!version.is_valid_ascii_identifier()) {
					base_error = "Version names must be valid identifiers, found '" + version + "' instead.";
					break;
				}
				String define = slices[1].strip_edges();
				if (!define.begins_with("\"") || !define.ends_with("\"")) {
					base_error = "Version text must be quoted using \"\", instead found '" + define + "'.";
					break;
				}
				define = "\n" + define.substr(1, define.length() - 2).c_unescape() + "\n"; // Add newline before and after just in case.

				version_texts[version] = define + "\n" + in_defines;
			}
		} else {
			if (stage == RenderingDevice::SHADER_STAGE_MAX && !line.strip_edges().is_empty()) {
				base_error = "Text was found that does not belong to a valid section: " + line;
				break;
			}

			if (stage != RenderingDevice::SHADER_STAGE_MAX) {
				if (line.strip_edges().begins_with("#include")) {
					if (in_include_func) {
						//process include
						String include = line.replace("#include", "").strip_edges();
						if (!include.begins_with("\"") || !include.ends_with("\"")) {
							base_error = "Malformed #include syntax, expected #include \"<path>\", found instead: " + include;
							break;
						}
						include = include.substr(1, include.length() - 2).strip_edges();

						String include_code = ShaderIncludeDB::get_built_in_include_file(include);
						if (!include_code.is_empty()) {
							stage_code[stage] += "\n" + include_code + "\n";
						} else {
							String include_text = in_include_func(include, in_include_func_userdata);
							if (!include_text.is_empty()) {
								stage_code[stage] += "\n" + include_text + "\n";
							} else {
								base_error = "#include failed for file '" + include + "'.";
							}
						}
					} else {
						base_error = "#include used, but no include function provided.";
					}
				} else {
					stage_code[stage] += line + "\n";
				}
			}
		}
	}

	if (base_error.is_empty()) {
		if (stage_found[RenderingDevice::SHADER_STAGE_COMPUTE] && stages_found > 1) {
			RETURN_VALUE_AFTER_ERROR_MSG(ERR_PARSE_ERROR, "When writing compute shaders, [compute] mustbe the only stage present.");
		}

		if (version_texts.is_empty()) {
			version_texts[""] = ""; //make sure a default version exists
		}

		bool errors_found = false;

		/* STEP 2, Compile the versions, add to shader file */

		for (const KeyValue<StringName, String> &E : version_texts) {
			Ref<RDShaderSPIRV> bytecode;
			bytecode.instantiate();

			for (int i = 0; i < RenderingDevice::SHADER_STAGE_MAX; i++) {
				String code = stage_code[i];
				if (code.is_empty()) {
					continue;
				}
				code = code.replace("VERSION_DEFINES", E.value);
				String error;
#ifdef MODULE_GLSLANG_ENABLED
				RenderingDevice::ShaderSpirvVersion spirv_version = RenderingDevice::SHADER_SPIRV_VERSION_1_3;
				if (i >= RenderingDevice::SHADER_STAGE_RAYGEN && i <= RenderingDevice::SHADER_STAGE_INTERSECTION) {
					spirv_version = RenderingDevice::SHADER_SPIRV_VERSION_1_4;
				}
				Vector<uint8_t> spirv = compile_glslang_shader(RenderingDevice::ShaderStage(i), ShaderIncludeDB::parse_include_files(code), RenderingDevice::SHADER_LANGUAGE_VULKAN_VERSION_1_1, spirv_version, &error);
				bytecode->set_stage_bytecode(RenderingDevice::ShaderStage(i), spirv);
#else
				error = "Shader compilation is not supported because glslang was not enabled.";
#endif
				if (!error.is_empty()) {
					error += String() + "\n\nStage '" + stage_str[i] + "' source code: \n\n";
					Vector<String> sclines = code.split("\n");
					for (int j = 0; j < sclines.size(); j++) {
						error += itos(j + 1) + "\t\t" + sclines[j] + "\n";
					}
					errors_found = true;
				}
				bytecode->set_stage_compile_error(RenderingDevice::ShaderStage(i), error);
			}

			set_bytecode(bytecode, E.key);
		}

		return errors_found ? ERR_PARSE_ERROR : OK;
	} else {
		return ERR_PARSE_ERROR;
	}
}
