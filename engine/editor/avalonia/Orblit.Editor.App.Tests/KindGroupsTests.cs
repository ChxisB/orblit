using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App.Tests;

/// <summary>The Add a thing list sorts every class under one plain heading.</summary>
public sealed class KindGroupsTests
{
    static readonly Dictionary<string, string[]> s_builtOn = new()
    {
        ["Entity3D"] = ["Camera3D", "GPUParticles3D", "GPUParticlesCollisionBox3D", "Marker3D", "PhysicalBoneSimulator3D", "RigidBody3D", "SpringBoneSimulator3D", "XRBodyModifier3D"],
        ["Entity2D"] = ["AnimatedSprite2D", "Area2D", "Marker2D"],
        ["Control"] = ["Button", "ColorRect"],
        ["Window"] = ["AcceptDialog"],
    };

    static string HeadingOf(string className, params string[] others) =>
        KindGroups.Place([className, .. others], root => s_builtOn.GetValueOrDefault(root, [])).First(placed => placed.ClassName == className).Group.Name;

    [Theory]
    [InlineData("Entity", "General")]
    [InlineData("Timer", "General")]
    [InlineData("Entity3D", "3D")]
    [InlineData("Marker3D", "3D")]
    [InlineData("Entity2D", "2D")]
    [InlineData("Marker2D", "2D")]
    [InlineData("Control", "UI")]
    [InlineData("Button", "UI")]
    [InlineData("AcceptDialog", "UI")]
    [InlineData("Camera3D", "Cameras")]
    [InlineData("SpotLight3D", "Lights and sky")]
    [InlineData("SkyCycle", "Lights and sky")]
    [InlineData("AnimatedSprite2D", "Sprites")]
    [InlineData("RigidBody3D", "Physics")]
    [InlineData("Area2D", "Physics")]
    [InlineData("PhysicalBoneSimulator3D", "Physics")]
    [InlineData("AudioStreamPlayer3D", "Audio")]
    [InlineData("AnimationPlayer", "Animation")]
    [InlineData("SpringBoneSimulator3D", "Animation")]
    [InlineData("XRBodyModifier3D", "Animation")]
    [InlineData("GPUParticles3D", "Particles")]
    [InlineData("GPUParticlesCollisionBox3D", "Particles")]
    [InlineData("NavigationAgent3D", "Navigation")]
    [InlineData("FirstPersonController3D", "Player controls")]
    public void A_class_goes_under_the_heading_its_name_or_its_root_gives(string className, string heading)
    {
        Assert.Equal(heading, HeadingOf(className));
    }

    [Fact]
    public void The_headings_come_in_list_order_and_the_classes_in_one_by_plain_name()
    {
        var placed = KindGroups.Place(["OmniLight3D", "Timer", "Camera3D", "DirectionalLight3D", "Entity", "SpotLight3D"], _ => []);

        Assert.Equal(["Entity", "Timer", "Camera3D", "OmniLight3D", "SpotLight3D", "DirectionalLight3D"], placed.Select(row => row.ClassName));
    }

    [Fact]
    public void No_two_headings_share_a_name()
    {
        Assert.Equal(KindGroups.All.Length, KindGroups.All.Select(group => group.Name).Distinct().Count());
    }
}
