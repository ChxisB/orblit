/**************************************************************************/
/*  gpu_particles_collision_sdf_editor_plugin.cpp                         */

#include "gpu_particles_collision_sdf_editor_plugin.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/spatial/gpu_particles_collision_spatial.h"
#include "scene/stage/stage.h"

void GPUParticlesCollisionSDF3DEditorPlugin::_bake() {
	if (col_sdf) {
		if (col_sdf->get_texture().is_null() || !col_sdf->get_texture()->get_path().is_resource_file()) {
			String path = get_stage()->get_edited_scene_root()->get_scene_file_path();
			if (path.is_empty()) {
				path = "res://" + col_sdf->get_name() + "_data.exr";
			} else {
				path = path.get_basename() + "." + col_sdf->get_name() + "_data.exr";
			}
			probe_file->set_current_path(path);
			probe_file->popup_file_dialog();
			return;
		}

		_sdf_save_path_and_bake(col_sdf->get_texture()->get_path());
	}
}

void GPUParticlesCollisionSDF3DEditorPlugin::edit(Object *in_object) {
	GPUParticlesCollisionSDF3D *s = Object::cast_to<GPUParticlesCollisionSDF3D>(in_object);
	if (!s) {
		return;
	}

	col_sdf = s;
}

bool GPUParticlesCollisionSDF3DEditorPlugin::handles(Object *in_object) const {
	return in_object->is_class("GPUParticlesCollisionSDF3D");
}

void GPUParticlesCollisionSDF3DEditorPlugin::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_FRAME: {
			if (!col_sdf) {
				return;
			}

			// Set information tooltip on the Bake button. This information is useful
			// to optimize performance (video RAM size) and reduce collision tunneling (individual cell size).

			const Vector3i size = col_sdf->get_estimated_cell_size();

			const Vector3 extents = col_sdf->get_size() / 2;

			int data_size = 2;
			const double size_mb = size.x * size.y * size.z * data_size / (1024.0 * 1024.0);
			// Add a qualitative measurement to help the user assess whether a GPUParticlesCollisionSDF3D node is using a lot of VRAM.
			String size_quality;
			if (size_mb < 8.0) {
				size_quality = TTR("Low");
			} else if (size_mb < 32.0) {
				size_quality = TTR("Moderate");
			} else {
				size_quality = TTR("High");
			}

			String text;
			text += vformat(TTR("Subdivisions: %s"), vformat(U"%d × %d × %d", size.x, size.y, size.z)) + "\n";
			text += vformat(TTR("Cell size: %s"), vformat(U"%.3f × %.3f × %.3f", extents.x / size.x, extents.y / size.y, extents.z / size.z)) + "\n";
			text += vformat(TTR("Video RAM size: %s MB (%s)"), String::num(size_mb, 2), size_quality);

			// Only update the tooltip when needed to avoid constant redrawing.
			if (bake->get_tooltip(Point2()) == text) {
				return;
			}

			bake->set_tooltip_text(text);
		} break;
	}
}

void GPUParticlesCollisionSDF3DEditorPlugin::make_visible(bool in_visible) {
	if (in_visible) {
		bake_hb->show();
		set_frame_enabled(true);
	} else {
		bake_hb->hide();
		set_frame_enabled(false);
	}
}

EditorProgress *GPUParticlesCollisionSDF3DEditorPlugin::tmp_progress = nullptr;

void GPUParticlesCollisionSDF3DEditorPlugin::bake_func_begin(int in_steps) {
	RETURN_IF(tmp_progress != nullptr);

	tmp_progress = heap_new(EditorProgress("bake_sdf", TTR("Bake SDF"), in_steps));
}

void GPUParticlesCollisionSDF3DEditorPlugin::bake_func_step(int in_step_arg, const String &in_description) {
	RETURN_IF_NULL(tmp_progress);
	tmp_progress->step(in_description, in_step_arg, false);
}

void GPUParticlesCollisionSDF3DEditorPlugin::bake_func_end() {
	RETURN_IF_NULL(tmp_progress);
	heap_delete(tmp_progress);
	tmp_progress = nullptr;
}

void GPUParticlesCollisionSDF3DEditorPlugin::_sdf_save_path_and_bake(const String &in_path) {
	probe_file->hide();
	if (col_sdf) {
		Ref<Image> bake_img = col_sdf->bake();
		if (bake_img.is_null()) {
			EditorNode::get_singleton()->show_warning(TTR("No faces detected during GPUParticlesCollisionSDF3D bake.\nCheck whether there are visible meshes matching the bake mask within its extents."));
			return;
		}

		Ref<ConfigFile> config;

		config.instantiate();
		if (FileAccess::exists(in_path + ".import")) {
			config->load(in_path + ".import");
		}

		config->set_value("remap", "importer", "3d_texture");
		config->set_value("remap", "type", "CompressedTexture3D");
		if (!config->has_section_key("params", "compress/mode")) {
			config->set_value("params", "compress/mode", 3); //user may want another compression, so leave it be
		}
		config->set_value("params", "compress/channel_pack", 1);
		config->set_value("params", "mipmaps/generate", false);
		config->set_value("params", "slices/horizontal", 1);
		config->set_value("params", "slices/vertical", bake_img->get_meta("depth"));

		config->save(in_path + ".import");

		Error err = bake_img->save_exr(in_path, false);
		RETURN_IF(err);
		ResourceLoader::import(in_path);
		Ref<Texture> t = ResourceLoader::load(in_path); //if already loaded, it will be updated on refocus?
		RETURN_IF(t.is_null());

		col_sdf->set_texture(t);
	}
}

GPUParticlesCollisionSDF3DEditorPlugin::GPUParticlesCollisionSDF3DEditorPlugin() {
	bake_hb = heap_new(HBoxContainer);
	bake_hb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	bake_hb->hide();
	bake = heap_new(Button);
	bake->set_theme_type_variation(SCENE_NAME(FlatButton));
	bake->set_button_icon(EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Bake"), EditorStringName(EditorIcons)));
	bake->set_text(TTR("Bake SDF"));
	bake->connect(SCENE_NAME(pressed), member_callable(this, &GPUParticlesCollisionSDF3DEditorPlugin::_bake));
	bake_hb->add_child(bake);

	add_control_to_container(CONTAINER_SPATIAL_EDITOR_MENU, bake_hb);
	col_sdf = nullptr;
	probe_file = heap_new(EditorFileDialog);
	probe_file->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	probe_file->add_filter("*.exr");
	probe_file->connect("file_selected", member_callable(this, &GPUParticlesCollisionSDF3DEditorPlugin::_sdf_save_path_and_bake));
	EditorInterface::get_singleton()->get_base_control()->add_child(probe_file);
	probe_file->set_title(TTR("Select path for SDF Texture"));

	GPUParticlesCollisionSDF3D::bake_begin_function = bake_func_begin;
	GPUParticlesCollisionSDF3D::bake_step_function = bake_func_step;
	GPUParticlesCollisionSDF3D::bake_end_function = bake_func_end;
}
