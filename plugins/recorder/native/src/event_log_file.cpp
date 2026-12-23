#include "event_log_file.hpp"

#include <format>
#include <stdexcept>
#include <utility>

#include "path_text.hpp"

namespace oly::recorder::detail {

  // Binary, so a line ends the same on every platform.
  EventLogFile::EventLogFile(std::filesystem::path path)
    : path_(std::move(path)),
      stream_(path_, std::ios::binary) {
    stream_ << "time,name,x,y,value\n";

    if (!stream_) {
      throw std::runtime_error("recorder: cannot create the event log " + pathText(path_));
    }
  }

  void EventLogFile::write(double seconds, std::string_view rows) {
    while (!rows.empty()) {
      const size_t length = rows.find('\n') + 1;

      stream_ << std::format("{:.6f},", seconds) << rows.substr(0, length);
      rows.remove_prefix(length);
    }

    if (!stream_) {
      throw std::runtime_error("recorder: cannot write the event log " + pathText(path_));
    }
  }

  std::optional<std::string> EventLogFile::close() {
    stream_.close();

    if (!stream_) {
      return "recorder: cannot write the event log " + pathText(path_);
    }

    return std::nullopt;
  }

}
