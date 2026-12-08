#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace oly::assets {
  enum class LoadState : uint8_t { NotLoaded,
                                   Loading,
                                   Loaded,
                                   Failed };

  // Whether the file part of `path` (before any '#') names a file under a source's root, read lexically: it is not absolute,
  // has no drive or root, and no ".." component. A path from data, such as a save or a dependency, is checked with it.
  bool staysUnderRoot(std::string_view path) noexcept;

  // Loader threads call a source, so an implementation is thread-safe.
  class AssetSource {
   public:
    static constexpr uint64_t WholeFile = UINT64_MAX;

    virtual ~AssetSource() = default;

    // Replaces `bytes` with the range. A range past the end of the file is an error; on failure `error` names the path.
    virtual bool read(std::string_view path, uint64_t offset, uint64_t size, std::vector<std::byte>& bytes, std::string& error) = 0;

    // Changes whenever the content of the path changes; empty when the path does not exist.
    virtual std::optional<uint64_t> modificationStamp(std::string_view path) = 0;
  };
}
