namespace Orblit.Editor.App.Tests;

public sealed class TodoScannerTests
{
    static TodoItem[] Scan(string text) => [.. TodoScanner.ScanText("res://a.cs", text)];

    [Fact]
    public void A_line_comment_gives_its_marker_words_and_line()
    {
        var items = Scan("int a;\n// TODO: split this up\n");

        Assert.Equal([new TodoItem("TODO", "split this up", "res://a.cs", 2)], items);
    }

    [Fact]
    public void A_tag_after_the_marker_stays_in_the_words()
    {
        Assert.Equal("(#12): fix the seam", Scan("// TODO(#12): fix the seam")[0].Text);
    }

    [Fact]
    public void A_comment_after_code_counts()
    {
        Assert.Equal(["FIXME"], Scan("var x = 1; // FIXME wrong sign").Select(item => item.Marker));
    }

    [Fact]
    public void A_block_comment_is_read_across_its_lines()
    {
        var items = Scan("/*\n * HACK keep the old order\n * more\n */\nint a; // TODO after the block");

        Assert.Equal([("HACK", 2), ("TODO", 5)], items.Select(item => (item.Marker, item.Line)));
        Assert.Equal("keep the old order", items[0].Text);
    }

    [Fact]
    public void A_block_comment_that_closes_on_its_line_leaves_the_rest_as_code()
    {
        Assert.Empty(Scan("/* note */ var TODO = 1;"));
    }

    [Fact]
    public void Two_comments_on_one_line_are_both_read()
    {
        Assert.Equal(["HACK"], Scan("/* a */ x(); // HACK b").Select(item => item.Marker));
    }

    [Fact]
    public void A_doc_comment_counts()
    {
        Assert.Equal(["TODO"], Scan("/// TODO describe the return").Select(item => item.Marker));
    }

    [Theory]
    [InlineData("var TODO = 1;")]
    [InlineData("// a todo in lower case")]
    [InlineData("// we list every TODO here")]
    [InlineData("// TODOS are fine")]
    [InlineData("string text = \"TODO\";")]
    public void Text_that_is_no_marked_comment_is_left_out(string line)
    {
        Assert.Empty(Scan(line));
    }

    [Fact]
    public void A_marker_with_no_words_gives_empty_text()
    {
        Assert.Equal("", Scan("// TODO")[0].Text);
    }

    [Fact]
    public void Windows_line_endings_keep_the_line_numbers()
    {
        Assert.Equal(3, Scan("a\r\nb\r\n// TODO c\r\n")[0].Line);
    }

    [Fact]
    public void Scan_orders_by_marker_then_path_then_line()
    {
        var files = new Dictionary<string, string>
        {
            ["res://b.cs"] = "// HACK one\n// TODO two\n",
            ["res://a.cs"] = "// TODO three\n// FIXME four\n// TODO five\n",
        };

        var items = TodoScanner.Scan([.. files.Keys], path => files[path]);

        Assert.Equal(
            [("TODO", "res://a.cs", 1), ("TODO", "res://a.cs", 3), ("TODO", "res://b.cs", 2), ("FIXME", "res://a.cs", 2), ("HACK", "res://b.cs", 1)],
            items.Select(item => (item.Marker, item.Path, item.Line)));
    }

    [Fact]
    public void Scan_skips_a_file_that_cannot_be_read()
    {
        var items = TodoScanner.Scan(["res://gone.cs", "res://here.cs"], path => path == "res://gone.cs" ? throw new IOException() : "// TODO x");

        Assert.Equal(["res://here.cs"], items.Select(item => item.Path));
    }
}
