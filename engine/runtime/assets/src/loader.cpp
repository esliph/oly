#include "oly/assets/loader.hpp"

#include <utility>

#include "oly/core/assert.hpp"

namespace oly::assets {
  LoadContext::LoadContext(AssetSource& source, std::string_view path)
    : source_(source),
      path_(path),
      filePart_(path.substr(0, path.find('#'))) {
    if (filePart_.size() < path.size()) {
      label_ = path.substr(filePart_.size() + 1);
    }
  }

  bool LoadContext::read(uint64_t offset, uint64_t size, std::vector<std::byte>& bytes) {
    return source_.read(filePart_, offset, size, bytes, error_);
  }

  bool LoadContext::readAll(std::vector<std::byte>& bytes) {
    return read(0, AssetSource::WholeFile, bytes);
  }

  void LoadContext::fail(std::string message) {
    error_ = std::move(message);
  }

  uint32_t LoadContext::dependOnUntyped(std::string_view path, std::string_view typeName) {
    OLY_ASSERT(false, "dependOn path=%.*s type=%.*s from \"%.*s\": dependencies are not supported yet", int(path.size()), path.data(), int(typeName.size()), typeName.data(), int(path_.size()), path_.data());
    return 0;
  }
}
