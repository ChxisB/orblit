/**************************************************************************/
/*  editor_scale.cpp                                                      */

#include "editor_scale.h"

float EditorScale::_scale = 1.0f;

void EditorScale::set_scale(float in_scale) {
	_scale = in_scale;
}

float EditorScale::get_scale() {
	return _scale;
}
