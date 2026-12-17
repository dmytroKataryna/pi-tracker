Спеціальні методи класу: копіювання, переміщення, конструктори
(B3 — питання і відповіді для співбесіди. Приклади з Pixels, що друкує COPY / move, як у R1
(sandbox/repeat/r1_move_copy.cpp). Перевірено: Mac clang і Linux GCC 13 — виводи однакові, листопад 2026)

1. Які методи компілятор генерує сам і коли перестає? Правило 0 / 3 / 5
    Шість методів: конструктор за замовчуванням, деструктор, конструктор копіювання, присвоєння копіюванням,
    конструктор переміщення, присвоєння переміщенням.
        конструктор за замовчуванням — лише якщо ви не написали жодного свого конструктора;
        копіювання — якщо ви його не оголосили (але стає видаленим, якщо оголошено переміщення);
        переміщення — лише якщо НЕ оголошено жодного з: деструктора, копіювання, іншого переміщення.
    Пастка: досить додати лише деструктор — і переміщення тихо зникає:
        struct FrameZero        { Pixels pixels; };                                // std::move → move
        struct FrameDtor        { Pixels pixels; ~FrameDtor() {} };                // std::move → COPY!
        struct FrameDtorDefault { Pixels pixels; ~FrameDtorDefault() = default; }; // std::move → COPY!
    Ні помилки, ні попередження: std::move просто стає копіюванням. Навіть = default усередині класу
    рахується як «оголосили».
    Правило 0: не писати жодного з п'яти — поля (unique_ptr, vector, string) самі правильно копіюються,
        переміщуються і звільняються. Варіант за замовчуванням.
    Правило 3/5: написали хоч один із п'яти (деструктор, 2 копіювання, 2 переміщення) — значить, керуєте
        ресурсом вручну: оголосіть усі п'ять (написати або = default / = delete).
        Приклад правила 5 — UniqueFd: деструктор закриває, копіювання = delete, обидва переміщення написані.

2. = default і = delete. Як заборонити копіювання?
        struct Radio {
          Radio(const Radio&) = delete;
          Radio& operator=(const Radio&) = delete;
        };
        Radio b = a;   // error: call to deleted constructor of 'Radio'
    Увага: після цього переміщення теж не генерується (копіювання вже оголошено):
    Radio c = std::move(a) — та сама помилка. Якщо переміщення потрібне — оголосити явно:
    = default (якщо поля переміщуються безпечно) або написати самому (якщо ресурс «сирий», як int fd).
    Простіше — правило 0: поле std::unique_ptr саме робить клас некопійованим, але переміщуваним.
    = delete і для звичайних функцій — щоб заборонити небажане перетворення:
        void setChannel(int);
        void setChannel(double) = delete;
        setChannel(2.5);   // error: call to deleted function

3. Конструктор копіювання проти присвоєння
        Frame b = a;   // конструктор копіювання — створюється НОВИЙ об'єкт, попри знак =
        b = a;         // присвоєння — b вже існує
    Присвоєння має спершу звільнити старий ресурс b і правильно впоратися з a = a.
    Та сама різниця, що між конструктором переміщення і присвоєнням переміщенням (R1).

4. Copy elision і RVO: скільки разів викличеться конструктор, коли об'єкт повертають за значенням?
        FrameZero makeTemp()      { return FrameZero{}; }                        // нічого не друкує
        FrameZero makeLocal()     { FrameZero local; return local; }             // нічого не друкує
        FrameZero makeLocalMove() { FrameZero local; return std::move(local); }  // move
    return FrameZero{};  — з C++17 гарантовано: об'єкт одразу створюється у змінній викликача,
        жодної копії і жодного переміщення.
    return local;  — NRVO: компілятори майже завжди роблять так само (стандарт не гарантує). Якщо не вийде
        (наприклад, у різних гілках повертаються різні локальні змінні) — автоматичне переміщення, не копія.
    return std::move(local);  — гірше: заважає NRVO, зайве переміщення; попередження -Wpessimizing-move.
    Відповідь: «Один конструктор, жодної копії. Тимчасовий об'єкт стандарт гарантує не копіювати з C++17,
    іменований компілятор будує на місці (NRVO) або переміщує. std::move у return не пишу».

5. Навіщо explicit-конструктор?
    Конструктор з одним параметром без explicit дозволяє неявне перетворення:
        struct Packet { Packet(std::size_t size); };                    // без explicit
        struct SafePacket { explicit SafePacket(std::size_t size); };

        void send(const Packet&);
        void sendSafe(const SafePacket&);

        send(42);                  // компілюється: тихо створює Packet розміром 42
        sendSafe(42);              // error: no matching function for call to 'sendSafe'
        sendSafe(SafePacket{42});  // OK: перетворення видно в коді
    Правило: конструктори з одним параметром — explicit. Винятки: копіювання, переміщення і навмисні
    «природні» перетворення (std::string з "тексту"). У Kotlin неявних перетворень немає взагалі
    (навіть Int → Long — через toLong()).

6. Список ініціалізації і делегуючий конструктор
    Список ініціалізації (: m_link(fd)) одразу створює поле з потрібним значенням.
    Присвоєння в тілі — два кроки: спершу поле створюється за замовчуванням, потім йому присвоюють.
    Тому лише в списку ініціалізації можна задати: поля const, посилання, поля без конструктора за замовчуванням:
        struct Drone {
          Drone(int fd) { m_link = Link(fd); }   // error: constructor for 'Drone' must explicitly
          Link m_link;                           // initialize the member 'm_link' which does not
        };                                       // have a default constructor
        // правильно: Drone(int fd) : m_link(fd) {}
    Ініціалізатор у класі (int m_channel = 7;) — коли конструктор поле не згадує.
    Делегуючий конструктор викликає інший конструктор того самого класу
    (аналог вторинного конструктора в Kotlin: constructor() : this("/dev/radio0")):
        Radio() : Radio("/dev/radio0") {}
    Обмеження: у такому списку — лише делегування.
        Radio(int ch) : Radio("/dev/radio0"), m_channel(ch)
        // error: an initializer for a delegating constructor must appear alone
    Решту полів — у тілі.

7. std::move проти std::forward. Forwarding reference
    std::move(x) — безумовний дозвіл забрати вміст x. Сам нічого не переміщує, лише позначає x як rvalue.
    Forwarding reference — T&&, де T виводиться з аргументів шаблону (так само auto&&). Приймає будь-що.
        Звичайний Frame&& без шаблону — просто rvalue-посилання.
    std::forward<T>(x) — умовне переміщення: переміщує, лише якщо викликач передав rvalue.
        Аргумент іде далі таким, яким прийшов (perfect forwarding).
        template <typename T>
        void pushForward(T&& value) { m_queue.push_back(std::forward<T>(value)); }

        template <typename T>
        void pushMove(T&& value) { m_queue.push_back(std::move(value)); }   // помилка!

        pushForward(f);              // COPY — f у викликача лишається цілим
        pushForward(std::move(f));   // move
        pushForward(grab());         // move
        pushMove(g);                 // move — g у викликача тихо спорожнів!
    Так працюють emplace_back, std::make_unique, конструктор std::thread: передають аргументи
    в конструктор об'єкта без змін.
    Pipeline::push(Frame frame) + std::move (R1) — простіша альтернатива: одне зайве переміщення, без шаблону.
    Мінімум: «std::move — завжди дозвіл забрати. std::forward — лише в шаблоні з T&&: зберігає те, що передав
    викликач — копію для lvalue, переміщення для rvalue».

8. Чому const-об'єкт не переміщується?
    std::move нічого не переміщує — лише перетворює на T&& («дозвіл забрати»). Для const-об'єкта виходить const T&&.
    Конструктор переміщення приймає Frame&& без const, бо мусить змінити джерело: забрати вказівник і занулити його.
    const Frame&& до нього не підходить, зате підходить конструктор копіювання (const Frame&).
    Тому std::move на const-об'єкті мовчки КОПІЮЄ (перевірено, clang і GCC 13):
        Frame a;
        const Frame c;
        Frame x = std::move(a);          // move
        Frame y = std::move(c);          // copy
        const std::string s(100, 'x');
        std::string t = std::move(s);    // після цього s.size() = 100: рядок скопіювався
    Компілятор не попереджає (-Wall -Wextra мовчать). Ловить clang-tidy: performance-move-const-arg.
    Де трапляється: const-локальна змінна, яку потім віддають через std::move; const-поле класу —
    «переміщення» такого класу копіює це поле.
    Kotlin-аналогія: val забороняє лише переприсвоєння, а const у C++ — будь-яку зміну об'єкта,
    а переміщення якраз змінює джерело.
