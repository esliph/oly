#pragma once

#include <string>
#include <string_view>

namespace oly::recorder {

  class Plugin;

  namespace detail {

    class Recording;

  }

  // A World resource the plugin always inserts: what a recording logs of the game, one CSV row for each entry.
  class EventLog {
   private:
    friend class Plugin;
    friend class detail::Recording;

    std::string rows_; // "name,x,y,value\n" for each entry the plugin has not taken yet
    bool isRecording_ = false;

   public:
    // Does nothing when the log is off. A name that is empty or holds a comma, a quote or a line break is a contract error.
    // Parallel systems that add need an order, as with any resource: add from handlers.
    void add(std::string_view name, float x = 0.0f, float y = 0.0f, float value = 0.0f);

   private:
    void reset(bool isRecording) noexcept;
    void moveRowsTo(std::string& rows);
  };

}
