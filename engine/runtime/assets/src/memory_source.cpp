#include "oly/assets/memory_source.hpp"

#include <algorithm>

namespace oly::assets {
  void MemorySource::write(std::string path, std::vector<std::byte> bytes) {
    const std::lock_guard<std::mutex> lock(mutex_);
    File& file = files_[std::move(path)];
    file.bytes = std::move(bytes);
    file.stamp = nextStamp_++;
  }

  void MemorySource::remove(std::string_view path) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto found = files_.find(path);
    if (found != files_.end()) {
      files_.erase(found);
    }
  }

  bool MemorySource::read(std::string_view path, uint64_t offset, uint64_t size, std::vector<std::byte>& bytes, std::string& error) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto found = files_.find(path);
    if (found == files_.end()) {
      error = "no file \"" + std::string(path) + "\" in the memory source";
      return false;
    }

    const std::vector<std::byte>& content = found->second.bytes;
    if (offset > content.size() || (size != WholeFile && size > content.size() - offset)) {
      error = "range of \"" + std::string(path) + "\" is past the end of the file (offset " + std::to_string(offset) + ", size " + std::to_string(size) + ", file size " + std::to_string(content.size()) + ")";
      return false;
    }

    const uint64_t length = size == WholeFile ? content.size() - offset : size;
    const auto first = content.begin() + static_cast<std::ptrdiff_t>(offset);
    bytes.assign(first, first + static_cast<std::ptrdiff_t>(length));
    return true;
  }

  std::optional<uint64_t> MemorySource::modificationStamp(std::string_view path) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto found = files_.find(path);
    if (found == files_.end()) {
      return std::nullopt;
    }
    return found->second.stamp;
  }
}
