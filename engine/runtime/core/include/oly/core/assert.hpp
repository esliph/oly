#pragma once

#include <format>
#include <string_view>

#ifndef OLY_ENABLE_ASSERTS
#ifdef NDEBUG
#define OLY_ENABLE_ASSERTS 0
#else
#define OLY_ENABLE_ASSERTS 1
#endif
#endif

namespace oly::core {

  using AssertHandler = void (*)(const char* message) noexcept;

  // Installs the handler and returns the previous one; nullptr restores the default (writes to stderr and calls std::abort()).
  // If the handler returns, the process aborts anyway.
  AssertHandler setAssertHandler(AssertHandler handler) noexcept;

  namespace detail {

    [[noreturn]] void assertFailFormatted(const char* expression, const char* file, int line, std::string_view format, std::format_args arguments) noexcept;

    // The formatting stays out of line in assertFailFormatted, so a call site only builds the format_args.
    template <typename... Arguments>
    [[noreturn]] void assertFail(const char* expression, const char* file, int line, std::format_string<Arguments...> format, Arguments&&... arguments) noexcept {
      assertFailFormatted(expression, file, line, format.get(), std::make_format_args(arguments...));
    }

  }

}

#if OLY_ENABLE_ASSERTS
#define OLY_ASSERT(condition, ...)                                                  \
  do {                                                                              \
    if (!(condition)) {                                                             \
      ::oly::core::detail::assertFail(#condition, __FILE__, __LINE__, __VA_ARGS__); \
    }                                                                               \
  } while (0)
#else
#define OLY_ASSERT(condition, ...) \
  do {                             \
  } while (0)
#endif
