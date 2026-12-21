#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>

namespace oly::native_host::detail {
  struct CrashLogInfo {
    const char* game;
    const char* version;
    const char* engineVersion;
    const char* engineCommit;
    const char* platform;
    const char* module;
    const char* buildId;
  };

  struct CrashTime {
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;
  };

  // A fixed buffer that the crash handler fills without allocating. A line that does not fit is dropped whole, with every line
  // after it, so the log always ends at a line.
  class LogBuffer {
   private:
    char* data_;
    size_t capacity_;
    size_t size_ = 0;
    size_t lineStart_ = 0;
    bool lineOverflowed_ = false;
    bool full_ = false;

   public:
    LogBuffer(char* data, size_t capacity) noexcept;

    void text(const char* value) noexcept;
    void hex(uint64_t value) noexcept;
    void decimal(uint64_t value) noexcept;
    void endLine() noexcept;

    size_t size() const noexcept;

   private:
    void character(char value) noexcept;
  };

  // The lines up to "build id", which do not change while the process runs.
  void writeCrashHeader(LogBuffer& buffer, const CrashLogInfo& info) noexcept;
  void writeCrashDate(LogBuffer& buffer, const CrashTime& time) noexcept;
  void writeCrashThread(LogBuffer& buffer, uint64_t thread) noexcept;
  void writeCrashFrame(LogBuffer& buffer, unsigned index, const char* module, uint64_t offset) noexcept;

  CrashTime crashTimeFromUnixSeconds(int64_t seconds) noexcept;

  // The clock of the crash handler. A test sets it to a fixed time to make two crashes land in the same second.
  extern CrashTime (*crashClock)() noexcept;

  // crash-YYYYMMDD-HHMMSS.log, with -<attempt> before the extension from the second attempt on. Returns the length, or 0 when
  // the buffer is too small.
  size_t crashLogName(char* buffer, size_t capacity, const CrashTime& time, unsigned attempt) noexcept;

  // The executable's folder when a file can be created there, otherwise the user's data folder (SDL_GetPrefPath, which creates it).
  std::filesystem::path chooseCrashFolder(const std::filesystem::path& executableFolder, const char* game);
}
