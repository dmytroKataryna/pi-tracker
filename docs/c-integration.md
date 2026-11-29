Інтеграція з C і іншими мовами: ABI, PIMPL, бібліотеки в CMake, JNI
(B1, частина 4 — питання і відповіді для співбесіди. Приклад PIMPL перевірено на Mac clang;
фрагменти JNI не компілювались — на Mac немає JDK, це довідка за документацією JNI. Листопад 2026)

Пов'язане:
    extern "C" і name mangling            — docs/build-stages.md, розділ 7
    статичні .a і динамічні .so, rpath    — docs/build-stages.md, розділ 8
    RAII-обгортка над C API, колбеки      — B1, частина 3 (sandbox/prep/b1/part3/)

1. Що таке ABI і що його ламає?
    ABI (бінарний інтерфейс) — домовленості на рівні машинного коду: розмір класів і зміщення полів,
    розташування vtable, закодовані імена функцій, порядок передачі аргументів.
    Клієнт бібліотеки отримує ці розміри й зміщення під час СВОЄЇ компіляції — вони «запечені» в його код.
    Ламає ABI:
        - додати або переставити поле в класі: клієнт виділяє стару кількість байт, бібліотека пише
          нове поле за межі → пам'ять тихо псується;
        - додати або переставити віртуальну функцію (зсувається vtable);
        - змінити сигнатуру функції → під час запуску symbol lookup error: undefined symbol.
    Не ламає: нова звичайна (не віртуальна) функція, зміна коду всередині .cpp.
    Порівняння з Java: JVM знаходить поля й методи за іменем під час завантаження класу, тому нове
    приватне поле в класі бібліотеки клієнтам не шкодить. У C++ розміри вже в машинному коді клієнта.

2. «DLL hell» — що це і як з ним живуть на Linux?
    Дві програми потребують різних несумісних версій однієї бібліотеки.
    На Linux — версіонування: при поломці ABI бібліотека отримує нову головну версію
    (libfoo.so.1 → libfoo.so.2), обидві лежать поруч. Програма пам'ятає потрібну версію (запис SONAME,
    видно через readelf -d).
    На Android проблеми майже немає: кожен APK везе власні .so.
    Найстабільніший ABI — у C API, тому багато бібліотек на C++ назовні віддають функції через extern "C".

3. Як PIMPL допомагає тримати ABI стабільним?
    У заголовку — лише покажчик на прихований Impl, усі поля живуть у .cpp:

        // radio.h — це бачать клієнти
        class Radio {
        public:
          Radio();
          ~Radio();                       // лише оголошення!
          int channel() const;
        private:
          struct Impl;                    // що всередині — клієнт не знає
          std::unique_ptr<Impl> m_impl;   // sizeof(Radio) = 8 назавжди
        };

        // radio.cpp
        struct Radio::Impl { int channel = 7; std::vector<std::uint8_t> buffer; };
        Radio::Radio() : m_impl(std::make_unique<Impl>()) {}
        Radio::~Radio() = default;        // тут Impl уже повністю відомий

    Плюси: у Impl можна додавати поля без поломки ABI; заголовок не тягне важких #include —
        клієнти компілюються швидше; реалізація прихована.
    Мінуси: виділення в купі і ще один перехід за покажчиком на кожен виклик.
    Підступ: деструктор оголосити в .h і визначити в .cpp. Інакше компілятор згенерує його в заголовку,
        де Impl ще невідомий: invalid application of 'sizeof' to an incomplete type 'Radio::Impl'.
        (Та сама помилка, що в unique_ptr<radio_device> без власного deleter.)
        Якщо потрібне переміщення — так само: оголосити в .h, визначити в .cpp як = default.

4. Як підключити сторонню бібліотеку в CMake? (приклади з цього проєкту)
    find_package          шукає вже встановлену бібліотеку: OpenCV, HailoRT, Threads (CMakeLists.txt)
    pkg_check_modules     для бібліотек, що описують себе через pkg-config: libcamera, GStreamer
    FetchContent          завантажує вихідний код і збирає разом з проєктом: GoogleTest (portable/CMakeLists.txt)
    Conan, vcpkg          менеджери пакетів для C++ (аналог Gradle + Maven Central): версії, готові зібрані
                          бібліотеки, збірка під іншу платформу (наприклад, ARM для дрона)
    target_link_libraries: PRIVATE / PUBLIC — майже точний аналог implementation / api у Gradle:
        PRIVATE — бібліотекою користується лише ця ціль:                  sensord PRIVATE pitracker
        PUBLIC  — її типи видно в заголовках цілі, тож вона потрібна й тим,
                  хто цю ціль підключає:                                 pitracker_camera PUBLIC PkgConfig::LIBCAMERA

5. JNI — мінімум (самому писати не доводилось; відповідь — як розумію механізм)
    1) Як Kotlin викликає C++?
       У Kotlin — external fun і System.loadLibrary("radio"). У C++ — функція з іменем Java_пакет_Клас_метод:
           extern "C" JNIEXPORT jint JNICALL
           Java_com_example_RadioBridge_open(JNIEnv* env, jobject thiz, jstring device);
       extern "C" — бо JVM шукає функцію за звичайним, незакодованим іменем.
       Інший спосіб — зареєструвати функції вручну: RegisterNatives у JNI_OnLoad.
    2) Пам'ять на межі
       Java-об'єкти належать GC. jobject, що прийшов у функцію, — локальне посилання, дійсне лише до виходу
       з нативної функції. Зберегти між викликами — NewGlobalRef, потім обов'язково DeleteGlobalRef (інакше витік).
       Багато локальних посилань у циклі — DeleteLocalRef (таблиця локальних посилань обмежена).
       Пам'ять, виділену в C++, GC не бачить. Типово: Kotlin-клас зберігає покажчик на C++-об'єкт як Long
       (nativeHandle), close() викликає нативну функцію з delete, а в Kotlin клас використовують через use { }.
       Це та сама обгортка над непрозорим дескриптором, що в частині 3, тільки дзеркально.
    3) Перетворення типів
       Примітиви — напряму: jint = int32_t, jlong = int64_t.
       Рядок: GetStringUTFChars → const char*, після — обов'язково ReleaseStringUTFChars (кодування modified UTF-8).
       Масив: GetByteArrayElements / ReleaseByteArrayElements (може бути копія) або GetByteArrayRegion
       (копія у ваш буфер).
       Великі дані (кадри камери): direct ByteBuffer (ByteBuffer.allocateDirect) і GetDirectBufferAddress —
       покажчик на ту саму пам'ять, без копіювання.
    4) Винятки
       C++-виняток не можна випускати в JVM (як і в C-код) — застосунок упаде. У кожній JNI-функції
       try { … } catch (...) і перетворити на Java-виняток:
           env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), "…");
       і повернутися з функції.
       Навпаки: якщо C++ викликав Kotlin-метод і той кинув виняток, C++ не переривається — після кожного
       такого виклику перевіряти env->ExceptionCheck().
    5) Потоки
       JNIEnv* дійсний лише в своєму потоці — не зберігати і не передавати в інший потік.
       Колбек із потоку C++-бібліотеки (наприклад, камери): зберегти JavaVM* (дають у JNI_OnLoad),
       у потоці колбеку AttachCurrentThread → свій JNIEnv*, перед завершенням потоку DetachCurrentThread;
       Kotlin-об'єкт колбеку тримати як глобальне посилання.
    6) UnsatisfiedLinkError — типові причини
       .so немає в APK для потрібної архітектури (arm64-v8a) або вона не знаходить свою залежність
       (аналог cannot open shared object file); ім'я функції не збігається або немає extern "C"
       (аналог undefined reference).
