#include <cstdint>
#include <expected>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <doctest/doctest.h>

namespace {
  enum class Shade : uint8_t { Light = 3, Dark = 7 };

  class Holder {
   private:
    std::vector<int> values_{1, 2, 3};
    std::unique_ptr<int> owned_ = std::make_unique<int>(5);

   public:
    auto& values(this auto& self) noexcept {
      return self.values_;
    }

    template <typename Self>
    auto& owned(this Self& self) noexcept {
      return std::forward_like<Self&>(*self.owned_);
    }
  };

  std::expected<int, std::string> parseDigit(char character) {
    if (character < '0' || character > '9') {
      return std::unexpected("not a digit: " + std::string(1, character));
    }

    return character - '0';
  }

  std::string_view shadeName(Shade shade) {
    switch (shade) {
      case Shade::Light: return "light";
      case Shade::Dark: return "dark";
    }

    std::unreachable();
  }
}

static_assert(std::is_same_v<decltype(std::declval<Holder&>().values()), std::vector<int>&>);
static_assert(std::is_same_v<decltype(std::declval<const Holder&>().values()), const std::vector<int>&>);
static_assert(std::is_same_v<decltype(std::declval<Holder&>().owned()), int&>);
static_assert(std::is_same_v<decltype(std::declval<const Holder&>().owned()), const int&>);
static_assert(std::is_same_v<decltype(std::to_underlying(Shade::Dark)), uint8_t>);

TEST_CASE("deducing this reaches the members of a const and a mutable object") {
  Holder holder;
  const Holder& view = holder;

  holder.values().push_back(4);

  CHECK(view.values().size() == 4);
  CHECK(view.owned() == 5);
}

TEST_CASE("std::expected carries a value through and_then and a message through transform_error") {
  const auto doubled = [](int digit) { return std::expected<int, std::string>(digit * 2); };
  const auto prefixed = [](const std::string& error) { return "parse: " + error; };

  const std::expected<int, std::string> value = parseDigit('7').and_then(doubled);
  const std::expected<int, std::string> error = parseDigit('x').transform_error(prefixed);

  CHECK(value == 14);
  CHECK(error.error() == "parse: not a digit: x");
}

TEST_CASE("std::unreachable closes a switch over every enumerator") {
  CHECK(shadeName(Shade::Light) == "light");
  CHECK(shadeName(Shade::Dark) == "dark");
}

TEST_CASE("std::to_underlying gives the enumerator's value") {
  CHECK(std::to_underlying(Shade::Dark) == 7);
}

TEST_CASE("std::ranges::to builds a container from a view") {
  const auto square = [](int value) { return value * value; };

  const std::vector<int> squares = std::views::iota(1, 4) | std::views::transform(square) | std::ranges::to<std::vector>();

  CHECK(squares == std::vector<int>{1, 4, 9});
}

TEST_CASE("contains finds a substring in a string and a string_view") {
  const std::string text = "frame phase";
  const std::string_view view = text;

  CHECK(text.contains("phase"));
  CHECK(view.contains("frame"));
  CHECK_FALSE(view.contains("step"));
}
