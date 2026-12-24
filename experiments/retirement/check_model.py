"""Finite cross-checks for the partition and retention arguments, independent of CoD."""

from itertools import combinations, groupby, product

if not __debug__:
    raise RuntimeError("Run with Python assertions enabled.")

# Three objects, two executions, three times and all possible sets of edge constraints.
objects = range(3)
sizes = (1, 2, 5)
pairs = list(combinations(objects, 2))
partitions = [(0, 0, 0), (0, 0, 1), (0, 1, 0), (0, 1, 1), (0, 1, 2)]
times = tuple(product(range(1, 4), repeat=3))


def cost(partition, deadlines):
    # Enumerate releases independently, discarding early schedules.
    feasible = (
        r
        for r in times
        if all(r[i] >= deadlines[i] for i in objects)
        and all(partition[i] != partition[j] or r[i] == r[j] for i, j in pairs)
    )
    return min(sum(sizes[i] * (r[i] - deadlines[i]) for i in objects) for r in feasible)


values = {(p, t): cost(p, t) for p in partitions for t in times}
count = 0
for mask in range(8):
    edges = [e for k, e in enumerate(pairs) if mask & 1 << k]
    legal = [p for p in partitions if all(p[i] == p[j] for i, j in edges)]
    comp = [{i} for i in objects]
    for i, j in edges:
        union = comp[i] | comp[j]
        for k in union:
            comp[k] = union
    for a, b in product(times, repeat=2):
        count += 1
        profiles = list(zip(a, b))
        exact = [p for p in legal if values[p, a] == values[p, b] == 0]
        assert bool(exact) == all(profiles[i] == profiles[j] for i, j in edges)
        if exact:
            best = min(len(set(p)) for p in exact)
            assert best == len(set(profiles))
            assert sum(len(set(p)) == best for p in exact) == 1
        bounds = [
            sum(sizes[i] * (max(t[j] for j in comp[i]) - t[i]) for i in objects)
            for t in (a, b)
        ]
        assert all(
            values[p, t] >= bound for p in legal for t, bound in zip((a, b), bounds)
        )
        assert any([values[p, a], values[p, b]] == bounds for p in legal)
print("Retirement and retention cases checked:", count)
for layout, window in [
    ("arrival order", ("W" * 8 + "C") * 125),
    ("grouped", "W" * 1000 + "C" * 125),
    ("adjacent workspaces", "".join(["W" * 8] * 125 + ["C"] * 125)),
]:
    spans = [len(list(g)) for c, g in groupby(window) if c == "W"]
    assert len(window) == 1125 and sum(spans) == 1000
    assert max(spans) == (8 if layout == "arrival order" else 1000)
    print(layout, "largest free span in MB", max(spans))
