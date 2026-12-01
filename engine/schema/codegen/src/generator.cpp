#include "oly/schema/generator.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "oly/schema/emitter.hpp"
#include "oly/schema/schema.hpp"

namespace oly::schema {
  namespace {
    constexpr std::string_view usage = "usage: oly-schema [<game.oly>] [--app <file.oly>] [--plugin <name>=<file.oly> ...] [--engine-plugin <name>=<file.oly> ...] [--uses <name>=<name>[,<name>...] ...] --emit <emitter>=<target> [--emit <emitter>=<target> ...]\n";

    // `--emit <name>=<target>`, `--plugin <name>=<file.oly>`, `--engine-plugin <name>=<file.oly>` or
    // `--uses <name>=<name>[,<name>...]`.
    struct NamedValue {
      std::string name;
      std::string value;
      bool engine = false;
    };

    // `game` and `app` are empty without their files. `plugins` keeps the order of the command line, which is the install
    // order.
    struct Requests {
      std::string game;
      std::string app;
      std::vector<NamedValue> plugins;
      std::vector<NamedValue> uses;
      std::vector<NamedValue> emits;
    };

    std::optional<NamedValue> splitNamedValue(std::string_view text) {
      const std::size_t separator = text.find('=');

      if (separator == std::string_view::npos || separator == 0) {
        return std::nullopt;
      }

      return NamedValue{std::string(text.substr(0, separator)), std::string(text.substr(separator + 1))};
    }

    // The first argument is the game file unless it is a flag. The order of the --plugin and --engine-plugin arguments is the
    // install order.
    std::optional<Requests> parseRequests(std::span<const std::string_view> arguments) {
      Requests requests;
      std::size_t first = 0;

      if (!arguments[0].starts_with("--")) {
        requests.game = std::string(arguments[0]);
        first = 1;
      }

      for (std::size_t index = first; index < arguments.size(); index += 2) {
        if (index + 1 >= arguments.size()) {
          return std::nullopt;
        }

        if (arguments[index] == "--app") {
          if (!requests.app.empty() || arguments[index + 1].empty()) {
            return std::nullopt;
          }

          requests.app = std::string(arguments[index + 1]);
          continue;
        }

        std::optional<NamedValue> request = splitNamedValue(arguments[index + 1]);

        if (!request) {
          return std::nullopt;
        }

        if (arguments[index] == "--emit") {
          requests.emits.push_back(std::move(*request));
        } else if (arguments[index] == "--uses" && !request->value.empty()) {
          requests.uses.push_back(std::move(*request));
        } else if ((arguments[index] == "--plugin" || arguments[index] == "--engine-plugin") && !request->value.empty()) {
          request->engine = arguments[index] == "--engine-plugin";
          requests.plugins.push_back(std::move(*request));
        } else {
          return std::nullopt;
        }
      }

      if (requests.emits.empty()) {
        return std::nullopt;
      }

      return requests;
    }

    const Emitter* findEmitter(std::string_view name) {
      for (const Emitter& emitter : emitters()) {
        if (emitter.name == name) {
          return &emitter;
        }
      }

      return nullptr;
    }

    std::string availableEmitters() {
      std::string names;

      for (const Emitter& emitter : emitters()) {
        if (!names.empty()) {
          names += ", ";
        }

        names += emitter.name;
      }

      return names;
    }

    std::optional<std::string> readText(const std::string& path) {
      std::ifstream file(path, std::ios::binary);

      if (!file) {
        return std::nullopt;
      }

      std::ostringstream text;
      text << file.rdbuf();

      return text.str();
    }

    std::vector<std::string> splitNames(const std::string& text) {
      std::vector<std::string> names;
      std::istringstream stream(text);
      std::string name;

      while (std::getline(stream, name, ',')) {
        names.push_back(name);
      }

      return names;
    }

    // Returns the plugin a --uses names that no --plugin or --engine-plugin gives, or nothing.
    std::optional<std::string> applyUses(const std::vector<NamedValue>& uses, std::vector<PluginSource>& plugins) {
      for (const NamedValue& request : uses) {
        const auto plugin = std::find_if(plugins.begin(), plugins.end(), [&](const PluginSource& candidate) { return candidate.name == request.name; });

        if (plugin == plugins.end()) {
          return request.name;
        }

        for (std::string& name : splitNames(request.value)) {
          plugin->uses.push_back(std::move(name));
        }
      }

      return std::nullopt;
    }

    bool writeFile(const EmittedFile& file) {
      if (!file.path.parent_path().empty()) {
        std::error_code error;
        std::filesystem::create_directories(file.path.parent_path(), error);

        if (error) {
          return false;
        }
      }

      std::ofstream output(file.path, std::ios::binary);
      output << file.contents;
      output.flush();

      return static_cast<bool>(output);
    }
  }

  int runGenerator(std::span<const std::string_view> arguments, std::ostream& errors) {
    const std::optional<Requests> requests = arguments.empty() ? std::nullopt : parseRequests(arguments);

    if (!requests) {
      errors << usage;
      return 1;
    }

    for (const NamedValue& request : requests->emits) {
      if (findEmitter(request.name) == nullptr) {
        errors << "unknown emitter \"" << request.name << "\"; available: " << availableEmitters() << "\n";
        return 1;
      }
    }

    const std::string& input = requests->game;
    std::optional<std::string> text = std::string();

    if (!input.empty()) {
      text = readText(input);
    }

    if (!text) {
      errors << "cannot read " << input << "\n";
      return 1;
    }

    std::optional<AppSource> app;

    if (!requests->app.empty()) {
      std::optional<std::string> appText = readText(requests->app);

      if (!appText) {
        errors << "cannot read " << requests->app << "\n";
        return 1;
      }

      app = AppSource{requests->app, std::move(*appText)};
    }

    std::vector<PluginSource> plugins;

    for (const NamedValue& request : requests->plugins) {
      std::optional<std::string> pluginText = readText(request.value);

      if (!pluginText) {
        errors << "cannot read " << request.value << "\n";
        return 1;
      }

      plugins.push_back({request.name, request.value, std::move(*pluginText), request.engine});
    }

    if (const std::optional<std::string> ghost = applyUses(requests->uses, plugins)) {
      errors << "--uses names plugin " << *ghost << ", which no --plugin or --engine-plugin gives\n";
      return 1;
    }

    std::vector<EmittedFile> files;

    try {
      const Schema schema = mergeSchemas(plugins, *text, input, app);

      for (const NamedValue& request : requests->emits) {
        for (EmittedFile& file : findEmitter(request.name)->emit(schema, request.value)) {
          files.push_back(std::move(file));
        }
      }
    } catch (const SchemaError& error) {
      errors << error.what() << "\n";
      return 1;
    }

    for (const EmittedFile& file : files) {
      if (!writeFile(file)) {
        errors << "cannot write " << file.path.string() << "\n";
        return 1;
      }
    }

    return 0;
  }
}
