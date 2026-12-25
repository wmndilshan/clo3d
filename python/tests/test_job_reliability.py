"""Background jobs (phase 15): a job's recorded outcome is what happened to its work, whatever else goes wrong."""
import asyncio
import gc
import struct
import sys

import pytest

from python.design import render_job
from python.jobs.job_manager import JobManager, JobStatus


async def _broken_listener(event):
    raise RuntimeError("listener went away")


def test_failing_listener_does_not_change_the_outcome():
    async def run():
        m = JobManager()

        async def good():
            return {"x": 1}

        async def bad():
            raise ValueError("work failed")

        a, b = m.create_job("a"), m.create_job("b")
        await m.start_job(a.job_id, good, _broken_listener)
        await m.start_job(b.job_id, bad, _broken_listener)
        assert (a.status, a.result, a.error) == (JobStatus.COMPLETED, {"x": 1}, None)
        assert (b.status, b.error) == (JobStatus.FAILED, "work failed")

    asyncio.run(run())


def test_started_jobs_survive_garbage_collection_and_are_released_when_done():
    async def run():
        m = JobManager()
        jobs = [m.create_job(f"j{i}") for i in range(50)]

        def start(job):
            async def work():
                # Only this frame refers to the future, so only the task refers to the frame.
                fut = asyncio.get_running_loop().create_future()
                asyncio.get_running_loop().call_later(0.05, lambda: fut.done() or fut.set_result(None))
                await fut
                return {"ok": True}
            m.start_job(job.job_id, work)

        for j in jobs:
            start(j)
        assert len(m._tasks) == 50
        for _ in range(5):
            gc.collect()
            await asyncio.sleep(0.02)
        while m._tasks:
            await asyncio.sleep(0.01)
        assert {j.status for j in jobs} == {JobStatus.COMPLETED}

    asyncio.run(run())


def test_job_interrupted_by_shutdown_is_not_left_running():
    async def run():
        m = JobManager()
        started = asyncio.Event()

        async def work():
            started.set()
            await asyncio.Event().wait()

        job = m.create_job("j")
        task = m.start_job(job.job_id, work)
        await started.wait()
        task.cancel()
        with pytest.raises(asyncio.CancelledError):
            await task
        assert job.status == JobStatus.CANCELLED

    asyncio.run(run())


# ---- renderer: a stand-in program that behaves as told ----------------------------------------------------------------
PNG = b"\x89PNG\r\n\x1a\n" + b"\0\0\0\rIHDR" + struct.pack(">II", 4, 3) + b"\0" * 20


@pytest.fixture
def renderer(tmp_path, monkeypatch):
    script = tmp_path / "fake_renderer.py"
    monkeypatch.setenv("CLO3D_RENDER_DIR", str(tmp_path / "out"))
    monkeypatch.setattr(render_job, "desktop_binary", lambda: sys.executable)
    real = asyncio.create_subprocess_exec

    async def spawn(exe, *args, **kw):
        return await real(exe, str(script), *args, **kw)

    monkeypatch.setattr(render_job.asyncio, "create_subprocess_exec", spawn)
    doc = tmp_path / "d.json"
    doc.write_text("{}")

    def behave(body):
        script.write_text("import sys, time\nout = sys.argv[sys.argv.index('--render') + 1]\n" + body)
        return str(doc)

    return behave, tmp_path / "out"


def test_failed_or_cancelled_render_keeps_the_previous_picture(renderer):
    behave, out = renderer
    good = behave(f"open(out, 'wb').write({PNG!r})\n")
    r = asyncio.run(render_job.run_render(good, "p.png"))
    assert r["image"]["width"] == 4 and (out / "p.png").read_bytes() == PNG

    with pytest.raises(RuntimeError, match="RENDER_FAILED"):
        asyncio.run(render_job.run_render(behave("sys.exit(5)\n"), "p.png"))
    with pytest.raises(ValueError):
        asyncio.run(render_job.run_render(behave("open(out, 'wb').write(b'half')\n"), "p.png"))
    slow = behave("open(out, 'wb').write(b'half'); time.sleep(60)\n")
    assert asyncio.run(render_job.run_render(slow, "p.png", is_cancelled=lambda: True)) == {"cancelled": True}

    async def interrupted():
        t = asyncio.create_task(render_job.run_render(slow, "p.png"))
        await asyncio.sleep(0.5)
        t.cancel()
        with pytest.raises(asyncio.CancelledError):
            await t

    asyncio.run(interrupted())   # returns at once: the 60 s program was ended
    assert (out / "p.png").read_bytes() == PNG
    assert [f.name for f in out.iterdir()] == ["p.png"]
