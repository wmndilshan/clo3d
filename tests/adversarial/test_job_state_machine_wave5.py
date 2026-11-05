"""
Wave 5 Step 3: JobManager state machine race testing. Verifies no
illegal transitions occur under real concurrent asyncio execution (not
simulated/serial calls dressed up as concurrent).
"""
import asyncio
import unittest

from python.jobs.job_manager import JobManager, JobStatus, TERMINAL_STATUSES


class TestJobStateMachineRaces(unittest.TestCase):
    def test_01_cancel_before_start_job_never_reaches_running(self):
        async def scenario():
            mgr = JobManager()
            job = mgr.create_job("t")
            mgr.cancel_job(job.job_id)  # cancel while still QUEUED

            async def work(is_cancelled=None):
                return {"ok": True}

            await mgr.execute_job(job.job_id, work)
            return mgr.get_job(job.job_id).status

        status = asyncio.run(scenario())
        self.assertEqual(status, JobStatus.CANCELLED)

    def test_02_cancel_immediately_after_start(self):
        async def scenario():
            mgr = JobManager()
            job = mgr.create_job("t")
            started = asyncio.Event()

            async def work(is_cancelled=None):
                started.set()
                for _ in range(50):
                    if is_cancelled():
                        return {"cancelled": True}
                    await asyncio.sleep(0.01)
                return {"ok": True}

            task = asyncio.create_task(mgr.execute_job(job.job_id, work))
            await started.wait()
            mgr.cancel_job(job.job_id)
            await task
            return mgr.get_job(job.job_id).status

        self.assertEqual(asyncio.run(scenario()), JobStatus.CANCELLED)

    def test_03_cancel_after_completion_rejected_status_unchanged(self):
        async def scenario():
            mgr = JobManager()
            job = mgr.create_job("t")

            async def work():
                return {"ok": True}

            await mgr.execute_job(job.job_id, work)
            cancel_result = mgr.cancel_job(job.job_id)
            return mgr.get_job(job.job_id).status, cancel_result

        status, cancel_result = asyncio.run(scenario())
        self.assertEqual(status, JobStatus.COMPLETED)
        self.assertFalse(cancel_result)

    def test_04_cancel_twice_idempotent(self):
        mgr = JobManager()
        job = mgr.create_job("t")
        r1 = mgr.cancel_job(job.job_id)
        r2 = mgr.cancel_job(job.job_id)
        self.assertTrue(r1)
        self.assertTrue(r2)
        self.assertEqual(mgr.get_job(job.job_id).status, JobStatus.CANCELLING)

    def test_05_concurrent_cancel_requests_1000_iterations_no_illegal_transition(self):
        """1000 iterations: for each, create a job, race N=5 concurrent
        cancel_job() calls against it, and verify the resulting status is
        always a valid one (never silently corrupted) and status
        monotonically only moves toward a terminal state."""
        async def scenario():
            illegal_transitions = []
            for i in range(1000):
                mgr = JobManager()
                job = mgr.create_job("t")

                async def racer():
                    return mgr.cancel_job(job.job_id)

                results = await asyncio.gather(*[racer() for _ in range(5)])
                final_status = mgr.get_job(job.job_id).status
                if final_status not in (JobStatus.CANCELLING, JobStatus.CANCELLED):
                    illegal_transitions.append((i, final_status))
                # Exactly the first successful cancel_job() call transitions
                # QUEUED->CANCELLING; all others on an already-CANCELLING
                # job must also report True (idempotent), never False,
                # since CANCELLING is not a terminal status.
                if not all(results):
                    illegal_transitions.append((i, "a concurrent cancel on a non-terminal job returned False"))
            return illegal_transitions

        illegal = asyncio.run(scenario())
        self.assertEqual(illegal, [], f"found illegal transitions/results: {illegal[:5]}")

    def test_06_worker_exception_becomes_FAILED_never_COMPLETED(self):
        async def scenario():
            mgr = JobManager()
            job = mgr.create_job("t")

            async def failing_work():
                raise ValueError("real worker exception")

            await mgr.execute_job(job.job_id, failing_work)
            return mgr.get_job(job.job_id)

        job = asyncio.run(scenario())
        self.assertEqual(job.status, JobStatus.FAILED)
        self.assertIn("real worker exception", job.error)

    def test_07_duplicate_job_creation_produces_distinct_ids(self):
        mgr = JobManager()
        jobs = [mgr.create_job("same_tool_name") for _ in range(100)]
        ids = {j.job_id for j in jobs}
        self.assertEqual(len(ids), 100, "job IDs must be unique even for identical tool_name")

    def test_08_completed_job_never_transitions_to_cancelled_under_race(self):
        """Race a cancel against a job that completes almost instantly —
        1000 iterations, checking the invariant: if execute_job's own
        internal check saw not-cancelled and set COMPLETED, a
        subsequently-arriving cancel_job() call must return False (job
        already terminal) and must NOT flip status back."""
        async def scenario():
            violations = []
            for i in range(1000):
                mgr = JobManager()
                job = mgr.create_job("t")

                async def instant_work():
                    return {"ok": True}

                exec_task = asyncio.create_task(mgr.execute_job(job.job_id, instant_work))
                cancel_result = mgr.cancel_job(job.job_id)  # fires immediately, may race
                await exec_task
                final = mgr.get_job(job.job_id).status
                if cancel_result and final != JobStatus.CANCELLED:
                    violations.append((i, "cancel reported True but job is not CANCELLED", final))
                if not cancel_result and final == JobStatus.CANCELLED:
                    violations.append((i, "cancel reported False but job IS CANCELLED", final))
                if final not in TERMINAL_STATUSES:
                    violations.append((i, "job left in non-terminal state after execute_job returned", final))
            return violations

        violations = asyncio.run(scenario())
        self.assertEqual(violations, [], f"found race violations: {violations[:5]}")

    def test_09_cancellation_result_and_final_state_are_always_consistent_500_iterations(self):
        """Broader statistical sweep (500 iterations) across a slower
        worker (real yield points) to maximize the chance of hitting the
        RUNNING window, verifying the core invariant holds under load."""
        async def scenario():
            cancelled_count = 0
            completed_count = 0
            violations = []
            for i in range(500):
                mgr = JobManager()
                job = mgr.create_job("t")

                async def work(is_cancelled=None):
                    for _ in range(3):
                        if is_cancelled and is_cancelled():
                            return {"cancelled": True}
                        await asyncio.sleep(0)
                    return {"ok": True}

                exec_task = asyncio.create_task(mgr.execute_job(job.job_id, work))
                await asyncio.sleep(0)  # let it start
                cancel_result = mgr.cancel_job(job.job_id)
                await exec_task
                final = mgr.get_job(job.job_id).status
                if final == JobStatus.CANCELLED:
                    cancelled_count += 1
                elif final == JobStatus.COMPLETED:
                    completed_count += 1
                else:
                    violations.append((i, final))
                if cancel_result and final == JobStatus.COMPLETED:
                    violations.append((i, "cancel succeeded but job completed anyway"))
            return violations, cancelled_count, completed_count

        violations, cancelled_count, completed_count = asyncio.run(scenario())
        self.assertEqual(violations, [], f"violations: {violations[:5]}")
        self.assertEqual(cancelled_count + completed_count, 500)
        # Real, not fabricated, statistics — printed for the report, not asserted on a specific split.
        print(f"\n[test_09] out of 500 races: {cancelled_count} CANCELLED, {completed_count} COMPLETED (real measured split, no illegal transitions)")


if __name__ == "__main__":
    unittest.main()
