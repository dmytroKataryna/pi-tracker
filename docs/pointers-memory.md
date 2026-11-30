Покажчики, пам'ять, приведення типів і const
(B4 — питання і відповіді для співбесіди. Усі приклади перевірено: Mac clang і Pi GCC 14 — виводи однакові,
якщо не сказано інше. Листопад 2026)

1. Посилання проти покажчика
        int a = 1, b = 5;
        int& r = a;
        r = b;      // НЕ перепривʼязка: у a записується 5
        b = 7;      // → a=5 r=5 b=7

        int x = 1, y = 5;
        int* p = &x;
        p = &y;     // покажчик перепривʼязали до y
        *p = 9;     // → x=1 y=9

                         посилання T&               покажчик T*
        ініціалізація    обов'язкова                можна пізніше
        nullptr          не буває                   буває
        перепривʼязати   ні (r = b копіює значення) так
        синтаксис        як звичайна змінна         *p, p->, арифметика

    Посилання — коли об'єкт точно є (параметри const T& і T&).
    Покажчик — коли об'єкта може не бути (nullptr), треба перепривʼязувати, C API.
    Kotlin: посилання в Kotlin ближче до C++-ПОКАЖЧИКА (можна перепризначити, буває null — T?).
        C++-посилання — друге ім'я тієї самої змінної, прямого аналога в Kotlin немає.
    Посилання теж може «висіти»: повернути int& на локальну змінну компілятор дозволяє, але попереджає:
        clang: reference to stack memory associated with local variable 'local' returned
        GCC:   reference to local variable 'local' returned

2. Стек проти купи. Де лежать глобальні змінні й код?
                     стек                                купа
        що там       локальні змінні                     new / malloc, дані vector / string / unique_ptr
        виділення    зсув регістра sp — кілька інструкцій виклик алокатора: пошук вільного блоку,
                                                         інколи блокування, інколи системний виклик
        звільнення   автоматично при виході з { }        delete / free (або RAII)
        розмір       обмежений: на Pi ulimit -s = 8192 КБ скільки є пам'яті
        переповнення SIGSEGV (код 139)                   std::bad_alloc або OOM killer

    std::array проти std::vector:
        std::array<uint8_t, 4096> arr{};   // sizeof = 4096: дані ВСЕРЕДИНІ об'єкта → на стеку
        std::vector<uint8_t> vec(4096);    // sizeof = 24: покажчик + розмір + місткість на стеку,
                                           // 4096 байт — у купі
    Адреси на Pi: &local, arr.data(), &vec — поруч (0x7ffff0e57a…); vec.data() — далеко (0x5556…, купа).
    Локальний std::array на 16 МБ → Segmentation fault, код 139 (і на Mac, і на Pi).
    Java: усі об'єкти в купі, на стеку лише примітиви й посилання. У C++ об'єкт може повністю жити на стеку.

    Сегменти програми (nm на Pi):
        int g_init = 5;                  // D  .data    ініціалізовані глобальні й static
        int g_zero;                      // B  .bss     нульові (у файлі не займають місця)
        const int g_const = 7;           // r  .rodata  лише для читання
        const char* g_text = "hello";    // покажчик — у .data, сам "hello" — у .rodata
        static int calls = 0;            // b  .bss     static-локальна у функції: живе до кінця програми
        int counter() { … }              // T  .text    код функцій

3. Чому в циклі реального часу уникають купи?
    Цикл реального часу — обробка кадру (30 fps → 33 мс на кадр), цикл керування (1 кГц → 1 мс).
    Важливий не середній час, а найгірший: один пропущений дедлайн — смикання або втрачена команда.
    Що не так з купою:
        - час malloc / new непередбачуваний: зазвичай швидко, але інколи алокатор шукає й об'єднує блоки,
          чекає на блокування (інші потоки теж виділяють пам'ять) або робить системний виклик
          (brk / mmap), а перший запис у нові сторінки дає page fault;
        - фрагментація: за години роботи вільна пам'ять розпадається на дрібні шматки, і велике виділення
          може не вдатися, хоча вільних байтів загалом вистачає (особливо на мікроконтролерах без MMU);
        - відмова посеред польоту: bad_alloc у циклі керування нормально не обробиш.
    Що роблять:
        - усе виділяють на старті: reserve, std::array, пул буферів, кільцевий буфер;
        - у циклі лише перевикористовують готові буфери (як 4 буфери libcamera, BlockingQueue з місткістю);
        - у циклі немає push_back понад місткість, склеювання std::string, make_shared;
        - на Linux додатково mlockall(MCL_CURRENT | MCL_FUTURE): сторінки не вивантажуються, немає page fault;
        - перевірка: тест із лічильником у власному operator new — у циклі має бути 0 виділень.
    Стандарти для авіоніки й вбудованих систем (MISRA, JSF AV C++) забороняють купу або дозволяють її
    лише під час ініціалізації.

4. Передача аргументів: як обирати?
        за значенням T     дрібні типи (int, double, покажчик, span, string_view)
                           або «sink»-параметр, який функція збереже   void setRate(int hz); void sink(Pixels p)
        const T&           великий об'єкт лише для читання              void log(const std::string& msg)
        T&                 функція змінює об'єкт викликача              bool readInto(Frame& out)
        T* / const T*      об'єкта може не бути (nullptr), C API        void draw(const Overlay* maybe)
        unique_ptr<T>      передача володіння                           void adopt(std::unique_ptr<Frame>)

    Що друкує Pixels (копіювання і переміщення друкують COPY / move, як у R1):
        byValue(f):            COPY          ← увесь вектор скопійовано
        byConstRef(f):                       ← нічого
        byRef(f):                            ← нічого, і може змінити f
        byPtr(nullptr):        null
        sink(f):               COPY, move=   ← копія в параметр, потім move у поле
        sink(std::move(f)):    move, move=   ← жодної копії
    Kotlin: будь-який об'єкт передається як копія посилання — найближче до const T& або T*.
    Замість out-параметра краще повернути значення — завдяки RVO копії не буде.

    Чому const std::string& не копіює, а const std::string — копіює?
        Посилання — друге ім'я ОБ'ЄКТА ВИКЛИКАЧА, а не нова змінна. Під капотом компілятор передає
        адресу (8 байт) — як покажчик, тільки без * і без nullptr.
        Параметр за значенням — НОВИЙ об'єкт: викликається конструктор копіювання std::string,
        він виділяє пам'ять і копіює символи. const тут лише забороняє змінювати копію — копія все одно є.
            std::string text = "camera 0: frame dropped, queue full (30 > 20)";
            logByValue(text);   // &msg ≠ &text, 1 виділення пам'яті
            logByRef(text);     // &msg == &text — той самий об'єкт, 0 виділень

    Чому std::vector за значенням копіює всі елементи, а не лише покажчик і розмір?
        vector ВОЛОДІЄ своїми елементами. Його конструктор копіювання — глибока копія: новий буфер
        і копія кожного елемента.
            std::vector<int> b = a;   // a.data() ≠ b.data()
            b[0] = 100;               // a[0] лишається 1
        Якби копіювалися лише покажчик і розмір, два вектори володіли б одним буфером → обидва деструктори
        звільнили б його → double free (та сама помилка, що в Fd: два об'єкти з одним числом → close двічі).
        «Покажчик + розмір» без володіння — це std::span (16 байт) і std::string_view: їх копіювати дешево.
        Kotlin: val b = a — один список на двох; у C++ auto b = a — як a.toMutableList().

5. signed ↔ unsigned: що відбувається з бітами? Чому (-1 < 1u) — false?
    Біти не змінюються — змінюється, як їх читають: (unsigned)-1 = 0xFFFFFFFF = 4294967295.
    Якщо в порівнянні чи арифметиці один операнд unsigned, а другий int — int ПЕРЕТВОРЮЄТЬСЯ на unsigned:
        -1 < 1u                     // 0: насправді 4294967295 < 1
        std::cmp_less(-1, 1u)       // 1: правильне порівняння (C++20, <utility>)
        empty.size() - 1            // 18446744073709551615 (SIZE_MAX) — цикл з дня 17
        std::uint8_t b = 250;
        b + 10                      // 260, sizeof = 4: uint8_t спершу розширюється до int
        b += 10;                    // 4: при записі назад лишається лише молодший байт (260 mod 256)
    Попередження -Wsign-compare: GCC — про обидва порівняння, clang — лише про int < size().
    Правило: перед a - b з unsigned переконатися, що b <= a; або порівнювати без віднімання: i + 1 < v.size().

    Переповнення: unsigned — визначене, загортається по колу (UINT_MAX + 1 == 0). signed — UB:
        bool alwaysBigger(int x) { return x + 1 > x; }
        alwaysBigger(INT_MAX)   // clang -O0 → 0, clang -O2 → 1, GCC → 1 навіть з -O0
    Компілятор має право вважати, що переповнення не буває, і замінює вираз на true.
    clang з UBSan: signed integer overflow: 2147483647 + 1 cannot be represented in type 'int'.
    GCC з UBSan мовчить — порівняння прибрано ще під час компіляції.
    Kotlin: переповнення Int визначене (загортається), беззнакові типи — окремі (UInt).

6. malloc / free проти new / delete. delete замість delete[]? delete nullptr?
                        malloc / free                 new / delete
        що робить       виділяє байти                 виділяє + викликає конструктор (delete — деструктор)
        результат       void*                         T*
        не вдалося      повертає NULL                 кидає std::bad_alloc
    Не змішувати: malloc → free, new → delete, new[] → delete[], виділене бібліотекою → її xxx_free.
        ASan на Pi: alloc-dealloc-mismatch (malloc vs operator delete)
    delete замість delete[] — UB. Обидва компілятори попереджають: -Wmismatched-new-delete.
        Mac: викликається лише один ~Tracked, далі abort (134).
        Pi:  munmap_chunk(): invalid pointer, Aborted (134).
        ASan: attempting free on address which was not malloc()-ed.
    delete nullptr — нічого не робить, безпечно (free(NULL) — теж). if (p) delete p; — зайве.
    Звідки delete[] знає кількість? Якщо в типу є деструктор, new[] виділяє більше й перед масивом ховає
    службовий запис із кількістю елементів:
        new int[3]       (3 × 4 = 12 байт) → просить 12      — деструкторів немає, кількість не потрібна
        new Tracked[3]   (3 × 4 = 12 байт) → Pi просить 20 (+8), Mac — 28 (+16)
    Звичайний delete отримує адресу першого елемента, а не початку блоку → віддає алокатору неправильну
    адресу → падіння.
    Сучасна відповідь: ні те, ні інше — std::vector, std::make_unique. Голі new / delete — лише всередині RAII-класу.

7. Макроси: чим небезпечні і чим замінити?
    Препроцесор лише підставляє текст: немає типів, немає області видимості, аргумент не обчислюється,
    а вставляється як є.
        #define SQUARE_BAD(x) x * x
        #define SQUARE(x) ((x) * (x))
        constexpr int square(int x) { return x * x; }

        SQUARE_BAD(1 + 2)   // 5: розгортається в 1 + 2 * 1 + 2
        SQUARE(1 + 2)       // 9: дужки рятують
        SQUARE(i++)         // 12, i = 5: i збільшено двічі — UB (clang -Wunsequenced, GCC -Wsequence-point)
        square(j++)         // 9, j = 4: аргумент обчислено один раз
    Макрос із кількох інструкцій і if без { }:
        #define LOG_ERR(msg) std::printf("error: "); std::printf("%s\n", msg)
        if (failed)                    // failed == false
          LOG_ERR("camera timeout");   // все одно друкує "camera timeout"
    Під if потрапляє лише перша інструкція. GCC попереджає (-Wmultistatement-macros), clang — ні.
    Латка — do { … } while (0); краще — функція.
    Чим замінити: константа — constexpr int kMaxSpeedCm = 500; функція — constexpr / inline, шаблон.
        Типи перевіряються, є простір імен, аргумент обчислюється один раз, значення видно в налагоджувачі,
        static_assert(square(4) == 16) працює під час компіляції.
    Де макроси досі потрібні: include guard; #ifdef для платформи (#ifdef __cplusplus, #ifdef B460800 у MSP);
        __FILE__ / __LINE__ у логах; assert — теж макрос (вимикається NDEBUG).

8. static_cast, reinterpret_cast, const_cast, dynamic_cast і C-style приведення
        static_cast       перевірка під час компіляції: числа (double → int), void* → T* (колбек з user_data),
                          base ↔ derived БЕЗ перевірки справжнього типу
        dynamic_cast      перевірка справжнього типу під час виконання (потрібен virtual у класі)
        const_cast        знімає const: старий C API приймає char*, але не змінює (wrapGray, день 19)
        reinterpret_cast  «читай ці біти як інший тип»: адреса регістра → покажчик, T* → unsigned char*

        Sensor* s = new Gps;
        dynamic_cast<Imu*>(s)    // nullptr: перевірив — це не Imu        ≈ Kotlin  s as? Imu
        dynamic_cast<Imu&>(*s)   // кидає std::bad_cast                  ≈ Kotlin  s as Imu
        static_cast<Imu*>(s)     // НЕ nullptr: не перевіряє → далі UB

    C-style (T)x по черзі пробує const_cast, static_cast, reinterpret_cast — і мовчки робить найгірше:
        const Frame f;
        ((Frame&)f).x = 1;              // компілюється мовчки: зняли const → UB
        static_cast<Frame&>(f).x = 1;   // error: … drops 'const' qualifier
        (int*)&d;                       // мовчки reinterpret double → int
        static_cast<int*>(&d);          // error: static_cast from 'double *' to 'int *' is not allowed
    Плюс C-style не знайти пошуком, а reinterpret_cast — grep-ом.
    Змінювати через const_cast об'єкт, оголошений const, — UB.
    Часто потрібен dynamic_cast — найчастіше бракує віртуальної функції.

9. const проти constexpr і consteval. Const correctness. mutable
        const int a = readHz();          // const: «не змінюю»; значення може бути відоме лише під час виконання
        constexpr int b = readHz();      // error: constexpr variable 'b' must be initialized by a constant expression
        constexpr std::size_t crcTableSize() { return 256; }
        std::array<uint8_t, crcTableSize()> table{};   // ok: значення відоме під час компіляції
        crcTableSize() + n;                            // ok: constexpr-функція працює і під час виконання
        consteval int kib(int n) { return n * 1024; }
        constexpr int buf = kib(64);     // ok
        kib(n);                          // error: call to consteval function 'kib' is not a constant expression
    constexpr-функція МОЖЕ виконатися під час компіляції, consteval — МУСИТЬ.
    Kotlin: const val ≈ constexpr, val ≈ const.

    Const correctness: методи, що не змінюють об'єкт, — const. Тоді через const Radio& їх можна викликати,
    а неконстантні — ні:
        clang: 'this' argument to member function 'setChannel' has type 'const Radio', but function is not marked const
        GCC:   passing 'const Radio' as 'this' argument discards qualifiers
    mutable — поле, яке можна змінювати навіть у const-методі. Для того, що не є видимим станом об'єкта:
        м'ютекс (mutable std::mutex m_mutex у badPackets() const), кеш, лічильник викликів.
        Не плутати з volatile.

10. Константний покажчик проти покажчика на константу
    Читати справа наліво:
        const uint8_t* p1 = data;   // покажчик на const uint8_t
        *p1 = 0;                    // ✗ read-only variable is not assignable
        p1 = other;                 // ✓
        uint8_t* const p2 = data;   // const-покажчик на uint8_t
        *p2 = 0;                    // ✓
        p2 = other;                 // ✗ cannot assign to variable 'p2' with const-qualified type 'uint8_t *const'
    const uint8_t* const p3 — обидва ✗.
    const uint8_t* data у radio_packet_cb — обіцянка «твій буфер лише читаю» (як std::span<const uint8_t>).
    Kotlin: val list: MutableList ≈ T* const (не перепривʼязати, вміст змінювати можна);
            var list: List ≈ const T* (перепривʼязати можна, вміст — лише читати).

11. volatile: для чого і чому НЕ для потоків?
    Кожне читання й запис volatile-змінної — справжнє звернення до пам'яті: не тримати в регістрі, не викидати.
    Для чого: регістри пристроїв (MMIO); пам'ять, яку змінює DMA чи переривання на мікроконтролері;
    volatile sig_atomic_t в обробнику сигналу.
        auto* status = reinterpret_cast<volatile std::uint32_t*>(0x40021000);  // адреса регістра
        while ((*status & kReady) == 0) {}   // кожна ітерація читає регістр заново

    Прапорець зупинки, який інший потік ставить через 50 мс (-O2):
                               Pi, GCC                  Mac, clang
        bool                   зависає назавжди         виходить одразу, 0 ітерацій
        volatile bool          зупиняється              зупиняється, але TSan: data race
        std::atomic<bool>      зупиняється              зупиняється, TSan мовчить
    З bool один і той самий код — протилежна поведінка: це і є UB. GCC прочитав прапорець один раз,
    clang вирішив, що нескінченний порожній цикл неможливий, і викинув його.
    volatile «працює» випадково, але гонка лишається: немає атомарності (16-байтна структура читається
    розірваною) і немає впорядкування інших звернень до пам'яті (ARM переставляє).
    Kotlin @Volatile ≈ C++ std::atomic, а НЕ C++ volatile.

12. Strict aliasing: чому reinterpret_cast на буфер — UB? memcpy і std::bit_cast
    Об'єкт типу T можна читати лише як T (або char / unsigned char / std::byte). Компілятор на це
    покладається: вважає, що int* і float* не вказують на одну пам'ять.
        int store(int* i, float* f) { *i = 1; *f = 0.0f; return *i; }
        store(&x, reinterpret_cast<float*>(&x));
        // -O0: 0;  -O2: 1, хоча в пам'яті x = 0   (Mac і Pi однаково, без попереджень)
    reinterpret_cast<const int32_t*>(buf + 6) — чотири проблеми:
        1) aliasing — UB;
        2) вирівнювання — UBSan: load of misaligned address … which requires 4 byte alignment;
        3) порядок байтів формату може не збігатися з порядком байтів процесора;
        4) межі — ніхто не перевірив, що за buf + 6 є 4 байти.
    Правильно:
        std::int32_t v;
        std::memcpy(&v, buf + 6, sizeof v);     // легально; на Pi з -O2 — одна інструкція: ldr w0, [x0, 6]
        float f = std::bit_cast<float>(bits);   // C++20 <bit>: 0x3F800000 → 1.0, типи одного розміру
        readU32Le(buf, 6)                       // зсуви + OR: явний порядок байтів (MAVLink)
    memcpy не повільніший — компілятор сам перетворює його на одне читання.
    Kotlin: ByteBuffer.order(LITTLE_ENDIAN).getInt(6).

Повторення: B4 (листопад 2026)
Результат ≈ 3,5 / 6. Закріпилося: посилання не перепривʼязується, std::array проти std::vector,
int → unsigned у порівнянні, mutable проти volatile, константні покажчики.
Повторити: хто з приведень повертає nullptr; чотири проблеми reinterpret_cast на буфері; delete[];
подвійне обчислення аргументу в макросі.

1. Що надрукує?
        void setLimit(int& limit, int value) { limit = value; }
        int a = 10, b = 20;
        int& r = a;
        r = b;
        setLimit(r, 30);
        printf("%d %d\n", a, b);
    30 20 ✓. r = b записує 20 в a (не перепривʼязка — інакше було б 10 30); setLimit отримує a під іменем limit.
    Уточнення: це не «копія посилання» — limit ще одне ім'я того самого a, під капотом передається адреса.

2. а) Яка функція впаде і чому? sizeof кожної змінної, де лежать дані?
        void processA() { std::array<float, 3'000'000> samples{}; }
        void processB() { std::vector<float> history(3'000'000); }
    Впаде processA ✓: 3 млн float × 4 = 12 МБ на стеку при ліміті 8 МБ → Segmentation fault, 139 (Mac і Pi).
    sizeof(samples) = 12 000 000, sizeof(history) = 24 (покажчик + розмір + місткість), дані vector — у купі.
    Моя помилка: сказав «3 млн байтів» — забув помножити на sizeof(float).
   б) Що не так і як сучасно?
        Sample* batch = new Sample[16];
        delete batch;
    Помилка — delete замість delete[]: UB (викличеться лише перший деструктор, алокатор отримає неправильну
    адресу; Pi: munmap_chunk(): invalid pointer, abort). Попередження -Wmismatched-new-delete.
    Сучасно: std::vector<Sample> batch(16); або std::array<Sample, 16>.
    Моя помилка: сказав лише «new застарів» і не назвав саму помилку delete / delete[].

3. sum, sizeof(sum), stored, less? Як порівняти правильно?
        std::uint8_t a = 200, b = 100;
        auto sum = a + b;               // 300, sizeof 4: uint8_t розширюється до int
        std::uint8_t stored = a + b;    // 44: лишається молодший байт, 300 − 256 = 44
        int threshold = -1;
        std::vector<int> v{5, 3, 8};
        bool less = threshold < v.size();   // false: -1 → SIZE_MAX
    Правильно: std::cmp_less(threshold, v.size()) (C++20) або спершу перевірити threshold < 0.
    Мої помилки: порахував 45 замість 44; назвав це «overflow» — для беззнакового це визначена поведінка
    (залишок від ділення на 256), а не UB.

4. m і readings? Чим замінити?
        #define MAX(a, b) ((a) > (b) ? (a) : (b))
        int readings = 4;
        int m = MAX(readings++, 3);
    m = 5, readings = 6: розгортається в ((readings++) > (3) ? (readings++) : (3)) — readings++ виконується
    ДВІЧІ: в умові (4 > 3, далі 5) і у вибраній гілці (повертає 5, далі 6).
    Заміна ✓: inline / constexpr-функція або std::max.
    Моя помилка: не порахував значень, пояснив лише загально («++ неадекватно відпрацьовує»).

5. а) mutable чи volatile для m_reads, щоб скомпілювалося?
        struct Telemetry {
          int altitude() const { ++m_reads; return m_alt; }
          int m_alt = 100;
          int m_reads = 0;
        };
    mutable ✓. volatile НЕ знімає const — помилка та сама (cannot assign to non-static data member within
    const member function). volatile каже компілятору не тримати значення в регістрі (MMIO) і з const не пов'язане.
   б) Які рядки не скомпілюються?
        const std::uint8_t* p = buffer;
        std::uint8_t* const q = buffer;
        p[0] = 1;     // ✗ вміст лише для читання
        q = other;    // ✗ сам покажчик константний
        p = other;    // ✓
        q[0] = 1;     // ✓
    ✓ повністю.

6. а) s насправді вказує на Gps:
        Imu* imu = static_cast<Imu*>(s);
        imu->calibrate();
    static_cast НЕ перевіряє тип і НІКОЛИ не повертає nullptr: повертає адресу Gps, calibrate() пише в пам'ять Gps
    як в Imu → UB. UBSan: downcast of address … which does not point to an object of type 'Imu' … object is of type 'Gps'.
    Правильно: if (auto* imu = dynamic_cast<Imu*>(s)) imu->calibrate();  — nullptr повертає dynamic_cast.
    Ще краще — віртуальна calibrate() у Sensor.
    Моя помилка: сказав «imu може бути nullptr» — переплутав static_cast з dynamic_cast.
   б) Висота — два байти з позиції 3, little-endian:
        return *reinterpret_cast<const std::int16_t*>(packet + 3);
    Чотири проблеми: 1) вирівнювання — позиція 3 непарна (UBSan: load of misaligned address … requires 2 byte
    alignment, Mac і Pi); 2) strict aliasing — UB; 3) порядок байтів — формат фіксує LE, а приведення читає так,
    як вирішує процесор; 4) межі — ніхто не перевірив, що байти 3 і 4 існують.
    Правильно: return static_cast<std::int16_t>(packet[3] | (packet[4] << 8));   // 0x2C, 0x01 → 300
    або std::memcpy у змінну int16_t (тоді порядок байтів — окремо).
    Моя помилка: назвав лише порядок байтів (минулого разу — лише вирівнювання).

Повторення 2: B4 (30 листопада 2026)
Результат ≈ 1,25 / 3. Закріпилося: dynamic_cast на чужий тип → nullptr; «макроси — подвійне обчислення».
Повторити: що повертає static_cast на чужий тип; aliasing і межі в reinterpret_cast на буфері;
постфіксний ++; delete[] (пропущено вдруге поспіль).

1. Чому дорівнюють a і b? Що буде на b->axes?
        struct Sensor { virtual ~Sensor() = default; };
        struct Imu  : Sensor { int axes = 6; };
        struct Baro : Sensor { };
        Sensor* s = new Baro;
        Imu* a = dynamic_cast<Imu*>(s);
        Imu* b = static_cast<Imu*>(s);
        printf("%d\n", b->axes);
    a == nullptr ✓. b == s — static_cast нічого не перевіряє під час виконання і повертає ту саму адресу.
    b->axes читає поле, якого в Baro немає → UB.
        без санітайзера (Mac і Pi): a=0x0  b=s   b->axes=0 — «працює», друкує сміття
        ASan: heap-buffer-overflow q1.cpp:11
    Kotlin: dynamic_cast ≈ s as? Imu (null); static_cast ≈ as, але без винятку.
    Моя помилка: не відповів про b.

2. Висота — float з 5-го байта пакета UART. Чотири проблеми і як переписати?
        float parseAltitude(const uint8_t* rx) {
            return *reinterpret_cast<const float*>(rx + 5);
        }
    1) вирівнювання: rx + 5 не кратна 4 (UBSan, Mac і Pi: load of misaligned address … requires 4 byte alignment;
       на деяких ARM — SIGBUS); 2) strict aliasing: байти uint8_t читаються через float* → UB;
    3) порядок байтів: протокол фіксує його, приведення читає як вирішить процесор;
    4) межі: ніхто не перевірив, що в пакеті ≥ 9 байт.
    Правильно (ASan+UBSan чисто на Mac і Pi):
        std::optional<float> parseAltitude(std::span<const uint8_t> rx) {
            if (rx.size() < 9) return std::nullopt;
            uint32_t raw = uint32_t(rx[5])       | uint32_t(rx[6]) << 8 |
                           uint32_t(rx[7]) << 16 | uint32_t(rx[8]) << 24;   // little-endian
            return std::bit_cast<float>(raw);
        }
    Моя помилка: назвав порядок байтів і memcpy; вирівнювання назвав «padding»; aliasing і межі пропустив
    (aliasing — уже не вперше, див. розділ 12 і docs/binary-data.md).

3. m та idx? Що ще не так?
        #define MIN(a, b) ((a) < (b) ? (a) : (b))
        void process() {
            int16_t* samples = new int16_t[256];
            int idx = 2;
            int m = MIN(idx++, 5);
            delete samples;
        }
    m = 3, idx = 4: ((idx++) < (5) ? (idx++) : (5))
        1-й idx++: 2 < 5 → true, idx стає 3;   2-й idx++: m = 3, idx стає 4.
    Постфіксний ++ ЗМІНЮЄ змінну і повертає СТАРЕ значення (як у Kotlin: val m = i++).
    delete замість delete[] → UB:
        Mac: warning: 'delete' applied to a pointer that was allocated with 'new[]'; did you mean 'delete[]'?
        Pi:  -Wmismatched-new-delete; ASan: alloc-dealloc-mismatch (operator new [] vs operator delete)
    Сучасно: std::vector<int16_t> samples(256); або std::array.
    Мої помилки: m = 4, idx = 2 («постфікс повертає копію і не змінює оригінал» — неправда);
    delete / delete[] не помітив.
