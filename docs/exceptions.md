Винятки
(B6 — питання і відповіді для співбесіди. Приклади перевірено: Mac clang і GCC 13 (orb; Pi був недоступний) —
виводи однакові, якщо не сказано інше. Листопад 2026)

Різниця з Java/Kotlin: у C++ немає finally — прибирання робить деструктор (RAII). Схоже на try-with-resources,
але працює автоматично для кожного об'єкта і кожного поля. Перевірених (checked) винятків немає, як у Kotlin.

1. Виняток у конструкторі: що зруйнується?
    Об'єкт вважається НЕ створеним → його деструктор НЕ викликається.
    Поля й базові класи, які встигли створитися, знищуються у зворотному порядку.
        struct Camera {
            Log a{"a"};
            Log b{"b"};
            int* buf = nullptr;
            Camera() {
                buf = new int[1024];                       // голий ресурс
                throw std::runtime_error("no sensor");
            }
            ~Camera() { puts("~Camera"); delete[] buf; }
        };
        try { Camera c; } catch (const std::exception& e) { printf("caught: %s\n", e.what()); }

        +a
        +b
        -b                  ← поля, які встигли створитися, знищено
        -a
        caught: no sensor   ← ~Camera НЕ викликано → delete[] теж
        GCC ASan: 4096 byte(s) leaked in 1 allocation(s)
    Виправлення: std::vector<int> buf — поле знищиться саме, ASan чисто.
    Правило: у конструкторі кожен ресурс одразу кладемо в RAII-поле.

2. Виняток із деструктора: чому std::terminate?
    З C++11 деструктори неявно noexcept. Виняток вилітає з noexcept-функції → std::terminate,
    зовнішній catch не допомагає:
        struct Port { ~Port() { throw std::runtime_error("close failed"); } };
        try { Port p; } catch (...) { puts("caught"); }
        puts("end");

        Mac: libc++abi: terminating due to uncaught exception of type std::runtime_error: close failed
        GCC: terminate called after throwing an instance of 'std::runtime_error'
        exit 134 (abort). Ні «caught», ні «end».
    Попередження: clang — '~Port' has a non-throwing exception specification but can still throw [-Wexceptions];
                  GCC — 'throw' will always call 'terminate' [-Wterminate].
    Друга причина: деструктори викликаються під час розкручування стека, коли вже летить інший виняток;
    кинути ще один → два винятки одночасно → terminate.
    Що робити: деструктор не кидає — ловить і логує. Якщо помилка закриття важлива — окремий close(),
    який повертає помилку; деструктор викликає його, лише якщо користувач цього не зробив (так у std::fstream).

3. noexcept: що буде, якщо виняток вилетить?
    std::terminate. noexcept — обіцянка, яку компілятор НЕ перевіряє (попереджає, лише коли throw прямо в тілі).
    Навіщо: компілятор може не генерувати код розкручування; бібліотека дивиться на noexcept,
    щоб обрати швидкий шлях (пункт 4).

4. Чому move-конструктор має бути noexcept?
    vector при розширенні переносить старі елементи в новий буфер. Якщо переміщення кине посередині —
    частина елементів уже «випотрошена», відкотитися неможливо. Тому vector ПЕРЕМІЩУЄ лише з noexcept move,
    інакше КОПІЮЄ (оригінал лишається цілим; std::move_if_noexcept).
    Frame з буфером 1000 байт, 5 × push_back:
        move без noexcept:  copies=7  moves=5    ← 7 копій по 1000 байт (розширення 1→2→4→8: 1+2+4)
        move з noexcept:    copies=0  moves=12
    Правило 0 дає це безкоштовно: struct Frame0 { std::vector<uint8_t> data; }; →
    is_nothrow_move_constructible = 1. Проблема — лише коли move пишуть вручну і забувають noexcept (див. B3).


5. Гарантії exception safety: nothrow, strong, basic
        nothrow      ніколи не кидає                                деструктори, swap, move з noexcept
        strong       або вдалося, або стан як до виклику            vector::push_back
        basic        без витоків, об'єкт придатний, але стан міг    більшість операцій
                     змінитися — невідомо як
        без гарантії витоки, висячі покажчики                       наївний operator= нижче
    Аналогія: strong — транзакція з відкатом; basic — «база не зламалась, але частину змін уже записано».
        struct Mission {
            std::string name = "old";
            std::vector<Waypoint> points{1, 2};
            void setBasic(const std::string& n, const std::vector<Waypoint>& p) {
                name = n;
                points = p;                         // кидає на 3-й копії Waypoint
            }
            void setStrong(const std::string& n, const std::vector<Waypoint>& p) {
                std::string newName = n;            // усе, що може кинути, — на копіях
                std::vector<Waypoint> newPoints = p;
                name.swap(newName);                 // далі лише операції, що не кидають
                points.swap(newPoints);
            }
        };
                    Mac (libc++)             GCC (libstdc++)
        basic:      name=new  points=0       name=new  points=2
        strong:     name=old  points=2       name=old  points=2
    basic: назва нова, точки старі або порожні — і на різних бібліотеках по-різному («придатний, але невідомо який»).
    Рецепт strong: спершу все, що може кинути, — на тимчасових копіях; потім фіксуємо лише операціями,
    які не кидають (swap, присвоєння int).

6. Ідіома copy-and-swap
    Наївний operator= для класу з голим ресурсом (правило 5):
        FrameBuffer& operator=(const FrameBuffer& o) {
            delete[] m_data;                        // 1. звільнили старе
            m_data = new std::uint8_t[o.m_size];    // 2. може кинути bad_alloc
            m_size = o.m_size;
            std::copy_n(o.m_data, m_size, m_data);
            return *this;
        }
    Дві помилки:
        new кинув → m_data вказує на звільнену пам'ять, деструктор звільнить її вдруге:
            GCC: free(): double free detected in tcache 2, exit 134; ASan: heap-use-after-free; Mac без ASan — мовчить.
        a = a → звільнили свої дані, копіюємо з нового неініціалізованого буфера в нього ж — дані втрачено:
            замість 7 виходить 0 (Mac), 1 (GCC), 190 (ASan заповнює нову пам'ять байтом 0xbe).
    Copy-and-swap:
        friend void swap(FrameBuffer& a, FrameBuffer& b) noexcept {
            std::swap(a.m_size, b.m_size);
            std::swap(a.m_data, b.m_data);
        }
        FrameBuffer& operator=(FrameBuffer other) noexcept {   // параметр ЗА ЗНАЧЕННЯМ
            swap(*this, other);                                // у нас нові дані, в other — старі
            return *this;
        }                                                      // other знищується і звільняє старі дані
    Чому працює:
        копія робиться ще до входу в тіло; кинула → *this не чіпали → strong (bad_alloc → a.first=7, ASan чисто);
        a = a коректно (копія, потім обмін);
        стару пам'ять звільняє деструктор other — код прибирання не дублюється;
        один operator= і для копіювання, і для переміщення.
    Ціна: присвоєння зі змінної завжди алокує, навіть коли буфер того самого розміру можна було б перевикористати
    (тому std::vector так не робить). На практиці рідко: правило 0 робить усе саме; потрібно для власного
    класу-обгортки над ресурсом. Класичне питання на співбесіді.
    Ручна альтернатива — теж strong: спершу new і memcpy у fresh, потім delete[] старого (див. повторення, питання 3).

    Параметр за значенням — завжди копія? Ні: other створює той конструктор, що підходить до аргументу
    (Mac і GCC однаково):
        a = b;                  copy ctor     allocs=1   ← b має лишитися цілим, копія неминуча
        a = std::move(b);       move ctor     allocs=0   ← other забирає покажчик у b
        a = FrameBuffer(64);    (нічого)      allocs=1   ← тимчасовий будується одразу в other (C++17, B3)
        a = makeFrame();        (нічого)      allocs=1   ← те саме; allocs=1 — створення нового кадру, не копія
    «Копіювати чи переміщувати» вирішується на вході, тіло завжди однакове — swap.
    Порівняно з окремим move-присвоєнням — на одне переміщення більше (кілька присвоєнь покажчиків).

Частина 3. Для прикладів:
        struct SensorError : std::runtime_error {
            using std::runtime_error::runtime_error;
            virtual const char* kind() const { return "sensor"; }
        };
        struct I2cError : SensorError {
            int addr;
            explicit I2cError(int a) : SensorError("i2c NACK"), addr(a) {}
            const char* kind() const override { return "i2c"; }
        };

7. Порядок catch-блоків
    Спрацьовує ПЕРШИЙ відповідний блок зверху вниз, а не «найточніший» → похідні перед базовими.
        try { throw I2cError(0x68); }
        catch (const SensorError& e) { printf("SensorError: %s\n", e.what()); }   // ← спрацює цей
        catch (const I2cError& e)    { printf("I2cError 0x%x\n", e.addr); }       // ← ніколи
        → SensorError: i2c NACK
        обидва компілятори: warning: exception of type 'I2cError' will be caught by earlier handler [-Wexceptions]
    У Java це помилка компіляції, у C++ — лише попередження. catch (...) — останнім.

8. Чому ловити за const&?
    За значенням: slicing (копіюється лише базова частина, перевизначені віртуальні методи губляться)
    і зайва копія.
        catch (SensorError e)        → kind=sensor     ← I2cError «обрізано»
        catch (const SensorError& e) → kind=i2c
        GCC: warning: catching polymorphic type 'struct SensorError' by value [-Wcatch-value=]; clang мовчить.

9. throw; проти throw e;
        catch (const SensorError& e) { log(e); throw e; }   // кидає КОПІЮ статичного типу SensorError
        catch (const SensorError& e) { log(e); throw; }     // кидає той самий оригінальний I2cError
        throw e;  → зовнішній catch бачить SensorError     ← знову slicing
        throw;    → зовнішній catch бачить I2cError

10. Неспійманий виняток
    std::terminate → abort, exit 134. Деструктори локальних об'єктів можуть НЕ викликатися: на обох компіляторах
    ~Log у main не надрукувався — стек не розкручувався, RAII не спрацював (лог не скинеться у файл).
    Тому в main часто ставлять зовнішній catch (const std::exception&): записати в лог і вийти коректно.

11. Виняток у потоці
    Виняток, що вилетів із функції std::thread → std::terminate для ВСЬОГО процесу; join() його не передає.
    У кожного потоку свій стек, виняток розкручує лише стек свого потоку — try навколо join() не допомагає ніколи.
    Java: неспійманий виняток вбиває лише свій потік (UncaughtExceptionHandler), main працює далі.
    Як передати в інший потік:
        // 1. std::async: future.get() кидає виняток заново в потоці, який його викликав
        auto f = std::async(std::launch::async, []() -> int { throw std::runtime_error("camera timeout"); });
        try { f.get(); } catch (const std::exception& e) { printf("main caught: %s\n", e.what()); }

        // 2. Вручну (так future і працює всередині)
        std::exception_ptr err;
        std::thread t([&err] {
            try { work(); } catch (...) { err = std::current_exception(); }
        });
        t.join();
        if (err) std::rethrow_exception(err);

        → async: main caught: camera timeout / exception_ptr: main caught: imu timeout

12. Винятки в embedded
    Чому часто вимикають (-fno-exceptions):
        throw дорогий і непередбачуваний: без винятку код майже нічого не платить («zero-cost», таблиці),
            але throw + catch ≈ 2900 нс (Mac), ≈ 1300 нс (GCC) проти ≈ 1 нс для коду повернення;
            об'єкт винятку виділяється в купі (див. pointers-memory.md, «купа в циклі реального часу»);
        таблиці розкручування збільшують бінарник — на мікроконтролері важить кожен кілобайт flash;
        стандарти коду обмежують або забороняють (MISRA, AUTOSAR, Google style).
    З -fno-exceptions:
        throw у коді → помилка компіляції:
            clang: cannot use 'throw' with exceptions disabled
            GCC:   exception handling disabled, use '-fexceptions' to enable
        v.at(10) → abort, exit 134 (GCC друкує out_of_range, Mac — мовчки).
    Чим замінити:
        коди помилок (enum class) — як RADIO_ERR_IO у C SDK;
        std::optional<T> — значення або «нічого», без причини;
        std::expected<T, E> (C++23) — значення або причина помилки; аналог Kotlin Result<T>; працює з -fno-exceptions.
            enum class ParseError { TooShort, BadCrc };
            std::expected<float, ParseError> parseAltitude(std::span<const std::uint8_t> rx) {
                if (rx.size() < 9) return std::unexpected(ParseError::TooShort);
                return 12.5f;
            }
            if (auto a = parseAltitude(rx)) printf("alt=%.1f\n", *a);
            else                            printf("error=%d\n", (int)a.error());
    Відповідь для співбесіди: «На межі з C SDK — коди помилок, усередині — expected / optional. Винятки, якщо
    проєкт їх дозволяє, — лише для справді виняткових ситуацій під час ініціалізації, не в циклі керування».

Повторення: B6, частина 1 (30 листопада 2026)
Результат ≈ 2 / 3. Закріпилося: порядок руйнування при винятку в конструкторі; компілятор не попереджає,
коли throw схований у викликаній функції; vector без noexcept move копіює.
Повторити: виняток крізь noexcept-функцію — завжди terminate, зовнішній catch не допомагає.

1. Що надрукує, і в якому порядку?
        struct Device { Device() { puts("+Device"); } ~Device() { puts("-Device"); } };
        struct Gimbal : Device {
            Log imu{"imu"};
            std::unique_ptr<Log> motor;
            Log* raw = nullptr;
            Gimbal() {
                motor = std::make_unique<Log>("motor");
                raw = new Log("raw");
                throw std::runtime_error("calibration failed");
            }
            ~Gimbal() { delete raw; puts("~Gimbal"); }
        };
        try { Gimbal g; } catch (const std::exception& e) { printf("caught: %s\n", e.what()); }
    ✓ +Device +imu +motor +raw -motor -imu -Device caught: calibration failed
    Ні -raw, ні ~Gimbal: деструктор не викликався → raw витік (GCC ASan: 8 byte(s) leaked in 1 allocation(s)).
    motor прибрався сам (unique_ptr-поле). Виправлення: raw теж unique_ptr.

2. Що надрукує? Чи попередить компілятор?
        int readSensor() { throw std::runtime_error("i2c NACK"); }
        void tick() noexcept { int v = readSensor(); printf("%d\n", v); }
        int main() {
            try { tick(); } catch (const std::exception& e) { printf("caught: %s\n", e.what()); }
            puts("end");
        }
    Компілятор не попереджає ✓ (throw схований у readSensor).
    Вивід: terminate (Mac: libc++abi: terminating due to uncaught exception …; GCC: terminate called after
    throwing …), exit 134, ні «caught», ні «end». noexcept — стіна: виняток на її межі → std::terminate.
    Моя помилка: відповів «caught: i2c NACK, end».

3. Що надрукує? Що зміниться з одним словом? А якщо прибрати обидва конструктори?
        struct Packet {
            std::string payload;
            Packet(std::string p) : payload(std::move(p)) {}
            Packet(const Packet& o) : payload(o.payload) { puts("copy"); }
            Packet(Packet&& o) : payload(std::move(o.payload)) { puts("move"); }
        };
        std::vector<Packet> v;
        v.emplace_back("a"); v.emplace_back("b"); v.emplace_back("c");
    як є:                               copy copy copy ✓
    + noexcept на move:                 move move move
    без обох конструкторів (правило 0): нічого — згенерований move noexcept (move std::string не кидає)
    emplace_back будує новий елемент на місці; копіюються лише СТАРІ при розширенні:
    "b" — місткість 1→2 (переноситься a), "c" — 2→4 (a, b). v.reserve(3) — переносів немає.
    Моя помилка: не відповів про noexcept і правило 0.


Повторення: B6, частина 2 (2 грудня 2026)
Результат ≈ 1,75 / 3. Закріпилося: як зробити strong перестановкою; ручний operator= «спершу копія, потім delete».
Повторити: параметр за значенням створюється конструктором копіювання (або переміщення); memcpy не кидає.

1. Яку гарантію дає update? Що з полями, якщо push_back кине? Як зробити strong без нових рядків?
        struct Packet { int id; float alt; };
        class Telemetry {
            int m_count = 0;
            std::vector<Packet> m_history;
            Packet m_last{};
        public:
            void update(const Packet& p) {
                ++m_count;
                m_history.push_back(p);     // може кинути bad_alloc
                m_last = p;
            }
        };
    basic: count=2 history=1 last.id=1 — нічого не витекло, але лічильник бреше.
    ✓ push_back першим → count=1 history=1 last.id=1 (strong): push_back сам strong, ++int і присвоєння
    простої структури кинути не можуть.
    Моя помилка: не назвав гарантію (basic).

2. FrameBuffer з copy-and-swap. Скільки алокацій? Коли звільняється старий буфер a? Що в b після (2)?
        FrameBuffer a(16, 7), b(32, 9);
        a = b;              // (1)
        a = std::move(b);   // (2)
        a = a;              // (3)
    (1) allocs=1: other — копія b (конструктор копіювання); старий буфер a (16) звільняє other наприкінці.
    (2) allocs=0 ✓: other забрав буфер b; звільнено старий буфер a (32). b.first=-1 — b порожній (m_data=nullptr).
    (3) allocs=1: копія себе і обмін — коректно, але марнотратно.
    Якби a і b вказували на ті самі дані — наприкінці було б подвійне звільнення.
    Стан після move: у цьому класі визначений (std::exchange → nullptr); «придатний, але невідомо який» —
    обіцянка стандартних типів.
    Моя помилка: сказав «без алокації, a і b вказують на b» — забув, що параметр за значенням — це копія
    (Java-рефлекс: передати об'єкт = передати посилання); про (3) — «просто swap».

3. Чи є помилки? Яку гарантію дає? Чим відрізняється від copy-and-swap?
        Buffer& operator=(const Buffer& o) {
            if (this == &o) return *this;
            std::uint8_t* fresh = new std::uint8_t[o.m_size];
            std::memcpy(fresh, o.m_data, o.m_size);
            delete[] m_data;
            m_data = fresh;
            m_size = o.m_size;
            return *this;
        }
    ✓ strong. Помилок немає: кинути може лише new — тоді ще нічого не змінено і не виділено.
    Перевірено (ASan чисто, Mac і GCC): a = a → 7, bad_alloc → 7 (без змін), a = b → 9.
    Перевірка this == &o — лише прискорення: без неї теж коректно, бо копія робиться ДО delete[].
    Відмінності: обробляє лише копіювання (move-присвоєння — окремо); зате можна оптимізувати —
    однаковий розмір → memcpy у старий буфер без алокації.
    Моя помилка: сказав, що memcpy може кинути і fresh витече — memcpy не кидає.


Повторення: B6, частина 3 (2 грудня 2026)
Результат ≈ 2 / 3. Закріпилося: порядок catch і slicing при catch за значенням; async / exception_ptr; expected.
Повторити: виняток із потоку — terminate всього процесу, try навколо join() не допомагає.

1. Що надрукує? Дві проблеми.
        try { throw I2cError(0x68); }
        catch (std::exception e)     { printf("A: %s\n", e.what()); }
        catch (const SensorError& e) { printf("B: %s\n", e.what()); }
    ✓ std::exception перехоплює все похідне першим; за значенням → slicing.
    Вивід: A: std::exception — загубився навіть текст: std::exception не зберігає рядок, what() повертає "std::exception".
    GCC: catching polymorphic type 'class std::exception' by value; обидва: will be caught by earlier handler.

2. Що надрукує? Як передати помилку в main?
        int main() {
            std::thread t([] { throw std::runtime_error("camera timeout"); });
            try { t.join(); }
            catch (const std::exception& e) { printf("caught: %s\n", e.what()); }
            puts("end");
        }
    Нічого з коду: Mac — libc++abi: terminating due to uncaught exception …; GCC — terminate called after throwing …;
    exit 134, ні «caught», ні «end». Виняток розкручує лише стек свого потоку; try у main — на іншому стеку.
    ✓ Передати: std::async + future.get() або локальна std::exception_ptr (current_exception / rethrow_exception).
    Моя помилка: відповів «caught: std::exception, end»; потім — «terminate стається ще до try»
    (справа не в часі, а в тому, що стеки різні).

3. -fno-exceptions, readImu() читає 12 байт по I2C: NACK або погана CRC. Сигнатура, виклик, чому не optional?
    ✓ std::expected — три результати (значення, NACK, погана CRC); optional має два і губить причину,
    а реакції різні: NACK → перезапуск шини / повтор; погана CRC → пропустити зразок.
        struct ImuSample { std::int16_t ax, ay, az, gx, gy, gz; };
        enum class ImuError { Nack, BadCrc };
        [[nodiscard]] std::expected<ImuSample, ImuError> readImu();

        auto s = readImu();
        if (s)                                  fuse(*s);
        else if (s.error() == ImuError::Nack)   resetBus();
        else                                    ++m_crcErrors;
    Перевірено з -fno-exceptions (Mac і GCC). [[nodiscard]]: readImu(); без перевірки →
    warning: ignoring return value of function declared with 'nodiscard' attribute.
    Моя помилка: не написав сигнатуру й виклик.
