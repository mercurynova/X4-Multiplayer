using System.Security.Cryptography;
using Google.FlatBuffers;
using X4MP.Core.Saves;
using X4MP.Core.Session;
using X4MP.Core.Tests.Session;
using X4MP.Core.World;
using X4MP.Proto;

namespace X4MP.Core.Tests.Saves;

/// <summary>
/// CI run 49577242224 (UploadKill run 21): the authority's socket drops (the service aborts its uploads and forgets them), the authority
/// reconnects and sends <c>SaveUploadBegin</c> again for the same file while the aborted worker may still hold the <c>.part</c> file. The new
/// worker must wait for it, which only works when the service tracks workers by part file and not through its table of live uploads.
/// </summary>
public sealed class UploadResumeAfterDisconnectTests : IDisposable
{
    private readonly string _dir = Path.Combine(Path.GetTempPath(), "x4mp-upload-dc-" + Guid.NewGuid().ToString("N"));

    public void Dispose()
    {
        try
        {
            Directory.Delete(_dir, recursive: true);
        }
        catch (IOException)
        {
        }
    }

    private static FlatBufferBuilder Begin(CheckpointId checkpoint, byte[] sha, long size)
    {
        var fbb = new FlatBufferBuilder(128);
        var shaOffset = SaveUploadBegin.CreateSha256Vector(fbb, sha);
        var name = fbb.CreateString("x");
        fbb.Finish(SaveUploadBegin.CreateSaveUploadBegin(fbb, checkpoint.ToWire(), UploadKind.Save, (ulong)size, shaOffset, name, true).Value);
        return fbb;
    }

    [Fact]
    public async Task AReconnectedAuthoritysBeginWaitsForTheWorkerTheDropAborted()
    {
        var saves = new SaveService(() => new SaveOptions(), new SaveFileStore(_dir), new InMemorySaveCatalog(), new WorldMirror());
        var oldWorkerStillUnwinding = new TaskCompletionSource();
        saves.HoldWorkerForTest = oldWorkerStillUnwinding.Task; // the first worker counts as running until the test lets it end
        await using var rig = new ActorRig(null, null, null, [saves]);
        var checkpoint = new CheckpointId(7, 9);
        byte[] sha = SHA256.HashData([1, 2, 3]);

        var first = await rig.JoinAuthorityAsync("Boss");
        await rig.SendAsync(first, MsgType.SaveUploadBegin, Begin(checkpoint, sha, 4096));
        var firstUpload = Assert.Single(saves.UploadsForTest);
        Assert.Empty(firstUpload.WaitFor);
        Assert.Single(first.Connection.SentOf(MsgType.SaveUploadAccept));

        // the socket drops: AuthorityGone aborts the upload and clears the table, but its worker may not have unwound
        first.Connection.Drop();
        for (int i = 0; i < 200 && (await rig.NodeAsync(first.PlayerId)).Phase != NodePhase.Detached; i++)
        {
            await Task.Delay(10);
        }

        await rig.Actor.FlushAsync();
        Assert.Empty(saves.UploadsForTest);

        var second = await rig.ResumeAsync("Boss", first);
        Assert.True(second.Accepted);
        await rig.SendAsync(second, MsgType.SaveUploadBegin, Begin(checkpoint, sha, 4096));
        var secondUpload = Assert.Single(saves.UploadsForTest);
        Assert.Contains(firstUpload.Finished, secondUpload.WaitFor);
        Assert.NotNull(secondUpload.ResolveOffset); // the offset is decided after the wait, by the worker

        // nothing is accepted (and no file is opened) while the old worker is still running
        await Task.Delay(200);
        Assert.Empty(second.Connection.SentOf(MsgType.SaveUploadAccept));
        saves.HoldWorkerForTest = null;
        oldWorkerStillUnwinding.SetResult();

        // the accept still arrives, from the worker, once the old one has ended
        for (int i = 0; i < 500 && second.Connection.SentOf(MsgType.SaveUploadAccept).Count == 0; i++)
        {
            await Task.Delay(10);
        }

        Assert.Single(second.Connection.SentOf(MsgType.SaveUploadAccept));
        Assert.True(firstUpload.Finished.IsCompleted);
    }
}
