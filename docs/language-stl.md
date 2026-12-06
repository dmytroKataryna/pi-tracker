Мова і STL
(B7 — коротко, на рівні «знаю, що це». Приклади перевірено: Mac clang і GCC 13 (orb; Pi був недоступний) —
виводи однакові, якщо не сказано інше. Грудень 2026)


Частина 1. Статичні змінні, auto, enum class, optional / variant / any

1. Статичне поле класу: де й коли ініціалізується?
    Одне поле на весь клас (Java static, Kotlin companion object). Ініціалізується ДО main, не в конструкторі.
    У класі — лише оголошення; визначення — рівно в одному .cpp:
        // camera.h
        class Camera {
        public:
            Camera() { ++s_count; }
            static int s_count;                 // лише оголошення
            static inline int s_open = 0;       // C++17: визначення прямо в заголовку
            static constexpr int kMaxFps = 60;  // константа
        };
        // camera.cpp
        int Camera::s_count = 0;                // визначення

        Camera a, b;  →  count=2 open=0 max=60
    Забули визначення → помилка ЛІНКЕРА (не компілятора):
        GCC: undefined reference to `Camera::s_count'
        Mac: Undefined symbols for architecture arm64: "Camera::s_count"

2. static поза класом: три значення static
        у класі               одне поле на весь клас                                   companion object
        у функції             створюється при першому виклику, живе до кінця програми
        у .cpp поза класом    видно лише в цьому .cpp (internal linkage)               private val у файлі (Kotlin)
    Приклад:
        static int s_calls = 0;              // лише для цього .cpp
        int nextFrameId() {
            static int id = 100;             // ініціалізується один раз
            ++s_calls;
            return id++;
        }
        // три виклики → 100 101 102 calls=3
    static-функція поза класом — теж видна лише у своєму файлі. Сучасна заміна: анонімний namespace
        namespace { int s_calls = 0; }

    Пастка: глобальна змінна в заголовку. counter.h включено в a.cpp (тричі ++g_frames) і b.cpp (друкує):
        static int g_frames = 0;   →  frames=0   ← у КОЖНОГО .cpp своя копія, помилки немає
        int g_frames = 0;          →  лінкер: GCC "multiple definition of `g_frames'"
                                              Mac "duplicate symbol '_g_frames'"
        inline int g_frames = 0;   →  frames=3   ← C++17, одна змінна на всю програму
    Найнебезпечніше — static у заголовку: компілюється, але кожен .cpp працює зі своєю копією.
    Одна спільна змінна через заголовок: inline (C++17) або extern у заголовку + визначення в одному .cpp.

3. Static initialization order fiasco
    Порядок ініціалізації глобальних об'єктів з РІЗНИХ .cpp не визначений. Якщо конструктор одного глобального
    об'єкта читає інший — результат залежить від порядку файлів при лінкуванні:
        // prefix.cpp
        std::string g_prefix = "/var/log/drone/camera-front-left";
        // logger.cpp
        extern std::string g_prefix;
        struct Logger { Logger() { printf("prefix size=%zu\n", g_prefix.size()); } };
        Logger g_logger;

        logger.cpp prefix.cpp  →  prefix size=0     ← рядок ще не створено
        prefix.cpp logger.cpp  →  prefix size=32
        ASan (ASAN_OPTIONS=check_initialization_order=1): initialization-order-fiasco   (Mac і GCC)
    Чому 0, а не падіння: глобальна пам'ять до старту заповнена нулями → порожній рядок / вектор.
    Формально UB; на практиці — тихо неправильне значення.
    (Короткий рядок на 17 символів на Mac проблеми не показав — libc++ ініціалізує його без конструктора;
    тому в прикладі довгий.)

    Виправлення 1: статична змінна у функції — створюється при першому виклику, з C++11 потокобезпечно
    (на цьому ж побудований потокобезпечний Singleton):
        const std::string& prefix() {
            static const std::string p = "/var/log/drone/camera-front-left";
            return p;
        }                                        // → size=32 за будь-якого порядку
    Виправлення 2 (для констант, найкраще): constexpr — значення готове під час компіляції, порядку немає:
        // config.h
        inline constexpr std::array<int, 3> kAllowedFps = {15, 30, 60};
    Функція зі static потрібна, коли значення не обчислити під час компіляції (наприклад, читається з файлу).

4. auto: коли непомітно копіює
    auto відкидає & і const → без & отримуємо КОПІЮ. Вектор із 3 рядків по 40 символів:
        for (auto s : names)          allocs=3   ← копія кожного рядка
        for (const auto& s : names)   allocs=0
        auto first = names[0];        allocs=1   ← копія
        auto& ref  = names[0];        allocs=0   ← зміни через ref видно в names
    Звичка: у range-for — const auto& (або auto&, якщо треба змінювати).
    Відмінність від Java/Kotlin: там for (x in list) дає посилання на той самий об'єкт, а в C++ auto без & — КОПІЯ.
    Для типів, які не можна копіювати (unique_ptr, свій UniquePtr, std::thread), auto без & навіть не скомпілюється
    (перевірено на C4, 6 грудня 2026):
        for (auto p : v)          error: call to deleted constructor of 'UniquePtr<Probe>'
        for (const auto& p : v)   OK, друкує 1 2

5. enum проти enum class
                                 enum Mode { Idle }                    enum class FlightMode : uint8_t { Idle }
        імена                    «витікають» назовні                   FlightMode::Idle, конфліктів немає
        у int                    неявно (int x = Idle;)                лише static_cast<int>(m)
        порівняння різних enum   компілюється з попередженням          помилка
        розмір                   вибирає компілятор (тут 4)            можна задати: uint8_t → 1 байт
    Повідомлення:
        два enum з Idle:   GCC: 'Idle' conflicts with a previous declaration
                           clang: redefinition of enumerator 'Idle'
        int y = m;         GCC: cannot convert 'FlightMode' to 'int' in initialization
        Red == Idle:       clang: comparison of different enumeration types ('Color' and 'Mode') is deprecated
                           GCC: comparison between 'enum Color' and 'enum Mode' [-Wenum-compare]
    uint8_t у «enum class FlightMode : std::uint8_t» — БАЗОВИЙ тип (underlying type), не наслідування.
    Висновок: завжди enum class; звичайний enum — лише для сумісності з C.

6. std::optional, std::variant, std::any
                        що це                                  Kotlin / Java     купа
        optional<T>     T або нічого                           T?                ні (optional<int> = 8 байт)
        variant<A,B,C>  рівно один з типів, безпечний union    sealed class      ні (найбільший тип + індекс)
        any             будь-що                                Object            може бути
    Приклади:
        using Telemetry = std::variant<ImuSample, GpsFix, Battery>;

        std::optional<float> findCalibration(bool found) { if (found) return 1.02f; return std::nullopt; }
        findCalibration(false).value_or(1.0f)   →  1.00

        sizeof: optional<int>=8, optional<double>=16, variant=24 (GpsFix=16), any=32 (Mac) / 16 (GCC)
    Помилки типу:
        std::get<GpsFix>(t), а в t Battery  →  std::bad_variant_access
                                               (what(): Mac "bad_variant_access", GCC "std::get: wrong index for variant")
        std::any_cast<int>(a), а в a string →  std::bad_any_cast
    any на практиці потрібен рідко: тип відомий лише під час виконання, можлива алокація.

7. Як дістати значення з variant: get_if, get, holds_alternative, visit
    get_if бере ВКАЗІВНИК, бо й повертає вказівник (nullptr при неправильному типі). Як dynamic_cast:
    версія з вказівником → nullptr, версія з посиланням → виняток.
        std::get_if<GpsFix>(&msg)              msg as? GpsFix    вказівник або nullptr
        std::get<GpsFix>(msg)                  msg as GpsFix     посилання або bad_variant_access
        std::holds_alternative<Battery>(msg)   msg is Battery    bool
    Забули & → clang: no matching function for call to 'get_if'.
    У реальному коді — std::visit (аналог when для sealed class):
        template <class... Fs> struct Overloaded : Fs... { using Fs::operator()...; };  // ідіома, копіюється як є

        std::visit(Overloaded{
            [](const ImuSample& s) { printf("imu az=%.1f\n", s.az); },
            [](const GpsFix& g)    { printf("gps %.4f %.4f\n", g.lat, g.lon); },
            [](const Battery& b)   { printf("battery %.1f V\n", b.volts); },
        }, msg);
    Як when у Kotlin — компілятор перевіряє, що оброблено всі типи. Без гілки Battery:
        Mac: `std::visit` requires the visitor to be exhaustive
        GCC: no type named 'type' in 'struct std::invoke_result<...>' (довше і незрозуміліше)
    Додали тип у variant → компілятор покаже всі місця, де його ще не обробили.


Частина 2. Контейнери
(Час у мс сильно залежить від машини — дивитися на співвідношення.)

8. Як влаштований vector і як росте
    Один суцільний буфер (як ArrayList): size — скільки елементів, capacity — на скільки є місце.
    Місце скінчилося → новий буфер удвічі більший, елементи переносяться, старий звільняється:
        capacity: 1 2 4 8 16 32 64 128 256 512 1024
        1000 push_back:                   allocs=11
        reserve(1000) + 1000 push_back:   allocs=1
    Тому push_back — O(1) у середньому («амортизовано»). ×2 — libc++ і libstdc++ (MSVC — ×1,5, довідково).
    reserve проти resize:
        reserve(100): size=0   cap=100   ← лише місце, елементів немає
        resize(100):  size=100 cap=100   ← 100 елементів, заповнених нулями

    Типовий баг: посилання на елемент після push_back. Розширення переносить усе в новий буфер →
    старі посилання, вказівники й ітератори вказують у звільнену пам'ять:
        std::vector<Waypoint> route = {{50.45, 30.52}};
        Waypoint& home = route[0];
        route.push_back({50.46, 30.53});      // новий буфер
        printf("home lat=%.2f\n", home.lat);

        без ASan:  home lat=0.00        ← тихо неправильне значення
        ASan:      heap-use-after-free  (Mac і GCC)

    Як дешево видалити з середини: erase зсуває весь хвіст — O(n). Якщо порядок не важливий —
    на місце видаленого ставимо останній і pop_back — O(1):
        10 000 × erase(begin()+10) з вектора на 100 000:   ≈100 ms
        10 000 × (v[10] = v.back(); v.pop_back()):         ≈0 ms

9. Cache miss: чому vector майже завжди швидший за list
    Сума 10 мільйонів int:
                              Mac        GCC
        vector                1–4 ms     3 ms
        list (свіжий)        19–49 ms   13–19 ms
        list (перемішаний)   1300 ms    1750 ms   ← вузли розкидані по купі, як після тривалої роботи
    Процесор читає пам'ять рядками кешу по 64 байти: для vector одне читання — 16 int, плюс prefetcher
    підвантажує наступні. У list кожен елемент — окрема алокація: вузол 24 байти (4 байти даних + 2 вказівники);
    розкидані вузли → кожен крок — cache miss.
    list потрібен лише коли ітератори / вказівники мають лишатися дійсними після вставок, або для splice
    (перенести вузли без копіювання). На практиці рідко. З LinkedList у Java — те саме.

10. map проти unordered_map
                          std::map                         std::unordered_map
        що це             червоно-чорне дерево (TreeMap)   хеш-таблиця (HashMap)
        пошук             O(log n)                         O(1) у середньому, O(n) у найгіршому
        порядок           відсортований: 10 30 60          будь-який: 60 10 30
        1 млн пошуків     180 ms Mac / 669 ms GCC          19 / 27 ms
    Найгірший випадок — погана хеш (тут завжди 0): усі ключі в одному кошику, таблиця стає списком:
        20 000 вставок: нормальна хеш 0 ms | хеш = 0: 254 ms, bucket_size = 20000

    Типовий баг: operator[] ВСТАВЛЯЄ відсутній ключ (це не get, як у Kotlin, де map[k] → null):
        std::map<std::string, float> calib = {{"gyro", 0.98f}};
        if (calib["imu"] > 1.0f) puts("recalibrate");      // тихо додав "imu" = 0
        printf("size=%zu\n", calib.size());                 // size=2
    Лише прочитати: find, contains (C++20) або at (кидає out_of_range).
    Для const map оператор [] не компілюється:
        Mac: no viable overloaded operator[] for type 'const std::map<...>'
        GCC: passing 'const std::map<...>' as 'this' argument discards qualifiers
    (Окремо: на GCC std::out_of_range без #include <stdexcept> не компілюється, на Mac — компілюється,
    бо libc++ підтягує його транзитивно. Включайте те, що використовуєте.)

11. Свій тип як ключ
    Як у Java: TreeMap потребує compareTo, HashMap — hashCode і equals.
        struct SensorId {
            std::uint8_t bus;
            std::uint8_t addr;
            auto operator<=>(const SensorId&) const = default;   // C++20: дає <, ==, != ... → достатньо для map
        };

        template <> struct std::hash<SensorId> {                 // потрібно для unordered_map
            std::size_t operator()(const SensorId& s) const noexcept { return (std::size_t(s.bus) << 8) | s.addr; }
        };
    Забули:
        без <    → GCC: no match for 'operator<' (operand types are 'const SensorId' and 'const SensorId')
                   clang: invalid operands to binary expression ('const SensorId' and 'const SensorId')
        без hash → clang: call to implicitly-deleted default constructor of 'std::hash<SensorId>'
                   GCC: use of deleted function '...unordered_map()'  (довге)
    Контракт як у Java: рівні об'єкти → однакова хеш.

12. string, SSO, string_view
    SSO (small string optimization): короткий рядок лежить прямо всередині об'єкта string, без купи.
                         Mac (libc++)    GCC (libstdc++)
        sizeof(string)   24              32
        у купу з         23 символів     16 символів
    string_view — вказівник + довжина (16 байт), «вікно» у чужий рядок. Нічого не зберігає і не виділяє:
        f(const std::string&) з літералом на 38 символів:   allocs=1   ← створюється тимчасовий string
        f(std::string_view)   з тим самим літералом:        allocs=0
        string::substr(5):                                  allocs=1
        string_view::substr(5):                             allocs=0
    Правило: string_view — для параметрів, які лише читають. Зберігати в полі небезпечно — власник рядка
    може померти раніше (R2: string_view від тимчасового об'єкта).


Частина 3. Шаблони, SFINAE і concepts, placement new

13. Шаблон проти generics у Java
    Java — стирання типів (type erasure): один код для всіх T, під час виконання там Object
    (тому List<int> неможливий, лише List<Integer>). C++ — під час компіляції генерує ОКРЕМУ копію
    для кожного типу (інстанціювання):
        template <typename T>
        T clampValue(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

        clampValue(120, 0, 100);         // 100
        clampValue(-3.5f, 0.0f, 1.0f);   // 0.0
    nm -C main.o — дві різні функції:
        int clampValue<int>(int, int, int)
        float clampValue<float>(float, float, float)
    Плюс: без упаковки в об'єкти, можна вбудувати. Ціна: більший бінарник. Кожен .cpp, що використовує шаблон,
    генерує свою копію; лінкер залишає одну (у GCC nm позначає їх W — weak).

14. Чому реалізацію шаблону пишуть у заголовку
    Щоб згенерувати clampValue<int>, компілятор має бачити ТІЛО там, де функцію викликають.
    Тіло в clamp.cpp → clamp.cpp не знає, що комусь потрібен int, і нічого не генерує; main.cpp бачить
    лише оголошення і сподівається на лінкер:
        GCC: undefined reference to `int clampValue<int>(int, int, int)'
        Mac: Undefined symbols for architecture arm64: "int clampValue<int>(int, int, int)"
    Етап ЛІНКЕРА (ключові слова «undefined reference», «symbols»).
    Аналогія: шаблон — креслення деталі. Деталь роблять там, де є і креслення, і замовлення.
    У main.cpp є замовлення, але немає креслення; у clamp.cpp — навпаки.
    Виправлення: тіло в заголовок. Або (довідково) явне інстанціювання в .cpp — працює лише для перелічених типів:
        template int clampValue<int>(int, int, int);
        template class RingBuffer<int, 8>;          // для класу

15. Спеціалізація
    Окрема реалізація шаблону для конкретного типу. Приклад із частини 2: template <> struct std::hash<SensorId> { ... };

16. Variadic templates, type_traits, CRTP — по одному реченню
    Variadic: template <typename... Ts> — будь-яка кількість аргументів; так make_unique / emplace_back
    передають аргументи в конструктор.
        template <typename... Ts> auto sum(Ts... xs) { return (xs + ...); }   // sum(1, 2, 3) = 6
        auto c = std::make_unique<Camera>(640, 480, "front");                 // → Camera 640x480 front
    type_traits: питання про тип, на які компілятор відповідає під час компіляції. Найкорисніше зі static_assert,
    наприклад перед memcpy структури в пакет:
        template <typename T>
        void sendRaw(const T& v) {
            static_assert(std::is_trivially_copyable_v<T>, "sendRaw: T must be trivially copyable");
            std::memcpy(buf, &v, sizeof(T));
        }
        sendRaw(ImuPacket{1, 9.8f});         // sent 8 bytes
        sendRaw(Telemetry{1, 120.f, "ok"});  // error: static assertion failed ... sendRaw: T must be trivially copyable
    (У Telemetry є std::string — усередині вказівник на купу; його байти на іншій стороні нічого не означають.)
    CRTP (довідково): базовий клас-шаблон отримує похідний як параметр і викликає його методи через static_cast —
    поліморфізм без vtable під час компіляції: sizeof 4 байти проти 16 з virtual.
        template <class Derived>
        struct SensorBase { void poll() { static_cast<Derived*>(this)->read(); } };
        struct Imu : SensorBase<Imu> { float az = 9.8f; void read() { ... } };

17. SFINAE і concepts
    SFINAE — «substitution failure is not an error»: якщо підставити T у сигнатуру не вдається, компілятор
    не видає помилку, а мовчки викидає цей варіант. enable_if цим «вимикає» функцію для непотрібних типів:
        // до C++20: SFINAE
        template <typename T, std::enable_if_t<std::is_integral_v<T>, int> = 0>
        void describe(T v);

        // C++20: concept
        template <std::integral T>
        void describe(T v);
    Як fun <T : Number> у Kotlin чи <T extends Number> у Java — але порядок навпаки: спершу обмеження, потім ім'я.
    І це не наслідування, а перевірка властивостей типу. Concept — набір типів (std::floating_point =
    float, double, long double), а не один тип.
    Три записи того самого:
        template <std::floating_point T> T scaleA(T raw);
        template <typename T> requires std::floating_point<T> T scaleB(T raw);
        auto scaleC(std::floating_point auto raw);
    describe("imu"), GCC:
        SFINAE:   no type named 'type' in 'struct std::enable_if<false, int>'      ← здогадайтеся самі
        concept:  constraints not satisfied
                  the expression 'is_integral_v<_Tp> [with _Tp = const char*]' evaluated to 'false'
        clang:    because 'const char *' does not satisfy 'integral'
    Тому з C++20 — concepts: намір видно з оголошення, помилки зрозумілі.
    Шаблон НЕ перетворює типи під час виведення: scaleA(512) → T = int → обмеження не виконано;
    звичайна функція plainScale(double) перетворює 512 → double. Явно: scaleA<double>(512) → 1.652.

18. placement new
    Звичайний new = виділити пам'ять + конструктор. Placement new = лише конструктор у пам'яті, яку ви дали.
    Статичні пули без купи в embedded; так само всередині vector, optional, variant.
        alignas(Frame) static std::byte g_slot[sizeof(Frame)];   // місце заздалегідь, не в купі

        Frame* f = new (g_slot) Frame(640, 480);   // лише конструктор
        // allocs=0, f == g_slot
        f->~Frame();                                // деструктор — вручну
    Правила: alignas обов'язковий; деструктор викликаєте самі; НІКОЛИ delete — цю пам'ять не виділяв new.
    Пара: new ↔ delete, placement new ↔ ~T(). (C++20: std::construct_at / std::destroy_at — те саме.)


Частина 4. Стек, точки зупинки, профілювання
(perf і valgrind на orb не встановлені, Pi був недоступний — профілювання показано через gprof (orb) і sample (Mac);
команди perf — довідка, тут не запускались.)

19. Переповнення стека
    Скільки стека:
                                  Mac        Linux (Pi, orb)
        головний потік            8 МБ       8 МБ (ulimit -s = 8192)
        інший std::thread         ≈512 КБ    8 МБ
        мікроконтролер / RTOS     —          кілобайти, задаються на кожну задачу
    Глибока рекурсія: функція з масивом 1 КБ без умови виходу падає на глибині ≈7000–8000:
        Mac і GCC:  Segmentation fault, exit 139
        ASan:       stack-overflow ... in walk(int)
    Великий масив на стеку:
        void processFrame() {
            std::array<std::uint8_t, 640 * 480 * 3> rgb{};   // 921 600 байт на стеку
            ...
        }
        у main:                    frame ok (Mac і Linux)
        у std::thread, Mac:        Bus error, exit 138   ← стек потоку 512 КБ
        у std::thread, Linux:      frame ok
        Linux з ulimit -s 512:     Segmentation fault навіть у main
    Той самий код на одній платформі працює, на іншій падає.
    Java: StackOverflowError — виняток; C++ — сигнал, процес гине.
    Попередження компілятора:
        -Wframe-larger-than=65536
          clang: stack frame size (921664) exceeds limit (65536) in 'processFrame()'
          GCC:   the frame size of 921616 bytes is larger than 65536 bytes
        GCC -fstack-usage — пише розмір кадру кожної функції у файл .su.
    Виправлення: великі буфери — у vector / поле класу / static; рекурсію — циклом із власним стеком у vector.

20. Як працюють точки зупинки
    Програмна: налагоджувач ЗАПИСУЄ замість інструкції trap-інструкцію — x86 int3 (байт 0xCC), ARM64 brk (4 байти).
    Процесор виконує її → ядро надсилає SIGTRAP → процес під налагоджувачем, тому ядро його зупиняє і будить
    налагоджувач (Linux: ptrace — системний виклик, через який gdb читає й пише пам'ять і регістри іншого процесу).
    Continue: повернути оригінальну інструкцію, один крок, знову поставити trap, далі.
    Без налагоджувача trap вбиває процес:
        clang __builtin_debugtrap()  →  brk #0xf000
        GCC   asm("brk #0")          →  Trace/breakpoint trap, exit 133 (128 + 5 = SIGTRAP)
    Апаратні точки зупинки і watchpoint: адреса в налагоджувальних регістрах процесора (зазвичай 4), код не змінюється.
    Watchpoint — зупинка, коли хтось ПИШЕ за адресою. «Хто зіпсував мою змінну?»:
        struct State { int history[4]; int flightMode; };   // flightMode = 1 (Armed)
        State g_state{{}, 1};
        void logSample(int i, int v) { g_state.history[i] = v; }
        for (int i = 0; i <= 4; ++i) logSample(i, 0);        // <= замість <
        // flightMode=0

        ASan:  мовчить   ← вихід за межі всередині однієї структури: між полями немає «червоних зон»
        UBSan: index 4 out of bounds for type 'int[4]'
        lldb:  watchpoint set variable g_state.flightMode → continue
               stop reason = watchpoint 1, old value: 1, new value: 0
               frame #0: logSample(i=4, v=0) at watch.cpp:7
        gdb:   watch g_state.flightMode

21. Профілювання: вимірюйте, а не вгадуйте
    Семплюючий профайлер багато разів на секунду зупиняє програму і записує стек. Де більше записів — гаряча точка.
        perf (Linux)                 perf record -g ./app → perf report; наживо perf top -p PID — основний
        valgrind --tool=callgrind    точні лічильники, у 20–50 разів повільніше; перегляд у kcachegrind
        gprof                        збирати з -pg; старий і простий
        Mac                          Instruments або sample PID
    Профілювати -O2 -g (у Debug гарячі місця інші).
    Приклад: processSample = kalmanStep (математика з sin, «підозріла») + sensorIndex (лінійний пошук серед 200 рядків):
        gprof (GCC):  sensorIndex 46%  +  bcmp 41% (порівняння рядків з неї)  |  sinf 5%  |  kalmanStep 1%
        sample (Mac): processSample ≈820 семплів → sensorIndex ≈790, kalmanStep ≈30
    Виправлення — індекс один раз при старті:
        Mac: 4,2 с → 0,45 с     GCC: 3,7 с → 0,14 с
    Вгадували б — оптимізували б Kalman і виграли кілька відсотків.


Повторення: B7, частина 1 (2 грудня 2026)
Результат ≈ 2,75 / 3. Закріпилося: причина fiasco і виправлення через static у функції; range-for і auto копіюють;
вибір enum class / variant / optional.
Повторити: назвати конкретний вивід (а не лише «UB»); printf %d для bool друкує число.

1. Що надрукує? Від чого залежить? Як виправити?
        // config.cpp
        std::vector<int> g_allowedFps = {15, 30, 60};
        // camera.cpp
        extern std::vector<int> g_allowedFps;
        struct Camera {
            int fps = 0;
            Camera() { fps = g_allowedFps.empty() ? -1 : g_allowedFps.back(); printf("Camera fps=%d\n", fps); }
        };
        Camera g_camera;

        camera.cpp config.cpp  →  Camera fps=-1    ← вектор ще не створено, пам'ять нульова → empty()
        config.cpp camera.cpp  →  Camera fps=60
    ✓ функція зі static всередині, що повертає посилання → fps=60 за будь-якого порядку:
        const std::vector<int>& allowedFps() {
            static const std::vector<int> fps = {15, 30, 60};
            return fps;
        }
    Краще для константи: inline constexpr std::array<int, 3> kAllowedFps = {15, 30, 60}; → 60 (Mac і GCC).
    Дрібниця: префікс g_ — для глобальних, а тут змінна локальна.
    Моя помилка: не назвав, що саме надрукується (-1 або 60 залежно від порядку лінкування).

2. Що надрукує?
        struct Sensor { bool enabled = true; };
        std::vector<Sensor> sensors(3);
        for (auto s : sensors) s.enabled = false;
        auto first = sensors[0];
        first.enabled = false;
        printf("%d %d\n", sensors[0].enabled, sensors[1].enabled);

        1 1
    ✓ скрізь копії, оригінал не змінився. GCC попереджає: variable 's' set but not used; clang мовчить.
    Моя помилка: сказав «true» — printf %d друкує число.

3. Який тип?
    а) режим польоту одним байтом у пакеті  →  enum class FlightMode : std::uint8_t ✓
    б) телеметрія: ImuSample, GpsFix або Battery  →  std::variant ✓
    в) калібрування, якого може не бути  →  std::optional ✓
    Моя помилка: назвав uint8_t «похідним» — це базовий тип (underlying type).

Повторення: B7, частина 2 (2 грудня 2026)
Результат ≈ 1,5 / 3. Закріпилося: push_back перевиділяє → старі ітератори висять; map / unordered_map / vector
для типових задач.
Повторити: operator[] вставляє (не повертає «нічого»); у мапи немає індексів — пошук за ключем через find;
string_view як параметр «лише прочитати».

1. Що надрукує? Чому? Як виправити?
        std::vector<int> ids = {1, 2, 3};
        for (int id : ids)
            if (id % 2 == 1) ids.push_back(id * 10);
        for (int id : ids) printf("%d ", id);

        Mac:      1 2 3 10       або   1 2 3 10 50
        GCC -O2:  1 2 3 10 1435914266
        очікували: 1 2 3 10 30
        ASan: heap-use-after-free на рядку for
    Range-for — це прихований ітератор:
        for (auto it = ids.begin(), end = ids.end(); it != end; ++it) { int id = *it; ... }
    Після розширення it і end вказують у звільнений буфер. (У Java — ConcurrentModificationException,
    у C++ перевірки немає, тихе UB.)
    ✓ цикл за індексом → 1 2 3 10 30. Краще запам'ятати розмір до циклу:
        const std::size_t n = ids.size();
        for (std::size_t i = 0; i < n; ++i)
            if (ids[i] % 2 == 1) ids.push_back(ids[i] * 10);
    Інакше цикл пройде і по доданих (якби додавалися непарні — ріс би без кінця).
    int i < ids.size() → -Wsign-compare (знакове з беззнаковим, як -1 < size() з B4).
    Моя помилка: сказав, що висить int id — це копія; висить прихований ітератор.

2. Що надрукують? Напишіть errorCount (мапа — const&, відсутній датчик → 0).
        std::unordered_map<std::string, int> errors = {{"imu", 2}};
        printf("%d\n", errors["gps"]);
        printf("%zu\n", errors.size());

        0
        2       ← [] вставив "gps" = 0
    Правильно:
        int errorCount(const std::unordered_map<std::string, int>& m, const std::string& sensor) {
            auto it = m.find(sensor);
            return it != m.end() ? it->second : 0;
        }
        // imu=2 gps=0 size=1   ← мапа не змінилася
    return m[sensor]; на const-мапі не компілюється (Mac: no viable overloaded operator[]; GCC: discards qualifiers).
    Моя помилка: сказав, що errors["gps"] дасть помилку (рефлекс Kotlin: map[k] → null); size — 1.
    Функцію спершу написав як errors.size() з не-const посиланням.

    Друга спроба — перебір за індексом:
        for(std::uint_8 i = 0; i < m.size, i++) {
            if(m[i] == sensor) return m.at(i);
        }
    Синтаксис: uint_8 → uint8_t; m.size → m.size(); «,» → «;».
    Головне: у мапи немає індексів — [] і at приймають КЛЮЧ (std::string):
        GCC: no match for 'operator[]' (operand types are 'const std::unordered_map<...>' and 'uint8_t')
        GCC: no matching function for call to '...::at(uint8_t&) const'
    m[i] == sensor порівнює значення (int) з назвою — а назва це ключ.
    uint8_t — максимум 255: при 300 записах 255 → 0, цикл нескінченний.
    Якщо вже перебирати (як for ((name, count) in m) у Kotlin):
        for (const auto& [name, count] : m)
            if (name == sensor) return count;
        return 0;
    Працює, але O(n) — втрачається сенс хешу. find — O(1).

3. Що обрати?
    а) «I2C-адреса → назва», друкувати відсортовано  →  std::map ✓
    б) кеш кадрів за frame_id, лише пошук  →  std::unordered_map ✓ (+ reserve, якщо кількість відома)
    в) точки маршруту, часто проходимо по всіх, додаємо в кінець  →  std::vector ✓
       Причина — суцільна пам'ять і кеш, а не «будемо розширятись» (list теж уміє в кінець).
    г) параметр logLine(??? msg): і літерали, і std::string, лише друкує  →  std::string_view
       Моя помилка: char*.
           logLine("camera started") → warning: ISO C++11 does not allow conversion from string literal to 'char *'
           logLine(path)            → GCC: error: cannot convert 'std::string' to 'char*'
       const char* прийняв би літерал, але для std::string треба .c_str().

Повторення: B7, частина 3 (2 грудня 2026)
Результат ≈ 0,75 / 3 — частина вийшла щільною. Закріпилося: «деструктор не викликається» при placement new
у той самий слот.
Повторити: тіло шаблону має бути видиме (інакше — лінкер); синтаксис concept; placement new → ~T(), ніколи delete.

1. Що станеться при збиранні main.cpp + ring_buffer.cpp? Етап? Два виправлення.
        // ring_buffer.h — лише оголошення push / latest
        template <typename T, std::size_t N>
        class RingBuffer {
        public:
            void push(const T& v);
            T latest() const;
        private:
            std::array<T, N> m_data{};
            std::size_t m_head = 0;
        };
        // ring_buffer.cpp — тіла
        // main.cpp
        RingBuffer<int, 8> altitudes;
        altitudes.push(120);
        printf("latest=%d\n", altitudes.latest());

        GCC: undefined reference to `RingBuffer<int, 8ul>::push(int const&)'
        Mac: Undefined symbols for architecture arm64: "RingBuffer<int, 8ul>::push(int const&)"
    Етап лінкера. main.cpp — замовлення без креслення; ring_buffer.cpp — креслення без замовлення.
    Виправлення (обидва → latest=125): тіла в заголовок; або в кінці ring_buffer.cpp
        template class RingBuffer<int, 8>;
    Моя помилка: «не знаю» — той самий випадок, що clampValue у розділі 14.

2. Переписати через concept. Що з scaleToVolts(512)? Чому plainScale(double) приймає 512?
        template <typename T, std::enable_if_t<std::is_floating_point_v<T>, int> = 0>
        T scaleToVolts(T raw) { return raw * T(3.3) / T(1023); }
    Правильно:
        template <std::floating_point T>
        T scaleToVolts(T raw) { return raw * T(3.3) / T(1023); }
        // 512.0 → 1.652, 512.0f → 1.652
    scaleToVolts(512) → clang: because 'int' does not satisfy 'floating_point' — шаблон виводить T = int
    і не перетворює. plainScale(double) — тип параметра готовий, int → double неявно. Явно: scaleToVolts<double>(512).
    Моя помилка: template<float: T> — GCC: expected '>' before ':' token. Порядок як у Kotlin (T : Number),
    а в C++ навпаки; і float — тип, а потрібен concept (набір типів). Другу частину не відповів.

3. Дві проблеми? Виправлення.
        struct Frame {
            std::vector<std::uint8_t> pixels;
            Frame(int w, int h) : pixels(static_cast<std::size_t>(w) * h) {}
        };
        alignas(Frame) static std::byte g_slot[sizeof(Frame)];

        Frame* f = nullptr;
        for (int i = 0; i < 3; ++i) {
            f = new (g_slot) Frame(640, 480);
            process(*f);
        }
        delete f;
    ✓ деструктор не викликається → vector попереднього кадру не звільнено:
        GCC ASan: 614400 byte(s) leaked in 2 allocation(s)
    delete на пам'яті з placement new:
        GCC: free(): invalid pointer → Aborted, exit 134;  Mac: exit 134
        ASan: attempting free on address which was not malloc()-ed (bad-free)
    Виправлення (ASan чисто):
        for (int i = 0; i < 3; ++i) {
            Frame* f = new (g_slot) Frame(640, 480);
            process(*f);
            f->~Frame();
        }
    Моя помилка: вважав, що delete правильний, «лише видаляє тільки останній»; static_cast<size_t>(w) * h назвав
    проблемою — це правильна звичка: множення в 64 бітах, без переповнення int.

Повторення: B7, частина 4 (2 грудня 2026)
Результат ≈ 0,5 / 3 (кінець довгого дня). B7 загалом засвоєно слабко — повторити на мок-співбесіді.
Повторити: кадри викликів на стеку, дані vector у купі; глобальні — нулі, локальні — сміття; ASan не бачить
вихід за межі між полями структури (UBSan бачить); аргументи обчислюються до виклику функції.

1. Пляма 20×20 → blob size=400. Що буде, якщо пляма — весь кадр 640×480? Чому? Як виправити?
        constexpr int W = 640, H = 480;
        std::vector<std::uint8_t> g_mask(W * H, 0);
        int fill(int x, int y) {
            if (x < 0 || y < 0 || x >= W || y >= H || g_mask[y * W + x] != 255) return 0;
            g_mask[y * W + x] = 1;
            return 1 + fill(x + 1, y) + fill(x - 1, y) + fill(x, y + 1) + fill(x, y - 1);
        }
    У купі — пікселі; кожен ВИКЛИК fill — на стеку (GCC -fstack-usage: 48 байт при -O0, 96 при -O2).
    Глибина до 307 200 → ≈15 МБ > 8 МБ:
        Mac і GCC, -O0 і -O2: Segmentation fault, exit 139;  ASan: stack-overflow
    Виправлення — власний стек у vector:
        int fill(int sx, int sy) {
            std::vector<std::pair<int, int>> todo{{sx, sy}};
            int size = 0;
            while (!todo.empty()) {
                auto [x, y] = todo.back(); todo.pop_back();
                if (x < 0 || y < 0 || x >= W || y >= H || g_mask[y * W + x] != 255) continue;
                g_mask[y * W + x] = 1; ++size;
                todo.push_back({x + 1, y}); todo.push_back({x - 1, y});
                todo.push_back({x, y + 1}); todo.push_back({x, y - 1});
            }
            return size;
        }
        // blob size=307200
    Моя помилка: подумав про стек, але відкинув — «дані у vector, отже в купі».

2. Що надрукує? Хто спіймає: ASan, UBSan, watchpoint?
        struct Telemetry { float samples[8]; int count; };
        Telemetry g_tm{};
        void add(float v) { g_tm.samples[g_tm.count] = v; ++g_tm.count; }
        for (int i = 0; i < 9; ++i) add(1.0f);
        printf("count=%d\n", g_tm.count);

        count=1065353217
    samples[8] — та сама адреса, що count: 9-й add записує біти 1.0f (0x3F800000 = 1065353216), потім ++.
    ASan: мовчить (вихід за межі всередині структури).
    UBSan: index 8 out of bounds for type 'float [8]'.  Watchpoint на g_tm.count — зупинка в add() на 9-му виклику.
    ✓ вихід за межі samples.
    Моя помилка: «count містить сміття» — глобальні та static завжди нулі (сміття лише в локальних);
    «ASan мав би спіймати».

3. Debug-логи вимкнені, програма повільна; профайлер: __dtoa, __vfprintf, memmove, free, malloc, string::append.
        void logMsg(Level lvl, const std::string& msg) { if (lvl < g_level) return; std::puts(msg.c_str()); }
        for (...) {
            x = filter(x, z[i]);
            logMsg(Level::Debug, "sample " + std::to_string(i) + " x=" + std::to_string(x));
        }
    Аргумент будується ПОВНІСТЮ до виклику: to_string(float) → snprintf (__vfprintf, __dtoa), operator+ → append,
    malloc, free — 5 млн разів, а logMsg одразу return. (Kotlin: log.debug("x=$x") — те саме;
    тому isDebugEnabled або log.debug { ... }.)
    Виправлення — перевірити рівень ДО побудови; зазвичай макрос (може не обчислювати аргумент):
        #define LOG_DEBUG(expr) do { if (g_level <= Level::Debug) logMsg(Level::Debug, (expr)); } while (0)
        Mac: 1,0 с → 0,01 с      GCC: 1,30 с → 0,019 с
    Моя помилка: «не знаю».
