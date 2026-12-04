/**************************************************************************/
/*  box_container.h                                                       */

#pragma once

#include "scene/ui/container.h"

class BoxContainer : public Container {
	ORBLIT_CLASS(BoxContainer, Container);

public:
	enum AlignmentMode {
		ALIGNMENT_BEGIN,
		ALIGNMENT_CENTER,
		ALIGNMENT_END
	};

private:
	bool vertical = false;
	AlignmentMode alignment = ALIGNMENT_BEGIN;

	struct ThemeCache {
		int separation = 0;
	} theme_cache;

	bool reverse_sort = false;

	void _resort();
	Size2 _get_minimum_size(bool in_use_desired_sizes) const;

protected:
	bool is_fixed = false;

	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

public:
	Control *add_spacer(bool in_begin = false);

	void set_alignment(AlignmentMode in_alignment);
	AlignmentMode get_alignment() const;

	void set_vertical(bool in_vertical);
	bool is_vertical() const;

	void set_reverse_sort(bool in_reverse_sort);
	bool is_reverse_sort() const;

	virtual Size2 get_minimum_size() const override;
	virtual Size2 get_desired_size() const override;

	virtual Vector<int> get_allowed_size_flags_horizontal() const override;
	virtual Vector<int> get_allowed_size_flags_vertical() const override;

	BoxContainer(bool in_vertical = false);
};

class HBoxContainer : public BoxContainer {
	ORBLIT_CLASS(HBoxContainer, BoxContainer);

public:
	HBoxContainer() :
			BoxContainer(false) { is_fixed = true; }
};

class MarginContainer;
class VBoxContainer : public BoxContainer {
	ORBLIT_CLASS(VBoxContainer, BoxContainer);

public:
	MarginContainer *add_margin_child(const String &in_label, Control *in_control, bool in_expand = false);

	VBoxContainer() :
			BoxContainer(true) { is_fixed = true; }
};

DECLARE_VARIANT_ENUM(BoxContainer::AlignmentMode);
