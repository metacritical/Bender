"""AI-authored bounded scheduling of independent subprocesses, in input order."""
from concurrent.futures import ThreadPoolExecutor


def ordered(jobs, task, items):
    if jobs == 1:
        yield from map(task, items)
        return
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        yield from pool.map(task, items)
