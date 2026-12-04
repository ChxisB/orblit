using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// Lets a program on this machine call the editor's tools over HTTP. The body of each POST is one JSON-RPC message,
/// the same line the standard input server reads. It listens on the loopback only, asks for a bearer token, and
/// refuses any request that carries an Origin header, so a web page cannot reach it. The listener's prefix names
/// localhost and the port, so it answers a request with any other Host header with 404, which stops a page that
/// points its own name at this computer. It answers one request at a time, which keeps an assistant's calls in the
/// order it made them.
/// </summary>
internal sealed class LiveLink : IDisposable
{
    const int MaxBody = 16 * 1024 * 1024;

    // Only the time to receive the body counts. A tool call is allowed to run for as long as it needs.
    static readonly TimeSpan DefaultBodyTimeout = TimeSpan.FromSeconds(10);

    readonly HttpListener _listener;
    readonly McpServer _server;
    readonly byte[] _token;
    readonly TimeSpan _bodyTimeout;

    public LiveLink(McpServer server, string token, TimeSpan? bodyTimeout = null)
    {
        _server = server;
        _token = Encoding.UTF8.GetBytes(token);
        _bodyTimeout = bodyTimeout ?? DefaultBodyTimeout;
        (_listener, var port) = Listen();
        Port = port;
        _ = Task.Run(Serve);
    }

    public int Port { get; }

    // Abort ends at once. Close would wait for a request that is still in a tool call.
    public void Dispose() => _listener.Abort();

    // The prefix names localhost, because an address prefix makes the managed listener look up this computer's own host
    // name, and that lookup took five seconds on a Mac whose .local name did not resolve.
    // shortcut: the port is found by binding and releasing one, so another program can take it first, retry a few times until a real clash shows up.
    // shortcut: a Windows run has not shown that a normal user may listen on a localhost prefix, add a reservation step if it needs one.
    static (HttpListener Listener, int Port) Listen()
    {
        for (var attempt = 1; ; attempt++)
        {
            var port = FreePort();
            var listener = new HttpListener();
            listener.Prefixes.Add($"http://localhost:{port}/");
            try
            {
                listener.Start();
            }
            catch (HttpListenerException)
            {
                listener.Close();
                if (attempt == 5)
                {
                    throw;
                }
                continue;
            }
            if (BoundBeyondLoopback(port))
            {
                listener.Abort();
                throw new IOException("The editor could not keep the link on this computer only.");
            }
            return (listener, port);
        }
    }

    // The listener takes the address localhost resolves to. If that lookup fails it binds every address, and the link must never do that.
    internal static bool BoundBeyondLoopback(int port) => IPGlobalProperties.GetIPGlobalProperties()
        .GetActiveTcpListeners()
        .Any(endpoint => endpoint.Port == port && !IPAddress.IsLoopback(endpoint.Address));

    static int FreePort()
    {
        var probe = new TcpListener(IPAddress.Loopback, 0);
        probe.Start();
        try
        {
            return ((IPEndPoint)probe.LocalEndpoint).Port;
        }
        finally
        {
            probe.Stop();
        }
    }

    async Task Serve()
    {
        while (true)
        {
            HttpListenerContext context;
            try
            {
                context = await _listener.GetContextAsync();
            }
            // Closing the listener is how the link ends.
            catch (Exception e) when (e is HttpListenerException or ObjectDisposedException or InvalidOperationException)
            {
                return;
            }
            try
            {
                Answer(context);
            }
            // A client that hangs up mid-answer, or a request that breaks, costs that request and never the link.
            // shortcut: the client of a broken request sees the connection close, answer 500 first if a client needs the reason.
            catch (Exception e) when (e is not OutOfMemoryException)
            {
            }
        }
    }

    void Answer(HttpListenerContext context)
    {
        using var response = context.Response;
        var request = context.Request;
        var status = Refusal(request);
        response.StatusCode = status;
        if (status != 200)
        {
            return;
        }
        if (_server.Handle(ReadBody(context)) is not { } answer)
        {
            response.StatusCode = 202;
            return;
        }
        var bytes = Encoding.UTF8.GetBytes(answer);
        response.ContentType = "application/json; charset=utf-8";
        response.ContentLength64 = bytes.Length;
        response.OutputStream.Write(bytes);
    }

    // A client that promises a body and stops sending would hold the one thread that serves every call, so the
    // connection is cut when the body is late. The cut makes the read fail and the request ends there.
    string ReadBody(HttpListenerContext context)
    {
        using var cut = new Timer(_ => context.Response.Abort(), null, _bodyTimeout, Timeout.InfiniteTimeSpan);
        using var reader = new StreamReader(context.Request.InputStream, Encoding.UTF8);
        return reader.ReadToEnd();
    }

    // The status to refuse with, or 200 when the request may go on. A browser sets Origin on every cross-site request.
    int Refusal(HttpListenerRequest request)
    {
        if (request.Headers["Origin"] is not null)
        {
            return 403;
        }
        if (!HasToken(request))
        {
            return 401;
        }
        if (request.HttpMethod != "POST")
        {
            return 405;
        }
        return request.ContentLength64 is < 0 or > MaxBody ? 413 : 200;
    }

    bool HasToken(HttpListenerRequest request)
    {
        const string prefix = "Bearer ";
        var header = request.Headers["Authorization"];
        return header is not null
            && header.StartsWith(prefix, StringComparison.Ordinal)
            && CryptographicOperations.FixedTimeEquals(Encoding.UTF8.GetBytes(header[prefix.Length..]), _token);
    }
}
