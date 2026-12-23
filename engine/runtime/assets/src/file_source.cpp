#include "oly/assets/file_source.hpp"

#include <fstream>
#include <system_error>
#include <utility>

namespace oly::assets {

  FileSource::FileSource(std::filesystem::path root)
    : root_(std::move(root)) {}

  std::expected<std::vector<std::byte>, std::string> FileSource::read(std::string_view path, uint64_t offset, uint64_t size) {
    if (!staysUnderRoot(path)) {
      return std::unexpected("read path=" + std::string(path) + ": the path leaves the asset root " + root_.string());
    }

    const std::filesystem::path file = root_ / std::filesystem::path(path);
    std::error_code code;
    const bool exists = std::filesystem::is_regular_file(file, code);
    const uint64_t fileSize = exists ? std::filesystem::file_size(file, code) : 0;

    if (!exists || code) {
      return std::unexpected("cannot read \"" + std::string(path) + "\" under " + root_.string() + ": the file does not exist");
    }

    const bool endsPastFile = offset > fileSize || (size != WholeFile && size > fileSize - offset);

    if (endsPastFile) {
      return std::unexpected("range of \"" + std::string(path) + "\" is past the end of the file (offset " + std::to_string(offset) + ", size " + std::to_string(size) + ", file size " + std::to_string(fileSize) + ")");
    }

    const uint64_t length = size == WholeFile ? fileSize - offset : size;
    std::ifstream stream(file, std::ios::binary);

    stream.seekg(static_cast<std::streamoff>(offset));

    std::vector<std::byte> bytes(length);

    stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(length));

    if (!stream) {
      return std::unexpected("cannot read \"" + std::string(path) + "\" under " + root_.string() + ": the read failed");
    }

    return bytes;
  }

  std::optional<uint64_t> FileSource::modificationStamp(std::string_view path) {
    if (!staysUnderRoot(path)) {
      return std::nullopt;
    }

    std::error_code code;
    const auto time = std::filesystem::last_write_time(root_ / std::filesystem::path(path), code);

    if (code) {
      return std::nullopt;
    }

    return static_cast<uint64_t>(time.time_since_epoch().count());
  }

}
