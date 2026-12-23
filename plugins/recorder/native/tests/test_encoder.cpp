// Stands in for ffmpeg: takes its command line and writes the arguments to <path>.arguments, one a line, and its standard input
// to <path>, where <path> is the last argument without "file:". It fails on request:
//   --exit-after <bytes>   ends once it has read that many bytes
//   --exit-code <code>     ends with that code instead of 0
//   --discard              reads its input and writes no file
#include <SDL3/SDL_main.h>

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {

  uint64_t numberOf(std::string_view text) {
    uint64_t value = 0;

    std::from_chars(text.data(), text.data() + text.size(), value);

    return value;
  }

  // SDL_main.h gives the arguments in UTF-8 on every platform.
  std::filesystem::path pathOf(std::string_view text) {
    return std::u8string(text.begin(), text.end());
  }

}

int main(int argumentCount, char** arguments) {
  uint64_t exitAfter = 0;
  int exitCode = 0;
  bool discards = false;

  for (int index = 1; index < argumentCount; ++index) {
    const std::string_view argument = arguments[index];

    if (argument == "--exit-after") {
      exitAfter = numberOf(arguments[index + 1]);
    } else if (argument == "--exit-code") {
      exitCode = static_cast<int>(numberOf(arguments[index + 1]));
    } else if (argument == "--discard") {
      discards = true;
    }
  }

  std::ofstream output;

  if (!discards) {
    constexpr std::string_view Protocol = "file:";

    const std::string_view path = std::string_view(arguments[argumentCount - 1]).substr(Protocol.size());
    std::filesystem::path listPath = pathOf(path);

    listPath += ".arguments";

    std::ofstream list(listPath, std::ios::binary);

    for (int index = 1; index < argumentCount; ++index) {
      list << arguments[index] << '\n';
    }

    output.open(pathOf(path), std::ios::binary);
  }

#ifdef _WIN32
  _setmode(_fileno(stdin), _O_BINARY);
#endif

  std::vector<char> buffer(1 << 16);
  uint64_t total = 0;

  while (const size_t count = std::fread(buffer.data(), 1, buffer.size(), stdin)) {
    output.write(buffer.data(), static_cast<std::streamsize>(count));
    total += count;

    if (exitAfter != 0 && total >= exitAfter) {
      break;
    }
  }

  return exitCode;
}
