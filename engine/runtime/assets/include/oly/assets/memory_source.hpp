#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "oly/assets/source.hpp"

namespace oly::assets {

  class MemorySource final : public AssetSource {
   private:
    struct File {
      std::vector<std::byte> bytes;
      uint64_t stamp = 0;
    };

    std::mutex mutex_;
    std::map<std::string, File, std::less<>> files_;
    uint64_t nextStamp_ = 1;

   public:
    // Replaces the path's bytes and gives it a stamp no earlier write of this source had.
    void write(std::string path, std::vector<std::byte> bytes);

    void remove(std::string_view path);

    std::expected<std::vector<std::byte>, std::string> read(std::string_view path, uint64_t offset, uint64_t size) override;

    std::optional<uint64_t> modificationStamp(std::string_view path) override;
  };

}
