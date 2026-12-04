using System.Net;
using System.Text.RegularExpressions;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Ai.Chat;

namespace Orblit.Editor.App.Tests.Ai;

/// <summary>
/// The editor sends nothing about the people who use it. These tests fail when a source file opens a connection that
/// is not on the list, when a package that reports usage is added, or when a chat request goes anywhere but the
/// service the person chose.
/// </summary>
public sealed class NoTelemetryTests
{
    // Each file that may open a connection. A new file here is a choice that a reviewer makes on purpose.
    static readonly string[] s_connects =
    [
        "Orblit.Editor.App/Ai/Chat/ChatChannel.cs", // sends a chat request to the service the person chose
        "Orblit.Editor.App/Ai/Chat/ChatProviders.cs", // hands the one shared client to the providers
        "Orblit.Editor.App/EditorApp.cs", // makes that client
        "Orblit.Editor.App/Ai/LiveLink.cs", // listens on the loopback address for an assistant on this machine
        "Orblit.Editor.App/Ai/McpAttach.cs", // forwards to that listener
        "Orblit.Editor.App/TemplateMirror.cs", // downloads export templates when the person asks in the Export dialog
    ];

    static readonly Regex s_network = new(@"\b(HttpClient|HttpWebRequest|WebRequest|HttpListener|TcpClient|TcpListener|UdpClient|Socket|WebSocket|ClientWebSocket|NetworkStream|SslStream|Dns)\b");

    // A package whose job is to report what people do.
    static readonly Regex s_reporter = new("Sentry|ApplicationInsights|OpenTelemetry|AppCenter|Segment|Mixpanel|PostHog|Amplitude|Datadog|NewRelic|Raygun|Bugsnag|Firebase|Analytics", RegexOptions.IgnoreCase);

    static readonly Regex s_package = new(@"PackageReference\s+Include=""([^""]+)""");

    // Build output and the projects that only test or draw the editor never ship.
    static readonly Regex s_built = new(@"(^|/)(obj|bin)/|^[^/]+\.(Tests|Checks)/");

    const string Key = "sk-secret-key";

    [Fact]
    public void Only_the_files_on_the_list_open_a_connection()
    {
        var root = Root();
        var found = Shipped(root, "*.cs").Where(path => s_network.IsMatch(File.ReadAllText(Path.Combine(root, path)))).Order();

        Assert.Equal(s_connects.Order(), found);
    }

    [Fact]
    public void No_package_reports_usage()
    {
        var root = Root();
        var packages = Shipped(root, "*.csproj").SelectMany(path => s_package.Matches(File.ReadAllText(Path.Combine(root, path))).Select(match => match.Groups[1].Value)).ToList();

        Assert.NotEmpty(packages);
        Assert.DoesNotContain(packages, name => s_reporter.IsMatch(name));
    }

    [Theory]
    [InlineData("claude", "api.anthropic.com", "model,max_tokens,system,tools,messages", "x-api-key,anthropic-version")]
    [InlineData("gemini", "generativelanguage.googleapis.com", "systemInstruction,contents,tools", "x-goog-api-key")]
    [InlineData("openai", "api.openai.com", "model,messages,tools", "Authorization")]
    public async Task A_chat_request_goes_to_the_services_own_host_and_holds_only_the_messages_and_the_tools(string id, string host, string fields, string headers)
    {
        // A failed answer ends every provider the same way, and the request is kept before it.
        var service = new FakeService().Reply("{}", HttpStatusCode.InternalServerError);
        var provider = ChatProviders.Create(AiProvider.Find(id), "model-x", () => Key, new HttpClient(service));

        await Assert.ThrowsAsync<ChatException>(() => provider.Send([ChatMessage.FromPerson("hello")], [FakeTools.Tool("scene_outline")], default));

        var request = Assert.Single(service.Requests);
        Assert.Equal((Uri.UriSchemeHttps, host, ""), (request.Uri.Scheme, request.Uri.Host, request.Uri.Query));
        Assert.Equal(fields.Split(',').Order(), request.Body.Select(field => field.Key).Order());
        Assert.Equal(headers.Split(',').Order(), request.Headers.Keys.Order());
        Assert.DoesNotContain(Key, request.Uri + request.Text);
    }

    // The source folder holds the project folders, so a test finds it from where the test binary runs.
    static string Root()
    {
        var folder = new DirectoryInfo(AppContext.BaseDirectory);
        while (!File.Exists(Path.Combine(folder.FullName, "Orblit.Editor.App", "Orblit.Editor.App.csproj")))
        {
            folder = folder.Parent ?? throw new FileNotFoundException("No Orblit.Editor.App folder above the test binary.");
        }

        return folder.FullName;
    }

    static IEnumerable<string> Shipped(string root, string pattern) =>
        Directory.EnumerateFiles(root, pattern, SearchOption.AllDirectories)
            .Select(file => Path.GetRelativePath(root, file).Replace('\\', '/'))
            .Where(path => !s_built.IsMatch(path));
}
