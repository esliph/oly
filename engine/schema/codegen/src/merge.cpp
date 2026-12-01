#include <algorithm>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "oly/core/stable_id.hpp"
#include "oly/schema/schema.hpp"
#include "validation.hpp"

namespace oly::schema {
  namespace {
    constexpr std::string_view reservedNamespaces[] = {GameNamespace, "app", "oly"};

    bool isPluginName(std::string_view name) {
      auto isLower = [](char character) { return character >= 'a' && character <= 'z'; };
      auto isDigit = [](char character) { return character >= '0' && character <= '9'; };

      return !name.empty() && isLower(name.front()) && std::all_of(name.begin(), name.end(), [&](char character) { return isLower(character) || isDigit(character) || character == '_'; });
    }

    // Every plugin is its own namespace: the names must be valid C++ namespaces, distinct and not the engine's or the game's.
    void checkPluginNames(std::span<const PluginSource> plugins) {
      std::set<std::string_view> seen;

      for (const PluginSource& plugin : plugins) {
        if (!isPluginName(plugin.name)) {
          throw SchemaError(plugin.fileName, {}, "plugin name \"" + plugin.name + "\": use [a-z][a-z0-9_]*");
        }

        if (std::find(std::begin(reservedNamespaces), std::end(reservedNamespaces), plugin.name) != std::end(reservedNamespaces)) {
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
    }

    const Schema* findParsed(std::span<const PluginSource> plugins, const std::vector<Schema>& parsed, std::string_view name) {
      for (std::size_t index = 0; index < parsed.size(); ++index) {
        if (plugins[index].name == name) {
          return &parsed[index];
        }
      }

      return nullptr;
    }

    std::vector<const Schema*> visibleTo(const PluginSource& plugin, std::span<const PluginSource> plugins, const std::vector<Schema>& parsed) {
      std::vector<const Schema*> visible;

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
  }

  Schema mergeSchemas(std::span<const PluginSource> plugins, std::string_view gameSource, std::string_view gameFileName) {
    checkPluginNames(plugins);

    std::vector<Schema> pluginSchemas;
    pluginSchemas.reserve(plugins.size());

    for (const PluginSource& plugin : plugins) {
      const std::vector<const Schema*> visible = visibleTo(plugin, plugins, pluginSchemas);
      pluginSchemas.push_back(parseSchema(plugin.source, plugin.fileName, plugin.name, visible));
    }

    std::vector<const Schema*> everyPlugin;

    for (const Schema& schema : pluginSchemas) {
      everyPlugin.push_back(&schema);
    }

    Schema game = parseSchema(gameSource, gameFileName, GameNamespace, everyPlugin);

    Schema merged;
    merged.fileName = game.fileName;

    for (std::size_t index = 0; index < plugins.size(); ++index) {
      appendTypes(merged, pluginSchemas[index]);
      appendActions(merged.actions, pluginSchemas[index].actions);
      appendMachines(merged.machines, pluginSchemas[index].machines);
      merged.plugins.push_back({plugins[index].name, plugins[index].engine});
    }

    appendTypes(merged, game);
    appendActions(merged.actions, game.actions);
    appendMachines(merged.machines, game.machines);
    checkStableIds(merged, &core::stableIdOf);

    return merged;
  }
}
