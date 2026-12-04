using System.Numerics;
using System.Text.Json.Nodes;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// Turns property values to JSON and back. A vector is an array of its parts and a colour is an array of red,
/// green, blue and alpha. Only the kinds the scene's SetProperty takes can be set.
/// </summary>
internal static class PropertyJson
{
    const int Bool = 1;
    const int Int = 2;
    const int Float = 3;
    const int Text = 4;
    const int Vector2Type = 5;
    const int Vector3Type = 9;
    const int Color = 20;
    const int StringName = 21;

    public static JsonNode? ToJson(object? value) => value switch
    {
        null => null,
        bool flag => flag,
        int whole => whole,
        long whole => whole,
        double number => number,
        string text => text,
        Vector2 vector => new JsonArray(vector.X, vector.Y),
        Vector3 vector => new JsonArray(vector.X, vector.Y, vector.Z),
        Vector4 vector => new JsonArray(vector.X, vector.Y, vector.Z, vector.W),
        _ => value.ToString(),
    };

    /// <summary>The value to hand SetProperty for this JSON. Throws bad_argument that names the property and what it takes.</summary>
    public static object FromJson(EntityProperty property, JsonNode? node) => Convert(property.Type, node)
        ?? throw new AiToolException("bad_argument", Describe(property, node));

    /// <summary>Whether a property of this Variant type can be set at all.</summary>
    public static bool CanSet(int type) => type is Bool or Int or Float or Text or Vector2Type or Vector3Type or Color or StringName;

    static object? Convert(int type, JsonNode? node) => type switch
    {
        Bool => node is JsonValue flag && flag.TryGetValue<bool>(out var on) ? on : null,
        Int => Number(node) is { } whole && whole == Math.Floor(whole) ? (long)whole : null,
        Float => Number(node) is { } number ? number : null,
        Text or StringName => node is JsonValue text && text.TryGetValue<string>(out var words) ? words : null,
        Vector2Type => Parts(node, 2) is [var x, var y] ? new Vector2(x, y) : null,
        Vector3Type => Parts(node, 3) is [var x, var y, var z] ? new Vector3(x, y, z) : null,
        Color => Parts(node, 4) is [var r, var g, var b, var a] ? new Vector4(r, g, b, a) : null,
        _ => null,
    };

    static double? Number(JsonNode? node)
    {
        if (node is not JsonValue value)
        {
            return null;
        }
        if (value.TryGetValue<double>(out var number))
        {
            return number;
        }
        return value.TryGetValue<long>(out var whole) ? whole : null;
    }

    static float[]? Parts(JsonNode? node, int count)
    {
        if (node is not JsonArray array || array.Count != count)
        {
            return null;
        }
        var parts = array.Select(part => Number(part)).ToArray();
        return parts.Any(part => part is null) ? null : [.. parts.Select(part => (float)part!.Value)];
    }

    static string Describe(EntityProperty property, JsonNode? node)
    {
        var got = node?.ToJsonString() ?? "null";
        if (got.Length > 60)
        {
            got = got[..60] + "...";
        }
        return CanSet(property.Type)
            ? $"{property.Name} is a {VariantTypes.NameOf(property.Type)} and takes {Takes(property.Type)}. Got {got}."
            : $"{property.Name} is a {VariantTypes.NameOf(property.Type)} and cannot be set with this tool.";
    }

    static string Takes(int type) => type switch
    {
        Bool => "true or false",
        Int => "a whole number",
        Float => "a number",
        Vector2Type => "an array [x, y]",
        Vector3Type => "an array [x, y, z]",
        Color => "an array [r, g, b, a] of four numbers",
        _ => "a string",
    };
}
