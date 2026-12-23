/**************************************************************************/
/*  test_gltf_images.h                                                    */

#pragma once

#ifdef TOOLS_ENABLED

#include "test_gltf.h"

#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_resource_preview.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/spatial/primitive_meshes.cpp"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace TestGltf {
Ref<Texture2D> _check_texture(Entity *in_node_arg) {
	MeshInstance3D *mesh_instance_3d = Object::cast_to<MeshInstance3D>(in_node_arg->find_child("mesh_instance_3d", true, true));
	Ref<StandardMaterial3D> material = mesh_instance_3d->get_active_material(0);
	Ref<Texture2D> texture = material->get_texture(StandardMaterial3D::TextureParam::TEXTURE_ALBEDO);

	CHECK_MESSAGE(texture->get_size().x == 2, "Texture width not correct.");
	CHECK_MESSAGE(texture->get_size().y == 2, "Texture height not correct.");

	// Check if the loaded texture pixels are exactly as we expect.
	for (int x = 0; x < 2; ++x) {
		for (int y = 0; y < 2; ++y) {
			Color c = texture->get_image()->get_pixel(x, y);
			CHECK_MESSAGE(c == Color(x, y, y), "Texture content is incorrect.");
		}
	}
	return texture;
}

TEST_CASE("[Stage][Entity] Export GLTF with external texture and import") {
	init("gltf_images_external_export_import");
	// Setup scene.
	Ref<ImageTexture> original_texture;
	original_texture.instantiate();
	Ref<Image> image;
	image.instantiate();
	image->initialize_data(2, 2, false, Image::FORMAT_RGBA8);
	for (int x = 0; x < 2; ++x) {
		for (int y = 0; y < 2; ++y) {
			image->set_pixel(x, y, Color(x, y, y));
		}
	}

	original_texture->set_image(image);

	Ref<StandardMaterial3D> original_material;
	original_material.instantiate();
	original_material->set_texture(StandardMaterial3D::TextureParam::TEXTURE_ALBEDO, original_texture);
	original_material->set_name("material");

	Ref<PlaneMesh> original_meshdata;
	original_meshdata.instantiate();
	original_meshdata->set_name("planemesh");
	original_meshdata->surface_set_material(0, original_material);

	MeshInstance3D *original_mesh_instance = heap_new(MeshInstance3D);
	original_mesh_instance->set_mesh(original_meshdata);
	original_mesh_instance->set_name("mesh_instance_3d");

	Entity3D *original = heap_new(Entity3D);
	Stage::get_singleton()->get_root()->add_child(original);
	original->add_child(original_mesh_instance);
	original->set_owner(Stage::get_singleton()->get_root());
	original_mesh_instance->set_owner(Stage::get_singleton()->get_root());

	// Convert to GLFT and back.
	Entity *loaded = gltf_export_then_import(original, "gltf_images");
	_check_texture(loaded);

	heap_delete(original_mesh_instance);
	heap_delete(original);
	heap_delete(loaded);
}

TEST_CASE("[Stage][Entity][Editor] Import GLTF from .orblit/imported folder with external texture") {
	init("gltf_placed_in_dot_orblit_imported", "res://.orblit/imported");

	EditorFileSystem *efs = heap_new(EditorFileSystem);
	EditorResourcePreview *erp = heap_new(EditorResourcePreview);

	MUTE_ERROR_PRINTING
	Entity *loaded = gltf_import("res://.orblit/imported/gltf_placed_in_dot_orblit_imported.gltf");
	Ref<Texture2D> texture = _check_texture(loaded);
	UNMUTE_ERROR_PRINTING

	// In-editor imports of gltf and texture from .orblit/imported folder should end up in res:// if extract_path is defined.
	CHECK_MESSAGE(texture->get_path() == "res://gltf_placed_in_dot_orblit_imported_material_albedo000.png", "Texture not parsed as resource.");

	heap_delete(loaded);
	heap_delete(erp);
	heap_delete(efs);
}

TEST_CASE("[Stage][Entity][Editor] Import GLTF with texture outside of res:// directory") {
	init("gltf_pointing_to_texture_outside_of_res_folder", "res://");

	EditorFileSystem *efs = heap_new(EditorFileSystem);
	EditorResourcePreview *erp = heap_new(EditorResourcePreview);

	// Copy texture to the parent folder of res:// - i.e. to res://.. where we can't import from.
	String oneup = TestUtils::get_temp_path("texture.png");
	Error err;
	Ref<FileAccess> output = FileAccess::open(oneup, FileAccess::WRITE, &err);
	CHECK_MESSAGE(err == OK, "Unable to open texture file.");
	output->store_buffer(FileAccess::get_file_as_bytes("res://texture_source.png"));
	output->close();

	MUTE_ERROR_PRINTING
	Entity *loaded = gltf_import("res://gltf_pointing_to_texture_outside_of_res_folder.gltf");
	Ref<Texture2D> texture = _check_texture(loaded);
	UNMUTE_ERROR_PRINTING

	// Imports of gltf with texture from outside of res:// folder should end up being copied to res://
	CHECK_MESSAGE(texture->get_path() == "res://gltf_pointing_to_texture_outside_of_res_folder_material_albedo000.png", "Texture not parsed as resource.");

	heap_delete(loaded);
	heap_delete(erp);
	heap_delete(efs);
}

TEST_CASE("[Stage][Entity][Editor] Import GLTF with embedded texture, check how it got extracted") {
	init("gltf_embedded_texture", "res://");

	EditorFileSystem *efs = heap_new(EditorFileSystem);
	EditorResourcePreview *erp = heap_new(EditorResourcePreview);

	MUTE_ERROR_PRINTING
	Entity *loaded = gltf_import("res://embedded_texture.gltf");
	Ref<Texture2D> texture = _check_texture(loaded);
	UNMUTE_ERROR_PRINTING

	// In-editor imports of texture embedded in file should end up with a resource.
	CHECK_MESSAGE(texture->get_path() == "res://embedded_texture_material_albedo000.png", "Texture not parsed as resource.");

	heap_delete(loaded);
	heap_delete(erp);
	heap_delete(efs);
}

TEST_CASE("[Stage][GLTF] A Basis Universal import survives an image that fails to load") {
	const String json = R"({
		"asset": { "version": "2.0" },
		"images": [ { "uri": "data:application/octet-stream;base64," } ],
		"textures": [ { "source": 0 } ],
		"materials": [ { "pbrMetallicRoughness": { "baseColorTexture": { "index": 0 } } } ]
	})";
	Ref<GLTFDocument> document;
	document.instantiate();
	Ref<GLTFState> state;
	state.instantiate();
	state->set_handle_binary_image_mode(GLTFState::HANDLE_BINARY_IMAGE_MODE_EMBED_AS_BASISU);

	MUTE_ERROR_PRINTING;
	const Error err = document->append_from_buffer(json.to_utf8_buffer(), "", state);
	UNMUTE_ERROR_PRINTING;

	CHECK(err == OK);
	REQUIRE(state->get_materials().size() == 1);
	const Ref<StandardMaterial3D> material = state->get_materials()[0];
	CHECK(material->get_texture(StandardMaterial3D::TEXTURE_ALBEDO).is_null());
}

TEST_CASE("[Stage][Entity] Re-export GLTF with an image that never loaded") {
	const String source = R"({"asset":{"version":"2.0"},"extensionsUsed":["EXT_texture_webp"],"images":[{"uri":"data:image/png;base64,"}],"textures":[{"source":0}]})";
	Ref<GLTFDocument> doc;
	doc.instantiate();
	doc->set_image_format("Lossless WebP");
	doc->set_fallback_image_format("PNG");
	Ref<GLTFState> state;
	state.instantiate();

	MUTE_ERROR_PRINTING
	const Error error = doc->append_from_buffer(source.to_utf8_buffer(), "", state);
	const PackedByteArray exported = error == OK ? doc->generate_buffer(state) : PackedByteArray();
	UNMUTE_ERROR_PRINTING

	CHECK(error == OK);
	CHECK_FALSE(exported.is_empty());
}

} //namespace TestGltf

#endif // TOOLS_ENABLED
