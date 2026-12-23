#include "oly/native_host/detail/crash_log.hpp"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include <ctime>
#include <fstream>
#include <system_error>

namespace oly::native_host::detail {

  namespace {

    constexpr const char* DataFolderOrganization = "oly";
    constexpr const char* WriteProbeName = ".oly-crash-probe";

    CrashTime currentTime() noexcept {
      return crashTimeFromUnixSeconds(static_cast<int64_t>(std::time(nullptr)));
    }

    void twoDigits(LogBuffer& buffer, int value) noexcept {
      if (value < 10) {
        buffer.text("0");
      }

      buffer.decimal(static_cast<uint64_t>(value));
    }

    bool canCreateFileIn(const std::filesystem::path& folder) {
      const std::filesystem::path probe = folder / WriteProbeName;

      {
        std::ofstream file(probe, std::ios::binary | std::ios::trunc);

        if (!file) {
          return false;
        }
      }

      std::error_code ignored;

      std::filesystem::remove(probe, ignored);

      return true;
    }

  }

  CrashTime (*crashClock)() noexcept = &currentTime;

  LogBuffer::LogBuffer(char* data, size_t capacity) noexcept
    : data_(data),
      capacity_(capacity) {}

  void LogBuffer::character(char value) noexcept {
    // One byte stays free for the end of the line.
    const bool hasNoRoom = full_ || lineOverflowed_ || size_ + 1 >= capacity_;

    if (hasNoRoom) {
      lineOverflowed_ = true;
      return;
    }

    data_[size_++] = value;
  }

  void LogBuffer::text(const char* value) noexcept {
    for (; *value != '\0'; ++value) {
      character(*value);
    }
  }

  void LogBuffer::hex(uint64_t value) noexcept {
    constexpr char Digits[] = "0123456789abcdef";
    char reversed[16];
    size_t count = 0;

    do {
      reversed[count++] = Digits[value & 0xf];
      value >>= 4;
    } while (value != 0);

    text("0x");

    while (count > 0) {
      character(reversed[--count]);
    }
  }

  void LogBuffer::decimal(uint64_t value) noexcept {
    char reversed[20];
    size_t count = 0;

    do {
      reversed[count++] = static_cast<char>('0' + value % 10);
      value /= 10;
    } while (value != 0);

    while (count > 0) {
      character(reversed[--count]);
    }
  }

  void LogBuffer::endLine() noexcept {
    if (full_ || lineOverflowed_) {
      size_ = lineStart_;
      full_ = true;
      lineOverflowed_ = false;

      return;
    }

    data_[size_++] = '\n';
    lineStart_ = size_;
  }

  size_t LogBuffer::size() const noexcept {
    return size_;
  }

  void writeCrashHeader(LogBuffer& buffer, const CrashLogInfo& info) noexcept {
    buffer.text("oly crash log 1");
    buffer.endLine();

    buffer.text("game: ");
    buffer.text(info.game);
    buffer.endLine();

    buffer.text("version: ");
    buffer.text(info.version);
    buffer.endLine();

    buffer.text("engine: ");
    buffer.text(info.engineVersion);
    buffer.text(" ");
    buffer.text(info.engineCommit);
    buffer.endLine();

    buffer.text("platform: ");
    buffer.text(info.platform);
    buffer.endLine();

    buffer.text("module: ");
    buffer.text(info.module);
    buffer.endLine();

    buffer.text("build id: ");
    buffer.text(info.buildId[0] == '\0' ? "none" : info.buildId);
    buffer.endLine();
  }

  void writeCrashDate(LogBuffer& buffer, const CrashTime& time) noexcept {
    buffer.text("date: ");
    buffer.decimal(static_cast<uint64_t>(time.year));
    buffer.text("-");
    twoDigits(buffer, time.month);
    buffer.text("-");
    twoDigits(buffer, time.day);
    buffer.text("T");
    twoDigits(buffer, time.hour);
    buffer.text(":");
    twoDigits(buffer, time.minute);
    buffer.text(":");
    twoDigits(buffer, time.second);
    buffer.text("Z");
    buffer.endLine();
  }

  void writeCrashThread(LogBuffer& buffer, uint64_t thread) noexcept {
    buffer.text("thread: ");
    buffer.decimal(thread);
    buffer.endLine();
  }

  void writeCrashFrame(LogBuffer& buffer, unsigned index, const char* module, uint64_t offset) noexcept {
    buffer.text("frame ");
    buffer.decimal(index);
    buffer.text(": ");
    buffer.text(module);
    buffer.text("+");
    buffer.hex(offset);
    buffer.endLine();
  }

  CrashTime crashTimeFromUnixSeconds(int64_t seconds) noexcept {
    constexpr int64_t SecondsPerDay = 86400;
    int64_t days = seconds / SecondsPerDay;
    int64_t secondOfDay = seconds % SecondsPerDay;

    if (secondOfDay < 0) {
      secondOfDay += SecondsPerDay;
      --days;
    }

    // Howard Hinnant's civil_from_days, with years that start in March so the leap day ends the year.
    days += 719468;

    const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const int64_t dayOfEra = days - era * 146097;
    const int64_t yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
    const int64_t dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);

    const int64_t monthIndex = (5 * dayOfYear + 2) / 153;
    const int64_t month = monthIndex < 10 ? monthIndex + 3 : monthIndex - 9;
    const int64_t year = yearOfEra + era * 400 + (month <= 2 ? 1 : 0);

    return {static_cast<int>(year),
            static_cast<int>(month),
            static_cast<int>(dayOfYear - (153 * monthIndex + 2) / 5 + 1),
            static_cast<int>(secondOfDay / 3600),
            static_cast<int>(secondOfDay % 3600 / 60),
            static_cast<int>(secondOfDay % 60)};
  }

  size_t crashLogName(char* buffer, size_t capacity, const CrashTime& time, unsigned attempt) noexcept {
    // Longest name: "crash-" + 8 + "-" + 6 + "-" + 10 digits + ".log" + the end of the string.
    constexpr size_t Longest = 6 + 8 + 1 + 6 + 1 + 10 + 4 + 1;

    if (capacity < Longest) {
      return 0;
    }

    LogBuffer name(buffer, capacity);

    name.text("crash-");
    name.decimal(static_cast<uint64_t>(time.year * 10000 + time.month * 100 + time.day));
    name.text("-");
    twoDigits(name, time.hour);
    twoDigits(name, time.minute);
    twoDigits(name, time.second);

    if (attempt > 1) {
      name.text("-");
      name.decimal(attempt);
    }

    name.text(".log");

    const size_t length = name.size();

    buffer[length] = '\0';

    return length;
  }

  std::filesystem::path chooseCrashFolder(const std::filesystem::path& executableFolder, const char* game) {
    if (!executableFolder.empty() && canCreateFileIn(executableFolder)) {
      return executableFolder;
    }

    char* dataFolder = SDL_GetPrefPath(DataFolderOrganization, game);

    if (dataFolder == nullptr) {
      return executableFolder;
    }

    std::filesystem::path chosen(std::u8string(reinterpret_cast<const char8_t*>(dataFolder)));

    SDL_free(dataFolder);

    return chosen;
  }

}
