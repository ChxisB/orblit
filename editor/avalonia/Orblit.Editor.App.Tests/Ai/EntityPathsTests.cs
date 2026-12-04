using Orblit.Editor.App.Ai;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class EntityPathsTests
{
    static readonly OutlineNode s_lamp = new(3, "Lamp", "Entity3D", []);
    static readonly OutlineNode s_sound = new(4, "Sound", "Audio", []);
    static readonly OutlineNode s_field = new(2, "Field", "Entity3D", [s_lamp, s_sound]);
    static readonly OutlineNode s_world = new(1, "World", "Entity3D", [s_field]);

    [Fact]
    public void A_path_walks_the_names_from_the_root_down()
    {
        Assert.Equal(3, EntityPaths.Resolve(s_world, "Field/Lamp"));
        Assert.Equal(2, EntityPaths.Resolve(s_world, "Field"));
    }

    [Theory]
    [InlineData("")]
    [InlineData(".")]
    [InlineData("/")]
    [InlineData("./")]
    public void The_root_is_a_dot_or_nothing(string path)
    {
        Assert.Equal(1, EntityPaths.Resolve(s_world, path));
    }

    [Fact]
    public void A_slash_on_either_end_is_ignored()
    {
        Assert.Equal(4, EntityPaths.Resolve(s_world, "/Field/Sound/"));
    }

    [Fact]
    public void A_handle_turns_back_into_its_path()
    {
        Assert.Equal("Field/Lamp", EntityPaths.Of(s_world, 3));
        Assert.Equal(".", EntityPaths.Of(s_world, 1));
    }

    [Fact]
    public void A_missing_name_lists_the_children_of_the_last_entity_found()
    {
        var error = Assert.Throws<AiToolException>(() => EntityPaths.Resolve(s_world, "Field/Lampp"));

        Assert.Equal("not_found", error.Code);
        Assert.Contains("Field/Lampp", error.Message);
        Assert.Contains("Lamp, Sound", error.Message);
    }

    [Fact]
    public void A_missing_first_name_lists_the_children_of_the_root()
    {
        var error = Assert.Throws<AiToolException>(() => EntityPaths.Resolve(s_world, "Meadow"));

        Assert.Contains("Field", error.Message);
    }

    [Fact]
    public void An_entity_with_no_children_says_so()
    {
        var error = Assert.Throws<AiToolException>(() => EntityPaths.Resolve(s_world, "Field/Lamp/Bulb"));

        Assert.Contains("no children", error.Message);
    }

    [Fact]
    public void A_handle_that_is_not_in_the_tree_has_no_path()
    {
        Assert.Throws<AiToolException>(() => EntityPaths.Of(s_world, 99));
    }
}
