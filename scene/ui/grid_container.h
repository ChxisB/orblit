/**************************************************************************/
/*  grid_container.h                                                      */

#pragma once

#include "scene/ui/container.h"

// Places its children in rows of a fixed number of columns, filling the
// grid in tree order. Every column is as wide as its widest child and every
// row as tall as its tallest child. Tracks that expand share what is left.
class GridContainer : public Container {
	ORBLIT_CLASS(GridContainer, Container);

private:
	// A TrackAxis sizes the columns, or the rows, of the grid. It is defined
	// in the source file.
	class TrackAxis;

	struct ThemeCache {
		int h_separation = 0;
		int v_separation = 0;
	} theme_cache;

	int columns = 1;

	void lay_out_children();
	void measure_cells(const LocalVector<Control *> &in_cells, TrackAxis &in_columns, TrackAxis &in_rows) const;
	void place_cells(const LocalVector<Control *> &in_cells, const TrackAxis &in_columns, const TrackAxis &in_rows);

	// The measure picks which size of a child counts, minimum or desired.
	Size2 measure_children(Size2 (Control::*in_measure)() const) const;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_columns(int in_columns);
	int get_columns() const { return columns; }

	virtual Size2 get_minimum_size() const override;
	virtual Size2 get_desired_size() const override;

	int get_h_separation() const { return theme_cache.h_separation; }
};
