#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// Reads the subset of JSON that profiler::Plugin::writeTrace emits, and throws on anything else, so a malformed trace fails the test.
namespace trace_reader {

  struct Json {
    enum class Kind { Null,
                      Bool,
                      Number,
                      String,
                      Array,
                      Object };

    Kind kind = Kind::Null;
    std::string text;
    std::vector<Json> items;
    std::vector<std::string> keys;
    std::vector<Json> values;

    const Json* find(std::string_view key) const {
      for (size_t index = 0; index < keys.size(); ++index) {
        if (keys[index] == key) {
          return &values[index];
        }
      }

      return nullptr;
    }

    const Json& at(std::string_view key) const {
      const Json* value = find(key);

      if (value == nullptr) {
        throw std::runtime_error("trace_reader: missing key " + std::string(key));
      }

      return *value;
    }
  };

  class Parser {
   private:
    std::string_view text_;
    size_t position_ = 0;

   public:
    explicit Parser(std::string_view text)
      : text_(text) {}

    Json parseDocument() {
      Json value = parseValue();

      skipSpace();

      if (position_ != text_.size()) {
        fail("trailing characters");
      }

      return value;
    }

   private:
    [[noreturn]] void fail(const char* reason) const {
      throw std::runtime_error(std::string("trace_reader: ") + reason + " at " + std::to_string(position_));
    }

    bool atSpace() const {
      if (position_ >= text_.size()) {
        return false;
      }

      const char character = text_[position_];

      return character == ' ' || character == '\n' || character == '\r' || character == '\t';
    }

    bool atNumberCharacter() const {
      if (position_ >= text_.size()) {
        return false;
      }

      const char character = text_[position_];

      return character == '-' || character == '.' || (character >= '0' && character <= '9');
    }

    void skipSpace() {
      while (atSpace()) {
        ++position_;
      }
    }

    char peek() {
      skipSpace();

      if (position_ >= text_.size()) {
        fail("unexpected end");
      }

      return text_[position_];
    }

    void expect(char character) {
      if (peek() != character) {
        fail("unexpected character");
      }

      ++position_;
    }

    bool consume(std::string_view word) {
      if (text_.substr(position_, word.size()) != word) {
        return false;
      }

      position_ += word.size();

      return true;
    }

    Json parseValue() {
      const char character = peek();

      if (character == '{') {
        return parseObject();
      }

      if (character == '[') {
        return parseArray();
      }

      Json value;

      if (character == '"') {
        value.kind = Json::Kind::String;
        value.text = parseString();
      } else if (consume("true") || consume("false")) {
        value.kind = Json::Kind::Bool;
      } else if (consume("null")) {
        value.kind = Json::Kind::Null;
      } else {
        value.kind = Json::Kind::Number;
        value.text = parseNumber();
      }

      return value;
    }

    Json parseObject() {
      Json value;
      value.kind = Json::Kind::Object;

      expect('{');

      if (peek() == '}') {
        ++position_;
        return value;
      }

      while (true) {
        peek();
        value.keys.push_back(parseString());
        expect(':');
        value.values.push_back(parseValue());

        if (peek() == ',') {
          ++position_;
          continue;
        }

        expect('}');

        return value;
      }
    }

    Json parseArray() {
      Json value;
      value.kind = Json::Kind::Array;

      expect('[');

      if (peek() == ']') {
        ++position_;
        return value;
      }

      while (true) {
        value.items.push_back(parseValue());

        if (peek() == ',') {
          ++position_;
          continue;
        }

        expect(']');

        return value;
      }
    }

    std::string parseNumber() {
      const size_t start = position_;

      while (atNumberCharacter()) {
        ++position_;
      }

      if (position_ == start) {
        fail("expected a value");
      }

      return std::string(text_.substr(start, position_ - start));
    }

    std::string parseString() {
      expect('"');

      std::string result;

      while (position_ < text_.size() && text_[position_] != '"') {
        const char character = text_[position_++];

        if (static_cast<unsigned char>(character) < 0x20) {
          fail("raw control character in a string");
        }

        if (character != '\\') {
          result += character;
          continue;
        }

        if (position_ >= text_.size()) {
          fail("unterminated escape");
        }

        const char escaped = text_[position_++];

        switch (escaped) {
          case '"':
          case '\\':
          case '/':
            result += escaped;
            break;
          case 'n':
            result += '\n';
            break;
          case 'r':
            result += '\r';
            break;
          case 't':
            result += '\t';
            break;
          case 'b':
            result += '\b';
            break;
          case 'f':
            result += '\f';
            break;
          case 'u':
            result += parseUnicodeEscape();
            break;
          default:
            fail("unknown escape");
        }
      }

      if (position_ >= text_.size()) {
        fail("unterminated string");
      }

      ++position_;

      return result;
    }

    static int hexDigitOf(char character) {
      if (character >= 'a') {
        return character - 'a' + 10;
      }

      if (character >= 'A') {
        return character - 'A' + 10;
      }

      return character - '0';
    }

    char parseUnicodeEscape() {
      if (position_ + 4 > text_.size()) {
        fail("short unicode escape");
      }

      unsigned code = 0;

      for (int digit = 0; digit < 4; ++digit) {
        const char character = text_[position_++];

        code = code * 16 + static_cast<unsigned>(hexDigitOf(character));
      }

      if (code > 0x7f) {
        fail("the writer only escapes control characters");
      }

      return static_cast<char>(code);
    }
  };

  struct Event {
    std::string name;
    std::string category;
    std::string phase;
    std::string timestamp;
    std::string duration;
    uint32_t thread = 0;
    Json args;
  };

  inline Json parse(std::string_view text) {
    return Parser(text).parseDocument();
  }

  // "1234.567" is 1 234 567 ns.
  inline uint64_t nanosecondsOf(const std::string& microseconds) {
    const size_t dot = microseconds.find('.');

    if (dot == std::string::npos || microseconds.size() - dot != 4) {
      throw std::runtime_error("trace_reader: a time needs exactly three decimals: " + microseconds);
    }

    return std::stoull(microseconds.substr(0, dot)) * 1000 + std::stoull(microseconds.substr(dot + 1));
  }

  inline std::vector<Event> eventsOf(const Json& document) {
    std::vector<Event> events;

    for (const Json& item : document.at("traceEvents").items) {
      Event event;
      event.name = item.at("name").text;
      event.phase = item.at("ph").text;
      event.thread = static_cast<uint32_t>(std::stoul(item.at("tid").text));
      event.args = item.at("args");

      if (event.phase == "X") {
        event.category = item.at("cat").text;
        event.timestamp = item.at("ts").text;
        event.duration = item.at("dur").text;
      }

      events.push_back(std::move(event));
    }

    return events;
  }

}
