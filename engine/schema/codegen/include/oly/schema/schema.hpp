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
  // the asset of a handle when `kind` is not Scalar; `typeLocation` is where the type was written.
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

  // A component, a tag (no fields), an event, a struct, an enum (no fields: `values` and `storage` instead), a resource or
  // an asset (no fields and no layout: the game writes its C++ type).
  // `location` is the name's. `namespaceName` is the plugin's name, or "game" for the game's own file: the plugin's header
  // defines the plugin's types, the game's header the game's. A type has padding when its fields do not fill its size, or a
  // struct it holds has padding.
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

  // Each group in declaration order, which is its id order: the ComponentId order for `types`, the dispatch order for
  // `events`, and the declaration order for `actions`, `machines` and `assets`. A merged schema lists the plugins' declarations
  // first, in install order, and `plugins` names the plugins whose files it merged, in that order.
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

  // A plugin's .oly: `fileName` prefixes its errors. `uses` names the plugins whose namespaces the file may name, already
  // transitive and each given before this one.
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

  // "component", "tag", "event", "struct", "enum", "resource" or "asset".
  std::string_view typeKindName(TypeKind kind);

  // A struct or an enum of the schema by its short name, or nullptr.
  const Type* findDataType(const Schema& schema, std::string_view name);

  // An asset of the schema by its short name, or nullptr.
  const Type* findAsset(const Schema& schema, std::string_view name);

  // "<namespace>::<name>": the identity of a declaration, whose 64-bit FNV-1a is its stable id.
  std::string qualifiedName(std::string_view namespaceName, std::string_view name);

  // The C++ namespace of a plugin's types: oly::<name> for an engine plugin, <name> for a public one.
  std::string cppNamespace(const PluginInfo& plugin);

  // Parses, validates and lays out a .oly source of `namespaceName`, and gives each declaration its stable id.
  // `fileName` prefixes the errors and is kept in the Schema. `visible` holds the schemas of the namespaces the file may
  // name. Throws SchemaError at the first error.
  Schema parseSchema(std::string_view source, std::string_view fileName, std::string_view namespaceName = GameNamespace, std::span<const Schema* const> visible = {});

  // `hash` is the function that gives a qualified name its stable id (core::stableIdOf). Throws SchemaError naming both
  // declarations when two qualified names get one stable id, and naming the declaration whose id is NoStableId.
  void checkStableIds(const Schema& schema, core::StableId (*hash)(std::string_view));

  // Merges `app` first, as the engine plugin of that name, then the plugins in the given order (the install order), then
  // the game. Every file sees app; a plugin's file also sees the namespaces of its `uses`, the game's file every plugin.
  // With no app and no plugins the result equals parseSchema. Throws SchemaError at the first error of any file, when a
  // plugin is named game, app or oly or twice, when a plugin uses one not given before it, and when two qualified names
  // share a stable id.
  Schema mergeSchemas(std::span<const PluginSource> plugins, std::string_view gameSource, std::string_view gameFileName, const std::optional<AppSource>& app = std::nullopt);
}
