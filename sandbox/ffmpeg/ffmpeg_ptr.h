#pragma once

// P3. Обгортки RAII для об'єктів FFmpeg: unique_ptr зі своїм deleter.
//
// FFmpeg — бібліотека на C: усе, що вона створила, треба звільнити її ж
// функцією. Звичайний unique_ptr викликав би delete, а це тут помилка.
//
// Крок 1 (цей файл): дописати чотири deleter-и.
//
//   Тип               Чим звільняти
//   AVFormatContext   void avformat_close_input(AVFormatContext** s); закриває
//   і файл AVCodecContext    void avcodec_free_context(AVCodecContext** avctx);
//   AVPacket          void av_packet_free(AVPacket** pkt);
//   AVFrame           void av_frame_free(AVFrame** frame);
//
// Зверніть увагу на дві зірочки: функція хоче адресу вашої змінної-вказівника,
// щоб після звільнення записати туди nullptr.
//
// Крок 2: функція openInput у файлі open_input.cpp.
//
// Зібрати й перевірити (з будь-якої папки):
//   ~/pi-tracker/sandbox/ffmpeg/build.sh

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/frame.h>
}

#include <memory>
#include <string>

struct FormatCloser {
  void operator()(AVFormatContext *format) const {
    avformat_close_input(&format);
  }
};

struct CodecFree {
  void operator()(AVCodecContext *codec) const { avcodec_free_context(&codec); }
};

struct PacketFree {
  void operator()(AVPacket *packet) const { av_packet_free(&packet); }
};

struct FrameFree {
  void operator()(AVFrame *frame) const { av_frame_free(&frame); }
};

using FormatPtr = std::unique_ptr<AVFormatContext, FormatCloser>;
using CodecPtr = std::unique_ptr<AVCodecContext, CodecFree>;
using PacketPtr = std::unique_ptr<AVPacket, PacketFree>;
using FramePtr = std::unique_ptr<AVFrame, FrameFree>;

// Текст помилки FFmpeg за її кодом (готова, у video.cpp)
std::string errorText(int code);

// Відкриває відеофайл. Не вдалося → std::runtime_error з текстом errorText(код)
FormatPtr openInput(const std::string &path);

// Скільки кадрів у відео (готова, у video.cpp): показує, як користуватися
// обгортками
int countFrames(const std::string &path);
