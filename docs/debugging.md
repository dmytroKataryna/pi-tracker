Що означають -O0, -O2, -O3, -Os?
    Рівень оптимізації: наскільки сильно компілятор переробляє код, щоб він працював швидше.
    -O0 — майже без оптимізацій: кожен рядок C++ стає «чесними» інструкціями, кожна змінна лежить у пам'яті. Для налагодження.
    -O2 — вбудовує дрібні функції (inline), тримає змінні в регістрах, викидає «зайві» читання й записи, переставляє інструкції. Стандарт для релізу.
    -O3 — ще агресивніше, наприклад векторизує цикли (SIMD). Для обчислювальних задач.
    -Os — оптимізує розмір, а не швидкість. Для мікроконтролерів.
    Типова налагоджувальна збірка: -O0 -g. Типова релізна: -O2 -DNDEBUG.

Що робить -DNDEBUG?
    Вимикає всі assert. У релізі зникають перевірки, які спіймали б помилку,
    наприклад assert(has_value()) у hailort::Expected: без нього value() на помилці — просто UB.

Чому помилка проявляється лише з -O2, а з -O0 «працює»?
    Оптимізатор має право вважати, що в програмі немає UB, і переробляє код, спираючись на це.
    Якщо UB насправді є (гонка, звільнена пам'ять, вихід за межі, неініціалізована змінна), з -O0 вона може випадково працювати, а з -O2 ламається.
    Приклад (День 17): while (!stopRequested) зі звичайним bool з -O0 зупинявся, а з -O2 висів вічно:
    компілятор прочитав змінну один раз перед циклом. Виправлення — std::atomic<bool>.

Що означає код виходу 128 + N?
    Процес убив сигнал номер N.
    130 = SIGINT (Ctrl+C), 134 = SIGABRT (assert, abort, std::terminate), 137 = SIGKILL (kill -9, OOM),
    139 = SIGSEGV (звернення до чужої пам'яті).
    Ctrl+Z — це не завершення, а SIGTSTP: процес лише зупинено (стан T у ps), і він далі тримає камеру чи файли.

Програма падає з exit=139 щоразу в різних місцях і лише в релізі. Що робити?
    1. Прочитати симптом: 139 — SIGSEGV. Місце щоразу інше — це зіпсована пам'ять або гонка, а не проста логічна помилка.
    2. Подивитися всі попередження компілятора (-Wall -Wextra -Wconversion), до одного: вони часто вказують на справжню помилку.
    3. gdb на збірці -O2 -g: bt покаже, де впало. Але місце падіння ≠ місце помилки (див. нижче).
    4. Санітайзери — головний інструмент для таких випадків (див. нижче).
    5. Зменшити приклад: менше потоків, менші дані. Якщо раніше працювало — git bisect.

Які попередження компілятора вмикати і як їх читати?
    Окремі попередження не вмикають по одному — вмикають групи. У цьому проєкті (CMakeLists.txt і
    portable/CMakeLists.txt): add_compile_options(-Wall -Wextra -Wpedantic -Wconversion)
        -Wall         основний набір (назва обманює: це далеко не «все»)
        -Wextra       додаткові перевірки
        -Wpedantic    розширення компілятора, яких немає в стандарті C++
        -Wconversion  неявні перетворення, що можуть втратити дані (int → uint8_t, double → float)
    Назву конкретного попередження компілятор пише в кінці повідомлення — за нею й шукати в документації:
        comparison of integer expressions of different signedness: 'int' and 'size_type' [-Wsign-compare]
    -Wno-<назва> вимикає одне попередження — лише свідомо, коли зрозуміло, чому воно тут хибне.

    Групи в GCC і clang різні (перевірено: GCC 14 на Pi, clang на Mac):
                                  GCC                          clang
        -Wsign-compare            вмикає -Wall                 лише -Wextra
        -Wmismatched-new-delete   вмикає -Wall                 увімкнено завжди, навіть без прапорців
        -Wsign-conversion         НЕ входить у -Wconversion     входить у -Wconversion
    Тому завжди -Wall І -Wextra, а CI збирає обома компіляторами: на Mac з -Werror збірка може впасти там,
    де GCC мовчить (FrameDecoder: m_buffer.begin() + size_t → потрібен static_cast<ptrdiff_t>).

    Що вже траплялося в цьому проєкті (назви GCC / clang):
        -Wsign-compare                        int i < v.size() — після v.size() - 1 на порожньому векторі SIZE_MAX
        -Wreturn-local-addr / -Wreturn-stack-address    повернули посилання на локальну змінну
        -Wmismatched-new-delete               new[] … delete без []
        -Wsequence-point / -Wunsequenced      SQUARE(i++): i змінено двічі в одному виразі
        -Wmultistatement-macros (лише GCC)    макрос із кількох інструкцій під if без { }
        -Wreorder                             список ініціалізації не в порядку оголошення полів
        -Wpessimizing-move                    return std::move(local) заважає NRVO
        -Wunused-variable / -Wunused-function — щоразу вказували на справжню помилку:
                                              день 15 (функція без Yuv420View:: → undefined reference),
                                              день 17 (begin = stream[i] замість індексу), день 18 (gst_buffer_fill)
    Тиша компілятора ≠ немає помилки. Без жодного попередження (навіть з -Wall -Wextra):
        b0 & 0xC0 >> 6           >> виконується раніше за & → завжди 0 (GCC 14, день 18)
        x + 1 > x                переповнення int — UB, компілятор просто замінює на true
        -1 < 1u                  clang мовчить (GCC попереджає), результат false

Що таке санітайзери і який коли брати?
    Спеціальна збірка, яка перевіряє кожне звернення до пам'яті й повідомляє про помилку з номерами рядків.
    -fsanitize=address (ASan) — звільнена пам'ять, вихід за межі буфера, витоки. Працює на Raspberry Pi 5.
    -fsanitize=undefined (UBSan) — переповнення знакового int, неправильні перетворення, невирівняний доступ. Працює на Pi 5.
    -fsanitize=thread (TSan) — гонки даних. На Pi 5 не працює (47-бітний адресний простір), на Mac з clang працює.
    Обмеження: перевіряється лише код, зібраний із санітайзером. Помилку всередині чужої бібліотеки (libgstapp) ASan може не побачити.
    Ще одна корисна збірка без санітайзерів: -D_GLIBCXX_ASSERTIONS — перевірка меж у std::vector, std::span тощо (як IndexOutOfBounds у Java).

Як локально зібрати й запустити тести так само, як CI: з -Werror і з ASan + UBSan?
    Кожна конфігурація — у своїй теці build-*, тож перемикатися між ними можна без переконфігурування
    (build*/ уже в .gitignore). Перший cmake у новій теці завантажує googletest — це нормально.

    1) Попередження = помилки (як job "test" у CI):
        cmake -S portable -B build-werror -DCMAKE_BUILD_TYPE=Debug -DCMAKE_COMPILE_WARNING_AS_ERROR=ON
        cmake --build build-werror --parallel
        ctest --test-dir build-werror --output-on-failure

    2) ASan + UBSan (як job "sanitizers" у CI):
        Mac (clang + libc++):
        cmake -S portable -B build-asan -DCMAKE_BUILD_TYPE=Debug -DCMAKE_COMPILE_WARNING_AS_ERROR=ON \
          -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG"
        Linux / Pi (GCC + libstdc++) — те саме, але останній прапорець -D_GLIBCXX_ASSERTIONS.
        cmake --build build-asan --parallel
        ctest --test-dir build-asan --output-on-failure

    Лише частина тестів (швидше, і видно весь вивід):
        ./build-asan/unit_tests --gtest_filter='FrameDecoder.*'

    Що означають параметри:
    -DCMAKE_BUILD_TYPE=Debug — -O0 -g: без оптимізацій і з номерами рядків у звітах санітайзерів і в gdb.
    -DCMAKE_COMPILE_WARNING_AS_ERROR=ON — CMake додає -Werror: будь-яке попередження зупиняє збірку.
        Навіщо: -Wconversion, -Wunused-parameter тощо часто вказують на справжню помилку, а CI однаково впаде на них.
        Наслідок: заглушка з невикористаним параметром із -Werror не скомпілюється.
    -fsanitize=address (ASan) — вихід за межі масиву, звернення до звільненої пам'яті, подвійне звільнення.
        Програма ≈2 рази повільніша і їсть більше пам'яті — лише для тестів, не для польоту.
    -fsanitize=undefined (UBSan) — UB під час виконання: переповнення знакового int, зсув на ≥ ширину типу,
        невирівняний доступ, розіменування nullptr.
    -fno-sanitize-recover=all — після першої знайденої помилки зупинити програму (код 134).
        Без нього UBSan лише друкує "runtime error" і працює далі: процес завершується з кодом 0, тест ЗЕЛЕНИЙ,
        і помилку видно тільки в лозі. Перевірено: переповнення int без цього прапорця — exit 0, з ним — 134.
    -fno-omit-frame-pointer — не викидати покажчик кадру стека, щоб стек викликів у звіті був повним і читабельним.
    -D_GLIBCXX_ASSERTIONS (libstdc++, Linux) і -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG (libc++, Mac) —
        перевірка меж у самій стандартній бібліотеці: v[i], span::subspan, front() на порожньому тощо → abort з повідомленням.
        Навіщо поруч з ASan: читання v[5] при size() == 3, але capacity() == 10 — пам'ять «своя», тож ASan на Linux
        мовчить (exit 0), а _GLIBCXX_ASSERTIONS ловить: "Assertion '__n < this->size()' failed" (перевірено на GCC 13).

    ASan і TSan в одній збірці поєднати не можна. Гонки — окремою збіркою (на Mac; на Pi 5 TSan не працює):
        cmake -S portable -B build-tsan -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-fsanitize=thread -g -O1"
        cmake --build build-tsan --parallel && ctest --test-dir build-tsan --output-on-failure

Статичні аналізатори (clang-tidy, cppcheck) проти динамічних (санітайзери, Valgrind): у чому різниця?
(clang-tidy і cppcheck на Mac, Pi і orb не встановлені — довідка за документацією, не запускалось)
    Статичний аналіз читає код, не запускаючи програму: попередження компілятора (-Wall -Wextra — перший рівень),
    clang-tidy, cppcheck. Динамічний перевіряє програму під час роботи: ASan, UBSan, TSan, Valgrind.
                    статичний                                   динамічний
        бачить      усі шляхи коду, навіть ті,                  лише те, що справді виконалось
                    яких тести не зачіпають
        точність    бувають хибні тривоги; реальних даних       майже без хибних тривог, точний стек
                    не знає, тож багато пропускає
        ціна        без запуску, легко в CI на кожен PR         окрема збірка, повільніше (ASan ≈ 2×)
    clang-tidy — набори перевірок: bugprone-* (bugprone-use-after-move — використання після std::move),
        performance-* (performance-move-const-arg — std::move на const-об'єкті, тобто копія), modernize-*, cppcoreguidelines-*.
        Прапорці збірки бере з compile_commands.json (CMake: -DCMAKE_EXPORT_COMPILE_COMMANDS=ON)
        або запускається разом зі збіркою: -DCMAKE_CXX_CLANG_TIDY=clang-tidy.
    cppcheck — окремий інструмент: нульові вказівники, вихід за межі масиву відомого розміру, витоки,
        неініціалізовані змінні.
    Відповідь: «Потрібні обидва. Статичний — у CI на кожен PR, ловить типові помилки без тестів.
    Санітайзери — на прогоні тестів, ловлять те, що залежить від даних і часу. Один одного не замінюють».

Unit-тести проти інтеграційних. Що таке mock?
    Unit-тест перевіряє одну функцію чи клас окремо: швидко, без заліза, щоразу однаково.
        У цьому проєкті: парсери UBX і MSP на записаних байтах, кадрування, черги, LatencyStats, UniqueFd —
        усе в tests/, ганяється в CI на x86-64, arm64 і macOS.
    Інтеграційний тест перевіряє кілька справжніх частин разом: sensord зі справжнім UART і UDP,
        лідар через pty (псевдотермінал) замість заліза, ArduPilot SITL замість польотного контролера.
        Повільніший і крихкіший, зате ловить помилки на стиках.
    Підміни залежностей, щоб unit-тест не потребував заліза:
        fake  — спрощена робоча реалізація: шина, що віддає записані байти; I2C як масив регістрів
        stub  — повертає заготовлені відповіді й нічого не перевіряє
        mock  — ще й перевіряє, ЯК його викликали: з якими аргументами, скільки разів (gmock)
    Mock на gmock (перевірено з GoogleTest із build-debug):
        class MockI2c : public II2cBus {
         public:
          MOCK_METHOD(void, readRegs,
                      (std::uint8_t addr, std::uint8_t reg, std::span<std::uint8_t> out), (override));
        };
        auto bus = std::make_unique<MockI2c>();
        EXPECT_CALL(*bus, readRegs(0x68, 0x3B, testing::_))
            .WillOnce([](auto, auto, std::span<std::uint8_t> out) { out[0] = 0x40; out[1] = 0x00; });
        Mpu6050 imu(std::move(bus), 0x68);
        EXPECT_DOUBLE_EQ(imu.poll()->values[0], 1.0);          // [  PASSED  ] 1 test
    Очікування і виклик не збіглися (у тесті чекали регістр 0x3C, драйвер читає 0x3B) — тест падає з поясненням:
        Unexpected mock function call - returning directly.
          Expected arg #1: is equal to '<' (60, 0x3C)
                   Actual: ';' (59, 0x3B)
    Підмінити можна лише те, що приходить ззовні: залежність передають через інтерфейс у конструкторі (DI),
    а не створюють усередині класу.
    Android-аналогія: JUnit + Mockito (when / verify); інструментальні тести на пристрої — інтеграційні.

Скільки тестів писати на функцію?
    Не кількість, а випадки:
        звичайний випадок;
        межі: 0, 1, максимум, 0x8000 / 0x7FFF, порожній буфер, рівно повний буфер;
        помилки: битий checksum, обрізаний кадр, сміття перед кадром, кадр шматками по 1 байту (binary-data, питання 15);
        кожна гілка if, яка щось вирішує.
    Однакові за суттю входи (500 і 501 см) — один клас, досить одного тесту на клас.
    Покриття (gcov / llvm-cov) показує, які рядки тести взагалі не зачепили, але 100% покриття ≠ правильний код.
    На кожну знайдену помилку — спершу тест, що її відтворює (червоний), потім виправлення (зелений).

Як протестувати приватний метод?
    Через публічний інтерфейс: приватний метод — деталь реалізації, тестуємо поведінку, яку бачить користувач класу.
    Тоді зміни всередині класу не ламають тести.
    Якщо логіка всередині настільки складна, що хочеться тестувати окремо, — це сигнал її винести:
        у вільну функцію (namespace detail, окремий .h / .cpp) — так парсери TF-Luna і UBX живуть окремо
        від драйверів і тестуються без заліза;
        або в окремий клас, який основний клас отримує як залежність.
    Небажано: #define private public (перевизначати ключові слова заборонено), friend-тести (FRIEND_TEST у gtest) —
    тест зав'язується на нутрощі класу.
    Android-аналогія: @VisibleForTesting — робочий, але компромісний варіант того самого.

Приклад: помилка, яку видно лише з ASan
    std::vector<int> v(3, 7);
    const int *first = &v[0];
    v.push_back(8);              // vector переїхав у нову пам'ять, стару звільнив
    std::cout << *first << '\n'; // читання звільненої пам'яті
    Звичайна збірка (-O0 чи -O2): жодного попередження, друкує сміття (1432050758), exit=0 — помилка повністю тиха.
    З -fsanitize=address -g: "heap-use-after-free", читання — рядок 9, звільнення — рядок 8 (push_back), виділення — рядок 6.

Чому місце падіння не збігається з місцем помилки?
    Use-after-free: пам'ять звільнили в одному місці, а падає той, хто прийшов до неї пізніше.
    День 18: я віддав буфер у gst_app_src_push_buffer через get() замість release(), і GstBufferPtr звільнив його на } —
    а впав потік GStreamer "src:src", коли взяв цей буфер із черги. У bt не було жодної моєї функції.
    Тому після gdb варто думати «хто і коли звільнив цю пам'ять», а не лише «де впало».

Що станеться, якщо в operator= переміщення забути close старого дескриптора?
    Витік: старий номер лишається відкритим, хоча ним уже ніхто не користується. Щоразу +1 дескриптор.
    Процес має ліміт відкритих дескрипторів (ulimit -n, на Linux типово 1024). Коли його вичерпано, open/socket/accept
    повертають -1 з помилкою EMFILE "Too many open files" — ламається все одразу: порт, лог, UDP-сокет телеметрії.
    Перепідключення до порту раз на секунду: на 1022-й секунді (≈17 хв польоту) open повертає -1 (перевірено з ulimit -n 1024;
    номери 0, 1, 2 зайняті stdin/stdout/stderr).
    Не плутати з подвійним close: там навпаки — закриваємо чужий файл, який отримав той самий номер, і тихо пишемо не туди.

Як знайти витік файлових дескрипторів ще під час розробки?
    1. Юніт-тест класу-власника: після присвоєння чи деструктора старий номер закритий (fcntl(fd, F_GETFD) == -1, errno EBADF).
       У мене це UniqueFd.MoveAssignmentClosesOldFd (tests/unique_fd_test.cpp).
    2. Порахувати відкриті дескриптори «до» і «після» сценарію (наприклад, 100 перепідключень) — числа мають збігатися:
           std::size_t openFdCount() {
             std::size_t count = 0;
             for ([[maybe_unused]] const auto &entry : std::filesystem::directory_iterator("/dev/fd")) {
               ++count;
             }
             return count;
           }
       /dev/fd є і на Linux, і на Mac (перевірено: 5 витоків → before 4, after 9).
       У програмі: раз на хвилину писати в лог "open fds: N". Число, що в довгому прогоні лише росте, — витік.
    3. Зменшити ліміт під час розробки: ulimit -n 64 перед запуском — витік проявиться за хвилину на столі, а не в польоті.
    4. Що саме протікає в запущеному процесі: lsof -p <PID> або ls -l /proc/<PID>/fd (Linux). Той самий шлях багато разів — винуватець.
    5. Де в коді його відкрили (лише Linux): valgrind --track-fds=yes ./app — при виході стек для кожного незакритого дескриптора;
       strace -e trace=openat,close ./app — openat без парного close.
    Пастка: ASan/LeakSanitizer шукає лише витоки пам'яті. Витік дескрипторів він не бачить, «ASan чистий» тут нічого не гарантує.
    Android-аналогія: StrictMode.detectLeakedClosableObjects() (CloseGuard). У C++ вбудованого аналога немає, найближче — valgrind --track-fds.
    Головний захист — дизайн: результат open/socket одразу кладемо в UniqueFd, жодного «голого» int для дескриптора.

Повторення: падіння в польоті, нестабільні падіння, недійсні посилання
(Тема 6, листопад 2026)

Програма на дроні впала в польоті: у лозі лише "Segmentation fault", на столі не відтворюється. Що налаштувати ЗАЗДАЛЕГІДЬ?
    Core dump — знімок пам'яті процесу в момент смерті: стеки всіх потоків і значення змінних.
    Android-аналогія: tombstone + mapping.txt (або нестиснуті .so) для Crashlytics.
    1) Дозволити core dump:
         ulimit -c unlimited       — для запуску з терміналу (діє на цю оболонку й процеси, запущені з неї)
         LimitCORE=infinity        — у [Service] systemd-юніта (ulimit із термінала на сервіс не діє)
       Куди піде файл, вирішує /proc/sys/kernel/core_pattern. Якщо там "|.../systemd-coredump" — дампи збирає systemd:
         coredumpctl list          — усі падіння
         coredumpctl gdb sensord   — відкрити останнє падіння sensord одразу в gdb
    2) Збирати з -g (RelWithDebInfo = -O2 -g): у бінарнику з'являється таблиця «адреса → файл:рядок, імена змінних».
    3) Зберегти ТОЙ САМИЙ незрізаний бінарник, що літав (strip прибирає -g). Без нього стек — лише адреси, як без mapping.txt.
       Нова збірка з тих самих джерел не підійде: адреси можуть зсунутися (gdb попередить "core file may not match").

Що робити з core dump після посадки?
    gdb ./sensord core             (або coredumpctl gdb sensord)
        bt                         — стек потоку, що впав; читати згори вниз до першої СВОЄЇ функції
        frame 3                    — перейти в кадр №3 зі списку bt
        info locals / print x      — локальні змінні / будь-який вираз у цьому кадрі
        info threads, thread 2, bt — інші потоки (корисно, коли підозра на гонку)
    lldb: bt, frame select 3, frame variable, p x.
    З -O2 частина змінних — "<optimized out>": компілятор тримав їх лише в регістрах. Це нормально, дивитися сусідні кадри.

Витік пам'яті чи "Segmentation fault" — як відрізнити?
    Витік закінчується НЕ SIGSEGV. Коли пам'ять вичерпано, ядро вбиває процес (OOM killer):
    сигнал SIGKILL, у терміналі "Killed", код виходу 137 (128 + 9), у журналі ядра (dmesg або journalctl -k) —
    "Out of memory: Killed process 1234 (sensord)". Core dump при цьому не пишеться: SIGKILL не перехопити.
    "Segmentation fault" — SIGSEGV, код 139: звернення за поганою адресою (nullptr, звільнена пам'ять, вихід за межі).

Тест падає приблизно раз на 50 запусків, щоразу в іншому місці. Які інструменти й у якому порядку?
    «Щоразу в іншому місці» = місце падіння ≠ місце помилки: хтось раніше зіпсував пам'ять, а падає той,
    хто скористався нею пізніше. Друга типова причина — гонка потоків.
    1) ASan + UBSan (build-asan). Вони ловлять неправильний доступ У МОМЕНТ доступу, а не пізніше, і зазвичай
       уже з першого запуску: перевіряється кожне звернення, а не лише те, що випадково зачепило чужі дані.
    2) Якщо там чисто, а потоків більше одного — TSan (build-tsan на Mac; на Pi 5 не працює).
    3) Відтворити під налагоджувачем:
         ./unit_tests --gtest_filter='X.*' --gtest_repeat=200 --gtest_break_on_failure
       --gtest_shuffle — перемішати порядок тестів: інколи заважає те, що лишилося від попереднього тесту.
    ASan і TSan в одній збірці — ні. clang: "'-fsanitize=address' not allowed with '-fsanitize=thread'":
    кожен по-своєму розмічає «тіньову» пам'ять. ASan + UBSan — можна, так і зроблено в build-asan.

Відтворення на стенді: падіння, яке буває тільки на дроні
(Мок 2, питання 11; код перевірено на Mac clang і GCC 13 з ASan + UBSan, грудень 2026)

Падає тільки на дроні, на стенді — ні. Чим дрон відрізняється від стенда?
    Код той самий, а середовище — ні. Шукати треба, що саме на дроні інакше:
      Вхідні дані — справжні датчики: вібрація й наводки псують байти UART/MSP. Парсер без перевірки довжини
                    читає за межами буфера. На столі пакети завжди чисті.
      Час         — інше навантаження, перегрів → тротлінг CPU → інший порядок потоків → гонки, яких удома немає.
      Живлення    — просідання батареї. vcgencmd get_throttled: 0x0 — проблем не було, будь-що інше — було
                    недонапруження або тротлінг. Температура: vcgencmd measure_temp.
      Збірка      — на дроні Release -O2, удома Debug: UB часто проявляється лише з оптимізацією.
      Платформа   — glibc на Pi проти libc++ на Mac: на тому самому UB одна падає, інша мовчить
                    (мок 2, питання 7: Mac — terminate, Linux — тихе зависання або SIGSEGV).
      Тривалість  — години польоту: рідкісна гонка «раз на мільйон кадрів» встигає статися.

Як відтворити падіння з дрона на стенді? Порядок дій
    0) Core dump (див. вище): він каже, ДЕ впало і в якому потоці, тобто з чого почати.
    1) Санітайзери: build-asan (ASan + UBSan) працює і на Pi. TSan — лише на Mac (на Pi 5 не працює).
       Без ASan вихід за межі часто мовчить: читає сміття і завершується з exit 0 (приклад нижче).
       З ASan — падіння в момент доступу, з файлом і рядком.
    2) Ті самі вхідні дані: записати в польоті сирі байти й програти їх на стенді (див. нижче).
    3) Ті самі умови: навантажити CPU, поки програма працює, і ганяти довго:
         for i in 1 2 3 4; do yes > /dev/null & done     — 4 ядра на 100%
         kill %1 %2 %3 %4                                — прибрати навантаження
         ./unit_tests --gtest_repeat=1000                — тести в циклі
    4) Стрес-тест і фазинг парсерів: мільйони зіпсованих пакетів (див. нижче).
    5) Якщо раніше не падало — git bisect між версією, що літала без падінь, і поточною.
    Android-аналогія: падіння лише в користувачів → Crashlytics (core dump) + StrictMode (санітайзери)
    + відтворення із записаними відповідями сервера (MockWebServer).

Як записати дані в польоті й програти їх на стенді?
    Умова: парсер не знає, звідки беруться байти. Він приймає їх через feed(byte), а не читає fd сам —
    так і зроблено в msp::Parser і TfLunaParser. Тоді в польоті після кожного read() ті самі байти
    дописуються у файл:
        std::fwrite(buf, 1, n, rawLog);                  — сирі байти, як прийшли з UART
    На стенді той самий парсер читає їх із файлу:
        // replay_msp.cpp
        #include <cstdio>
        #include "pi_tracker/msp.h"
        using namespace pi_tracker;

        int main(int argc, char** argv) {
          if (argc < 2) { std::fprintf(stderr, "usage: %s flight_msp.bin\n", argv[0]); return 2; }
          std::FILE* f = std::fopen(argv[1], "rb");
          if (!f) { std::perror(argv[1]); return 1; }
          msp::Parser parser;
          std::uint8_t buf[256];
          std::size_t n = 0, frames = 0;
          while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
            for (std::size_t i = 0; i < n; ++i) {
              if (auto frame = parser.feed(buf[i])) {
                ++frames;
                if (auto a = msp::decodeAttitude(*frame))
                  std::printf("roll=%.1f pitch=%.1f yaw=%.0f\n", a->rollDeg, a->pitchDeg, a->yawDeg);
              }
            }
          }
          std::fclose(f);
          std::printf("frames=%zu checksumErrors=%zu\n", frames, parser.checksumErrors());
        }
    Збирати з санітайзерами:
        clang++ -std=c++20 -g -fsanitize=address,undefined -Iinclude replay_msp.cpp src/msp.cpp src/mavlink.cpp -o replay_msp
        ./replay_msp flight_msp.bin
    Перевірено на файлі з 4 кадрами ATTITUDE і сміттям між ними: "roll=1.5 pitch=-1.0 yaw=90" ×4,
    "frames=4 checksumErrors=0". Якщо в польоті прийшов пакет, що ламає парсер, тут він зламає його знову,
    але вже з рядком помилки від ASan.
    Для коду, що залежить від часу (таймаути, перепідключення), разом із байтами записувати мітку часу
    й довжину кожного шматка.
    Варіант без змін у програмі: socat створює пару віртуальних послідовних портів:
        socat -d -d pty,raw,echo=0 pty,raw,echo=0        — надрукує дві назви, наприклад /dev/pts/3 і /dev/pts/4
        cat flight_msp.bin > /dev/pts/4                  — програма відкриває /dev/pts/3 як свій UART
    (socat тут не перевірявся: не встановлений. На Pi: sudo apt install socat.)

Що таке фазинг і як ним перевірити парсер?
    Фазинг — подавати в код мільйони випадкових або «майже правильних» входів під ASan + UBSan і чекати падіння.
    Найкраще підходить для всього, що розбирає зовнішні байти: MSP, MAVLink, UBX, TF-Luna, NAL.

    1) Простий стрес-тест без додаткових інструментів: правильні заголовок і контрольна сума, але довільний
       розмір даних, плюс випадкове псування байтів:
        // stress_msp.cpp
        #include <cstdio>
        #include <random>
        #include <vector>
        #include "pi_tracker/msp.h"
        using namespace pi_tracker;

        int main() {
          std::mt19937 rng(12345);  // фіксоване зерно: падіння повториться при наступному запуску
          std::uniform_int_distribution<int> byte(0, 255);
          const std::uint8_t cmds[] = {msp::kApiVersion, msp::kFcVariant, msp::kFcVersion, msp::kRawImu, msp::kAttitude};
          msp::Parser parser;
          std::size_t frames = 0;
          for (int iter = 0; iter < 200'000; ++iter) {
            // правильні заголовок і сума, але довільний розмір даних — саме те, що декодери мають відкинути
            const auto size = static_cast<std::uint8_t>(byte(rng) % 24);
            const std::uint8_t cmd = cmds[byte(rng) % 5];
            std::vector<std::uint8_t> raw{'$', 'M', '>', size, cmd};
            std::uint8_t sum = size ^ cmd;
            for (int i = 0; i < size; ++i) {
              raw.push_back(static_cast<std::uint8_t>(byte(rng)));
              sum ^= raw.back();
            }
            raw.push_back(sum);
            if (byte(rng) < 16) {  // ~6% кадрів псуємо одним байтом, як вібрація чи наводка
              raw[static_cast<std::size_t>(byte(rng)) % raw.size()] = static_cast<std::uint8_t>(byte(rng));
            }
            for (const std::uint8_t b : raw) {
              if (auto f = parser.feed(b)) {
                ++frames;
                (void)msp::decodeApiVersion(*f);
                (void)msp::decodeFcVariant(*f);
                (void)msp::decodeFcVersion(*f);
                (void)msp::decodeAttitude(*f);
                (void)msp::decodeRawImu(*f);
              }
            }
          }
          std::printf("frames=%zu checksumErrors=%zu\n", frames, parser.checksumErrors());
        }
       Збірка:
        clang++ -std=c++20 -g -O1 -fsanitize=address,undefined -Iinclude stress_msp.cpp src/msp.cpp src/mavlink.cpp -o stress_msp
       Результат на поточному коді — чисто: Mac "frames=181329 checksumErrors=9580", GCC "frames=181578 checksumErrors=9505".
       Числа різні, бо uniform_int_distribution у libc++ (Mac) і libstdc++ (Pi) рахує по-різному:
       фіксоване зерно відтворює падіння лише з тією самою стандартною бібліотекою.

       Чи справді він ловить помилки? Навмисно зламав decodeRawImu: fits(frame, kRawImu, 6) замість 18.
         звичайна збірка:  exit 0, жодного сліду — «на столі все працює»
         ASan:             ERROR: AddressSanitizer: heap-buffer-overflow ... READ of size 1
                             #0 mavlink::readU16Le   mavlink.cpp:54
                             #1 mavlink::readI16Le   mavlink.cpp:66
                             #2 msp::decodeRawImu    msp.cpp:137
                             #3 main                 stress_msp.cpp:37

    2) libFuzzer — справжній фазер. Він сам підбирає байти, щоб заходити в нові гілки коду (стежить за покриттям),
       і зберігає вхід, що впав, у файл crash-<hash>. Потрібен clang: GCC його не має, Apple clang теж
       ("libclang_rt.fuzzer_osx.a not found"). На Pi: sudo apt install clang.
        // fuzz_msp.cpp
        #include <cstddef>
        #include <cstdint>
        #include "pi_tracker/msp.h"
        using namespace pi_tracker;

        extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
          msp::Parser parser;
          for (std::size_t i = 0; i < size; ++i) {
            if (auto f = parser.feed(data[i])) {
              (void)msp::decodeApiVersion(*f);
              (void)msp::decodeFcVariant(*f);
              (void)msp::decodeFcVersion(*f);
              (void)msp::decodeAttitude(*f);
              (void)msp::decodeRawImu(*f);
            }
          }
          return 0;
        }
       Збірка й запуск:
        clang++ -std=c++20 -g -O1 -fsanitize=fuzzer,address,undefined -Iinclude fuzz_msp.cpp src/msp.cpp src/mavlink.cpp -o fuzz_msp
        ./fuzz_msp -max_total_time=60                    — фазити хвилину
        ./fuzz_msp crash-<hash>                          — повторити знайдене падіння
       (Харнес компілюється; сам libFuzzer тут не запускався — його немає ні в Apple clang, ні в GCC.)

    Вхід, що валить парсер, додати в unit-тести як регресійний — тоді CI не дасть помилці повернутися.
    Фраза для співбесіди: «Парсери зовнішніх даних я фазю під ASan, а падіння з поля відтворюю,
    програючи записані в польоті байти через той самий код».

Що не так?
    std::vector<Frame> frames;
    frames.push_back(a);
    Frame &first = frames[0];
    frames.push_back(b);
    log(first.id);
    Коли size() == capacity(), push_back виділяє новий, більший блок, переносить туди елементи і ЗВІЛЬНЯЄ старий.
    first вказує в старий, уже звільнений блок — це висяче посилання (dangling), а не «інший елемент».
    Kotlin: ArrayList<Frame> зберігає посилання, а самі об'єкти живуть окремо, тож val first = list[0] лишається дійсним.
    std::vector<Frame> зберігає самі Frame усередині свого блоку, а посилання в C++ нічим не володіє і нічого не тримає живим.
    Те саме з покажчиками, ітераторами, std::span і std::string_view на вміст vector.
    Звичайна збірка (перевірено на Mac): друкує id=4 замість 1, exit 0 — не падає, а мовчки дає сміття:
    звільнена пам'ять лишається в процесі, і аллокатор уже записав туди свої дані.
    ASan:
        ERROR: AddressSanitizer: heap-use-after-free
        READ of size 4
            #0 in main uaf.cpp:10                  ← де прочитали
        freed by thread T0 here:
            #8 vector::push_back
            #9 in main uaf.cpp:9                   ← хто звільнив
        previously allocated by thread T0 here:
            #9 in main uaf.cpp:7                   ← де виділили
    Три стеки — кожен читати до першого рядка свого коду.
    Виправлення: брати посилання вже після всіх push_back; зберігати індекс; скопіювати: Frame first = frames[0];
    reserve наперед — лише коли кількість точно відома, і це крихко: хтось потім додасть ще один push_back.

Методичка: core dump на Pi — увімкнути, зібрати, дістати, відкрити
(Перевірено на Pi 5: Debian, gdb 16.3, g++ 14; листопад 2026)

Що таке core dump і коли він потрібен?
    Знімок пам'яті процесу в момент падіння: стеки всіх потоків, значення змінних. Пише його ядро, на пристрої
    не потрібен ні gdb, ні інший налагоджувач. Відповідає на питання ЩО зламалося (стек, nullptr, номер кадру).
    Історії в ньому немає: локальних змінних функцій, які вже повернулися, не видно, точки зупинки й кроки не працюють.
    ЧОМУ так сталося — перевіряють потім живим запуском (точка зупинки, ASan/TSan, юніт-тест).
    Android-аналогія: tombstone / heap dump.

1) Зібрати з налагоджувальною інформацією
    g++ -std=c++20 -g -O0 app.cpp -o app      — для навчання: усі змінні видно
    g++ -std=c++20 -g -O2 app.cpp -o app      — як для польоту (CMake: -DCMAKE_BUILD_TYPE=RelWithDebInfo)
    Зберегти САМЕ ЦЕЙ бінарник поруч із версією коду. Відбиток збірки:
        readelf -n app | grep "Build ID"
    Core від однієї збірки з іншим бінарником не читається правильно (gdb попереджає "core file may not match").

2) Перевірити й увімкнути core dump
    ulimit -c                                  — 0 = вимкнено (на Pi так за замовчуванням)
    ulimit -c unlimited                        — увімкнути. Діє лише на ЦЮ оболонку і програми, запущені з неї;
                                                 нова SSH-сесія — знову 0
    cat /proc/sys/kernel/core_pattern          — куди пишеться файл. На Pi: "core" → у поточну теку процесу
    cat /proc/sys/kernel/core_uses_pid         — 1 → назва core.<PID> (наприклад core.2510)
    Тека має бути доступна процесу на запис, інакше core не з'явиться.
    Для systemd-сервісу (на дроні) ulimit із термінала не діє — у юніті:
        [Service]
        LimitCORE=infinity
        WorkingDirectory=/var/lib/sensord      ← тека з правом запису, туди й ляже core

3) Падіння
    ./app; echo "exit=$?"
        Segmentation fault (core dumped)       ← "(core dumped)" = файл записано
        exit=139                               ← 128 + 11, SIGSEGV
    Без ulimit буде просто "Segmentation fault" і жодного файлу.
    SIGKILL (OOM killer, kill -9) core НЕ пише — його не перехопити.

4) Дістати з пристрою (на Mac)
    scp pi5:coredemo/app pi5:coredemo/core.2510 ~/pi-tracker/build/coredemo/
    Розмір core ≈ пам'ять процесу: тут 800 КБ, у програми з кадрами камери — сотні МБ.
    У core може бути все, що було в пам'яті (кадри, ключі) — нікому не пересилати.

5) Відкрити
    На Pi:   gdb ./app core.2510               (gdb -tui ./app core.2510 — зверху ще й код)
    На Mac:  lldb ./app -c core.2510           (lldb читає Linux-core, пароль не потрібен)
    VS Code на Pi: Run and Debug → "core dump (gdb)" (~/pi-tracker/.vscode/launch.json: program + coreDumpPath)
    Команди gdb:
        bt                    — стек; читати згори до першої своєї функції
        frame 1  (up/down)    — перейти в інший кадр
        info args / info locals
        print *this, print m_detector, print frame.number
        list                  — код навколо поточного рядка
        quit
    Вправа 3 (sandbox/debug/ex3_model_reload.cpp), -O0:
        #0  Detector::detect (this=0x0, frame=...) at ex3_model_reload.cpp:21
        #1  Pipeline::onFrame (this=0x7ffffb985bc8, frame=...) at ex3_model_reload.cpp:40
        (gdb) frame 1
        (gdb) print *this     → {m_detector = std::unique_ptr<Detector> = {get() = 0x0}, m_targets = 99}
        (gdb) print frame.number → 100

    Пастка -O2: частина змінних "<optimized out>", а значення в пам'яті можуть бути ЗАСТАРІЛИМИ — компілятор тримав
    їх у регістрах. Та сама вправа з -O2 на Pi: print *this показав get() = 0x7ffff8a08948 і m_targets = 73728 (сміття),
    хоча насправді там nullptr і 99. Надійніше: this=0x0 у кадрі #0 і адреса падіння. Сумнівно — перезібрати з -O0.

6) Перевірити гіпотезу живим запуском
    gdb ./app → break Pipeline::reloadModel → run → next → print candidate
    VS Code: "ex3 live (gdb)", червона точка ліворуч від рядка, F5.
    Клавіші VS Code: F10 — крок (next), F11 — зайти у функцію (step), Shift+F11 — вийти (finish), F5 — далі (continue).

7) Прибрати
    rm core.*

Методичка: core dump з release-збірки (дрон) — символи окремим файлом
(Перевірено на Pi 5: g++ 14, gdb 16.3; і lldb на Mac; листопад 2026)

Чи можна зняти core dump зі звичайної release-збірки?
    Так. Core пише ядро, від збірки це не залежить: потрібні лише LimitCORE=infinity (або ulimit -c unlimited)
    і тека з правом запису (методичка вище, крок 2). Від збірки залежить інше — чи вдасться core ПРОЧИТАТИ.
    Release без -g і без символів (strip), gdb:
        #0  0x00005555d60b0930 in ?? ()
        #1  0x00007fff1b13225c in ?? () from /lib/aarch64-linux-gnu/libc.so.6
    lldb: app`___lldb_unnamed_symbol_940 + 124. Core є, а стек нічого не каже.

Як правильно: збирати з -g, на дрон — без символів, символи — в архів на землі
    Android-аналогія: ProGuard mapping.txt / native symbols для Crashlytics.
        g++ -std=c++20 -O2 -g app.cpp -o app
        objcopy --only-keep-debug app app.debug      — витягти налагоджувальну інформацію в окремий файл
        strip --strip-debug --strip-unneeded app     — прибрати її з бінарника
        objcopy --add-gnu-debuglink=app.debug app    — вписати в app ім'я файлу символів
    Вправа 3: app з -g 107 КБ → app 66 КБ (на дрон) + app.debug 46 КБ (в архів).
    -g НЕ змінює машинний код: секція .text з -g і без нього однакова байт у байт (cmp на Pi і на buildbox).
    Тобто на дроні той самий реліз, що й без -g, просто символи лежать окремо.
    Build ID у app і app.debug однаковий — за ним їх зіставляють:
        readelf -n app | grep "Build ID"
    (readelf на app.debug ще пише "Unable to find program interpreter name" — нормально, коду там немає.)
    app.debug архівувати для КОЖНОГО релізу разом із комітом і Build ID — як mapping.txt.

Після посадки: відкрити core з символами
    scp drone:/var/lib/sensord/core.1728 .          app і app.debug — з архіву цієї версії
    Варіант 1:
        gdb ./app core.1728
        (gdb) symbol-file app.debug
        (gdb) bt
    Варіант 2: покласти app.debug поруч з app — gdb знайде його сам через debuglink:
        gdb ./app core.1728
    lldb на Mac: lldb ./app -c core.1728, далі target symbols add app.debug
    Результат на Pi (-O2):
        #0  Detector::detect (this=0x0, frame=...) at ex3_model_reload.cpp:21
        #1  Pipeline::onFrame (this=0x7fffe7a9e9f0, frame=...) at ex3_model_reload.cpp:40
        #2  main () at ex3_model_reload.cpp:63
    Пастка -O2 та сама: frame 1 → print *this дав get() = 0x7fffe7a9eb78, m_targets = 73728 (сміття),
    print frame.number → "value has been optimized out". Вірити стеку й this=0x0, а не значенням змінних.

А якщо app.debug не зберегли?
    Зібрати ТОЙ САМИЙ коміт тим самим компілятором і з тими самими прапорцями, додати -g, зробити app.debug.
    На Pi спрацювало: реліз без -g + символи з окремої збірки з -g → стек з іменами й рядками.
    Але Build ID уже інший (99034af8… проти 65ef0ab9…), і gdb із symbol-file про це НЕ попереджає.
    Інша версія компілятора, інші прапорці чи інший коміт — і gdb мовчки покаже не ті функції й рядки.
    Тому app.debug зберігають одразу, під час збірки релізу.

CMake
    Release        = -O3 -DNDEBUG        без -g
    RelWithDebInfo = -O2 -g -DNDEBUG     інша оптимізація, ніж у Release
    Щоб символи були саме для того коду, що летить: або літати на RelWithDebInfo, або додати -g до Release
    (CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG -g"). Після збірки — objcopy / strip / objcopy, як вище.

Повторення: тема 6 (листопад 2026)

Що тут не так? Що скаже ASan? Як виправити?
    std::span<const std::uint8_t> payload = decoder.lastPayload(); // span на внутрішній буфер decoder
    decoder.feed(nextChunk);                                       // додає байти в той самий буфер
    sendToGroundStation(payload);
    span, як і string_view, нічим не володіє. feed додає байти у vector; якщо не вистачає capacity, vector виділяє
    новий блок, переносить байти і ЗВІЛЬНЯЄ старий. payload далі вказує в звільнений блок.
    ASan: НЕ "Segmentation fault", а "heap-use-after-free" з трьома стеками: читання (sendToGroundStation),
    звільнення (feed → vector::insert), виділення. Завершення від ASan: Mac — abort (134), Linux — exit 1.
    Звичайна збірка найчастіше НЕ падає, а мовчки відправляє сміття (як у вправі 1: BAD, exit 0).
    Виправлення: відправити ДО feed; або скопіювати перед feed:
        std::vector<std::uint8_t> copy(payload.begin(), payload.end());
    або lastPayload() повертає власну копію. Якщо лишаємо span — у коментарі: «дійсний до наступного feed()».

std::atomic<int> framesTotal, framesDropped; камера збільшує обидва, телеметрія рахує framesDropped / framesTotal.
Чи скаже щось TSan? Чи можна довіряти результату?
    TSan МОВЧИТЬ: кожне звернення атомарне, тож data race формально немає.
    Але довіряти не можна — це race condition (логічна гонка): між читанням framesDropped і framesTotal камера
    встигає збільшити лічильник, частка рахується з різних моментів. «TSan чистий» ≠ «код правильний».
    Для кількох значень, що мають бути узгоджені, — один м'ютекс на обидва (вправа 2, sandbox/debug/ex2_latest_position.cpp:
    atomic на кожному полі — TSan чистий, 1 269 565 змішаних позицій з 2 млн).
    Ще одна помилка без жодних інструментів: int / int — цілочисельне ділення. dropped < total → завжди 0;
    на старті total == 0 → ділення на нуль. Правильно: total == 0 ? 0.0 : static_cast<double>(dropped) / total.

Сервіс sensord зник у польоті. У журналі "Main process exited, code=killed, status=9/KILL", "core dumped" немає.
Що сталося, де підтвердити, чи можна було отримати core?
    status=9/KILL — процес убив SIGKILL (сигнал 9).
    Найімовірніше — OOM killer: скінчилася пам'ять (витік, черга без обмеження). Підтвердити в журналі ядра:
        journalctl -k   або   dmesg   → "Out of memory: Killed process 1234 (sensord)"
    Рідше: watchdog / тайм-аут зупинки systemd, чийсь kill -9.
    Core НЕ буде за жодних налаштувань: SIGKILL не перехопити, ядро core для нього не пише.
    Core вмикається не «в білді», а під час ЗАПУСКУ: LimitCORE=infinity у юніті або ulimit -c unlimited.
    -g у збірці лише робить core читабельним (імена функцій, рядки, змінні).
    SIGSEGV (139) → core є (якщо ввімкнено); SIGKILL (137) → core немає, дивитися журнал ядра.

Зависання: процес живий, але не відповідає
(Мок 3, питання 12; усі команди перевірено на Pi 5 демо-програмою з чотирма сценаріями: deadlock,
read без тайм-ауту, busy-wait, витік дескрипторів; грудень 2026)

Коротка відповідь на співбесіді (30 секунд): «Сервіс на дроні раз на кілька годин перестає відповідати, процес живий»
    Спершу не перезапускаю, а збираю докази, поки процес у цьому стані.
    1) top -H -p PID: CPU 0% — потоки на чомусь чекають (deadlock, read без тайм-ауту, wait без notify);
       100% — нескінченний цикл.
    2) ps -L (колонка wchan) і strace -f -p PID — на чому чекає кожен потік: futex = м'ютекс або condition_variable,
       read(3, — дескриптор 3, далі ls -l /proc/PID/fd/3.
    3) gdb -p PID → thread apply all bt — стек кожного потоку, тобто рядок у коді. Процес після цього живе далі.
    4) gcore PID — знімок для аналізу на землі, потім перезапуск.
    5) Ресурси: кількість fd проти ліміту, VmRSS, черги сокетів; журнал перед зависанням.
    «Раз на кілька годин» підказує: щось накопичується (fd, пам'ять, черга) або рідкісна гонка.
    Запобігання: тайм-аути на всіх блокуючих операціях, один порядок м'ютексів, watchdog з heartbeat.
    Android-аналогія: ANR — система знімає стеки всіх потоків у traces.txt; у Java — jstack PID.

Що перевірити першим?
    top -H -p PID (-H — окремий рядок на кожен потік; імена видно, якщо задати їх через pthread_setname_np).
        CPU ≈ 0%, стан S    — усі потоки сплять і чекають: deadlock, read/recv без тайм-ауту,
                              condition_variable без notify, join потоку, який не завершиться.
        CPU ≈ 100%, стан R  — потік крутиться: нескінченний цикл, busy-wait прапорця, livelock.
    Перевірено:
        deadlock:   camera S 0.0, telemetry S 0.0
        busy-wait:  worker R 99.9
    Не вбивати й не перезапускати одразу: після рестарту доказів не лишиться.

Як побачити, на чому чекає кожен потік?
    ps -L -o tid,stat,pcpu,wchan:24,comm -p PID — WCHAN = функція ядра, в якій потік спить. Перевірено (ядро Pi 5):
        futex_do_wait       — м'ютекс або condition_variable (на старіших ядрах назва інша, напр. futex_wait_queue)
        anon_pipe_read      — read з pipe; для UART, сокета, poll назви свої
        hrtimer_nanosleep   — sleep
    strace -f -p PID — системний виклик, у якому висить кожен потік (Ctrl+C — від'єднатися, процес живе далі):
        [pid 3889] futex(0x...110, FUTEX_WAIT_PRIVATE, 2, NULL <unfinished ...>   ← чекає м'ютекс
        [pid 3888] futex(0x...140, FUTEX_WAIT_PRIVATE, 2, NULL <unfinished ...>   ← чекає інший м'ютекс
        [pid 3938] read(3,  <unfinished ...>                                       ← чекає дані з fd 3
    Що за fd 3: ls -l /proc/PID/fd/3 → /dev/ttyAMA0, socket:[12345], pipe:[...].
    Mac: strace немає — sample PID або lldb (наступне питання).

Як дізнатися, де саме в коді?
    gdb -p PID -batch -ex "thread apply all bt"
    Підключається, друкує стеки всіх потоків і від'єднується — процес живе далі. Mac: lldb -p PID → bt all, або sample PID.
    Deadlock (перевірено, скорочено):
        Thread 3 "camera":     std::mutex::lock (this=<telemetryMtx>) … cameraLoop () at hang.cpp:25
        Thread 2 "telemetry":  std::mutex::lock (this=<cameraMtx>)    … telemetryLoop () at hang.cpp:32
    Кожен тримає один м'ютекс і чекає інший — ABBA, класичний deadlock (threads-system.md, частина 1).
    read без тайм-ауту:  Thread "uart"   … readUart (fd=<optimized out>) at hang.cpp:37
    busy-wait:           Thread "worker" … std::atomic<bool>::load … waitReady () at hang.cpp:41
    Права: на Pi OS gdb і strace підключаються до своїх процесів без sudo (модуля Yama немає).
    На Ubuntu /proc/sys/kernel/yama/ptrace_scope = 1 — лише через sudo. Сервіс іншого користувача — теж sudo.
    Щоб бачити файл:рядок, потрібен -g (RelWithDebInfo). Кадри libc без символів — "??", це нормально.

Як зберегти стан і все ж швидко перезапустити сервіс?
    gcore -o core PID → core.PID (перевірено: 22 МБ для маленької програми; процес після цього живий).
    Потім systemctl restart … — дрон знову працює, а аналіз — на землі:
        gdb ./hang core.PID -batch -ex "thread apply all bt"
    Перевірено: той самий стек, що й живцем (cameraLoop hang.cpp:25, telemetryLoop hang.cpp:32).
    Потрібен той самий бінарник із символами, що літав (див. «Методичка: core dump з release-збірки»).

Як перевірити ресурси: дескриптори, пам'ять, сокети?
    ls /proc/PID/fd | wc -l  і  grep "open files" /proc/PID/limits — число дійшло до ліміту → EMFILE.
    Перевірено: open у циклі без close → "open #1021: Too many open files", у /proc/PID/fd рівно 1024.
    Процес при цьому спокійний (CPU 0%, спить), але не може відкрити ні сокет, ні файл, ні лог.
    Що саме протікає:
        ls -l /proc/PID/fd | awk '{print $NF}' | sort | uniq -c | sort -rn | head
           1022 /dev/null      ← винуватець
    Пам'ять: grep VmRSS /proc/PID/status кілька разів з інтервалом — лише росте → витік або черга без обмеження.
    Сокети: ss -tnp — Recv-Q росте → дані приходять, а програма їх не читає.
    Журнал перед зависанням: journalctl -u sensord --since "-30 min" — останні рядки, помилки (EMFILE, тайм-аути).

Що підказує «раз на кілька годин»?
    Щось накопичується або трапляється рідко:
    - витік ресурсу: fd (≈17 хв при одному перепідключенні на секунду — див. питання про operator=), пам'ять,
      черга без обмеження;
    - рідкісна гонка: deadlock лише тоді, коли два потоки зійшлися в «поганий» момент;
    - зовнішня подія: пристрій перепідключився, лінк зник — і read/recv без тайм-ауту чекає вічно;
    - переповнення лічильника чи часу (uint16 номер кадру; uint32 мілісекунд — через 49,7 доби).
    Як відтворити: soak-тест на стенді на кілька годин на записаних даних (ulimit -n 64 — витік вилізе швидше),
    збірки з ASan і TSan, лог раз на хвилину: кількість fd, RSS, розміри черг.

Як не допустити або хоча б самовідновитися?
    - Тайм-аут на кожній блокуючій операції: poll з тайм-аутом, SO_RCVTIMEO, VTIME на UART, cv.wait_for замість wait.
    - Один порядок захоплення м'ютексів або std::scoped_lock(a, b).
    - Heartbeat: кожен потік збільшує свій atomic-лічильник; потік-наглядач бачить, що лічильник стоїть, пише в лог,
      хто завис, і викликає abort() → core dump → перезапуск.
    - systemd має вбудований watchdog: WatchdogSec= у юніті + sd_notify(0, "WATCHDOG=1") з головного циклу.
      Не надіслав вчасно — systemd надсилає SIGABRT (буде core dump), Restart=on-failure перезапускає сервіс.
    - Безпека польоту не має залежати від цього сервісу: у польотного контролера свій failsafe на втрату зв'язку.
