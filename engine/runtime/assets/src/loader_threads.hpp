#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "oly/assets/handle.hpp"
#include "oly/assets/loader.hpp"
#include "oly/assets/server.hpp"
#include "oly/assets/source.hpp"

namespace oly::assets::detail {
  using ErasedAsset = std::unique_ptr<void, void (*)(void*) noexcept>;

  struct LoadRequest {
    uint64_t sequence = 0;
    UntypedHandle handle;
    std::string path;
    LoadJob job;
    bool reload = false;
  };

  struct LoadedAsset {
    ErasedAsset asset;
    std::vector<DependencyRequest> dependencies;
  };

  struct LoadResult {
    uint64_t sequence = 0;
    UntypedHandle handle;
    std::expected<LoadedAsset, std::string> loaded;
    // The stamp of the file part, read before its bytes, so a write during the load is seen by the next poll.
    std::optional<uint64_t> stamp;
    bool reload = false;
  };

  struct FileStamp {
    std::string filePart;
    std::optional<uint64_t> stamp;
  };

  // With no threads, collect runs the queued requests and takeChangedFiles runs a due poll on the calling thread.
  class LoaderThreads {
   private:
    std::mutex mutex_;
    std::condition_variable requestReady_;
    std::condition_variable resultReady_;
    std::deque<LoadRequest> requests_;
    std::vector<LoadResult> results_;
    // The poll reads only these two and the source, never the server's slots.
    std::vector<FileStamp> watchedFiles_;
    std::vector<FileStamp> changedFiles_;
    AssetSource& source_;
    std::chrono::milliseconds pollInterval_;
    std::chrono::steady_clock::time_point nextPollWithoutThreads_;
    uint64_t submitted_ = 0;
    uint64_t finished_ = 0;
    bool stopping_ = false;
    std::vector<std::thread> threads_;

   public:
    // A `pollMilliseconds` of 0, or a build without threads, never polls on its own.
    LoaderThreads(uint32_t threadCount, uint32_t pollMilliseconds, AssetSource& source);
    LoaderThreads(const LoaderThreads&) = delete;
    LoaderThreads& operator=(const LoaderThreads&) = delete;
    // Joins the threads; the requests not started and the results not collected are destroyed.
    ~LoaderThreads();

    void submit(LoadRequest request);

    // `waitForEveryRequest`: returns only when every request submitted so far has its result.
    std::vector<LoadResult> collect(bool waitForEveryRequest);

    // The files the next polls compare, with the stamps of the versions loaded.
    void watch(std::vector<FileStamp> files);

    // One poll pass on the calling thread.
    void pollNow();

    // The watched files whose stamp differs from the watched one, with their new stamp; duplicates are possible.
    std::vector<FileStamp> takeChangedFiles();

   private:
    void work(bool polls);
    LoadResult run(const LoadRequest& request);
    void runQueuedHere();
  };
}
