"""Перевірка модуля motion: правильність і швидкість. Запускає build.sh."""
import sys
import time
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "build" / "py"))
import motion  # це наш C++


def slow_count(a, b, threshold):
    """Те саме на чистому Python: цикл по всіх пікселях."""
    changed = 0
    for x, y in zip(a.ravel().tolist(), b.ravel().tolist()):
        if abs(x - y) > threshold:
            changed += 1
    return changed


def frame(*values):
    return np.array(values, dtype=np.uint8)


passed = total = 0


def check(name, got, expected):
    global passed, total
    total += 1
    ok = got == expected
    passed += ok
    print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": отримали {got}, треба {expected}"))


def error_of(function, *args):
    try:
        function(*args)
    except Exception as error:
        return type(error).__name__
    return "немає помилки"


check("приклад з умови", motion.count_changed(frame(10, 100, 200, 50), frame(12, 160, 175, 0), 25), 2)
check("рівно threshold — не зміна", motion.count_changed(frame(0, 0), frame(25, 26), 25), 1)
check("b більше за a", motion.count_changed(frame(10), frame(200), 100), 1)
check("різниця -250 і +250", motion.count_changed(frame(0, 250), frame(250, 0), 249), 2)
check("однакові кадри", motion.count_changed(frame(7, 8, 9), frame(7, 8, 9), 0), 0)
check("порожні кадри", motion.count_changed(frame(), frame(), 10), 0)
check("різний розмір → ValueError", error_of(motion.count_changed, frame(1, 2, 3), frame(1, 2), 10), "ValueError")
check("порожній і непорожній → ValueError", error_of(motion.count_changed, frame(), frame(1, 2), 10), "ValueError")

rng = np.random.default_rng(1)
a = rng.integers(0, 256, (720, 1280), dtype=np.uint8)
b = rng.integers(0, 256, (720, 1280), dtype=np.uint8)
check("шум 1280x720 = версія на Python", motion.count_changed(a, b, 25), slow_count(a, b, 25))

print(f"\n{passed}/{total}")


def best_ms(function, repeats):
    times = []
    for _ in range(repeats):
        start = time.perf_counter()
        function(a, b, 25)
        times.append((time.perf_counter() - start) * 1000)
    return min(times)


if passed == total:
    python_ms = best_ms(slow_count, 5)
    cpp_ms = best_ms(motion.count_changed, 50)
    print(f"\nкадр 1280x720: Python {python_ms:.1f} мс, C++ {cpp_ms:.3f} мс → у {python_ms / cpp_ms:.0f} разів швидше")
    print("бюджет одного кадру при 30 fps — 33 мс")

sys.exit(passed != total)
