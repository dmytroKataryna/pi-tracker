// C1. atoi з переповненням і помилками (порівняти з std::from_chars).
//
// Напишіть parseInt: рядок → int.
//   - на початку можуть бути пробіли (' ');
//   - далі необов'язковий знак '+' або '-';
//   - далі хоча б одна цифра; після цифр — нічого (інакше TrailingChars);
//   - значення має влізти в int (INT_MIN..INT_MAX), інакше Overflow;
//   - без UB: збирати з -fsanitize=address,undefined;
//   - без std::stoi / strtol / from_chars / sscanf усередині.
//
// Збірка і запуск (Mac):
//   clang++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined
//   sandbox/c1_atoi.cpp -o build/c1_atoi && build/c1_atoi
#include <charconv>
#include <climits>
#include <cstdio>
#include <string>
#include <string_view>
#include <variant>

enum class ParseError { Empty, NoDigits, TrailingChars, Overflow };

// Або число, або помилка. std::expected з'явився лише в C++23, а проєкт
// збирається як C++20, тому std::variant: ParseError — enum class, у int сам
// не перетворюється, тож `return ParseError::Empty;` однозначно обирає помилку
using ParseResult = std::variant<int, ParseError>;

bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }

ParseResult parseInt(std::string_view s) {
  std::size_t i = 0;

  // 1. пробіли на початку
  while (i < s.size() && s[i] == ' ') {
    ++i;
  }
  if (i == s.size()) {
    return ParseError::Empty;
  }

  // 2. один необов'язковий знак
  bool isNegative = false;
  if (s[i] == '+' || s[i] == '-') {
    isNegative = (s[i] == '-');
    ++i;
  }

  // 3. одразу після знака — хоча б одна цифра
  if (i == s.size() || !is_digit(s[i])) {
    return ParseError::NoDigits;
  }

  // 4. цифри: збираємо ВІД'ЄМНЕ число — до INT_MIN на одне значення більше,
  //    ніж до INT_MAX, тому -2147483648 влазить
  int result = 0;
  for (; i < s.size() && is_digit(s[i]); ++i) {
    const int d = s[i] - '0';
    // result * 10 - d >= INT_MIN  <=>  result >= (INT_MIN + d) / 10
    // перевіряємо ДО множення, тому переповнення (UB) не стається
    if (result < (INT_MIN + d) / 10) {
      return ParseError::Overflow;
    }
    result = result * 10 - d;
  }

  // 5. після цифр — кінець рядка
  if (i != s.size()) {
    return ParseError::TrailingChars;
  }

  if (isNegative) {
    return result;
  }
  if (result == INT_MIN) {  // +2147483648 не влазить в int
    return ParseError::Overflow;
  }
  return -result;
}

// ---------- тести (не змінювати) ----------
const char *name(ParseError e) {
  switch (e) {
  case ParseError::Empty:
    return "Empty";
  case ParseError::NoDigits:
    return "NoDigits";
  case ParseError::TrailingChars:
    return "TrailingChars";
  case ParseError::Overflow:
    return "Overflow";
  }
  return "?";
}
std::string show(const ParseResult &r) {
  if (const int *value = std::get_if<int>(&r)) {
    return std::to_string(*value);
  }
  return name(std::get<ParseError>(r));
}
std::string fromChars(std::string_view s) {
  int v = 0;
  auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
  if (ec == std::errc::invalid_argument)
    return "invalid_argument";
  if (ec == std::errc::result_out_of_range)
    return "out_of_range";
  std::size_t used = static_cast<std::size_t>(ptr - s.data());
  return std::to_string(v) +
         (used < s.size() ? " (stopped at '" + std::string(1, *ptr) + "')"
                          : "");
}
int main() {
  struct Case {
    std::string_view in;
    std::string expected;
  };
  const Case cases[] = {
      {"123", "123"},
      {"-42", "-42"},
      {"+7", "7"},
      {"   15", "15"},
      {"0", "0"},
      {"-0", "0"},
      {"", "Empty"},
      {"   ", "Empty"},
      {"-", "NoDigits"},
      {"abc", "NoDigits"},
      {"12a", "TrailingChars"},
      {"12 ", "TrailingChars"},
      {"2147483647", "2147483647"},
      {"-2147483648", "-2147483648"},
      {"2147483648", "Overflow"},
      {"-2147483649", "Overflow"},
      {"99999999999999999999", "Overflow"},
  };
  int failed = 0;
  std::printf("%-24s %-14s %-14s %s\n", "input", "expected", "parseInt",
              "std::from_chars");
  for (const auto &c : cases) {
    std::string got = show(parseInt(c.in));
    bool ok = got == c.expected;
    if (!ok)
      ++failed;
    std::string quoted = "\"" + std::string(c.in) + "\"";
    std::printf("%-24s %-14s %-14s %-30s %s\n", quoted.c_str(),
                c.expected.c_str(), got.c_str(), fromChars(c.in).c_str(),
                ok ? "" : "<-- FAIL");
  }
  std::printf("\n%d / %zu passed\n",
              static_cast<int>(std::size(cases)) - failed, std::size(cases));
  return failed == 0 ? 0 : 1;
}
