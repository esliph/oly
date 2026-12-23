#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "oly/core/stable_id.hpp"

namespace oly::schema {

  enum class ScalarType : uint8_t { F32,
                                    F64,
                                    I8,
                                    U8,
                                    I16,
                                    U16,
                                    I32,
                                    U32,
                                    I64,
                                    U64,
                                    Entity };

  enum class ActionKind : uint8_t { Button,
                                    Axis2d,
                                    Pointer };

  enum class TypeKind : uint8_t { Component,
                                  Tag,
                                  Event,
                                  Struct,
                                  Enum,
                                  Resource,
                                  Asset };

  enum class FieldKind : uint8_t { Scalar,
                                   Struct,
                                   Enum,
                                   Handle };

  // 1-based; the column counts bytes.
  struct SourceLocation {
    uint32_t line = 1;
    uint32_t column = 1;
  };

  // `scalar` is the field's scalar, or the storage of its enum. `typeNamespace` and `typeName` name the struct, the enum or
  // the asset of a handle.
  struct Field {
    std::string name{};
    FieldKind kind = FieldKind::Scalar;
    ScalarType scalar = ScalarType::F32;
    std::string typeNamespace{};
    std::string typeName{};
    uint32_t arrayLength = 0; // 0 when the field is not an array
    uint32_t offset = 0;
    SourceLocation location{};
    SourceLocation typeLocation{};
  };

  struct EnumValue {
    std::string name{};
    SourceLocation location{};
  };

  struct Layout {
    uint32_t size = 0;
    uint32_t alignment = 1;
  };

  // A tag, an enum (`values` and `storage` instead) and an asset have no `fields`, and an asset has no `layout`: the game
  // writes its C++ type. `hasPadding` also counts the padding of a struct the type holds.
  struct Type {
    TypeKind kind = TypeKind::Component;
    std::string name{};
    std::vector<Field> fields{};
    Layout layout{};
    SourceLocation location{};
    std::string namespaceName{};
    core::StableId stableId = core::NoStableId;
    std::vector<EnumValue> values{};
    ScalarType storage = ScalarType::U8;
    bool hasPadding = false;
  };

  struct Action {
    std::string name{};
    ActionKind kind = ActionKind::Button;
    SourceLocation location{};
    std::string namespaceName{};
    core::StableId stableId = core::NoStableId;
  };

  // A state of a machine: its qualified name is <namespace>::<name>.
  struct MachineState {
    std::string name{};
    SourceLocation location{};
    core::StableId stableId = core::NoStableId;
  };

  // A machine and its states in order. Its scope tag is the type machineTypeName(name), with the qualified name
  // <namespace>::<name>#scope.
  struct Machine {
    std::string name{};
    std::vector<MachineState> states{};
    SourceLocation location{};
    std::string namespaceName{};
    core::StableId stableId = core::NoStableId;
  };

  // A plugin whose file a merged schema merged. An engine plugin lives in oly::<name>, a public one in <name>.
  struct PluginInfo {
    std::string name;
    bool engine;
  };

  // Each group is in declaration order, which is its id order: the ComponentId order for `types`, the dispatch order for
  // `events`. A merged schema lists the plugins' declarations first, in install order, the order of `plugins`.
  struct Schema {
    std::string fileName{};
    std::string namespaceName{}; // empty in a merged schema, which holds several namespaces
    std::vector<Type> types{};
    std::vector<Type> events{};
    std::vector<Type> structs{};
    std::vector<Type> enums{};
    std::vector<Type> resources{};
    std::vector<Type> assets{};
    std::vector<Action> actions{};
    std::vector<Machine> machines{};
    std::vector<PluginInfo> plugins{};
  };

  // `uses` names the plugins whose namespaces the file may name, already transitive and each given before this one.
  struct PluginSource {
    std::string name;
    std::string fileName;
    std::string source;
    bool engine = false;
    std::vector<std::string> uses{};
  };

  // The engine's own .oly, whose declarations every file of a merged schema may name.
  struct AppSource {
    std::string fileName;
    std::string source;
  };

  inline constexpr std::string_view GameNamespace = "game";
  inline constexpr std::string_view AppNamespace = "app";

  inline constexpr std::size_t MaxStatesPerMachine = 32;

  // The name of the scope tag type of a machine: its name with the first letter upper-cased.
  std::string machineTypeName(std::string_view machineName);

  // A syntax or validation error in a .oly file; what() is "<file>:<line>:<column>: <message>".
  class SchemaError : public std::runtime_error {
   public:
    SchemaError(std::string_view fileName, SourceLocation location, std::string_view message);
  };

  // The .oly spelling: "f32", "entity", "button", "axis2d".
  std::string_view scalarTypeName(ScalarType type);
  std::string_view actionKindName(ActionKind kind);

  std::string_view typeKindName(TypeKind kind);

  const Type* findDataType(const Schema& schema, std::string_view name);
  const Type* findAsset(const Schema& schema, std::string_view name);

  // "<namespace>::<name>": the identity of a declaration, whose 64-bit FNV-1a is its stable id.
  std::string qualifiedName(std::string_view namespaceName, std::string_view name);

  std::string cppNamespace(const PluginInfo& plugin);

  // `fileName` prefixes the errors. `visible` holds the schemas of the namespaces the file may name. Throws SchemaError at the
  // first error.
  Schema parseSchema(std::string_view source, std::string_view fileName, std::string_view namespaceName = GameNamespace, std::span<const Schema* const> visible = {});

  // `hash` gives a qualified name its stable id (core::stableIdOf). Throws SchemaError when two qualified names get one
  // stable id or a name gets NoStableId.
  void checkStableIds(const Schema& schema, core::StableId (*hash)(std::string_view));

  // The order of `plugins` is the install order. Every file sees app; a plugin's file also sees its `uses`, the game's file
  // every plugin. Throws SchemaError at the first error of a file, of the plugin names or uses, or of checkStableIds.
  Schema mergeSchemas(std::span<const PluginSource> plugins, std::string_view gameSource, std::string_view gameFileName, const std::optional<AppSource>& app = std::nullopt);

}
