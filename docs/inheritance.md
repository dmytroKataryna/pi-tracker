Віртуальні функції і наслідування
(B2 — питання і відповіді для співбесіди. Усі приклади перевірено: Mac clang і Linux GCC 13, листопад 2026)

Головна аналогія: C++ схожий на Kotlin, а не на Java. У Java всі методи віртуальні.
У Kotlin метод за замовчуванням final, а щоб перевизначити — потрібен open. У C++ роль open грає virtual.

1. Що робить virtual? Що таке vtable і vptr?
    Без virtual функцію обирають за типом посилання — під час компіляції.
    З virtual — за справжнім типом об'єкта — під час виконання.

        struct Sensor {
          void name() const;                  // не віртуальна
          virtual void read() const;          // віртуальна
          virtual ~Sensor() = default;
        };
        struct Imu : Sensor { void name() const; void read() const override; };

        Imu imu;
        const Sensor& s = imu;
        s.name();   // → Sensor::name
        s.read();   // → Imu::read

    Як це працює:
        - у кожного класу з віртуальними функціями є одна vtable — таблиця адрес його віртуальних функцій
          (лежить у даних програми, одна на клас);
        - кожен об'єкт такого класу має прихований покажчик vptr на таблицю свого класу
          (зазвичай перші 8 байт об'єкта);
        - виклик: об'єкт → vptr → vtable → адреса функції → виклик.
    Ціна: +8 байт на кожен об'єкт (структура з одним int — 4 байти, з віртуальним деструктором — 16)
    і непрямий виклик, який компілятор зазвичай не може вбудувати (inline).

2. Навіщо віртуальний деструктор?
        struct Base   { ~Base(); };                          // НЕ віртуальний
        struct Camera : Base { std::vector<uint8_t> frame; ~Camera(); };

        Base* p = new Camera;
        delete p;   // друкує лише ~Base

    ~Camera не викликається → frame не звільнено. Формально це UB.
    На Linux ASan пише new-delete-type-mismatch. З std::unique_ptr<Base> те саме (надрукується лише ~Base).
    Правило: клас, яким користуються через покажчик на базовий, — virtual ~Base() = default;
    Компілятор попереджає (-Wall) лише тоді, коли в класі вже є інші віртуальні функції:
        delete called on non-final 'Base' that has virtual functions but non-virtual destructor
    У Java цієї проблеми немає — там немає деструкторів.

3. Що таке slicing?
        void logByValue(Packet p);          // за значенням
        void logByRef(const Packet& p);     // за посиланням

        GpsPacket gps;
        logByValue(gps);   // → "Packet"
        logByRef(gps);     // → "GpsPacket lat=50.45"

    За значенням копіюється лише частина Packet: поля GpsPacket губляться, а копія — справжній Packet,
    тому виклик іде до Packet::describe.
    Як виправити: передавати за const& або покажчиком; поліморфні об'єкти зберігати як
    std::vector<std::unique_ptr<Packet>> (у std::vector<Packet> кожен об'єкт теж обріжеться).
    У Java всі об'єкти — посилання, тому slicing там неможливий.

4. Чисто віртуальна функція, абстрактний клас, інтерфейс, override, final?
    Чисто віртуальна: virtual void read() const = 0;  — аналог abstract fun.
        Клас з нею абстрактний: створити об'єкт не можна (variable type 'Sensor' is an abstract class).
    Інтерфейс у C++ — клас лише з чисто віртуальними функціями, віртуальним деструктором і без полів.
        Аналог interface у Kotlin.
    override — писати завжди. Якщо сигнатура не збіглася (наприклад, забули const), без override
        вийде НОВА функція: s.read() мовчки викличе Sensor::read (компілятор дає лише попередження).
        З override — помилка компіляції. У Kotlin override обов'язковий, у C++ — ні, тож стежити самим.
    final на класі — від нього не можна наслідуватися (base 'Imu' is marked 'final');
        на методі — його не можна перевизначати далі.

5. Overload проти override?
    Overload (перевантаження): одне ім'я, різні параметри; вибір під час компіляції за типами аргументів.
    Override (перевизначення): та сама сигнатура віртуальної функції в похідному класі;
        вибір під час виконання за типом об'єкта.
    Підступ — приховування імені: функція з тим самим ім'ям у похідному класі ховає ВСІ
    перевантаження базового класу з цим ім'ям:

        struct Sensor { void calibrate(double gain); };
        struct Imu : Sensor { void calibrate(int axis); };

        imu.calibrate(2.5);   // → Imu::calibrate(int 2) — double мовчки обрізався до 2!

    Виправлення: using Sensor::calibrate;  у класі Imu → викликається Sensor::calibrate(double 2.5).

6. Віртуальна функція з конструктора чи деструктора? Віртуальний конструктор?
        struct Sensor {
          Sensor()  { describe(); }
          virtual ~Sensor() { describe(); }
          virtual void describe() const;
        };
        struct Imu : Sensor { void describe() const override; };

        { Imu imu; }   // обидва рази → Sensor::describe

    Поки працює конструктор Sensor, частина Imu ще не створена — об'єкт поводиться як Sensor.
    У деструкторі навпаки: частину Imu вже знищено.
    Java поводиться інакше: з конструктора базового класу викличеться метод похідного, і він побачить
    ще неініціалізовані поля (IDE для Kotlin про це попереджає).

    Віртуального конструктора не буває (constructor cannot be declared 'virtual'): віртуальний виклик
    іде через vptr уже існуючого об'єкта, а під час створення тип і так точно відомий.
    Скопіювати об'єкт, не знаючи справжнього типу, — через clone():
        struct Packet {
          virtual ~Packet() = default;
          virtual std::unique_ptr<Packet> clone() const = 0;
        };
        struct GpsPacket : Packet {
          std::unique_ptr<Packet> clone() const override { return std::make_unique<GpsPacket>(*this); }
        };

7. Порядок конструювання й руйнування
        Base()               ← спершу базовий клас
        Member camera        ← потім поля, у порядку оголошення в класі
        Member radio
        Drone() body         ← останнім — тіло конструктора
        ~Drone() body        ← знищення — у зворотному порядку
        ~Member radio
        ~Member camera
        ~Base()

8. Порядок ініціалізації полів
    У порядку ОГОЛОШЕННЯ в класі, а не в порядку списку ініціалізації:
        struct Frame {
          Frame(int w, int h) : m_width(w), m_height(h), m_size(m_width * m_height) {}
          int m_size;      // оголошено ПЕРШИМ → рахується, коли m_width і m_height ще порожні
          int m_width;
          int m_height;
        };
        // Mac: size=-246661032, Linux: size=0, а очікується 307200
    Це UB. З -Wall обидва компілятори попереджають: field 'm_height' will be initialized after field 'm_size'
    (-Wreorder). Правило: список ініціалізації в тому ж порядку, що й поля; не будувати одне поле з іншого,
    якщо можна обійтися.

9. Як дістатися до приватних полів?
    Нормальний шлях — публічні методи.
    friend — функція або клас, яким клас сам дозволив бачити private (operator<< для друку,
        тісно пов'язаний клас). Дружба не успадковується і не діє в зворотний бік.
    Хаки (зсув покажчика до поля, #define private public) — UB, так не роблять. private перевіряє лише
        компілятор, у пам'яті поля лежать як звичайні. Рефлексії (як setAccessible(true) у Java) у C++ немає.
    Для тестів — перевіряти поведінку через публічний інтерфейс; складну логіку винести в окремий клас.

10. Ромбоподібне і віртуальне наслідування
        struct Device { int id; };
        struct Camera : Device {};
        struct Radio  : Device {};
        struct CameraRadio : Camera, Radio {};   // дві копії Device!

        cr.id = 5;   // error: member 'id' found in multiple base-class subobjects
    Без virtual об'єкт містить дві копії Device (sizeof = 8).
    З struct Camera : virtual Device — копія одна, але компілятор додає приховані покажчики (sizeof = 24).
    У Java множинного наслідування класів немає, лише інтерфейси. У C++ множинне наслідування від
    інтерфейсів (без полів) — нормально; від класів з даними його уникають.

11. Композиція чи наслідування?
    Наслідування — «є» (Imu є Sensor); для поліморфізму через інтерфейс.
    Композиція — «має» (Drone має Camera і Radio як поля). За замовчуванням — композиція: менше зв'язаності,
    частину легко замінити (у тестах Drone отримує IRadio& — і туди передають фейк).
    У Kotlin: class Drone(private val radio: Radio) і делегування через by.
