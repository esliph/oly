#include "oly/core/assert.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace oly::core {

  namespace {

    void defaultHandler(const char* message) noexcept {
      std::fprintf(stderr, "%s\n", message);
      std::fflush(stderr);
      std::abort();
    }

    AssertHandler g_handler = &defaultHandler;

  }

  AssertHandler setAssertHandler(AssertHandler handler) noexcept {
    const AssertHandler previous = g_handler;

    g_handler = handler ? handler : &defaultHandler;

    return previous;
  }

  namespace detail {

    void assertFailFormatted(const char* expression, const char* file, int line, std::string_view format, std::format_args arguments) noexcept {
      const std::string message = std::vformat(format, arguments);
      const std::string fullMessage = std::format("OLY_ASSERT failed: {} | {} ({}:{})", expression, message, file, line);

      g_handler(fullMessage.c_str());
      std::abort();
    }

  }

}
