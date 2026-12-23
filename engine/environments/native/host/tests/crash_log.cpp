#include "oly/native_host/detail/crash_log.hpp"

#include <SDL3/SDL_filesystem.h>
#include <doctest/doctest.h>

#include <cstddef>
#include <filesystem>
#include <string>
#include <system_error>

using oly::native_host::detail::chooseCrashFolder;
using oly::native_host::detail::CrashLogInfo;
using oly::native_host::detail::crashLogName;
using oly::native_host::detail::CrashTime;
using oly::native_host::detail::crashTimeFromUnixSeconds;
using oly::native_host::detail::LogBuffer;
using oly::native_host::detail::writeCrashDate;
using oly::native_host::detail::writeCrashFrame;
using oly::native_host::detail::writeCrashHeader;
using oly::native_host::detail::writeCrashThread;

namespace {

  const CrashLogInfo Info{"meu_jogo", "1.0.0", "0.2.0", "829e67d", "windows-x64", "meu_jogo.exe", "274625d2b8df7d24cea2221b0290de34"};

  const std::string FullLog =
    "oly crash log 1\n"
    "game: meu_jogo\n"
    "version: 1.0.0\n"
    "engine: 0.2.0 829e67d\n"
    "platform: windows-x64\n"
    "module: meu_jogo.exe\n"
    "build id: 274625d2b8df7d24cea2221b0290de34\n"
    "date: 2026-12-17T14:05:34Z\n"
    "error: exception 0xc0000005 at 0x0\n"
    "thread: 1234\n"
    "frame 0: meu_jogo.exe+0x1690\n"
    "frame 1: KERNEL32.dll+0x14819\n";

  size_t writeFullLog(char* data, size_t capacity) {
    LogBuffer buffer(data, capacity);

    writeCrashHeader(buffer, Info);
    writeCrashDate(buffer, CrashTime{2026, 12, 17, 14, 5, 34});

    buffer.text("error: exception ");
    buffer.hex(0xc0000005);
    buffer.text(" at ");
    buffer.hex(0);
    buffer.endLine();

    writeCrashThread(buffer, 1234);
    writeCrashFrame(buffer, 0, "meu_jogo.exe", 0x1690);
    writeCrashFrame(buffer, 1, "KERNEL32.dll", 0x14819);

    return buffer.size();
  }

}

TEST_CASE("a crash log has the fields of the format, in order") {
  char data[2048];

  const size_t size = writeFullLog(data, sizeof(data));

  CHECK(std::string(data, size) == FullLog);
}

TEST_CASE("a buffer that is too small cuts the log at a whole line") {
  for (size_t capacity = 0; capacity <= FullLog.size(); ++capacity) {
    std::string expected;
    size_t lineStart = 0;

    while (lineStart < FullLog.size()) {
      const size_t lineEnd = FullLog.find('\n', lineStart) + 1;

      if (lineEnd > capacity) {
        break;
      }

      expected = FullLog.substr(0, lineEnd);
      lineStart = lineEnd;
    }

    std::string data(capacity + 1, '#');
    const size_t size = writeFullLog(data.data(), capacity);

    CHECK_MESSAGE(data.substr(0, size) == expected, "capacity ", capacity);
    CHECK(data[capacity] == '#');
  }
}

TEST_CASE("a line dropped for lack of room drops the lines after it, even a short one") {
  char data[40];
  LogBuffer buffer(data, sizeof(data));

  buffer.text("a line that does not fit in the buffer at all");
  buffer.endLine();
  buffer.text("short");
  buffer.endLine();

  CHECK(buffer.size() == 0);
}

TEST_CASE("crashTimeFromUnixSeconds gives the UTC date and time") {
  const CrashTime log = crashTimeFromUnixSeconds(1797516334);
  const CrashTime leapDay = crashTimeFromUnixSeconds(1709251199);
  const CrashTime epoch = crashTimeFromUnixSeconds(0);
  const CrashTime afterCentury = crashTimeFromUnixSeconds(951868800);

  CHECK((log.year == 2026 && log.month == 12 && log.day == 17 && log.hour == 14 && log.minute == 5 && log.second == 34));
  CHECK((leapDay.year == 2024 && leapDay.month == 2 && leapDay.day == 29 && leapDay.hour == 23 && leapDay.minute == 59 && leapDay.second == 59));
  CHECK((epoch.year == 1970 && epoch.month == 1 && epoch.day == 1 && epoch.hour == 0));
  CHECK((afterCentury.year == 2000 && afterCentury.month == 3 && afterCentury.day == 1));
}

TEST_CASE("crashLogName adds an attempt number after the first") {
  char name[64];
  const CrashTime time{2026, 12, 17, 14, 5, 34};

  crashLogName(name, sizeof(name), time, 1);

  CHECK(std::string(name) == "crash-20261217-140534.log");

  crashLogName(name, sizeof(name), time, 2);

  CHECK(std::string(name) == "crash-20261217-140534-2.log");

  crashLogName(name, sizeof(name), time, 12);

  CHECK(std::string(name) == "crash-20261217-140534-12.log");
}

TEST_CASE("crashLogName returns 0 when the name does not fit") {
  char name[8];

  CHECK(crashLogName(name, sizeof(name), CrashTime{2026, 12, 17, 14, 5, 34}, 1) == 0);
}

TEST_CASE("chooseCrashFolder gives the executable's folder when a file can be created there") {
  const std::filesystem::path folder = std::filesystem::temp_directory_path() / u8"João jogo";

  std::filesystem::create_directories(folder);

  CHECK(chooseCrashFolder(folder, "oly_crash_log_test") == folder);

  std::filesystem::remove_all(folder);
}

TEST_CASE("chooseCrashFolder gives the data folder when the executable's folder cannot be written") {
  const std::filesystem::path missing = std::filesystem::temp_directory_path() / "oly_no_such_folder" / "deeper";

  const std::filesystem::path chosen = chooseCrashFolder(missing, "oly_crash_log_test");

  CHECK(chosen != missing);
  CHECK(std::filesystem::is_directory(chosen));
  CHECK(chosen.parent_path().parent_path().filename() == "oly");

  std::error_code ignored;

  std::filesystem::remove_all(chosen, ignored);
  std::filesystem::remove(chosen.parent_path().parent_path(), ignored);
}
