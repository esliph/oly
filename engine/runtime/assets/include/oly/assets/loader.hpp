#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "oly/assets/source.hpp"
#include "oly/core/identity.hpp"

namespace oly::assets {
  namespace detail {
    // `typeName` is a core::Identity name, which lives for the whole program.
    struct DependencyRequest {
      std::string path;
      std::string_view typeName;
    };
  }

  // One load: a loader runs on a loader thread, or inside AssetServer::update with no loader threads.
  class LoadContext {
   private:
    AssetSource& source_;
    std::string_view path_;
    std::string_view filePart_;
    std::string_view label_;
    std::string error_;
    std::vector<detail::DependencyRequest> dependencies_;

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

    // Names a dependency and returns its index: the handle exists only after the apply point that takes this load,
    // read with AssetServer::dependency<D>(parent, index).
    template <class D>
    uint32_t dependOn(std::string_view path) {
      static_assert(core::HasIdentity<D>, "dependOn: an asset type needs a core::Identity");
      return dependOnUntyped(path, core::Identity<D>::qualifiedName);
    }

    void fail(std::string message);

    std::vector<detail::DependencyRequest> takeDependencies() noexcept {
      return std::move(dependencies_);
    }

   private:
    uint32_t dependOnUntyped(std::string_view path, std::string_view typeName);
  };

  // Reports a failure with context.fail(message) and returns false.
  template <class T>
  using Loader = bool (*)(LoadContext& context, T& asset);
}
