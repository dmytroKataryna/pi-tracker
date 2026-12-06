// C5. RAII для FILE* через std::unique_ptr зі своїм deleter.
//
// У day05_fd.cpp ви писали клас Fd вручну (деструктор, move, заборона копій).
// Тут той самий результат без жодного свого деструктора: std::unique_ptr
// уміє викликати замість delete будь-яку функцію — "deleter".
// Тоді деструктор, move і заборону копій дає сам unique_ptr (rule of zero).
//
// Що зробити:
//   1) FileCloser::operator() — закрити файл (std::fclose);
//   2) openFile(path, mode) — відкрити через std::fopen і загорнути у FilePtr;
//      якщо не вдалося — повернути порожній FilePtr;
//   3) copyFile — зараз написана в стилі C і на деяких шляхах "губить"
//      відкриті файли. Знайдіть де, а потім перепишіть через FilePtr так,
//      щоб жодного std::fclose вручну не лишилось.
//
// Тести рахують відкриті дескриптори процесу до і після кожного кроку:
// leaked=1 означає, що файл лишився відкритим (ASan такого не бачить —
// він стежить лише за пам'яттю).
//
// Збірка і запуск (Mac):
//   clang++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined
//   sandbox/c5_file_raii.cpp -o build/c5_file_raii && build/c5_file_raii
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include <fcntl.h>  // fcntl — для підрахунку відкритих дескрипторів у тестах
#include <unistd.h> // getpid

struct FileCloser {
  void operator()(FILE *f) const noexcept { std::fclose(f); }
};

using FilePtr = std::unique_ptr<FILE, FileCloser>;

FilePtr openFile(const char *path, const char *mode) {
  return FilePtr(std::fopen(path, mode), FileCloser());
}

// Копіює вміст файлу from у файл to. true — успіх.
bool copyFile(const char *from, const char *to) {
  auto in = openFile(from, "rb");
  if (in.get() == nullptr)
    return false;

  auto out = openFile(to, "wb");
  if (out.get() == nullptr)
    return false;

  char buf[4096];
  std::size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, in.get())) > 0) {
    if (std::fwrite(buf, 1, n, out.get()) != n)
      return false;
  }

  return true;
}

// ---------- тести (не змінювати) ----------
namespace fs = std::filesystem;

int openFds() { // скільки дескрипторів зараз відкрито в процесі
  int n = 0;
  for (int fd = 0; fd < 1024; ++fd)
    if (fcntl(fd, F_GETFD) != -1)
      ++n;
  return n;
}
void writeText(const fs::path &p, const std::string &s) {
  std::ofstream(p, std::ios::binary) << s;
}
std::string readText(const fs::path &p) {
  std::ifstream in(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), {});
}

int main() {
  int failed = 0, total = 0;
  auto check = [&](const char *what, const std::string &got,
                   const std::string &expected) {
    ++total;
    bool ok = got == expected;
    if (!ok)
      ++failed;
    std::printf("%-30s %-22s %s\n", what, got.c_str(),
                ok ? "" : ("<-- FAIL, expected " + expected).c_str());
  };
  auto leaked = [](int before) {
    return "leaked=" + std::to_string(openFds() - before);
  };

  const fs::path dir =
      fs::temp_directory_path() / ("c5_" + std::to_string(getpid()));
  fs::create_directories(dir);
  const std::string small = (dir / "small.txt").string();
  const std::string big = (dir / "big.bin").string();
  const std::string empty = (dir / "empty.txt").string();
  const std::string missing = (dir / "missing.txt").string();
  const std::string copy = (dir / "copy.out").string();
  const std::string badDest = (dir / "no_such_dir" / "copy.out").string();
  writeText(small, "hello\n");
  std::string bigData;
  for (int i = 0; i < 100000; ++i)
    bigData += char('a' + i % 26);
  writeText(big, bigData);
  writeText(empty, "");

  {
    int before = openFds();
    FilePtr f = openFile(missing.c_str(), "rb");
    check("openFile(missing)", (f ? "open " : "null ") + leaked(before),
          "null leaked=0");
  }
  {
    int before = openFds();
    {
      FilePtr f = openFile(small.c_str(), "rb");
      check("openFile(small): inside", (f ? "open " : "null ") + leaked(before),
            "open leaked=1");
    }
    check("openFile(small): after scope", leaked(before), "leaked=0");
  }
  {
    int before = openFds();
    {
      FilePtr a = openFile(small.c_str(), "rb");
      FilePtr b = std::move(a);
      check("move: a, b",
            std::string(a ? "a=open" : "a=null") + (b ? " b=open" : " b=null"),
            "a=null b=open");
    }
    check("move: after scope", leaked(before), "leaked=0");
  }

  auto copyCase = [&](const char *what, const std::string &from,
                      const std::string &to, const std::string &expected) {
    fs::remove(copy);
    int before = openFds();
    bool ok = copyFile(from.c_str(), to.c_str());
    std::string got = ok ? "true" : "false";
    if (ok)
      got += readText(from) == readText(to) ? " same" : " DIFFERENT";
    check(what, got + " " + leaked(before), expected);
  };
  copyCase("copyFile small", small, copy, "true same leaked=0");
  copyCase("copyFile 100 KB", big, copy, "true same leaked=0");
  copyCase("copyFile empty", empty, copy, "true same leaked=0");
  copyCase("copyFile missing source", missing, copy, "false leaked=0");
  copyCase("copyFile bad destination", small, badDest, "false leaked=0");

  check("FilePtr copyable?",
        std::is_copy_constructible_v<FilePtr> ? "yes" : "no", "no");
  check("sizeof(FilePtr)==sizeof(FILE*)",
        sizeof(FilePtr) == sizeof(FILE *) ? "yes" : "no", "yes");

  fs::remove_all(dir);
  std::printf("\n%d / %d passed\n", total - failed, total);
  return failed == 0 ? 0 : 1;
}
