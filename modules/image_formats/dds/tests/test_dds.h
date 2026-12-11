/**************************************************************************/
/*  test_dds.h                                                            */

#pragma once

#include "../dds_enums.h"
#include "../image_saver_dds.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/marshalls.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestDDS {
String init(const String &in_test, const String &in_copy_target = String()) {
	String old_resource_path = TestProjectSettingsInternalsAccessor::resource_path();
	Error err;
	// Setup project settings with `res://` set to a temporary path.
	String project_folder = TestUtils::get_temp_path(in_test.get_file().get_basename());
	TestProjectSettingsInternalsAccessor::resource_path() = project_folder;
	ProjectSettings *ps = ProjectSettings::get_singleton();
	err = ps->setup(project_folder, String(), true);

	// Create the imported files folder as the editor import process expects it to exist.
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	da->make_dir_recursive(ps->globalize_path(ps->get_imported_files_path()));

	if (in_copy_target.is_empty()) {
		return old_resource_path;
	}

	// Copy all the necessary test data files to the res:// directory.
	String test_data = String("tests/data").path_join(in_test);
	da = DirAccess::open(test_data);
	CHECK_MESSAGE(da.is_valid(), "Unable to open folder.");
	da->list_dir_begin();
	for (String item = da->get_next(); !item.is_empty(); item = da->get_next()) {
		if (!FileAccess::exists(test_data.path_join(item))) {
			continue;
		}
		Ref<FileAccess> output = FileAccess::open(in_copy_target.path_join(item), FileAccess::WRITE, &err);
		CHECK_MESSAGE(err == OK, "Unable to open output file.");
		output->store_buffer(FileAccess::get_file_as_bytes(test_data.path_join(item)));
		output->close();
	}
	da->list_dir_end();
	return old_resource_path;
}

// A DXT1 file of zeroed blocks. The header's linear size is the top level's size in whole blocks.
Vector<uint8_t> dxt1_file(uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_mipmaps, uint32_t in_blocks) {
	const uint32_t flags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000; // Caps, height, width, pixel format, mipmap count, linear size.
	Vector<uint8_t> file;
	file.resize(128 + in_blocks * 8);
	file.fill(0);
	uint8_t *w = file.ptrw();
	encode_uint32(0x20534444, w); // "DDS "
	encode_uint32(124, w + 4);
	encode_uint32(flags, w + 8);
	encode_uint32(in_height_arg, w + 12);
	encode_uint32(in_width_arg, w + 16);
	encode_uint32(MAX(1u, (in_width_arg + 3) / 4) * MAX(1u, (in_height_arg + 3) / 4) * 8, w + 20);
	encode_uint32(in_mipmaps, w + 28);
	encode_uint32(32, w + 76);
	encode_uint32(0x4, w + 80); // DDPF_FOURCC.
	encode_uint32(0x31545844, w + 84); // "DXT1"
	return file;
}

TEST_CASE("[DDSLoader] Load DXT1 sizes that are not a multiple of the block") {
	Ref<Image> image;
	image.instantiate();

	CHECK(image->load_dds_from_buffer(dxt1_file(1, 1, 1, 1)) == OK);
	CHECK(image->get_width() == 1);
	CHECK(image->get_height() == 1);
	CHECK(image->get_format() == Image::FORMAT_DXT1);
	CHECK(image->get_data_size() == 8);

	// 3x3 and its 1x1 mipmap take one block each.
	CHECK(image->load_dds_from_buffer(dxt1_file(3, 3, 2, 2)) == OK);
	CHECK(image->get_width() == 3);
	CHECK(image->has_mipmaps());
	CHECK(image->get_data_size() == 16);

	// 7x5 takes 2x2 blocks, then 3x2 and 1x1 take one each.
	CHECK(image->load_dds_from_buffer(dxt1_file(7, 5, 3, 6)) == OK);
	CHECK(image->get_width() == 7);
	CHECK(image->get_height() == 5);
	CHECK(image->get_data_size() == 48);
}

TEST_CASE("[Stage][DDSSaver] Save DDS - Save valid image with mipmap" * doctest::skip(true)) {
	String old_resource_path = init("save_dds_valid_image_with_mipmap");
	Ref<Image> image = Image::create_empty(4, 4, false, Image::FORMAT_RGBA8);
	image->fill(Color(1, 0, 0)); // Fill with red color
	image->generate_mipmaps();
	image->compress_from_channels(Image::COMPRESS_S3TC, Image::USED_CHANNELS_RGBA);
	Error err = save_dds("res://valid_image_with_mipmap.dds", image);
	CHECK(err == OK);

	Ref<Image> loaded_image;
	loaded_image.instantiate();
	Vector<uint8_t> buffer = FileAccess::get_file_as_bytes("res://valid_image_with_mipmap.dds", &err);
	CHECK(err == OK);
	err = loaded_image->load_dds_from_buffer(buffer);
	CHECK(err == OK);
	Dictionary metrics = image->compute_image_metrics(loaded_image, false);
	CHECK(metrics.size() > 0);
	CHECK_MESSAGE(metrics.has("root_mean_squared"), "Metrics dictionary contains 'root_mean_squared'.");
	float rms = metrics["root_mean_squared"];
	CHECK(rms == 0.0f);
	TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
}

TEST_CASE("[Stage][DDSSaver] Save DDS - Save valid image with BPTC and S3TC compression" * doctest::skip(true)) {
	String old_resource_path = init("save_dds_valid_image_bptc_s3tc");
	Ref<Image> image_bptc = Image::create_empty(4, 4, false, Image::FORMAT_RGBA8);
	image_bptc->fill(Color(0, 0, 1)); // Fill with blue color
	image_bptc->compress_from_channels(Image::COMPRESS_BPTC, Image::USED_CHANNELS_RGBA);
	Error err_bptc = image_bptc->save_dds("res://valid_image_bptc.dds");
	CHECK(err_bptc == OK);

	Ref<Image> image_s3tc = Image::create_empty(4, 4, false, Image::FORMAT_RGBA8);
	image_s3tc->fill(Color(1, 1, 1)); // Fill with white color
	image_s3tc->compress_from_channels(Image::COMPRESS_S3TC, Image::USED_CHANNELS_RGBA);
	Error err_s3tc = image_s3tc->save_dds("res://valid_image_s3tc_combined.dds");
	CHECK(err_s3tc == OK);

	// Validate BPTC image
	Ref<Image> loaded_image_bptc;
	loaded_image_bptc.instantiate();
	Vector<uint8_t> buffer_bptc = FileAccess::get_file_as_bytes("res://valid_image_bptc.dds", &err_bptc);
	CHECK(err_bptc == OK);
	err_bptc = loaded_image_bptc->load_dds_from_buffer(buffer_bptc);
	CHECK(err_bptc == OK);
	Dictionary metrics_bptc = image_bptc->compute_image_metrics(loaded_image_bptc, false);
	CHECK(metrics_bptc.size() > 0);
	CHECK_MESSAGE(metrics_bptc.has("root_mean_squared"), "Metrics dictionary contains 'root_mean_squared' for BPTC.");
	float rms_bptc = metrics_bptc["root_mean_squared"];
	CHECK(rms_bptc == 0.0f);

	// Validate S3TC image
	Ref<Image> loaded_image_s3tc;
	loaded_image_s3tc.instantiate();
	Vector<uint8_t> buffer_s3tc = FileAccess::get_file_as_bytes("res://valid_image_s3tc_combined.dds", &err_s3tc);
	CHECK(err_s3tc == OK);
	err_s3tc = loaded_image_s3tc->load_dds_from_buffer(buffer_s3tc);
	CHECK(err_s3tc == OK);
	Dictionary metrics_s3tc = image_s3tc->compute_image_metrics(loaded_image_s3tc, false);
	CHECK(metrics_s3tc.size() > 0);
	CHECK_MESSAGE(metrics_s3tc.has("root_mean_squared"), "Metrics dictionary contains 'root_mean_squared' for S3TC.");
	float rms_s3tc = metrics_s3tc["root_mean_squared"];
	CHECK(rms_s3tc == 0.0f);
	TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
}

TEST_CASE("[Stage][DDSSaver] Save DDS - Save valid uncompressed image") {
	String old_resource_path = init("save_dds_valid_uncompressed");
	Ref<Image> image = Image::create_empty(4, 4, false, Image::FORMAT_RGBA8);
	image->fill(Color(0, 0, 1)); // Fill with blue color
	Error err = image->save_dds("res://valid_image_uncompressed.dds");
	CHECK(err == OK);
	Vector<uint8_t> buffer = FileAccess::get_file_as_bytes("res://valid_image_uncompressed.dds", &err);
	CHECK(err == OK);
	Ref<Image> loaded_image;
	loaded_image.instantiate();
	err = loaded_image->load_dds_from_buffer(buffer);
	CHECK(err == OK);
	Dictionary metrics = image->compute_image_metrics(loaded_image, false);
	CHECK(metrics.size() > 0);
	CHECK_MESSAGE(metrics.has("root_mean_squared"), "Metrics dictionary contains 'root_mean_squared' for uncompressed.");
	float rms = metrics["root_mean_squared"];
	CHECK(rms == 0.0f);
	TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
}

TEST_CASE("[DDSSaver] A two channel image keeps both channels") {
	Ref<Image> image = Image::create_empty(4, 4, true, Image::FORMAT_RG8);
	image->fill(Color(0.2, 0.8, 0));
	const Vector<uint8_t> buffer = save_dds_buffer(image);
	Ref<Image> loaded;
	loaded.instantiate();
	CHECK(loaded->load_dds_from_buffer(buffer) == OK);
	CHECK(loaded->get_format() == Image::FORMAT_RG8);
	CHECK(loaded->get_data() == image->get_data());
}

TEST_CASE("[DDSSaver] The header declares a mipmapped texture") {
	const Ref<Image> image = Image::create_empty(4, 4, true, Image::FORMAT_RGBA8);
	const Vector<uint8_t> buffer = save_dds_buffer(image);
	// The first capability word follows the magic, the header fields and the pixel format.
	CHECK(decode_uint32(buffer.ptr() + 108) == (DDSCAPS_TEXTURE | DDSCAPS_COMPLEX | DDSCAPS_MIPMAP));
}

TEST_CASE("[DDSSaver] A save that fails leaves the old file alone") {
	const String path = TestUtils::get_temp_path("kept.dds");
	FileAccess::open(path, FileAccess::WRITE)->store_string("old bytes");
	const Ref<Image> image = Image::create_empty(4, 4, false, Image::FORMAT_ETC2_RGB8);
	MUTE_ERROR_PRINTING
	const Error error = save_dds(path, image);
	UNMUTE_ERROR_PRINTING
	CHECK(error != OK);
	CHECK(FileAccess::get_file_as_string(path) == "old bytes");
}
} //namespace TestDDS
