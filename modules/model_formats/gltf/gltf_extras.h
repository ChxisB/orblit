/**************************************************************************/
/*  gltf_extras.h                                                         */

#pragma once

#include "core/io/resource.h"
#include "core/variant/dictionary.h"

// The "extras" object of a glTF entry travels on its resource as the "extras" meta.
inline void gltf_extras_to_meta(const Dictionary &in_extras, const Ref<Resource> &in_resource) {
	if (!in_extras.is_empty()) {
		in_resource->set_meta("extras", in_extras);
	}
}

// Entries the file already has win over the ones from the meta.
inline void gltf_meta_to_extras(const Ref<Resource> &in_resource, Dictionary &io_json) {
	if (!in_resource->has_meta("extras")) {
		return;
	}
	const Dictionary stored = in_resource->get_meta("extras");
	if (io_json.has("extras")) {
		Dictionary existing = io_json["extras"];
		existing.merge(stored);
	} else {
		io_json["extras"] = stored;
	}
}
