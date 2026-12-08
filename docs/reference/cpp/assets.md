# Assets in C++

[Reference](../../README.md#reference) · Glossary: [Assets](../glossary.md#assets)

Headers: `oly/assets/handle.hpp` for `UntypedHandle`, `Handle<T>` and `typed`, `oly/assets/source.hpp` for `AssetSource` and `LoadState`, `oly/assets/memory_source.hpp` for `MemorySource` and, on a desktop build, `oly/assets/file_source.hpp` for `FileSource`. The module knows paths, bytes and types only.

## Handles

### `UntypedHandle` and `Handle<T>`

```cpp
struct UntypedHandle {
  uint32_t slot = 0;
  uint32_t generation = 0;
  bool isNull() const noexcept;
};

template <class T>
struct Handle {
  UntypedHandle untyped;
  bool isNull() const noexcept;
};

template <class T>
Handle<T> typed(UntypedHandle untyped);
```

A handle names an asset by a slot and a generation. A generation is never 0, so `{0, 0}`, the default value, is the null handle. Both types are 8 bytes, with alignment 4, and trivially copyable, so a component may hold a `Handle<T>`. `Handle<T>` compiles while `T` is incomplete. `==` compares the slot and the generation. `typed<T>(untyped)` gives the typed handle of the same slot and generation.

### `LoadState`

```cpp
enum class LoadState : uint8_t { NotLoaded, Loading, Loaded, Failed };
```

The state of one asset.

## Sources

### `AssetSource`

```cpp
class AssetSource {
 public:
  static constexpr uint64_t WholeFile = UINT64_MAX;
  virtual ~AssetSource() = default;
  virtual bool read(std::string_view path, uint64_t offset, uint64_t size, std::vector<std::byte>& bytes, std::string& error) = 0;
  virtual std::optional<uint64_t> modificationStamp(std::string_view path) = 0;
};
```

The role that gives bytes to the assets. `read` replaces `bytes` with `size` bytes from `offset` (`WholeFile` reads to the end) and returns `true`; a missing path or a range past the end returns `false` and sets `error` to a message that names the path. `modificationStamp` is a value that changes whenever the content of the path changes, and is empty when the path does not exist. Loader threads call a source, so an implementation is thread-safe.

### `MemorySource`

```cpp
class MemorySource final : public AssetSource {
 public:
  void write(std::string path, std::vector<std::byte> bytes);
  void remove(std::string_view path);
};
```

A source that keeps its files in memory, for a test or a game that builds its data. `write` replaces the bytes of a path and gives it a stamp that no earlier write of the source had. `remove` forgets a path. A mutex inside makes every call thread-safe.

### `FileSource`

```cpp
class FileSource final : public AssetSource {
 public:
  explicit FileSource(std::filesystem::path root);
};
```

A source that reads the files under `root`. The stamp of a path is the last write time of its file. It is built on the desktop; a web build does not compile it.
