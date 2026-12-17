Потоки і система
(B8 — коротко, на рівні «знаю, що це». Приклади перевірено: Mac clang / lldb і GCC 13 (orb; Pi був недоступний) —
виводи однакові, якщо не сказано інше. Грудень 2026)


Частина 1. Життя потоку, deadlock, shared_mutex

1. Життя std::thread: двічі запустити? двічі join? знищити без join?
    Потік стартує в КОНСТРУКТОРІ, start() немає. Після join об'єкт порожній (joinable()=0);
    «запустити ще раз» = новий std::thread. (Java: другий Thread.start() → IllegalThreadStateException.)
    Другий join → std::system_error:
        Mac: thread::join failed: Invalid argument
        GCC: Invalid argument
    Знищити потік без join / detach → std::terminate, exit 134:
        Mac: libc++abi: terminating
        GCC: terminate called without an active exception
    Стандарт не вгадує: неявний join міг би зависнути, неявний detach — лишити потік з посиланнями на мертві об'єкти.
    std::jthread (C++20): деструктор = request_stop() + join(). Працює на Mac і GCC:
        {
            std::jthread t([](std::stop_token st) {
                while (!st.stop_requested()) { /* робота */ std::this_thread::sleep_for(10ms); }
            });
            ...
        }   // ~jthread: попросив зупинитися і дочекався
    Kotlin: корутина в scope — scope чекає дочірні, скасування кооперативне (як isActive).

2. Concurrency проти parallelism
    Concurrency — кілька задач у процесі одночасно, чергуються; можливо на одному ядрі (структура програми).
    Parallelism — буквально одночасно на різних ядрах (виконання).
    Kotlin: корутини на Dispatchers.Main — concurrency без parallelism; Dispatchers.Default — паралельно.
    std::thread::hardware_concurrency(): Mac 10, orb 10; у Pi 5 — 4 ядра.

3. Deadlock, livelock, starvation
    Deadlock — два потоки беруть ті самі м'ютекси у протилежному порядку:
        void imuThread() {                       // IMU → лог
            std::lock_guard a(g_imuMutex);
            std::lock_guard b(g_logMutex);       // рядок 13
        }
        void logThread() {                       // лог → IMU
            std::lock_guard b(g_logMutex);
            std::lock_guard a(g_imuMutex);       // рядок 24
        }

        Mac і GCC: зависає (GCC під timeout 3 → exit 124)
    Як знайти:
        налагоджувач до процесу, що завис: lldb -p PID → bt all  (gdb: thread apply all bt)
            thread #2  mutex::lock() ← imuThread() at dl.cpp:13
            thread #3  mutex::lock() ← logThread() at dl.cpp:24
        TSan (GCC, Linux): lock-order-inversion (potential deadlock) — навіть якщо цього разу не зависло.
        TSan на Mac (Apple clang) цього НЕ ловить (перевірено, і з detect_deadlocks=1).
    Виправлення — однаковий порядок скрізь або std::scoped_lock (бере обидва без deadlock) → done, TSan мовчить:
        std::scoped_lock lk(g_imuMutex, g_logMutex);
    Чотири умови Коффмана — deadlock можливий, лише коли виконуються ВСІ; досить зламати одну:
        взаємне виключення     →  не ділити стан: черга повідомлень, копії, atomic
        тримаю і чекаю         →  брати все одразу: scoped_lock(a, b)
        без відбирання         →  try_lock: не вийшло — відпустити своє і повторити
        циклічне очікування    →  один глобальний порядок м'ютексів
    Livelock — потоки активні, але прогресу немає (обидва try_lock → не вийшло → відпустили → повтор синхронно;
    як двоє в коридорі відступають в один бік).
    Starvation — потік ніколи не отримує ресурс (письменник за постійних читачів; низький пріоритет серед real-time).

4. shared_mutex: коли кращий за mutex
    Багато читачів одночасно АБО один письменник. Читання — std::shared_lock, запис — std::unique_lock
    (Java: ReentrantReadWriteLock).
    4 читачі + рідкісний письменник:
                                      Mac                          GCC
        читання = 1 пошук:     mutex 25–37 ms | shared 49–54    mutex 25–32 | shared 58–63
        читання = 50 пошуків:  mutex ≈950 ms  | shared 238      mutex ≈380  | shared ≈95
    shared_mutex сам важчий. Виграє, лише коли читань багато І кожне довге. Короткі секції — звичайний mutex.
    Вимірюйте.


Частина 2. Атомарність, false sharing, memory order, future / async, кількість потоків
Базове для співбесіди: ++ на int не атомарний → atomic (одне значення) або mutex (кілька полів); data race проти
race condition; false sharing одним реченням; async + get(); кількість потоків для CPU-bound / I/O-bound.
Довідково: інструкції ldadd / ldaxr, деталі memory_order, promise і broken promise.

5. Як процесор забезпечує атомарність
    ++x для int = прочитати, додати, записати. Два потоки читають те саме значення → збільшення губиться:
        2 потоки × 1 000 000 разів ++
        int:               1 393 556    ← загублено ~30% (data race, UB)
        std::atomic<int>:  2 000 000
    Атомарний ++ — одна спеціальна інструкція:
        Mac clang (ARM64):            ldaddal w9, w8, [x8]      ← «атомарно додай у пам'ять» (ARMv8.1, є на Pi 5 і Mac)
        GCC -mno-outline-atomics:     цикл ldaxr / stlxr / cbnz ← «прочитай і запам'ятай; запиши, лише якщо ніхто
                                                                    не чіпав; інакше повтори»
        GCC за замовчуванням:         bl __aarch64_ldadd4_acq_rel — вибирає ldadd або цикл під час виконання
        x86:                          префікс lock (lock xadd)
    На рівні кешу ядро на час операції бере рядок кешу у виключну власність (когерентність, MESI).

6. False sharing
    Два лічильники різних потоків в одному рядку кешу (64 байти на Pi, 128 на Mac) — ядра весь час відбирають
    рядок одне в одного:
        struct Packed { std::atomic<std::uint64_t> imu, gps; };                  // 16 байт, один рядок
        struct Padded { alignas(128) std::atomic<std::uint64_t> imu;
                        alignas(128) std::atomic<std::uint64_t> gps; };          // різні рядки

        2 потоки × 50 млн fetch_add:    Mac        GCC
        один рядок кешу:                495 ms     664–739 ms
        різні рядки:                    112 ms     106 ms
    Виправлення: alignas(розмір рядка) або рахувати в локальній змінній і записати один раз наприкінці.
    (std::hardware_destructive_interference_size на обох = 256 — консервативне значення для ARM64.)

7. Модель пам'яті: acquire / release
    Компілятор і процесор можуть переставляти операції з пам'яттю, якщо в одному потоці результат той самий.
    Без синхронізації інший потік бачить їх в іншому порядку або не бачить зовсім.
    Чекати на звичайний bool:
        bool g_ready = false;
        void waitReady() { while (!g_ready) {} }
        // інший потік ставить g_ready = true через 100 ms

                       Mac                     GCC
        -O0            ready after 105 ms      104 ms
        -O2            ready after 0 ms  ←!    0 ms  ←!
        atomic, -O2    ready after 105 ms      100 ms
    У -O2 waitReady стала однією інструкцією ret (обидва компілятори): «g_ready ніхто не змінює, інакше — data race,
    тобто UB» → цикл або нескінченний, або не потрібен.
    Шаблон «підготував дані → підняв прапорець»:
        Calibration g_calib;
        std::atomic<bool> g_ready{false};
        // завантажувач
        g_calib = {...};                                     // звичайні записи
        g_ready.store(true, std::memory_order_release);      // «публікує» все, що записано вище
        // користувач
        while (!g_ready.load(std::memory_order_acquire)) {}  // побачив true → бачить і g_calib
    Без вказаного порядку — seq_cst (найсуворіший і найпростіший). З bool замість atomic TSan: data race.

8. future, promise, async
    Kotlin: async { } + await() ≈ std::async + future.get(); CompletableDeferred ≈ std::promise.
        std::future<int> f = std::async(std::launch::async, calibrate);   // окремий потік
        // main continues at 0 ms
        f.get();                                                          // 42 at 205 ms — чекає результат
    get() перекидає виняток з потоку: get() rethrew: gyro self-test failed (B6).
    promise — значення ставите вручну з будь-якого потоку:
        std::promise<void> ready;
        std::future<void> readyF = ready.get_future();
        std::thread cam([&ready] { /* ініціалізація */ ready.set_value(); });
        readyF.wait();                     // camera ready after 55 ms
    Завжди std::launch::async: без нього можливий deferred — функція виконається лише в get(), у вашому потоці
    (deferred runs in main thread: 1).

9. Скільки потоків
    CPU-bound (сума sqrt для 400 млн чисел):
        потоків:    1      2      4     8     10    16    64
        Mac:      413    200     99    52    44    55    46  ms   (10 ядер)
        GCC:      381    194     99    53    67    60    50  ms   (orb, 9–10 ядер)
    CPU-bound (обчислення, обробка кадрів) — ≈ кількість ядер (hardware_concurrency()); більше — лише перемикання
    контексту. На Pi 5 — 4.
    I/O-bound (мережа, диск) — можна більше, ніж ядер (потоки сплять); для сотень з'єднань — асинхронний
    ввід-вивід (epoll) у кількох потоках.


Частина 3. Процеси, віртуальна пам'ять, TCP (базово)

10. Як процеси обмінюються даними (IPC)
    Кожен процес має свою пам'ять — вказівник з одного процесу в іншому нічого не означає.
    (Android: Binder / AIDL; для великих буферів — ashmem.)
        pipe               однонапрямлений потік байтів батько ↔ дитина (так працює | у shell)
                           → запустити утиліту і читати її вивід
        сокети             Unix-сокет (одна машина), TCP, UDP; двонапрямлені
                           → команди, телеметрія, зв'язок між машинами
        shared memory      одна область пам'яті в обох процесах (shm_open + mmap); без копіювання, найшвидше
                           → великі дані (кадри відео); синхронізація — ваша
        черга повідомлень  ядро зберігає окремі повідомлення (POSIX mq_*)
                           → невеликі команди з межами повідомлень
        сигнали            лише сповіщення «щось сталося», без даних → SIGTERM — зупинись (sensord)
    Приклад pipe:
        int fd[2];
        pipe(fd);                          // fd[0] — читати, fd[1] — писати
        if (fork() == 0) {                 // дочірній процес
            write(fd[1], "battery 15.8 V", 14);
            return 0;
        }
        char buf[64] = {};
        read(fd[0], buf, sizeof buf - 1);  // батьківський
        // parent got 14 bytes: battery 15.8 V     (Mac і GCC)

11. Віртуальна пам'ять: сторінки, page fault, swap
    Кожен процес бачить СВІЙ простір адрес. Адреси у вказівниках — віртуальні; у фізичні їх перетворює MMU
    за таблицею сторінок, яку веде ядро. Пам'ять ділиться на сторінки:
        page size:  Mac 16384 байт (16 КБ),  orb 4096 байт (4 КБ)      (Pi: getconf PAGESIZE)
    Пам'ять реально виділяється лише при першому записі:
        start:                 RSS    1 MB
        after malloc 1GB:      RSS    1 MB     ← лише резерв адрес
        after touching 512MB:  RSS  513 MB, page faults: 32768
    Однаково на Mac і GCC. Mac: 512 МБ / 16 КБ = 32 768 — кожна сторінка = один fault
    (ядро Linux на orb за один fault відображає кілька сторінок — довідково).
    Page fault — звернення до сторінки, якої зараз немає в таблиці:
        minor   — ядро дає вільну сторінку пам'яті (перший запис, як вище)
        major   — сторінку треба прочитати з диска (файл або swap) — повільно
        адреса нікуди не відображена → SIGSEGV
    Swap: коли RAM закінчується, рідко використовувані сторінки — на диск; звернення → major fault, гальмування.
    На embedded swap часто вимкнений. Пам'яті немає зовсім → OOM killer (SIGKILL, без core — тема 6).

12. TCP handshake
        клієнт                         сервер
          SYN (мій номер = x)    →
                                 ←    SYN-ACK (мій номер = y, твій x отримав)
          ACK (твій y отримав)   →
    Три кроки — щоб ОБИДВІ сторони підтвердили стартові номери послідовності (від них рахуються байти потоку →
    порядок і доставка).
    Handshake робить ЯДРО в connect(), ще до accept(). Сервер лише listen(), без accept():
        connect to 15760: OK after 207 us (Mac) / 127 us (GCC)
    accept() забирає з черги вже встановлене з'єднання (розмір черги — backlog у listen(s, 8)).
    Закриття: кожна сторона FIN → ACK (довідково: TIME_WAIT).
    UDP — без handshake, без гарантій доставки й порядку; зате без затримки встановлення → телеметрія, відео.

13. Процес і потік: що спільне, що різне
    Процес — запущена програма зі СВОЄЮ пам'яттю (адресним простором). Потік — хід виконання всередині процесу.
    Потоки одного процесу мають спільні:   код, глобальні й статичні змінні, купу, відкриті дескриптори
                                           (файли, сокети), робочу теку, обробники сигналів.
    У кожного потоку свої:                 стек, регістри, thread_local-змінні, errno, маска сигналів.
    Перевірено (Mac і GCC 13):
        int counter = 0;
        std::thread t([] { counter = 42; }); t.join();   → main бачить counter = 42
        fork(), у дитині counter = 42                   → батько бачить counter = 0: у дитини своя копія пам'яті
    Наслідки:
    - Потоки обмінюються даними через спільну пам'ять, але потрібна синхронізація (mutex, atomic).
      Процеси — лише через IPC (питання 10).
    - Падіння одного потоку вбиває ВЕСЬ процес: SIGSEGV у робочому потоці → main теж зник, exit 139 (перевірено).
      Окремий процес ізолює: впав детектор — камера й телеметрія живуть, systemd перезапускає лише його.
    - Потік створити дешевше, ніж процес: не треба нового адресного простору.
    У Linux обидва — «задачі» ядра (clone з різними прапорцями). Потік має свій TID: ps -L, /proc/PID/task.
    Android: застосунок — процес, у ньому main (UI) thread і робочі потоки; android:process — окремий процес.
    Пастка з fork: копіюється і буфер stdout. Коли вивід іде в pipe, рядок, надрукований до fork,
    з'явився двічі — у батька і в дитини (перевірено). Перед fork — fflush(stdout).

14. Сокет: що це, які операції, що робити з EINTR?
    Сокет — файловий дескриптор для мережевого (або локального, Unix) з'єднання; read / write / close працюють і з ним.
        Сервер TCP:  socket → bind (адреса, порт) → listen → accept (новий fd на кожного клієнта) → recv / send → close
        Клієнт TCP:  socket → connect → send / recv → close
        UDP:         socket → (bind) → sendto / recvfrom — без з'єднання, кожна датаграма окремо
        setsockopt:  SO_REUSEADDR — перезапуск сервера без "Address already in use"; SO_RCVTIMEO — тайм-аут recv.
        Чекати на кількох сокетах одразу — poll / epoll.
    Що повертає recv:  > 0 — скільки байтів прийшло (може бути менше, ніж просили: TCP — потік, binary-data, питання 23);
                       0 — друга сторона закрила з'єднання;  -1 — помилка, причина в errno.
    EINTR: блокуючий виклик (recv, accept, read, poll) перервав сигнал — спрацював його обробник.
    Це НЕ помилка з'єднання, виклик треба просто повторити. Перевірено (Mac і GCC 13): recv чекає,
    через 1 с приходить SIGALRM:
        без SA_RESTART:  recv = -1, errno = EINTR
        з SA_RESTART:    ядро саме перезапускає recv — той чекає далі й отримує дані
    Тому в src/tcp_io.cpp: errno == EINTR → наступне коло циклу, а не вихід з помилкою.
    send у з'єднання, яке друга сторона вже закрила: сигнал SIGPIPE вбиває процес, exit 141 = 128 + 13 (перевірено).
        Захист: send(fd, buf, n, MSG_NOSIGNAL) → -1, errno = EPIPE "Broken pipe" (Linux і Mac);
        або на весь процес signal(SIGPIPE, SIG_IGN).
        Для сервісу, що шле телеметрію, обов'язково: інакше відключення клієнта вбиває весь сервіс.
        src/tcp_io.cpp так і робить: sendAll передає MSG_NOSIGNAL. Тест TcpIo.SendToClosedPeerThrows
        перевіряє це без signal(SIGPIPE, SIG_IGN): на коді з прапорцями 0 процес тестів падав з exit 141.


Повторення: B8, частина 1 (3 грудня 2026)
Результат ≈ 1,75 / 3. Закріпилося: потік без join → помилка; самоблокування того самого м'ютекса; shared_lock — не для запису.
Повторити: для зависання — налагоджувач (bt), а не ASan / TSan; jthread як RAII для потоку.

1. Що буде, якщо linkUp() → false? Два виправлення.
        void startTelemetry() {
            std::thread t(sendTelemetry);
            if (!linkUp()) return;      // ранній вихід
            t.join();
        }

        Mac: libc++abi: terminating        GCC: terminate called without an active exception
        exit 134
    std::terminate, не виняток — зловити не можна.
    ✓ запускати після перевірки; ✓ join перед виходом (але треба пам'ятати кожен return і винятки;
    detach ризикований — потік переживе свої об'єкти).
    Надійніше — RAII (sending, end, exit 0):
        void startTelemetry() {
            std::jthread t(sendTelemetry);
            if (!linkUp()) return;      // ~jthread зробить join
        }
    Моя помилка: «буде помилка» — не назвав terminate; не згадав jthread.

2. Що буде при другому update? Як знайти? Як виправити?
        class Telemetry {
            std::mutex m_mutex;
            std::vector<float> m_alt;
        public:
            void update(float alt) {
                std::lock_guard lk(m_mutex);
                m_alt.push_back(alt);
                if (m_alt.size() % 2 == 0) dump();
            }
            void dump() {
                std::lock_guard lk(m_mutex);
                printf("samples=%zu last=%.1f\n", m_alt.size(), m_alt.back());
            }
        };
        t.update(120.f);
        t.update(125.f);
    Перший update: size 1 → dump не викликається. Другий: size 2 → dump() → чекає на м'ютекс, який сам тримає.
        Mac: зависла (вбив, exit 137)     GCC: timeout 3 → exit 124
    Для std::mutex — UB, на практиці зависання. ASan і TSan мовчать (перевірено).
    Знайти — налагоджувачем:
        lldb -p PID → bt
          frame #3: std::mutex::lock()
          frame #6: Telemetry::dump()   at q2.cpp:14
          frame #7: Telemetry::update() at q2.cpp:11     ← той самий потік, той самий м'ютекс
    Виправлення — закрита функція «під м'ютексом» + публічна обгортка (TSan чисто з двома потоками):
        void dumpLocked() const {                 // викликати лише під m_mutex
            printf("samples=%zu last=%.1f\n", m_alt.size(), m_alt.back());
        }
        void update(float alt) { std::lock_guard lk(m_mutex); m_alt.push_back(alt); if (...) dumpLocked(); }
        void dump()            { std::lock_guard lk(m_mutex); dumpLocked(); }
    (std::recursive_mutex дозволяє повторне блокування, але зазвичай це ознака погано продуманих меж блокування.)
    Моя помилка: сказав, що зависне перший update; інструмент — ASan (він для пам'яті);
    «прибрати lock з dump» — тоді публічний dump() ззовні без захисту → data race.

3. Що не так? Що скаже TSan? Виправлення.
        class CameraConfig {
            mutable std::shared_mutex m_mutex;
            int m_exposureUs = 10000;
            std::string m_mode = "auto";
        public:
            int exposure() const { std::shared_lock lk(m_mutex); return m_exposureUs; }
            void setExposure(int us, const std::string& mode) {
                std::shared_lock lk(m_mutex);
                m_exposureUs = us;
                m_mode = mode;
            }
        };
    shared_lock можуть тримати КІЛЬКА потоків одночасно → у setExposure він нічого не захищає:
    два письменники разом, та ще й з читачами; m_mode — std::string, може зіпсувати пам'ять.
        TSan (Mac і GCC): data race ... q3.cpp:13 in CameraConfig::setExposure
        GCC додатково:    data race ... basic_string.h ... _M_is_local()
    Виправлення: std::unique_lock lk(m_mutex); у setExposure → TSan чисто.
    (unique_lock — у <mutex>: без нього GCC: 'unique_lock' is not a member of 'std'; Mac компілює транзитивно.)
    Моя помилка: «напевно, декілька письменників» — напрямок правильний, але не пояснив, що shared_lock не ексклюзивний.

Повторення: B8, частина 2 (3 грудня 2026)
Результат ≈ 1,25 / 3. Закріпилося: x = x + 1 на atomic губить збільшення, виправлення ++ / fetch_add;
незбережені future → послідовно.
Повторити: data race проти race condition (TSan бачить лише перше); деструктор future від std::async чекає;
broken promise. (Тема складна; на співбесіді — базові питання.)

1. Що надрукує? TSan покаже data race? Виправлення.
        std::atomic<int> g_frames{0};
        void onFrames() { for (int i = 0; i < 1'000'000; ++i) g_frames = g_frames + 1; }
        std::thread cam1(onFrames), cam2(onFrames);

        Mac: frames=1046846      GCC: frames=1039593
    ✓ менше 2 млн: атомарне читання і окремий атомарний запис, між ними вклинюється інший потік.
    ✓ ++g_frames / fetch_add(1) — один атомарний крок. (lock навколо всього циклу теж працює, але потоки йдуть
    по черзі, і atomic уже не потрібен.)
    TSan МОВЧИТЬ (обидва): кожен доступ атомарний → data race немає; але «прочитав, потім записав» не атомарно
    як ціле → race condition.
        data race      — неатомарний доступ з двох потоків, хоча б один пише; UB; TSan ловить.
        race condition — результат залежить від того, хто встиг першим; буває й з atomic; TSan не бачить.
    Моя помилка: не відповів про TSan (ця різниця трапляється вчетверте).

2. По 1 с кожна. Через скільки ms рядок? Чому? Виправлення.
        std::async(std::launch::async, uploadLogs);
        std::async(std::launch::async, uploadFrames);
        printf("both started after %lld ms\n", ms_since(t0));

        both started after 2009 ms
    ✓ 2 секунди. Кожен async — свій потік, але future не збережено: тимчасовий, знищується на «;», а деструктор
    future від std::async ЧЕКАЄ завершення. Перший чекає 1 с, лише потім стартує другий.
    Компілятор: ignoring return value of function declared with 'nodiscard' attribute (обидва).
    Виправлення (both started after 0 ms, паралельно):
        auto a = std::async(std::launch::async, uploadLogs);
        auto b = std::async(std::launch::async, uploadFrames);
    Моя помилка: «запускаються на одному потоці».

3. Файлу немає. Що станеться? Як дати main причину?
        std::promise<int> calib;
        std::future<int> f = calib.get_future();
        std::thread loader([p = std::move(calib)]() mutable {
            if (!calibFileExists()) return;      // ранній вихід
            p.set_value(42);
        });
        printf("calib=%d\n", f.get());

        GCC: terminate called after throwing an instance of 'std::future_error'
               what():  std::future_error: Broken promise
        Mac: ... future_error: The associated promise has been destructed prior to the associated state becoming ready.
        exit 134
    Лямбда з promise знищилась без значення → promise кладе помилку «зламана обіцянка» → get() кидає → terminate.
    Виправлення:
        if (!calibFileExists()) {
            p.set_exception(std::make_exception_ptr(std::runtime_error("no /etc/calib.bin")));
            return;
        }
        // main: try { f.get(); } catch (const std::exception& e) → calibration failed: no /etc/calib.bin
    Простіше — std::async з функцією, що кидає: get() перекине сам.
    Моя помилка: «не знаю».

Повторення: B8, частина 3 (3 грудня 2026)
Результат ≈ 1,25 / 3. Закріпилося: вибір IPC (shared memory / сокети / pipe).
Повторити: ланцюжок nullptr → page fault → SIGSEGV → 139; SYN → RST → Connection refused.

1. Що обрати?
    а) кадри 1920×1080 з процесу камери в процес детектора, 30 разів на секунду  →  shared memory ✓
    б) наземна станція шле дрону команди через Wi-Fi  →  сокети ✓ (TCP або UDP з власними підтвердженнями, як MAVLink)
    в) запустити vcgencmd і читати вивід  →  pipe ✓

2. Що відбувається на рівні віртуальної пам'яті? Код виходу?
        int* p = nullptr;
        *p = 5;
    1) запис за віртуальною адресою 0;
    2) MMU шукає її в таблиці сторінок — сторінку 0 ядро навмисно не відображає (щоб nullptr падав одразу);
    3) page fault → ядро;
    4) адреса не належить жодній області процесу (код, купа, стек, mmap) → це помилка процесу;
    5) SIGSEGV → за замовчуванням завершення (+ core dump, якщо ввімкнено);
    6) Segmentation fault, exit 139 = 128 + 11.
        Mac: writing to 0x0    exit=139
        GCC: writing to (nil)  Segmentation fault, exit=139
    Формально UB; на практиці — саме так.
    Моя помилка: не відповів.

3. Хост доступний, на порту 9000 ніхто не слухає. Які пакети? Що поверне connect?
    Клієнт шле SYN → ядро сервера відповідає RST → connect() = -1, errno = ECONNREFUSED:
        connect to 15761: failed: Connection refused     (Mac і GCC)
    Якщо SYN мовчки відкидає firewall або хоста немає — відповіді немає, клієнт повторює SYN
    (orb: tcp_syn_retries = 6), connect висить до таймауту.
    «Connection refused» — хост живий, порт закритий; таймаут — пакети губляться по дорозі.
    Моя помилка: «піде handshake» — пішов лише перший SYN, відповідь — RST.
