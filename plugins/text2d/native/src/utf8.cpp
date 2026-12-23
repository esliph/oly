#include "utf8.hpp"

#include <cstddef>
#include <cstdint>

namespace oly::text2d {

  namespace {

    struct Sequence {
      size_t length;
      char32_t leadBits;
      // A smaller code point written with this length is overlong.
      char32_t smallest;
    };

    Sequence sequenceOf(uint8_t lead) {
      if (lead < 0x80) {
        return {1, lead, 0};
      }

      if ((lead & 0xE0) == 0xC0) {
        return {2, static_cast<char32_t>(lead & 0x1F), 0x80};
      }

      if ((lead & 0xF0) == 0xE0) {
        return {3, static_cast<char32_t>(lead & 0x0F), 0x800};
      }

      if ((lead & 0xF8) == 0xF0) {
        return {4, static_cast<char32_t>(lead & 0x07), 0x10000};
      }

      return {0, 0, 0};
    }

    bool isSurrogate(char32_t codePoint) {
      return codePoint >= 0xD800 && codePoint <= 0xDFFF;
    }

  }

  char32_t decodeNext(std::string_view& text) noexcept {
    const Sequence sequence = sequenceOf(static_cast<uint8_t>(text.front()));
    char32_t codePoint = sequence.leadBits;
    bool isValid = sequence.length != 0 && sequence.length <= text.size();

    for (size_t index = 1; isValid && index < sequence.length; ++index) {
      const uint8_t byte = static_cast<uint8_t>(text[index]);

      isValid = (byte & 0xC0) == 0x80;
      codePoint = codePoint << 6 | static_cast<char32_t>(byte & 0x3F);
    }

    isValid = isValid && codePoint >= sequence.smallest && codePoint < InvalidCodePoint && !isSurrogate(codePoint);
    text.remove_prefix(isValid ? sequence.length : 1);

    return isValid ? codePoint : InvalidCodePoint;
  }

}
