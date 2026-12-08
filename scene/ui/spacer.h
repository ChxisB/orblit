/**************************************************************************/
/*  spacer.h                                                              */

#pragma once

#include "scene/ui/control.h"

class Spacer : public Control {
	ORBLIT_CLASS(Spacer, Control);

	Size2 space;

protected:
	static void register_members();

public:
	void set_space(const Size2 &in_space);
	Size2 get_space() const;

	virtual Size2 get_minimum_size() const override;

	Spacer();
};
