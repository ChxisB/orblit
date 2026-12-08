/**************************************************************************/
/*  swf_movie.cpp                                                         */

#include "swf_movie.h"

#include "swf_parser.h"

#include "core/object/class_registry.h"

Error SwfMovie::load_bytes(const PackedByteArray &in_bytes_arg) {
	SwfData parsed;
	const Error err = SwfParser::parse(in_bytes_arg, parsed);
	if (err != OK) {
		return err;
	}
	data = parsed;
	emit_changed();
	return OK;
}

void SwfMovie::register_members() {
	ClassRegistry::bind_method(D_METHOD("load_bytes", "bytes"), &SwfMovie::load_bytes);
	ClassRegistry::bind_method(D_METHOD("get_frame_rate"), &SwfMovie::get_frame_rate);
	ClassRegistry::bind_method(D_METHOD("get_frame_count"), &SwfMovie::get_frame_count);
	ClassRegistry::bind_method(D_METHOD("get_stage_rect"), &SwfMovie::get_stage_rect);
	ClassRegistry::bind_method(D_METHOD("get_background_color"), &SwfMovie::get_background_color);
}
