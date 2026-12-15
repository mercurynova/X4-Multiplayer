using X4MP.Core.Session;
using X4MP.FakeNode;
using X4MP.Proto;
using X4MP.Protocol;

namespace X4MP.Server.Tests.Saves;

/// <summary>
/// M3-25 (session 4 finding 16): an authority that loads a checkpoint again finds the world mirror rolled back to that save (entities spawned after it
/// are despawned) and is told the first net id it may hand out.
/// </summary>
public sealed class AuthorityRollbackTests
{
    private static FakeAuthoritySaveOptions Options(SaveServer server, string dir) =>
        new() { SaveBytes = 2 * 1024L * 1024, Directory = Path.Combine(server.Dir, dir) };

    [Fact]
    public async Task ARejoiningAuthorityFindsTheWorldRolledBackToTheCheckpointAndGetsTheNextFreeNetId()
    {
        await using var server = await SaveServer.StartAsync("--X4MP:Saves:AutosaveMinutes=0");
        var first = await AuthorityRig.StartAsync(server, Options(server, "auth-1"));
        await server.WaitForAsync(s => s.Phase == SessionPhase.Running, 60_000, "first checkpoint");
        await first.WaitForCheckpointStoredAsync();

        uint floor = first.Authority.NetIds.NextNetId; // everything the authority allocates from here on is not in the checkpoint
        int inCheckpoint = server.World.Count;

        await first.SpawnStationsAsync(3);
        await SaveServer.WaitUntilAsync(() => server.World.Count == inCheckpoint + 3, 15_000, "three stations in the mirror");
        Assert.True(server.World.Contains(floor));

        await first.DropAsync();
        await server.WaitForAsync(s => s.Phase == SessionPhase.AuthorityLost, 30_000, "authority lost");

        await using var second = await AuthorityRig.StartAsync(server, Options(server, "auth-2"), ready: false);
        await server.WaitForAsync(s => s.Phase == SessionPhase.AuthorityLoading, 30_000, "authority loading");
        await SaveServer.WaitUntilAsync(() => AssignFor(second) is not null, 15_000, "AuthorityAssign for the rejoined authority");

        Assert.Equal(floor, AssignFor(second)!.NextNetId);
        // F33: the string table outlives the re-host; the new authority must append above it (its fresh plan would reuse low indices for other values)
        Assert.True(server.World.Strings.Count > 0);
        Assert.Equal(server.World.Strings.NextIndex, AssignFor(second)!.StringTableNext);
        // F33b: the same authority also receives the table itself (it interns its plan by value), ahead of the AuthorityAssign
        var table = StringsFor(second, beforeAssign: true);
        Assert.Equal(server.World.Strings.Snapshot().Select(e => (e.Index, e.Kind, e.Value)), table.OrderBy(e => e.Index));
        Assert.Empty(StringsFor(first, beforeAssign: false)); // a fresh session's authority (empty table) is sent none
        await SaveServer.WaitUntilAsync(() => server.World.Count == inCheckpoint, 15_000, "post-checkpoint stations removed");
        Assert.DoesNotContain(server.World.All, e => e.NetId >= floor);
        await first.DisposeAsync();
    }

    private static List<(uint Index, StringKind Kind, string Value)> StringsFor(AuthorityRig rig, bool beforeAssign)
    {
        var result = new List<(uint, StringKind, string)>();
        lock (rig.Other)
        {
            foreach (var frame in rig.Other)
            {
                if (beforeAssign && frame.Type == MsgType.AuthorityAssign)
                {
                    break;
                }

                if (frame.Type == MsgType.StringTableAdd)
                {
                    result.AddRange(MessageRegistry.Default.Decode<StringTableAdd>(frame).UnPack().Entries.Select(e => (e.Index, e.Kind, e.Value)));
                }
            }
        }

        return result;
    }

    private static AuthorityAssignT? AssignFor(AuthorityRig rig)
    {
        lock (rig.Other)
        {
            foreach (var frame in rig.Other)
            {
                if (frame.Type == MsgType.AuthorityAssign)
                {
                    return MessageRegistry.Default.Decode<AuthorityAssign>(frame).UnPack();
                }
            }
        }

        return null;
    }
}
