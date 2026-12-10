// Мок 2, питання 6. Зависання з CPU 0%: знайти причину дебагером.
//
// Модель pi-tracker: потік камери і потік рекордера ділять два м'ютекси.
// Кожен потік має зробити 1000 ітерацій, після чого програма друкує "done".
// Насправді вона майже завжди зависає за частку секунди, і CPU = 0%.
//
// Завдання:
//   1. Зібрати й запустити під дебагером (команди внизу). Почекати 1–2 с і
//      натиснути Pause (⏸).
//   2. У панелі CALL STACK розгорнути КОЖЕН потік. Верхні рядки стеку будуть
//      системні (__psynch_mutexwait, std::mutex::lock). Клацнути нижче, на
//      captureLoop / recorderLoop, і редактор покаже рядок у цьому файлі.
//      Для кожного потоку з'ясувати:
//        - на якому рядку він стоїть;
//        - який м'ютекс він УЖЕ тримає, а на який ЧЕКАЄ.
//      Це те саме, що `thread apply all bt` у gdb на дроні.
//   3. Пояснити словами, чому жоден потік не може продовжити.
//   4. Виправити самому і переконатися, що друкується "done".
//
// На Mac власника м'ютекса у Variables не видно (pthread_mutex_t закритий).
// Тому, що потік уже тримає, видно з коду: які lock_guard він уже пройшов.
// На Linux у gdb: `p cameraMtx` → поле __owner = TID потоку-власника.
//
// Без дебагера, поки програма висить, в іншому терміналі:
//   Mac:      sample <pid> 1          (стеки всіх потоків; pid друкується на
//   старті)
//             ps -M -p <pid>          (потоки і їхній %CPU)
//   Linux/Pi: ps -L -o tid,stat,wchan:20,comm -p <pid>
//             sudo gdb -p <pid> -batch -ex "thread apply all bt"
//
// Збірка для дебагу (Mac, з кореня репозиторію):
//   clang++ -std=c++20 -g -O0 sandbox/m2_deadlock.cpp -o build/m2_deadlock
//
// Конфіг для .vscode/launch.json (CodeLLDB), додати в "configurations":
//   {
//     "name": "sandbox: m2_deadlock",
//     "type": "lldb",
//     "request": "launch",
//     "program": "${workspaceFolder}/build/m2_deadlock",
//     "cwd": "${workspaceFolder}"
//   }

#include <cstdio>
#include <mutex>
#include <thread>
#include <unistd.h>

std::mutex cameraMtx;   // захищає стан камери (captured)
std::mutex recorderMtx; // захищає стан рекордера (recorded)
int captured = 0;
int recorded = 0;
int maxLag = 0;

constexpr int kIterations = 1000;

// Потік камери: отримав кадр (cameraMtx), потім віддає його рекордеру
// (recorderMtx).
void captureLoop() {
  for (int i = 0; i < kIterations; ++i) {
    {
      std::lock_guard cam(cameraMtx);
      ++captured;
      usleep(100); // "обробка кадру"
    }

    {
      std::lock_guard rec(recorderMtx);
      ++recorded;
    }
  }
}

// Потік рекордера: перевіряє свій стан (recorderMtx), потім питає камеру,
// скільки кадрів вона зняла (cameraMtx), щоб порахувати відставання.
//
// Фікс:
//   - deadlock: captureLoop ніколи не тримає два м'ютекси одночасно (ваш фікс);
//   - data race: рядок з lag читає ДВІ змінні з різними м'ютексами, тому
//     потрібні обидва одночасно. std::scoped_lock бере кілька м'ютексів
//     без deadlock (усередині std::lock: якщо другий зайнятий — відпускає
//     перший і пробує знову), тож порядок аргументів неважливий.
void recorderLoop() {
  for (int i = 0; i < kIterations; ++i) {
    {
      std::lock_guard rec(recorderMtx);
      usleep(100); // "запис на диск"
    }
    {
      std::scoped_lock both(cameraMtx, recorderMtx);
      int lag = captured - recorded;  // узгоджена пара: обидва значення з одного моменту
      if (lag > maxLag) {
        maxLag = lag;
      }
    }
  }
}

int main() {
  std::printf("pid %d\n", getpid());
  std::fflush(stdout);

  std::thread camera(captureLoop);
  std::thread recorder(recorderLoop);
  camera.join();
  recorder.join();

  std::printf("done: captured=%d recorded=%d maxLag=%d\n", captured, recorded,
              maxLag);
}
