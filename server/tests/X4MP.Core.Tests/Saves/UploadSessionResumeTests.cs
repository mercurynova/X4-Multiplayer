using System.IO.Compression;
using System.Security.Cryptography;
using Google.FlatBuffers;
using X4MP.Core.Net;
using X4MP.Core.Tests.Session;
using X4MP.Core.Saves;
using X4MP.Core.World;
using X4MP.Proto;

namespace X4MP.Core.Tests.Saves;

/// <summary>
/// CI run 47414594818 (UploadKill run 40): a connection killed before the first chunk, then a Begin that resumes from offset 0, was answered
/// <c>Aborted</c> ("storage error") because the aborted worker still had the <c>.part</c> file open when the new worker opened it. The new worker
/// has to wait for the old one to end.
/// </summary>
public sealed class UploadSessionResumeTests : IDisposable
{
    private readonly string _dir = Path.Combine(Path.GetTempPath(), "x4mp-upload-" + Guid.NewGuid().ToString("N"));

    public UploadSessionResumeTests() => Directory.CreateDirectory(_dir);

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

    private UploadSession Make(uint id, IReadOnlyList<Task>? waitFor = null) =>
        new(id, 1, "Host", null!, default(CheckpointId), UploadKind.Save, new string('a', 64), 10, "x", true, Path.Combine(_dir, "a.part"), 0, false, 1024, DateTimeOffset.UtcNow)
        {
            WaitFor = waitFor ?? [],
        };

    private async Task<(UploadSession Session, Task<UploadOutcome> Run)> OldWorkerHoldingThePartFileAsync()
    {
        var old = Make(1);
        var oldRun = Task.Run(old.RunAsync);
        old.Finished = oldRun;
        string part = Path.Combine(_dir, "a.part");
        for (int i = 0; i < 500 && !File.Exists(part); i++)
        {
            await Task.Delay(10);
        }

        Assert.True(File.Exists(part), "the old worker opened the part file");
        return (old, oldRun);
    }

    [Fact]
    public async Task ANewWorkerWaitsForTheAbortedOneToReleaseThePartFile()
    {
        var (old, oldRun) = await OldWorkerHoldingThePartFileAsync();
        old.Abort();
        var next = Make(2, [oldRun]);
        var run = Task.Run(next.RunAsync);
        next.PostEnd();

        var outcome = await run.WaitAsync(TimeSpan.FromSeconds(10));
        Assert.True((await oldRun).Aborted);
        // it got as far as the protocol check (no bytes arrived), not a sharing violation on the file
        Assert.StartsWith("incomplete", outcome.Detail, StringComparison.Ordinal);
    }

    private static byte[] Chunk(uint id, long offset, byte[] all, int count)
    {
        var fbb = new FlatBufferBuilder(count + 64);
        var data = SaveChunk.CreateDataVectorBlock(fbb, new ArraySegment<byte>(all, (int)offset, count));
        fbb.Finish(SaveChunk.CreateSaveChunk(fbb, id, (ulong)offset, data).Value);
        return fbb.SizedByteArray();
    }

    private static byte[] MakeSave()
    {
        var xml = "<?xml version=\"1.0\"?><savegame><info><save name=\"x\" date=\"1\"/><game id=\"X4\" version=\"900\" build=\"634655\"/></info>"
            + string.Concat(Enumerable.Range(0, 400).Select(i => $"<e i=\"{i * 7919 % 1000}\"/>")) + "</savegame>";
        using var ms = new MemoryStream();
        using (var gz = new GZipStream(ms, CompressionLevel.NoCompression, leaveOpen: true))
        {
            gz.Write(System.Text.Encoding.UTF8.GetBytes(xml));
        }

        return ms.ToArray();
    }

    /// <summary>
    /// The offset promised in the SaveUploadAccept has to equal the part file once the old worker has ended, even when the old worker still had
    /// queued chunks to write when the new Begin arrived (it is decided after the wait, not at Begin time).
    /// </summary>
    [Fact]
    public async Task TheResumeOffsetIsDecidedAfterTheOldWorkerHasEndedAndMatchesThePartFile()
    {
        byte[] save = MakeSave();
        string sha = Convert.ToHexStringLower(SHA256.HashData(save));
        string part = Path.Combine(_dir, "b.part");
        const int chunk = 64;
        var conn = new FakeConnection(TimeProvider.System);

        UploadSession New(uint id, IReadOnlyList<Task>? wait = null) =>
            new(id, 1, "Host", conn, default(CheckpointId), UploadKind.Save, sha, save.Length, "x", true, part, 0, false, chunk, DateTimeOffset.UtcNow)
            {
                WaitFor = wait ?? [],
            };

        var old = New(1);
        for (int i = 0; i < 4; i++)
        {
            old.PostChunk(Chunk(1, i * chunk, save, chunk)); // queued before the worker even starts
        }

        var oldRun = Task.Run(old.RunAsync);
        old.Finished = oldRun;
        old.Abort();

        var next = New(2, [oldRun]);
        var accepted = new TaskCompletionSource<long>(TaskCreationOptions.RunContinuationsAsynchronously);
        next.ResolveOffset = () => (false, File.Exists(part) ? new FileInfo(part).Length : 0);
        next.Accepted = offset => accepted.TrySetResult(offset);
        var run = Task.Run(next.RunAsync);

        long offset = await accepted.Task.WaitAsync(TimeSpan.FromSeconds(10));
        Assert.True(oldRun.IsCompleted, "the offset was decided only after the old worker ended");
        long onDisk = File.Exists(part) ? new FileInfo(part).Length : 0;
        Assert.Equal(onDisk, offset);
        Assert.Equal(0, offset % chunk);

        for (long pos = offset; pos < save.Length; pos += chunk)
        {
            next.PostChunk(Chunk(2, pos, save, (int)Math.Min(chunk, save.Length - pos)));
        }

        next.PostEnd();
        var outcome = await run.WaitAsync(TimeSpan.FromSeconds(10));
        Assert.Equal(SaveStoreResult.Stored, outcome.Result);
        Assert.Equal(sha, Convert.ToHexStringLower(SHA256.HashData(File.ReadAllBytes(part))));
    }
}
