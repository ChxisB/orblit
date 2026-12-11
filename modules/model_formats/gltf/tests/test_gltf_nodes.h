/**************************************************************************/
/*  test_gltf_nodes.h                                                     */

#pragma once

#include "../gltf_document.h"
#include "../gltf_state.h"

#include "tests/test_macros.h"

namespace TestGltfNodes {

TEST_CASE("[GLTF] A node hierarchy that loops is refused") {
	const String source = R"({"asset":{"version":"2.0"},"scenes":[{"nodes":[0]}],"nodes":[{"children":[1]},{"children":[0]}]})";
	Ref<GLTFDocument> document;
	document.instantiate();
	Ref<GLTFState> state;
	state.instantiate();

	MUTE_ERROR_PRINTING
	const Error error = document->append_from_buffer(source.to_utf8_buffer(), "", state);
	UNMUTE_ERROR_PRINTING

	CHECK(error != OK);
}

} // namespace TestGltfNodes
