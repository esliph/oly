#include "encoder.hpp"

#include <SDL3/SDL.h>

#ifdef SDL_PLATFORM_WINDOWS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#endif

#include <stdexcept>

namespace oly::recorder::detail {

  namespace {

    [[noreturn]] void fail(const std::string& program) {
      throw std::runtime_error("recorder: cannot start the encoder " + program + ": " + SDL_GetError());
    }

    // SDL leaves its end of the pipe non-blocking, so a full pipe would make the writer spin or sleep. Blocking, the slower side
    // paces the game.
    bool setBlocking(SDL_IOStream* input) {
      const SDL_PropertiesID properties = SDL_GetIOProperties(input);

#ifdef SDL_PLATFORM_WINDOWS
      void* pipe = SDL_GetPointerProperty(properties, SDL_PROP_IOSTREAM_WINDOWS_HANDLE_POINTER, INVALID_HANDLE_VALUE);
      DWORD mode = PIPE_WAIT;

      return SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr) != 0 || SDL_SetError("SetNamedPipeHandleState failed");
#else
      const int descriptor = static_cast<int>(SDL_GetNumberProperty(properties, SDL_PROP_IOSTREAM_FILE_DESCRIPTOR_NUMBER, -1));
      const int flags = fcntl(descriptor, F_GETFL);

      return (flags != -1 && fcntl(descriptor, F_SETFL, flags & ~O_NONBLOCK) != -1) || SDL_SetError("fcntl failed");
#endif
    }

    // A game with no console has no error output to hand over, and SDL would refuse to start the process.
    SDL_ProcessIO errorOutput() {
#ifdef SDL_PLATFORM_WINDOWS
      const HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);

      if (handle == nullptr || handle == INVALID_HANDLE_VALUE) {
        return SDL_PROCESS_STDIO_NULL;
      }
#endif

      return SDL_PROCESS_STDIO_INHERITED;
    }

  }

  Encoder::Encoder(const std::vector<std::string>& command) {
    std::vector<const char*> arguments;

    for (const std::string& argument : command) {
      arguments.push_back(argument.c_str());
    }

    arguments.push_back(nullptr);

    const SDL_PropertiesID properties = SDL_CreateProperties();

    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, arguments.data());
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, errorOutput());

    process_ = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);

    if (process_ == nullptr) {
      fail(command.front());
    }

    input_ = SDL_GetProcessInput(process_);

    if (input_ == nullptr || !setBlocking(input_)) {
      SDL_KillProcess(process_, true);
      SDL_DestroyProcess(process_);
      fail(command.front());
    }
  }

  Encoder::~Encoder() {
    close();
  }

  bool Encoder::write(std::span<const uint8_t> bytes) noexcept {
    while (!bytes.empty()) {
      const size_t written = SDL_WriteIO(input_, bytes.data(), bytes.size());

      if (written == 0) {
        return false;
      }

      bytes = bytes.subspan(written);
    }

    return true;
  }

  std::optional<int> Encoder::close() noexcept {
    if (process_ == nullptr) {
      return std::nullopt;
    }

    SDL_CloseIO(input_);

    int exitCode = 0;
    const bool waited = SDL_WaitProcess(process_, true, &exitCode);

    SDL_DestroyProcess(process_);
    process_ = nullptr;
    input_ = nullptr;

    return waited ? std::optional<int>(exitCode) : std::nullopt;
  }

}
