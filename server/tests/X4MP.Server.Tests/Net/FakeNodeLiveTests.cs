using X4MP.Proto;
using X4MP.Core.Net;
using X4MP.FakeNode;

namespace X4MP.Server.Tests.Net;

/// <summary>The FakeNode live runner (swarm, authority, client) against the real server over TCP.</summary>
[Collection("net")]
public class FakeNodeLiveTests
{
    /// <summary>True in <see cref="FakeNodeLiveActorTests"/>: the SessionActor is the admission handler.</summary>
    protected virtual bool UseActor => false;

    private static readonly LiveRunOptions Quick = new()
    {
        PingInterval = TimeSpan.FromMilliseconds(100),
        ReportInterval = TimeSpan.FromMilliseconds(500),
        ConnectStagger = TimeSpan.FromMilliseconds(10),
        SessionDetect = TimeSpan.FromMilliseconds(300),
    };

    private static NetOptions Roomy() => new() { MaxConnectionsPerIp = 64, MaxPlayers = 32, HandshakeTimeoutSeconds = 5 };

    [Fact]
    public async Task SwarmWithAuthorityConnectsEveryNodeWithoutErrors()
    {
        await using var harness = (TcpHarness)await NetHarness.CreateAsync("tcp", Roomy(), withGateway: true, useActor: UseActor);
        var options = CliParser.Parse(["swarm", "--clients", "8", "--with-authority", "--duration", "2"]).Options! with { Port = harness.Port };
        var output = new StringWriter();

        int exit = await LiveRunner.RunAsync(options, output, Quick, CancellationToken.None);

        string text = output.ToString();
        Assert.Equal(0, exit);
        Assert.Contains("summary: nodes=9 joined=9 errors=0", text);
        Assert.Equal(9, text.Split('\n').Count(l => l.Contains("welcome:", StringComparison.Ordinal)));
        Assert.Contains("roles=Authority", text);
        Assert.Contains("connected=9/9", text);
        await Task.Delay(300);
        Assert.Empty(harness.Gateway!.AdmittedNodes);
    }

    [Fact]
    public async Task SingleClientAndAuthorityPrintWelcomeAndRtt()
    {
        await using var harness = (TcpHarness)await NetHarness.CreateAsync("tcp", Roomy(), withGateway: true, useActor: UseActor);
        foreach (var command in new[] { "client", "authority" })
        {
            var options = CliParser.Parse([command, "--duration", "1", "--name", "Solo" + command]).Options! with { Port = harness.Port };
            var output = new StringWriter();
            int exit = await LiveRunner.RunAsync(options, output, Quick, CancellationToken.None);
            Assert.Equal(0, exit);
            Assert.Contains("welcome:", output.ToString());
            Assert.Contains("rtt=", output.ToString());
            Assert.Contains("errors=0", output.ToString());
        }
    }

    [Fact]
    public async Task CancellationEndsCleanly()
    {
        await using var harness = (TcpHarness)await NetHarness.CreateAsync("tcp", Roomy(), withGateway: true, useActor: UseActor);
        var options = CliParser.Parse(["client"]).Options! with { Port = harness.Port };
        using var cts = new CancellationTokenSource(TimeSpan.FromMilliseconds(600));
        Assert.Equal(0, await LiveRunner.RunAsync(options, new StringWriter(), Quick, cts.Token));
    }

    [Fact]
    public async Task UnreachableServerReportsErrorsAndNonZeroExit()
    {
        var options = CliParser.Parse(["client", "--duration", "10", "--server", "127.0.0.1:1"]).Options!;
        var output = new StringWriter();
        Assert.Equal(1, await LiveRunner.RunAsync(options, output, Quick, CancellationToken.None));
        Assert.Contains("connect failed", output.ToString());
    }

    [Fact]
    public async Task ANodeWhoseHandshakeTimesOutReconnectsLikeTheRealMod()
    {
        // CI run 47414594818: a stalled server answered 2 of 5 bots after the client-side handshake timeout and the swarm failed on it.
        await using var harness = (TcpHarness)await NetHarness.CreateAsync("tcp", Roomy(), withGateway: true, useActor: UseActor);
        var front = new System.Net.Sockets.TcpListener(System.Net.IPAddress.Loopback, 0);
        front.Start();
        int frontPort = ((System.Net.IPEndPoint)front.LocalEndpoint).Port;
        int accepted = 0;
        using var stop = new CancellationTokenSource();
        var silent = new List<System.Net.Sockets.TcpClient>();
        var acceptLoop = Task.Run(async () =>
        {
            try
            {
                while (true)
                {
                    var inbound = await front.AcceptTcpClientAsync(stop.Token);
                    if (Interlocked.Increment(ref accepted) == 1)
                    {
                        silent.Add(inbound); // the first handshake never gets a ServerHello
                        continue;
                    }

                    var upstream = new System.Net.Sockets.TcpClient();
                    await upstream.ConnectAsync(System.Net.IPAddress.Loopback, harness.Port, stop.Token);
                    _ = Task.Run(() => inbound.GetStream().CopyToAsync(upstream.GetStream(), stop.Token), stop.Token);
                    _ = Task.Run(() => upstream.GetStream().CopyToAsync(inbound.GetStream(), stop.Token), stop.Token);
                }
            }
            catch (OperationCanceledException)
            {
            }
        });

        var options = CliParser.Parse(["client", "--duration", "2"]).Options! with { Port = frontPort };
        var output = new StringWriter();
        int exit = await LiveRunner.RunAsync(options, output, Quick with { HandshakeTimeout = TimeSpan.FromMilliseconds(400) }, CancellationToken.None);

        string text = output.ToString();
        await stop.CancelAsync();
        front.Stop();
        await acceptLoop;
        foreach (var c in silent)
        {
            c.Dispose();
        }

        Assert.Equal(0, exit);
        Assert.Contains("handshake timed out (attempt 1 of 3), reconnecting", text);
        Assert.Contains("welcome:", text);
        Assert.Contains("errors=0", text);
    }

    [Fact]
    public void TheHandshakeRetryIsJitteredDeterministicallyAndOnlyRetriesWhatARetryCanFix()
    {
        Assert.True(LiveRunner.IsRetryableHandshake(DisconnectCode.HandshakeTimeout, afterTimeout: false));
        Assert.False(LiveRunner.IsRetryableHandshake(DisconnectCode.RateLimited, afterTimeout: false));
        Assert.False(LiveRunner.IsRetryableHandshake(DisconnectCode.NameTaken, afterTimeout: false));
        Assert.True(LiveRunner.IsRetryableHandshake(DisconnectCode.RateLimited, afterTimeout: true));
        Assert.True(LiveRunner.IsRetryableHandshake(DisconnectCode.NameTaken, afterTimeout: true));
        Assert.False(LiveRunner.IsRetryableHandshake(DisconnectCode.AuthFailed, afterTimeout: true));
        Assert.False(LiveRunner.IsRetryableHandshake(DisconnectCode.GameVersionMismatch, afterTimeout: true));

        var a = LiveRunner.RetryDelay(1, "Bot01", 1);
        Assert.Equal(a, LiveRunner.RetryDelay(1, "Bot01", 1));
        var all = Enumerable.Range(1, 20).Select(i => LiveRunner.RetryDelay(1, $"Bot{i:00}", 1)).ToArray();
        Assert.All(all, d => Assert.InRange(d.TotalMilliseconds, 250, 1000));
        Assert.True(all.Distinct().Count() > 1, "the bots do not all reconnect at the same instant");
    }

    [Fact]
    public async Task InspectConnectsListensAndSummarisesTheFramesItSaw()
    {
        await using var harness = (TcpHarness)await NetHarness.CreateAsync("tcp", Roomy(), withGateway: true, useActor: UseActor);
        var options = CliParser.Parse(["inspect", "--no-join", "--duration", "1"]).Options! with { Port = harness.Port };
        var output = new StringWriter();
        Assert.Equal(0, await LiveRunner.RunAsync(options, output, Quick, CancellationToken.None));
        Assert.Contains("inspect: connected", output.ToString());
        Assert.Contains("inspect: frames-received=", output.ToString());
    }
}

/// <summary>The FakeNode live runs again with the <c>SessionActor</c> as the gateway's admission handler.</summary>
[Collection("net")]
public sealed class FakeNodeLiveActorTests : FakeNodeLiveTests
{
    protected override bool UseActor => true;
}
