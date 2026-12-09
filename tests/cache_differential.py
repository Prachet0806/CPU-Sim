"""Compare every C++ cache access with an ordered-list Python LRU."""

import random
import subprocess
import sys


def check(exe, sets, ways, line_size, seed):
    rng = random.Random(seed)
    addresses = []
    for index in range(sets):
        # Fill every way, refresh the resident lines in shuffled order,
        # then overflow the set and probe each original line.
        lines = [(tag * sets + index) * line_size for tag in range(ways)]
        addresses.extend(lines)
        rng.shuffle(lines)
        addresses.extend(lines)
        addresses.append((ways * sets + index) * line_size)
        addresses.extend(lines)
    for _ in range(3000):
        if rng.randrange(8) == 0:
            addresses.append(rng.getrandbits(64))
        else:
            addresses.append(rng.randrange(sets * (2 * ways + 1) * line_size))

    resident = [[] for _ in range(sets)]
    expected = []
    for address in addresses:
        line = address // line_size
        order = resident[line % sets]
        if line in order:
            order.remove(line)
            expected.append(2)
        else:
            if len(order) == ways:
                order.pop(0)
            expected.append(9)
        order.append(line)

    result = subprocess.run(
        [exe],
        input=" ".join(map(str, [sets, ways, line_size, *addresses])),
        capture_output=True,
        text=True,
        check=True,
    )
    actual = list(map(int, result.stdout.split()))
    geometry = f"{sets} sets, {ways} ways, {line_size}-byte lines, seed {seed}"
    if len(actual) != len(expected) + 3:
        raise AssertionError(f"{geometry}: unexpected trace output size")
    for step, (observed, wanted) in enumerate(zip(actual, expected)):
        if observed != wanted:
            raise AssertionError(
                f"{geometry}, access {step} at {addresses[step]:#x}: "
                f"expected latency {wanted}, got {observed}"
            )
    hits = expected.count(2)
    if actual[-3:] != [hits, len(expected) - hits, len(expected)]:
        raise AssertionError(f"{geometry}: incorrect total counters {actual[-3:]}")


if __name__ == "__main__":
    for ways in (1, 2, 4, 8):
        for sets, line_size in ((1, 16), (4, 64), (16, 8)):
            for seed in (17, 103, 2026):
                check(sys.argv[1], sets, ways, line_size, seed)
