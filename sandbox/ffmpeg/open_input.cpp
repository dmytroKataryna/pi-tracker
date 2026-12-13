// P3, крок 2. Відкрити відеофайл і повернути його власника.
//
// Функція FFmpeg:
//   int avformat_open_input(AVFormatContext** ps, const char* url,
//                           const AVInputFormat* fmt, AVDictionary** options);
//   - ps: адреса вказівника, який ДО виклику дорівнює nullptr;
//     функція сама створить об'єкт і запише туди його адресу;
//   - fmt і options нам не потрібні: nullptr;
//   - повертає 0, якщо все гаразд, і від'ємний код, якщо ні
//     (тоді звільняти нічого не треба, ps лишається nullptr).

#include "ffmpeg_ptr.h"

#include <stdexcept>

FormatPtr openInput(const std::string &path) {
  AVFormatContext *ps = nullptr;
  auto code = avformat_open_input(&ps, path.c_str(), nullptr, nullptr);
  if (code < 0) {
    throw std::runtime_error(errorText(code));
  }
  return FormatPtr(ps);
}
