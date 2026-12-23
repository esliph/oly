#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "oly/schema/schema.hpp"
#include "resolution.hpp"
#include "validation.hpp"

namespace oly::schema {

  namespace {

    enum class TokenKind { Word,
                           LeftBrace,
                           RightBrace,
                           LeftBracket,
                           RightBracket,
                           Colon,
                           DoubleColon,
                           Semicolon,
                           Comma,
                           Less,
                           Greater,
                           End };

    constexpr uint32_t MaxArrayLength = 65535;

    struct Token {
      TokenKind kind = TokenKind::End;
      std::string text{};
      SourceLocation location{};
    };

    std::string describe(const Token& token) {
      return token.kind == TokenKind::End ? "end of file" : "\"" + token.text + "\"";
    }

    bool isWordCharacter(char character) {
      return (character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9') || character == '_';
    }

    bool isWhitespace(char character) {
      return character == ' ' || character == '\t' || character == '\r' || character == '\n';
    }

    class Lexer {
     private:
      std::string_view source_;
      std::string_view fileName_;
      std::size_t position_ = 0;
      SourceLocation location_{};

     public:
      Lexer(std::string_view source, std::string_view fileName)
        : source_(source),
          fileName_(fileName) {}

      Token next() {
        skipTrivia();

        const SourceLocation start = location_;

        if (position_ >= source_.size()) {
          return {TokenKind::End, {}, start};
        }

        const char character = source_[position_];

        if (isWordCharacter(character)) {
          std::string word;

          while (position_ < source_.size() && isWordCharacter(source_[position_])) {
            word += source_[position_];
            advance();
          }

          return {TokenKind::Word, std::move(word), start};
        }

        const std::optional<TokenKind> punctuation = punctuationKind(character);

        if (!punctuation) {
          throw SchemaError(fileName_, start, std::string("unexpected character '") + character + "'");
        }

        advance();

        const bool isDoubleColon = *punctuation == TokenKind::Colon && position_ < source_.size() && source_[position_] == ':';

        if (isDoubleColon) {
          advance();
          return {TokenKind::DoubleColon, "::", start};
        }

        return {*punctuation, std::string(1, character), start};
      }

     private:
      static std::optional<TokenKind> punctuationKind(char character) {
        switch (character) {
          case '{':
            return TokenKind::LeftBrace;
          case '}':
            return TokenKind::RightBrace;
          case '[':
            return TokenKind::LeftBracket;
          case ']':
            return TokenKind::RightBracket;
          case ':':
            return TokenKind::Colon;
          case ';':
            return TokenKind::Semicolon;
          case ',':
            return TokenKind::Comma;
          case '<':
            return TokenKind::Less;
          case '>':
            return TokenKind::Greater;
          default:
            return std::nullopt;
        }
      }

      void advance() {
        if (source_[position_] == '\n') {
          ++location_.line;
          location_.column = 1;
        } else {
          ++location_.column;
        }

        ++position_;
      }

      void skipTrivia() {
        while (position_ < source_.size()) {
          const char character = source_[position_];

          if (character == '#') {
            while (position_ < source_.size() && source_[position_] != '\n') {
              advance();
            }
          } else if (isWhitespace(character)) {
            advance();
          } else {
            return;
          }
        }
      }
    };

    class Parser {
     private:
      Lexer lexer_;
      std::string_view fileName_;
      Token current_;
      Schema schema_{};

     public:
      Parser(std::string_view source, std::string_view fileName)
        : lexer_(source, fileName),
          fileName_(fileName),
          current_(lexer_.next()) {
        schema_.fileName = std::string(fileName);
      }

      Schema parse() {
        while (current_.kind != TokenKind::End) {
          parseDeclaration();
        }

        return std::move(schema_);
      }

     private:
      [[noreturn]] void fail(SourceLocation location, const std::string& message) const {
        throw SchemaError(fileName_, location, message);
      }

      void advance() {
        current_ = lexer_.next();
      }

      Token take(TokenKind kind, const std::string& expectation) {
        if (current_.kind != kind) {
          fail(current_.location, expectation + ", found " + describe(current_));
        }

        Token taken = std::move(current_);

        advance();

        return taken;
      }

      void parseDeclaration() {
        if (current_.kind != TokenKind::Word) {
          fail(current_.location, "expected a declaration, found " + describe(current_));
        }

        const std::string keyword = current_.text;

        if (keyword == "component") {
          advance();
          parseTypeWithFields(TypeKind::Component, keyword);
        } else if (keyword == "event") {
          advance();
          parseTypeWithFields(TypeKind::Event, keyword);
        } else if (keyword == "struct") {
          advance();
          parseTypeWithFields(TypeKind::Struct, keyword);
        } else if (keyword == "resource") {
          advance();
          parseTypeWithFields(TypeKind::Resource, keyword);
        } else if (keyword == "enum") {
          advance();
          parseEnum();
        } else if (keyword == "tag") {
          advance();
          parseTag();
        } else if (keyword == "action") {
          advance();
          parseAction();
        } else if (keyword == "machine") {
          advance();
          parseMachine();
        } else if (keyword == "asset") {
          advance();
          parseAsset();
        } else {
          fail(current_.location, "unknown declaration \"" + keyword + "\"; use component, tag, event, action, machine, struct, enum, resource or asset");
        }
      }

      void parseMachine() {
        const Token name = take(TokenKind::Word, "expected a machine name after machine");

        take(TokenKind::LeftBrace, "expected \"{\" after machine " + name.text);

        Machine machine;
        machine.name = name.text;
        machine.location = name.location;

        while (current_.kind != TokenKind::RightBrace) {
          const Token state = take(TokenKind::Word, "expected a state name in machine " + name.text);

          machine.states.push_back({state.text, state.location, core::NoStableId});

          if (current_.kind == TokenKind::Comma) {
            advance();
          } else if (current_.kind != TokenKind::RightBrace) {
            fail(current_.location, "expected \",\" or \"}\" after state " + state.text + ", found " + describe(current_));
          }
        }

        advance();
        schema_.machines.push_back(std::move(machine));
      }

      void parseEnum() {
        const Token name = take(TokenKind::Word, "expected an enum name after enum");

        take(TokenKind::LeftBrace, "expected \"{\" after enum " + name.text);

        Type type{TypeKind::Enum, name.text, {}, {}, name.location};

        while (current_.kind != TokenKind::RightBrace) {
          const Token value = take(TokenKind::Word, "expected a value name in enum " + name.text);

          type.values.push_back({value.text, value.location});

          if (current_.kind == TokenKind::Comma) {
            advance();
          } else if (current_.kind != TokenKind::RightBrace) {
            fail(current_.location, "expected \",\" or \"}\" after value " + value.text + ", found " + describe(current_));
          }
        }

        advance();
        schema_.enums.push_back(std::move(type));
      }

      void parseTag() {
        const Token name = take(TokenKind::Word, "expected a type name after tag");

        schema_.types.push_back({TypeKind::Tag, name.text, {}, {}, name.location});
      }

      void parseAsset() {
        const Token name = take(TokenKind::Word, "expected an asset name after asset");

        schema_.assets.push_back({TypeKind::Asset, name.text, {}, {}, name.location});
      }

      void parseTypeWithFields(TypeKind kind, const std::string& keyword) {
        const Token name = take(TokenKind::Word, "expected a type name after " + keyword);

        take(TokenKind::LeftBrace, "expected \"{\" after " + keyword + " " + name.text);

        Type type{kind, name.text, {}, {}, name.location};

        parseFields(type);
        groupOf(kind).push_back(std::move(type));
      }

      std::vector<Type>& groupOf(TypeKind kind) {
        switch (kind) {
          case TypeKind::Event:
            return schema_.events;
          case TypeKind::Struct:
            return schema_.structs;
          case TypeKind::Resource:
            return schema_.resources;
          default:
            return schema_.types;
        }
      }

      void parseFields(Type& type) {
        while (current_.kind != TokenKind::RightBrace) {
          const Token name = take(TokenKind::Word, "expected a field name in " + type.name);

          take(TokenKind::Colon, "expected \":\" after field " + name.text);

          Field field;
          field.name = name.text;
          field.location = name.location;

          parseFieldType(field, type.name);
          type.fields.push_back(std::move(field));

          if (current_.kind == TokenKind::Comma) {
            advance();
          } else if (current_.kind != TokenKind::RightBrace) {
            fail(current_.location, "expected \",\" or \"}\" after field " + name.text + ", found " + describe(current_));
          }
        }

        advance();
      }

      void parseFieldType(Field& field, const std::string& typeName) {
        if (current_.kind != TokenKind::LeftBracket) {
          parseElement(field);
          return;
        }

        advance();

        if (current_.kind == TokenKind::LeftBracket) {
          fail(current_.location, "field " + field.name + " in " + typeName + ": an array element is a scalar, a struct, an enum or a handle, not an array");
        }

        parseElement(field);
        take(TokenKind::Semicolon, "expected \";\" after the element of field " + field.name);

        const Token length = take(TokenKind::Word, "expected an array length for field " + field.name);

        field.arrayLength = arrayLengthOf(length, field.name, typeName);
        take(TokenKind::RightBracket, "expected \"]\" after the array length of field " + field.name);
      }

      void parseElement(Field& field) {
        const Token first = take(TokenKind::Word, "expected a type for field " + field.name);

        field.typeLocation = first.location;

        // `handle` is a keyword only before `<`, so a field may still be named handle.
        if (first.text == "handle" && current_.kind == TokenKind::Less) {
          parseHandle(field);
          return;
        }

        if (current_.kind == TokenKind::DoubleColon) {
          advance();
          field.typeNamespace = first.text;
          field.typeName = take(TokenKind::Word, "expected a type name after \"" + first.text + "::\"").text;
        } else if (const std::optional<ScalarType> scalar = scalarTypeOf(first.text)) {
          field.scalar = *scalar;
        } else {
          field.typeName = first.text;
        }
      }

      void parseHandle(Field& field) {
        advance();

        const Token first = take(TokenKind::Word, "expected an asset name in the handle of field " + field.name);

        field.kind = FieldKind::Handle;
        field.typeLocation = first.location;
        field.typeName = first.text;

        if (current_.kind == TokenKind::DoubleColon) {
          advance();
          field.typeNamespace = first.text;
          field.typeName = take(TokenKind::Word, "expected an asset name after \"" + first.text + "::\"").text;
        }

        take(TokenKind::Greater, "expected \">\" after the asset of field " + field.name);
      }

      static std::optional<ScalarType> scalarTypeOf(const std::string& text) {
        for (int index = 0; index <= static_cast<int>(ScalarType::Entity); ++index) {
          if (scalarTypeName(static_cast<ScalarType>(index)) == text) {
            return static_cast<ScalarType>(index);
          }
        }

        return std::nullopt;
      }

      uint32_t arrayLengthOf(const Token& token, const std::string& fieldName, const std::string& typeName) const {
        const bool isDecimal = token.text.size() <= 5 && std::all_of(token.text.begin(), token.text.end(), [](char character) static { return character >= '0' && character <= '9'; });
        const uint32_t length = isDecimal ? static_cast<uint32_t>(std::stoul(token.text)) : 0;

        if (length < 1 || length > MaxArrayLength) {
          fail(token.location, "array length \"" + token.text + "\" of field " + fieldName + " in " + typeName + ": use an integer from 1 to " + std::to_string(MaxArrayLength));
        }

        return length;
      }

      void parseAction() {
        const Token name = take(TokenKind::Word, "expected an action name after action");

        take(TokenKind::Colon, "expected \":\" after action " + name.text);

        const Token kindToken = take(TokenKind::Word, "expected an action kind for " + name.text);

        schema_.actions.push_back({name.text, actionKindOf(kindToken, name.text), name.location});
      }

      ActionKind actionKindOf(const Token& token, const std::string& actionName) const {
        for (int index = 0; index <= static_cast<int>(ActionKind::Pointer); ++index) {
          if (actionKindName(static_cast<ActionKind>(index)) == token.text) {
            return static_cast<ActionKind>(index);
          }
        }

        fail(token.location, "action " + actionName + ": unknown kind \"" + token.text + "\"; use button, axis2d or pointer");
      }
    };

  }

  Schema parseSchema(std::string_view source, std::string_view fileName, std::string_view namespaceName, std::span<const Schema* const> visible) {
    Schema schema = Parser(source, fileName).parse();
    schema.namespaceName = std::string(namespaceName);

    validateSchema(schema);
    resolveSchema(schema, namespaceName, visible);

    for (Action& action : schema.actions) {
      action.namespaceName = std::string(namespaceName);
      action.stableId = core::stableIdOf(qualifiedName(namespaceName, action.name));
    }

    for (Machine& machine : schema.machines) {
      machine.namespaceName = std::string(namespaceName);
      machine.stableId = core::stableIdOf(qualifiedName(namespaceName, machine.name));

      for (MachineState& state : machine.states) {
        state.stableId = core::stableIdOf(qualifiedName(namespaceName, state.name));
      }
    }

    return schema;
  }

}
