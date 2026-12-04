using X4MP.Core.Net;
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

    [Fact]
    public async Task WithoutWaitingTheOpenFileOfTheOldWorkerRefusesTheNewOne()
    {
        // the reproduction of the race: documents why WaitFor exists (this is what a resume used to hit)
        var (old, oldRun) = await OldWorkerHoldingThePartFileAsync();
        var next = Make(2);
        var outcome = await Task.Run(next.RunAsync).WaitAsync(TimeSpan.FromSeconds(10));
        Assert.StartsWith("storage error", outcome.Detail, StringComparison.Ordinal);
        old.Abort();
        await oldRun;
    }
}
