#include "oly/assets/source.hpp"

namespace oly::assets {

  bool staysUnderRoot(std::string_view path) noexcept {
    const std::string_view filePart = path.substr(0, path.find('#'));
    const bool rooted = !filePart.empty() && (filePart.front() == '/' || filePart.front() == '\\');
    const bool drive = filePart.size() >= 2 && filePart[1] == ':';

    if (rooted || drive) {
      return false;
    }

    size_t start = 0;

    while (start <= filePart.size()) {
      const size_t end = filePart.find_first_of("/\\", start);
      const size_t length = end == std::string_view::npos ? std::string_view::npos : end - start;
      const std::string_view component = filePart.substr(start, length);

      if (component == "..") {
        return false;
      }

      if (end == std::string_view::npos) {
        break;
      }

      start = end + 1;
    }

    return true;
  }

}
