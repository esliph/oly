#include "oly/native_host/detail/distribution.hpp"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_messagebox.h>

#include <string>

namespace oly::native_host::detail {

  namespace {

    std::filesystem::path pathFromUtf8(const char* text) {
      return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(text)));
    }

  }

  std::filesystem::path executableFolder() {
    const char* base = SDL_GetBasePath();

    if (base == nullptr) {
      return {};
    }

    return pathFromUtf8(base);
  }

  oly::app::EngineConfig distributionConfig(oly::app::EngineConfig config, const std::filesystem::path& folder) {
    config.assetPollMilliseconds = 0;

    if (folder.empty()) {
      return config;
    }

    const std::filesystem::path root = pathFromUtf8(config.assetRoot.c_str());

    if (root.is_relative()) {
      const std::u8string resolved = (folder / root).u8string();

      config.assetRoot.assign(reinterpret_cast<const char*>(resolved.data()), resolved.size());
    }

    return config;
  }

  void showMessageBox(const char* title, const char* message) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, message, nullptr);
  }

}
