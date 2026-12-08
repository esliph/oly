#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "oly/assets/source.hpp"

namespace oly::assets {
  // The stamp is the file's last write time. A web build does not compile file_source.cpp: a game there reads through another source.
  class FileSource final : public AssetSource {
   private:
    std::filesystem::path root_;

   public:
    explicit FileSource(std::filesystem::path root);

    bool read(std::string_view path, uint64_t offset, uint64_t size, std::vector<std::byte>& bytes, std::string& error) override;

    std::optional<uint64_t> modificationStamp(std::string_view path) override;
  };
}
