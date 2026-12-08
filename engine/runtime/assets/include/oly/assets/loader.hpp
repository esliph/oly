#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "oly/assets/source.hpp"
#include "oly/core/identity.hpp"

namespace oly::assets {
  // One load: a loader runs on a loader thread, or inside AssetServer::update with no loader threads.
  class LoadContext {
   private:
    AssetSource& source_;
    std::string_view path_;
    std::string_view filePart_;
    std::string_view label_;
    std::string error_;

   public:
    // `path` outlives the context.
    LoadContext(AssetSource& source, std::string_view path);

    std::string_view path() const noexcept {
      return path_;
    }

    std::string_view label() const noexcept {
      return label_;
    }

    const std::string& error() const noexcept {
      return error_;
    }

    // Read the file part of the path; on failure the source's message becomes the load's error.
    bool read(uint64_t offset, uint64_t size, std::vector<std::byte>& bytes);
    bool readAll(std::vector<std::byte>& bytes);

    template <class D>
    uint32_t dependOn(std::string_view path) {
      static_assert(core::HasIdentity<D>, "dependOn: an asset type needs a core::Identity");
      return dependOnUntyped(path, core::Identity<D>::qualifiedName);
    }

    void fail(std::string message);

   private:
    uint32_t dependOnUntyped(std::string_view path, std::string_view typeName);
  };

  // Reports a failure with context.fail(message) and returns false.
  template <class T>
  using Loader = bool (*)(LoadContext& context, T& asset);
}
