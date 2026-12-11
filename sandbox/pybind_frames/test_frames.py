"""Перевірка модуля frames: дані, відсутність копії, час життя кадру. Запускає build.sh."""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "build" / "py"))
import frames  # це наш C++

W, H = 1280, 720
expected = ((np.arange(W) + np.arange(H)[:, None]) % 256).astype(np.uint8)

passed = total = 0


def check(name, got, want):
    global passed, total
    total += 1
    ok = got == want
    passed += ok
    # flush: якщо модуль упаде, уже надруковані рядки не загубляться
    print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": отримали {got}, треба {want}"), flush=True)


image = frames.capture(W, H)
check("розмір масиву", image.shape, (H, W))
check("кадр живий, поки живий масив", frames.alive(), 1)
check("пікселі правильні", bool((image == expected).all()), True)
check("без копії: та сама адреса", image.ctypes.data == frames.last_address(), True)

row = image[5]
del image
check("масив видалено, але зріз тримає кадр", frames.alive(), 1)
check("зріз читає правильні дані", bool((row == expected[5]).all()), True)

del row
check("зріз видалено → кадр звільнено", frames.alive(), 0)

for _ in range(100):
    image = frames.capture(W, H)
del image
check("100 кадрів у циклі → жодного витоку", frames.alive(), 0)

print(f"\n{passed}/{total}")
sys.exit(passed != total)
