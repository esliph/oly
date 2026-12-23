#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

struct SDL_IOStream;
struct SDL_Process;

namespace oly::recorder::detail {

  // The process that turns the images into the video: it reads them from its standard input. It has no shell, its errors go to
  // the errors of the game and its output is dropped.
  class Encoder {
   private:
    SDL_Process* process_ = nullptr;
    SDL_IOStream* input_ = nullptr;

   public:
    // command is the program, then its arguments, all in UTF-8. Throws std::runtime_error when the process does not start.
    explicit Encoder(const std::vector<std::string>& command);
    ~Encoder();
    Encoder(const Encoder&) = delete;
    Encoder& operator=(const Encoder&) = delete;

    // Waits while the process reads; false when it stopped reading.
    bool write(std::span<const uint8_t> bytes) noexcept;

    // Ends the input and waits for the process. Returns its exit code, below 0 for the signal that ended it, or nothing when the
    // wait failed. Call it once, with no write after it.
    std::optional<int> close() noexcept;
  };

}
