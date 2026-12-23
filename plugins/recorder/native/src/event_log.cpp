#include "oly/recorder/event_log.hpp"

#include <format>
#include <iterator>

#include "oly/core/assert.hpp"

namespace oly::recorder {

  void EventLog::add(std::string_view name, float x, float y, float value) {
    [[maybe_unused]] const bool isName = !name.empty() && name.find_first_of(",\"\r\n") == std::string_view::npos;

    OLY_ASSERT(isName, "EventLog::add: name \"{}\" is empty or holds a comma, a quote or a line break", name);

    if (!isRecording_) {
      return;
    }

    // std::format ignores the locale: the decimal mark is always a point.
    std::format_to(std::back_inserter(rows_), "{},{},{},{}\n", name, x, y, value);
  }

  void EventLog::reset(bool isRecording) noexcept {
    rows_.clear();
    isRecording_ = isRecording;
  }

  void EventLog::moveRowsTo(std::string& rows) {
    rows.append(rows_);
    rows_.clear();
  }

}
