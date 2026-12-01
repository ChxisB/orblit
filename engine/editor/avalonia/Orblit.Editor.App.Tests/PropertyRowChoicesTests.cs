using Avalonia.Controls;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Tests;

public sealed class PropertyRowChoicesTests
{
    const int Int = 2;
    const int Text = 4;
    const int HintEnum = 2;

    static (PropertyRow Row, ComboBox Box) Choices(int type, object value, string choices)
    {
        var row = new PropertyRow(new EntityProperty("Entity", "Group", "mode", type, value) { Hint = HintEnum, HintString = choices });
        return (row, (ComboBox)row.Editor);
    }

    [Fact]
    public void A_text_value_the_list_does_not_name_stays_shown()
    {
        UiThread.Run(() =>
        {
            var (row, box) = Choices(Text, "legacy", "a,b");

            Assert.Equal("legacy", box.SelectedItem);
            Assert.Equal(["a", "b", "legacy"], box.Items.Cast<string>());

            row.Show("b");

            Assert.Equal("b", box.SelectedItem);
            Assert.Equal(["a", "b"], box.Items.Cast<string>());
        });
    }

    [Fact]
    public void Each_stray_value_a_selection_passes_through_replaces_the_one_before()
    {
        UiThread.Run(() =>
        {
            var (row, box) = Choices(Int, 7L, "Inherit,On,Off");

            row.Show(9L);

            Assert.Equal("9", box.SelectedItem);
            Assert.Equal(["Inherit", "On", "Off", "9"], box.Items.Cast<string>());
        });
    }

    [Fact]
    public void A_number_the_list_does_not_name_stays_shown_and_a_listed_one_picks_as_before()
    {
        UiThread.Run(() =>
        {
            var (row, box) = Choices(Int, 7L, "Inherit,On,Off");
            var entered = new List<object>();
            row.Entered += entered.Add;

            Assert.Equal("7", box.SelectedItem);

            box.SelectedIndex = 2;

            Assert.Equal([2L], entered);
        });
    }

    [Fact]
    public void An_empty_text_value_shows_no_pick()
    {
        UiThread.Run(() =>
        {
            var (_, box) = Choices(Text, "", "a,b");

            Assert.Equal(-1, box.SelectedIndex);
            Assert.Equal(2, box.Items.Count);
        });
    }
}
