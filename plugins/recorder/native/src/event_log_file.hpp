#pragma once

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

namespace oly::recorder::detail {

  class EventLogFile {
   private:
    std::filesystem::path path_;
    std::ofstream stream_;

   public:
    // Creates the file and writes the header. Throws std::runtime_error with the path.
    explicit EventLogFile(std::filesystem::path path);

    // One line "seconds,row" for each line of rows. Throws std::runtime_error with the path.
    void write(double seconds, std::string_view rows);

    // The failure, when the file could not be written whole.
    std::optional<std::string> close();
  };

}
