// Перевірка: deleter-и, openInput, декодування (готове, міняти не треба)
#include "ffmpeg_ptr.h"

#include <cstdio>
#include <filesystem>
#include <iterator>
#include <string>

#ifdef __APPLE__
#include <malloc/malloc.h>
static long heapInUse() {
  malloc_statistics_t stats;
  malloc_zone_statistics(nullptr, &stats);
  return static_cast<long>(stats.size_in_use);
}
#else
#include <malloc.h>
static long heapInUse() {
  const auto info = mallinfo2();
  return static_cast<long>(info.uordblks + info.hblkhd);
}
#endif

static int passed = 0, total = 0;

static void check(const char* name, bool ok, const std::string& details) {
  ++total;
  passed += ok;
  std::printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name, ok ? "" : ": ", ok ? "" : details.c_str());
  std::fflush(stdout);
}

static long openFiles() {
  namespace fs = std::filesystem;
  return std::distance(fs::directory_iterator("/dev/fd"), fs::directory_iterator{});
}

// Виконує дію 100 разів і перевіряє, чи не росте пам'ять
template <typename Action>
static void checkNoLeak(const char* name, Action action) {
  action();  // перший раз бібліотека створює свої сталі таблиці, це не витік
  const long before = heapInUse();
  for (int i = 0; i < 100; ++i) {
    action();
  }
  const long grown = heapInUse() - before;
  check(name, grown < 5000, "за 100 разів пам'ять зросла на " + std::to_string(grown / 1024) + " КБ");
}

static std::string errorOf(const std::string& path) {
  try {
    openInput(path);
    return "немає помилки";
  } catch (const std::exception& error) {
    return error.what();
  }
}

int main(int argc, char** argv) {
  const std::string dir = argc > 1 ? argv[1] : ".";
  const std::string video = dir + "/test.mp4";
  const std::string broken = dir + "/broken.mp4";
  av_log_set_level(AV_LOG_QUIET);

  std::puts("крок 1: deleter-и");
  checkNoLeak("AVFrame звільняється", [] {
    FramePtr frame(av_frame_alloc());
    frame->format = AV_PIX_FMT_GRAY8;
    frame->width = 64;
    frame->height = 64;
    av_frame_get_buffer(frame.get(), 0);
  });
  checkNoLeak("AVPacket звільняється", [] {
    PacketPtr packet(av_packet_alloc());
    av_new_packet(packet.get(), 4096);
  });
  checkNoLeak("AVCodecContext звільняється", [] {
    CodecPtr codec(avcodec_alloc_context3(avcodec_find_decoder(AV_CODEC_ID_MPEG4)));
  });

  std::puts("\nкрок 2: openInput");
  const std::string missing = errorOf(dir + "/nema.mp4");
  check("немає файлу → виняток", missing == errorText(AVERROR(ENOENT)), "отримали «" + missing + "»");
  const std::string invalid = errorOf(broken);
  check("зіпсований файл → виняток", invalid == errorText(AVERROR_INVALIDDATA), "отримали «" + invalid + "»");
  const std::string good = errorOf(video);
  check("справжнє відео відкривається", good == "немає помилки", "отримали «" + good + "»");

  if (good == "немає помилки") {
    const long files = openFiles();
    checkNoLeak("AVFormatContext звільняється", [&] { openInput(video); });
    check("файли закриваються", openFiles() == files,
          "лишилося відкритими: " + std::to_string(openFiles() - files));
    int frames = 0;
    std::string error;
    try {
      frames = countFrames(video);
    } catch (const std::exception& e) {
      error = e.what();
    }
    check("у відео 60 кадрів", frames == 60, "отримали " + std::to_string(frames) + " " + error);
  }

  std::printf("\n%d/9\n", passed);
  return passed != 9;
}
