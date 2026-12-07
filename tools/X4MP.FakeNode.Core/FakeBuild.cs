using X4MP.Protocol.Client;

namespace X4MP.FakeNode;

/// <summary>The game build the fake nodes and fake saves claim: one source, the <see cref="NodeClientOptions.GameBuild"/> default ("900-634655").</summary>
public static class FakeBuild
{
    /// <summary>The build number part ("634655").</summary>
    public static string Number { get; } = new NodeClientOptions().GameBuild.Split('-')[^1];
}
