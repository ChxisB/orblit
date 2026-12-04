/**************************************************************************/
/*  test_editor_atlas_packer.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_atlas_packer)

#ifdef TOOLS_ENABLED

#include "editor/import/editor_atlas_packer.h"

namespace TestEditorAtlasPacker {

static EditorAtlasPacker::Chart rectangle(const Vector2 &in_position, const Vector2 &in_size) {
	EditorAtlasPacker::Chart chart;
	chart.vertices = { in_position, in_position + Vector2(in_size.x, 0), in_position + in_size, in_position + Vector2(0, in_size.y) };
	chart.faces = { { { 0, 1, 2 } }, { { 0, 2, 3 } } };
	return chart;
}

// Where the chart lands in the atlas.
static Rect2 placed(const EditorAtlasPacker::Chart &in_chart) {
	Rect2 bounds(in_chart.vertices[0], Size2());
	for (const Vector2 &vertex : in_chart.vertices) {
		bounds.expand_to(vertex);
	}
	if (in_chart.transposed) {
		SWAP(bounds.position.x, bounds.position.y);
		SWAP(bounds.size.x, bounds.size.y);
	}
	bounds.position += in_chart.final_offset;
	return bounds;
}

TEST_CASE("[Editor][AtlasPacker] Charts land inside the atlas without overlapping") {
	Vector<EditorAtlasPacker::Chart> charts = { rectangle(Vector2(100, 40), Vector2(64, 16)), rectangle(Vector2(8, 8), Vector2(16, 120)) };
	charts.write[1].can_transpose = true;

	int width = 0;
	int height = 0;
	EditorAtlasPacker::chart_pack(charts, width, height);

	CHECK_FALSE(charts[0].transposed);
	CHECK(charts[1].transposed);
	const Rect2 atlas(0, 0, width, height);
	CHECK(atlas.encloses(placed(charts[0])));
	CHECK(atlas.encloses(placed(charts[1])));
	CHECK_FALSE(placed(charts[0]).intersects(placed(charts[1])));
}

} // namespace TestEditorAtlasPacker

#endif // TOOLS_ENABLED
