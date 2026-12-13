// Декодування відео через FFmpeg (готове, міняти не треба)
#include "ffmpeg_ptr.h"

#include <stdexcept>

std::string errorText(int code) {
  char text[AV_ERROR_MAX_STRING_SIZE] = {};
  av_strerror(code, text, sizeof text);
  return text;
}

namespace {

// Більшість функцій FFmpeg повертає від'ємне число, якщо щось пішло не так
int orThrow(int result) {
  if (result < 0) {
    throw std::runtime_error(errorText(result));
  }
  return result;
}

}  // namespace

int countFrames(const std::string& path) {
  // 1. Контейнер (mp4): які в ньому доріжки. get() — лише показати адресу функції C
  FormatPtr format = openInput(path);
  orThrow(avformat_find_stream_info(format.get(), nullptr));
  const AVCodec* codec = nullptr;
  const int stream = orThrow(
      av_find_best_stream(format.get(), AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0));

  // 2. Декодер для відеодоріжки
  CodecPtr decoder(avcodec_alloc_context3(codec));
  orThrow(avcodec_parameters_to_context(decoder.get(), format->streams[stream]->codecpar));
  orThrow(avcodec_open2(decoder.get(), codec, nullptr));

  // 3. Стиснений пакет → декодер → готові кадри
  PacketPtr packet(av_packet_alloc());
  FramePtr frame(av_frame_alloc());
  int frames = 0;
  auto takeReadyFrames = [&] {
    while (avcodec_receive_frame(decoder.get(), frame.get()) == 0) {
      ++frames;
    }
  };

  while (av_read_frame(format.get(), packet.get()) == 0) {
    if (packet->stream_index == stream) {
      orThrow(avcodec_send_packet(decoder.get(), packet.get()));
      takeReadyFrames();
    }
    av_packet_unref(packet.get());  // дані пакета більше не потрібні, сам пакет — ще так
  }
  orThrow(avcodec_send_packet(decoder.get(), nullptr));  // кінець: віддай кадри, що лишилися
  takeReadyFrames();
  return frames;
  // Жодного free: усе звільнять деструктори, навіть якщо вище вилетів виняток
}
