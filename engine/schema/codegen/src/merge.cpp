#include <algorithm>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "oly/core/stable_id.hpp"
#include "oly/schema/schema.hpp"
#include "validation.hpp"

namespace oly::schema {

  namespace {

    constexpr std::string_view reservedNamespaces[] = {GameNamespace, AppNamespace, "oly"};

    bool isPluginName(std::string_view name) {
      const auto isLower = [](char character) static { return character >= 'a' && character <= 'z'; };
      const auto isDigit = [](char character) static { return character >= '0' && character <= '9'; };
      const auto isNameCharacter = [&](char character) { return isLower(character) || isDigit(character) || character == '_'; };

      return !name.empty() && isLower(name.front()) && std::all_of(name.begin(), name.end(), isNameCharacter);
    }

    // Every plugin name becomes a C++ namespace.
    void checkPluginNames(std::span<const PluginSource> plugins) {
      std::set<std::string_view> seen;

      for (const PluginSource& plugin : plugins) {
        if (!isPluginName(plugin.name)) {
          throw SchemaError(plugin.fileName, {}, "plugin name \"" + plugin.name + "\": use [a-z][a-z0-9_]*");
        }

        const bool isReserved = std::find(std::begin(reservedNamespaces), std::end(reservedNamespaces), plugin.name) != std::end(reservedNamespaces);

        if (isReserved) {
          throw SchemaError(plugin.fileName, {}, "plugin name \"" + plugin.name + "\" is reserved: game, app and oly belong to the engine and the game");
        }

        if (!seen.insert(plugin.name).second) {
          throw SchemaError(plugin.fileName, {}, "plugin \"" + plugin.name + "\" is listed twice");
        }
      }
    }

    void append(std::vector<Type>& merged, std::vector<Type>& types) {
      for (Type& type : types) {
        merged.push_back(std::move(type));
      }
    }

    void appendTypes(Schema& merged, Schema& schema) {
      append(merged.types, schema.types);
      append(merged.events, schema.events);
      append(merged.structs, schema.structs);
      append(merged.enums, schema.enums);
      append(merged.resources, schema.resources);
      append(merged.assets, schema.assets);
    }

    const Schema* findParsed(std::span<const PluginSource> plugins, const std::vector<Schema>& parsed, std::string_view name) {
      for (const auto& [plugin, schema] : std::views::zip(plugins, parsed)) {
        if (plugin.name == name) {
          return &schema;
        }
      }

      return nullptr;
    }

    std::vector<const Schema*> visibleTo(const PluginSource& plugin, std::span<const PluginSource> plugins, const std::vector<Schema>& parsed, const std::optional<Schema>& app) {
      std::vector<const Schema*> visible;

      if (app) {
        visible.push_back(&*app);
      }

      for (const std::string& used : plugin.uses) {
        const Schema* schema = findParsed(plugins, parsed, used);

        if (schema == nullptr) {
          throw SchemaError(plugin.fileName, {}, "plugin " + plugin.name + " uses " + used + ", which is not given before it");
        }

        visible.push_back(schema);
      }

      return visible;
    }

    void appendMachines(std::vector<Machine>& merged, std::vector<Machine>& machines) {
      for (Machine& machine : machines) {
        merged.push_back(std::move(machine));
      }
    }

    void appendActions(std::vector<Action>& merged, std::vector<Action>& actions) {
      for (Action& action : actions) {
        merged.push_back(std::move(action));
      }
    }

    void appendNamespace(Schema& merged, Schema& schema, PluginInfo info) {
      appendTypes(merged, schema);
      appendActions(merged.actions, schema.actions);
      appendMachines(merged.machines, schema.machines);
      merged.plugins.push_back(std::move(info));
    }

  }

  Schema mergeSchemas(std::span<const PluginSource> plugins, std::string_view gameSource, std::string_view gameFileName, const std::optional<AppSource>& app) {
    checkPluginNames(plugins);

    std::optional<Schema> appSchema;

    if (app) {
      appSchema = parseSchema(app->source, app->fileName, AppNamespace);
    }

    std::vector<Schema> pluginSchemas;
    pluginSchemas.reserve(plugins.size());

    for (const PluginSource& plugin : plugins) {
      const std::vector<const Schema*> visible = visibleTo(plugin, plugins, pluginSchemas, appSchema);

      pluginSchemas.push_back(parseSchema(plugin.source, plugin.fileName, plugin.name, visible));
    }

    std::vector<const Schema*> visibleToGame;

    if (appSchema) {
      visibleToGame.push_back(&*appSchema);
    }

    for (const Schema& schema : pluginSchemas) {
      visibleToGame.push_back(&schema);
    }

    Schema game = parseSchema(gameSource, gameFileName, GameNamespace, visibleToGame);

    Schema merged;
    merged.fileName = game.fileName;

    if (appSchema) {
      appendNamespace(merged, *appSchema, {std::string(AppNamespace), true});
    }

    for (const auto& [plugin, schema] : std::views::zip(plugins, pluginSchemas)) {
      appendNamespace(merged, schema, {plugin.name, plugin.engine});
    }

    appendTypes(merged, game);
    appendActions(merged.actions, game.actions);
    appendMachines(merged.machines, game.machines);

    checkStableIds(merged, &core::stableIdOf);

    return merged;
  }

}
