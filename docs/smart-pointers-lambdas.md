Розумні вказівники і лямбди
(B5 — питання і відповіді для співбесіди. Усі приклади перевірено: Mac clang і Pi GCC 14, TSan — на Mac.
Листопад 2026)

1. Які розумні вказівники є і коли який?
                         хто володіє                       коли
        unique_ptr<T>    один власник, лише переміщення    за замовчуванням: Radio, буфер, C-ресурс з deleter
        shared_ptr<T>    кілька власників, лічильник       час життя не визначає жоден один власник: кадр,
                                                           який водночас тримають енкодер, запис і мережа
        weak_ptr<T>      не володіє, «спостерігає»         розірвати цикл, спостерігач, кеш
        T* / T&          не володіє                        «лише користуюсь», власник живе довше

    auto_ptr прибрали в C++17.
    Що передавати у функцію:
        лише користується об'єктом   → T& або T*
        забирає володіння            → unique_ptr<T> за значенням
        зберігає собі копію          → shared_ptr<T> за значенням
    Kotlin: кожне посилання схоже на shared_ptr, але пам'ять звільняє GC, а не лічильник.
        У C++ власника обирають явно.

2. shared_ptr: лічильник, control block, чому make_shared кращий
    shared_ptr = 16 байт: покажчик на об'єкт + покажчик на control block
    (лічильник сильних посилань, лічильник weak_ptr, deleter).
        auto b = std::make_shared<Frame>(2);   // use_count 1
        { auto c = b; }                        // усередині 2, після } знову 1
        std::weak_ptr<Frame> w = b;            // use_count лишається 1: weak не рахується
        b.reset();                             // ~Frame, w.expired() == 1, w.lock() == nullptr

    Скільки виділень пам'яті (рахував власним operator new):
        std::shared_ptr<Frame>(new Frame)   → 2 алокації (об'єкт і control block окремо)
        std::make_shared<Frame>(…)          → 1 алокація (усе одним блоком)
    Плюси make_shared: менше викликів алокатора, об'єкт і лічильник поруч у пам'яті, немає голого new.

    Нюанс: блок один, тому пам'ять об'єкта звільняється лише коли зникне ОСТАННІЙ weak_ptr.
    Кадр 1 МБ, Pi:
        make_shared:       sp.reset() → ~Frame, але 1 000 016 байт ще зайняті;  w.reset() → delete
        shared_ptr(new):   sp.reset() → ~Frame і delete 1 000 000 одразу;        w.reset() → delete 24
    Для великих об'єктів, на які довго дивляться через weak_ptr, краще shared_ptr(new …).

3. Як лічильник синхронізується між потоками? Що НЕ захищено?
    Лічильник атомарний: копіювати й знищувати РІЗНІ копії shared_ptr у різних потоках безпечно.
    Більше нічого не захищено:
        сценарій                                            TSan          звичайна збірка
        своя копія в кожного потоку, об'єкт не змінюють     мовчить       ок
        свої копії, обидва роблять ++frames в об'єкті       data race     -O0: ≈102 000 замість 200 000
        ОДИН І ТОЙ САМИЙ shared_ptr: один потік             data race     Pi: падає 10 з 10 (139/134),
          перепризначає, другий копіює                                    Mac: 133/139
    Самому об'єкту потрібен м'ютекс або atomic.
    Один спільний екземпляр shared_ptr:
        Pi (GCC 14): std::atomic<std::shared_ptr<T>> (C++20) — 5 з 5 запусків без падінь;
        Mac (libc++): ще не підтримується — «std::atomic<T> requires that 'T' be a trivially copyable type».
        Переносимо: м'ютекс навколо присвоєння й копіювання.
    Пастка: з -O2 випадок ++frames дав рівно 200 000 — компілятор злив цикл в одне додавання
    і сховав гонку. TSan її все одно бачить.

4. weak_ptr: навіщо?
    Цикл: Drone тримає shared_ptr<Camera>, Camera тримає shared_ptr<Drone>.
        звичайна збірка:   drone.use_count = 2, жоден деструктор не викликався, exit 0 — тихий витік
        ASan на Pi:        LeakSanitizer: 64 byte(s) leaked in 2 allocation(s)
        зворотне посилання як weak_ptr:   use_count = 1, ~Drone, ~Camera ✓
    Java GC збирає такі цикли, лічильник посилань — ніколи.
    Правило: власник тримає shared_ptr, зворотне посилання — weak_ptr.
    Де ще:
        спостерігач (колбек): підписка не повинна тримати підписника живим —
            if (auto self = weak.lock()) { … }   // lock() порожній, якщо об'єкта вже немає
            Android: WeakReference на Activity в listener-і.
        кеш: тримати кадр, поки ним хтось користується, але не продовжувати йому життя.

5. Накладні витрати
    sizeof (Mac і Pi однаково):
        T*                                   8
        unique_ptr<T>                        8    та сама адреса і той самий код, що з голим покажчиком
        unique_ptr<FILE, CloseFile>          8    функтор без полів нічого не додає
        unique_ptr<FILE, лямбда>             8
        unique_ptr<FILE, int(*)(FILE*)>     16    зберігає ще й адресу функції, виклик непрямий
        shared_ptr<T> / weak_ptr<T>         16    + control block у купі
    unique_ptr — «zero-cost», якщо deleter без стану; з покажчиком на функцію (decltype(&fclose)) — 16 байт.
    shared_ptr: 16 байт + control block + атомарна операція на кожну копію й знищення.
        Не копіювати без потреби: передавати const shared_ptr& або просто T&.


6. Що таке лямбда і функтор?
    Функтор — клас з operator(): його об'єкт можна викликати як функцію.
    Лямбда — короткий запис такого класу: компілятор генерує клас, захоплені змінні стають полями,
    тіло — operator() (за замовчуванням const).
        int threshold = 50;
        auto isHot = [threshold](int t) { return t > threshold; };
        // компілятор генерує приблизно:
        struct IsHot {
            int threshold;                                          // захоплення = поле
            bool operator()(int t) const { return t > threshold; }
        };
        isHot(70), IsHot{50}(70)            → 1 1
        sizeof(isHot)                       → 4   (одне поле int)
        sizeof(лямбди без захоплень)        → 1   (порожній клас)
    Розмір лямбди = розмір її захоплень: [x] — копія x, [&x] — адреса (8 байт на 64-біт).
    Kotlin: { t: Int -> t > threshold } під капотом теж об'єкт класу з полем.

7. Захоплення за значенням і за посиланням
        int gain = 2;
        auto byValue = [gain](int x)  { return x * gain; };   // копія на момент створення
        auto byRef   = [&gain](int x) { return x * gain; };   // посилання на саму змінну
        gain = 10;
        byValue(3), byRef(3)                → 6 30
    Java захоплює лише effectively final — схоже на [gain]. Kotlin бачить поточне значення var — схоже на [&gain].
    [=] / [&] захоплюють усе, що використано; на співбесіді радять перелічувати явно, особливо в колбеках.

8. Довідково (питають рідко): mutable, захоплення з ініціалізацією, лямбда як C-колбек
    mutable — щоб змінювати свою копію:
        auto bad = [n = 0]() { return ++n; };
            Mac: cannot assign to a variable captured by copy in a non-mutable lambda
            Pi:  increment of read-only variable 'n'
        auto counter = [n = 0]() mutable { return ++n; };
        counter(); counter(); counter()     → 3
        auto copy = counter;                // копія об'єкта разом із полем n
        counter(), copy()                   → 4 4
    Перемістити unique_ptr у лямбду:
        auto task = [f = std::move(frame)] { return f->size; };    // frame тепер null
    Таку лямбду не можна покласти в std::function (вимагає копіювання):
        Mac: call to implicitly-deleted copy constructor of '(lambda …)'
        Pi:  static assertion failed: std::function target must be copy-constructible
        C++23 std::move_only_function — є в GCC 14 (-std=c++23), в Apple clang ще немає.
    Лямбда без захоплень перетворюється на покажчик на функцію, тому її можна передати в C API;
    із захопленнями — ні:
        Pi: cannot convert 'main()::<lambda(int)>' to 'radio_cb' {aka 'void (*)(int)'}
        Причина: полям лямбди ніде жити в покажчику на функцію. Тому C SDK має void* user_data
        (у Radio туди передається this) — це «функція + її дані», зібрані вручну.

9. Час життя: лямбда пережила те, що захопила
    Лямбда зберігає те, що захопила, але життя не продовжує: [&x] — адреса x, [this] — адреса об'єкта.
    Якщо її викликають пізніше (черга, колбек, потік), об'єкта вже може не бути.

    а) [&] у лямбді, яку виконають пізніше:
        std::vector<std::function<void()>> tasks;
        void schedule() {
            int altitude = 120;
            tasks.push_back([&altitude] { printf("altitude=%d\n", altitude); });
        }   // altitude знищено
        звичайна збірка:  Mac altitude=1, GCC altitude=43690 — сміття, без падіння
        ASan:             stack-use-after-return
                          (Mac: ASAN_OPTIONS=detect_stack_use_after_return=1; Linux GCC 13 — ловить і так)
    Правило: викликають тут і зараз (std::sort, find_if) → [&] ок;
             лямбда кудись «їде» (черга, колбек, потік) → захоплювати за значенням.

    б) [this] у колбеку, об'єкт помер раніше за підписку:
        struct Tracker {
            int frames = 0;
            void subscribe() { bus.push_back([this] { ++frames; }); }
        };
        auto t = std::make_unique<Tracker>();
        t->subscribe();
        t.reset();
        bus[0]();
        звичайна збірка:  Mac frames=3, GCC frames=-1431306187 — тихо пише в чужу пам'ять
        ASan:             heap-use-after-free
    Android: listener тримає Activity після onDestroy — у Kotlin це витік (GC тримає Activity),
    у C++ — use-after-free (об'єкта вже немає).
    Виправлення:
        відписатися в деструкторі (найчастіше; Radio спершу зупиняє SDK, потім знищуються поля);
        weak_ptr, якщо об'єкт живе в shared_ptr:
            struct Tracker : std::enable_shared_from_this<Tracker> {
                void subscribe() {
                    bus.push_back([weak = weak_from_this()] {
                        if (auto self = weak.lock()) ++self->frames;
                    });
                }
            };
            → frames=1 / ~Tracker / «Tracker вже знищено, пропускаю», ASan чисто.

    в) Пастка [=] у методі: захоплює this (покажчик), а не поля:
        struct Pid {
            double kp = 2.0;
            auto makeStep() { return [=](double err) { return kp * err; }; }   // насправді this->kp
        };
        Mac: implicit capture of 'this' with a capture default of '=' is deprecated
        GCC: implicit capture of 'this' via '[=]' is deprecated in C++20
    Копія поля — [kp = kp], копія всього об'єкта — [*this] (C++17).

    г) Потік: std::thread з [&] і detach — локальні змінні помирають наприкінці функції, а потік працює.
    Безпечно: [port] (копія в лямбді); std::thread t(openPort, port) — std::thread сам копіює аргументи;
    або не detach, а потік як поле класу (std::jthread) і join у деструкторі.

10. Скільки коштує std::function?
    32 байти (Mac і GCC); виклик непрямий — компілятор не може вбудувати тіло;
    великі захоплення не вміщуються всередину → алокація в купі:
        захоплення  8 байт  → 0 алокацій
        захоплення 16 байт  → 0
        захоплення 24 байти → 1        (Mac і GCC однаково)
    std::function — щоб ЗБЕРІГАТИ колбек (підписались один раз).
    У гарячому циклі — шаблон або auto: без алокацій і з вбудовуванням:
        template <typename F>
        void forEachDetection(const std::vector<Det>& dets, F&& f) { for (const auto& d : dets) f(d); }

Повторення: B5, частина 1 (30 листопада 2026)
Результат: 2 з 3. Закріпилося: use_count і weak_ptr::lock, «свої копії shared_ptr — об'єкт один».
Повторити: цикл shared_ptr — це витік, а не нескінченний цикл.

1. Чому дорівнює b.use_count() після a.reset()? Чи знищено Frame? Що поверне w.lock()?
        auto a = std::make_shared<Frame>();
        auto b = a;
        std::weak_ptr<Frame> w = a;
        a.reset();
    ✓ use_count = 1, Frame живий, lock() повертає непорожній shared_ptr.
    Поки живе результат lock(), лічильник = 2. Вивід: b.use_count=1 / lock=non-null use_count=2 / ~Frame — в кінці main.

2. Два потоки, у кожного своя копія shared_ptr<Stats>, обидва роблять ++stats->frames. Безпечно?
    ✓ Ні: об'єкт один на двох, потрібен м'ютекс або atomic.
    Додати на співбесіді: у shared_ptr атомарний лише лічильник посилань, а не об'єкт;
    ++frames — читання-зміна-запис, гонка → UB, губляться інкременти.

3. Що станеться наприкінці main? Як виправити одним словом?
        struct Camera;
        struct Drone  { std::shared_ptr<Camera> camera; ~Drone()  { puts("~Drone"); } };
        struct Camera { std::shared_ptr<Drone>  owner;  ~Camera() { puts("~Camera"); } };
        auto drone = std::make_shared<Drone>();
        drone->camera = std::make_shared<Camera>();
        drone->camera->owner = drone;
    Жоден деструктор не викликається — тихий витік:
        кінець main: знищується локальна drone → лічильник Drone 2 → 1 (тримає camera->owner);
        Drone живий → живе його поле camera → лічильник Camera = 1;
        кожен тримає іншого, жоден лічильник не доходить до нуля.
    Звичайна збірка: drone.use_count=2, exit 0. ASan на Pi: 64 byte(s) leaked in 2 allocation(s).
    Виправлення: weak_ptr — std::weak_ptr<Drone> owner; → use_count=1, ~Drone, ~Camera.
    Моя помилка: сказав «нескінченно виконується деструктор, виправити наслідуванням».


Повторення: B5, частина 2 — лямбди (30 листопада 2026)
Результат ≈ 2,25 / 3. Закріпилося: [x] проти [&x]; лямбда в потоці з [&] пережила локальну змінну;
лямбда читає поле знищеного об'єкта.
Повторити: sizeof лямбди; чому параметр функції не рятує від [&]; що саме захоплює [=] у методі.

1. Що надрукує? Чому sizeof(a) і sizeof(b) різні?
        int limit = 100;
        auto a = [limit]  { return limit; };
        auto b = [&limit] { return limit; };
        limit = 5;
        printf("%d %d %zu %zu\n", a(), b(), sizeof(a), sizeof(b));
    100 5 ✓. sizeof 4 8 (Mac і GCC): [limit] → struct { int limit; } — копія int;
    [&limit] → struct { int& limit; } — посилання зберігається як адреса.
    Моя помилка: не знав, чому дорівнює sizeof лямбди.

2. Що не так? Два способи виправити.
        void startTelemetry() {
            std::string port = "/dev/ttyAMA0";
            std::thread t([&] { openPort(port); /* далі читає порт у циклі */ });
            t.detach();
        }
    ✓ port знищується наприкінці функції, а потік ще працює з посиланням на нього
    (звичайна збірка: «open » з порожнім рядком; ASan: stack-use-after-return).
    Працює (ASan чисто): [port]; std::thread t(openPort, port) — потік копіює аргументи;
    або без detach: потік як поле (std::jthread), join у деструкторі.
    Моя помилка: запропонував зробити string параметром startTelemetry — параметр теж локальна змінна,
    з [&] так само висить (Mac ASan: heap-use-after-free, GCC: stack-use-after-scope).

3. Надрукувало 3.000000. Чи все гаразд?
        struct Pid {
            double kp = 2.0;
            std::function<double(double)> makeStep() { return [=](double err) { return kp * err; }; }
        };
        std::function<double(double)> step;
        { Pid pid; step = pid.makeStep(); }
        printf("%f\n", step(1.5));
    ✓ pid уже знищено, а лямбда читає його поле.
    Чому: [=] захопив this (адресу pid), а не kp — компілятори попереджають (deprecated in C++20).
    ASan: stack-use-after-scope t3.cpp:5. 3.000000 — випадковість, стек ще не перезаписали.
    Виправлення: [kp = kp] або [*this].
    Моя помилка: не назвав, що захоплено this, вердикт ASan і виправлення.
