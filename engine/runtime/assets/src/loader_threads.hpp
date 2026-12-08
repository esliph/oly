#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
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
  };

  struct LoadResult {
    uint64_t sequence = 0;
    UntypedHandle handle;
    ErasedAsset asset;
    std::string error;
    std::vector<DependencyRequest> dependencies;
    bool succeeded = false;
  };

  // With no threads, collect runs the queued requests on the calling thread.
  class LoaderThreads {
   private:
    std::mutex mutex_;
    std::condition_variable requestReady_;
    std::condition_variable resultReady_;
    std::deque<LoadRequest> requests_;
    std::vector<LoadResult> results_;
    AssetSource& source_;
    uint64_t submitted_ = 0;
    uint64_t finished_ = 0;
    bool stopping_ = false;
    std::vector<std::thread> threads_;

   public:
    LoaderThreads(uint32_t threadCount, AssetSource& source);
    LoaderThreads(const LoaderThreads&) = delete;
    LoaderThreads& operator=(const LoaderThreads&) = delete;
    // Joins the threads; the requests not started and the results not collected are destroyed.
    ~LoaderThreads();

    void submit(LoadRequest request);

    // `waitForEveryRequest`: returns only when every request submitted so far has its result.
    std::vector<LoadResult> collect(bool waitForEveryRequest);

   private:
    void work();
    LoadResult run(const LoadRequest& request);
    void runQueuedHere();
  };
}
