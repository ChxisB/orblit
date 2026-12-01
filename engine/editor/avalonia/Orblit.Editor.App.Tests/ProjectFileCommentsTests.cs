using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Tests;

public sealed class ProjectFileCommentsTests
{
    [Fact]
    public void A_comment_goes_back_over_the_line_it_stood_over()
    {
        const string Before = "; Engine settings\nconfig_version=5\n\n[globals]\n\n; loads first\nSound=\"*res://sound.cs\"\n\n[display]\n\n; wide\nwindow/size/viewport_width=1280\n";
        const string After = "config_version=5\n\n[globals]\n\nSound=\"*res://sound.cs\"\n\n[display]\n\nwindow/size/viewport_width=1920\n";

        Assert.Equal(
            "; Engine settings\nconfig_version=5\n\n[globals]\n\n; loads first\nSound=\"*res://sound.cs\"\n\n[display]\n\n; wide\nwindow/size/viewport_width=1920\n",
            ProjectFileComments.Restore(Before, After));
    }

    [Fact]
    public void A_comment_over_a_key_that_is_gone_goes_with_it()
    {
        const string Before = "config_version=5\n\n[display]\n\n; wide\nwindow/size/viewport_width=1280\nwindow/size/viewport_height=720\n";
        const string After = "config_version=5\n\n[display]\n\nwindow/size/viewport_height=720\n";

        Assert.Equal(After, ProjectFileComments.Restore(Before, After));
    }

    [Fact]
    public void A_comment_over_a_section_and_one_at_the_end_stay_where_they_were()
    {
        const string Before = "config_version=5\n\n; what the game shows\n[display]\n\nwindow/size/viewport_width=1280\n\n; last word\n";
        const string After = "config_version=5\n\n[display]\n\nwindow/size/viewport_width=1920\n";

        Assert.Equal(
            "config_version=5\n\n; what the game shows\n[display]\n\nwindow/size/viewport_width=1920\n; last word\n",
            ProjectFileComments.Restore(Before, After));
    }

    [Fact]
    public void The_lines_of_a_many_line_value_are_not_taken_for_keys()
    {
        const string Before = "[input]\n\n; the ones players use\njump={\n\"deadzone\": 0.5,\n\"events\": []\n}\n";
        const string After = "[input]\n\njump={\n\"deadzone\": 0.5,\n\"events\": []\n}\n";

        Assert.Equal(Before, ProjectFileComments.Restore(Before, After));
    }

    [Fact]
    public void A_file_with_no_comments_comes_back_as_it_was_saved()
    {
        const string After = "config_version=5\n\n[display]\n\nwindow/size/viewport_width=1920\n";

        Assert.Equal(After, ProjectFileComments.Restore(After, After));
    }
}
