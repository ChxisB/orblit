using Orblit.Editor.App.Ai;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class LastLinesTests
{
    [Fact]
    public void Only_the_last_lines_are_kept_in_the_order_they_came()
    {
        var lines = new LastLines(2);

        lines.Add("a");
        lines.Add("b");
        lines.Add("c");

        Assert.Equal(["b", "c"], lines.Snapshot());
    }

    [Fact]
    public void The_end_of_a_stream_adds_nothing()
    {
        var lines = new LastLines(2);

        lines.Add(null);

        Assert.Empty(lines.Snapshot());
    }

    [Fact]
    public async Task Two_threads_can_write_at_once_without_losing_the_limit()
    {
        var lines = new LastLines(5);

        await Task.WhenAll(
            Task.Run(() => Enumerable.Range(0, 500).ToList().ForEach(each => lines.Add($"out {each}"))),
            Task.Run(() => Enumerable.Range(0, 500).ToList().ForEach(each => lines.Add($"err {each}"))));

        Assert.Equal(5, lines.Snapshot().Length);
    }
}
