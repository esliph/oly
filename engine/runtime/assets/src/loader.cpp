#include "oly/assets/loader.hpp"

namespace oly::assets {

  LoadContext::LoadContext(AssetSource& source, std::string_view path)
    : source_(source),
      path_(path),
      filePart_(path.substr(0, path.find('#'))) {
    if (filePart_.size() < path.size()) {
      label_ = path.substr(filePart_.size() + 1);
    }
  }

  std::expected<std::vector<std::byte>, std::string> LoadContext::read(uint64_t offset, uint64_t size) {
    return source_.read(filePart_, offset, size);
  }

  std::expected<std::vector<std::byte>, std::string> LoadContext::readAll() {
    return read(0, AssetSource::WholeFile);
  }

  uint32_t LoadContext::dependOnUntyped(std::string_view path, std::string_view typeName) {
    dependencies_.push_back(detail::DependencyRequest{std::string(path), typeName});
    return static_cast<uint32_t>(dependencies_.size() - 1);
  }

}
