#include "loader_threads.hpp"

#include <utility>

#include "oly/assets/loader.hpp"

namespace oly::assets::detail {
  LoaderThreads::LoaderThreads(uint32_t threadCount, AssetSource& source)
    : source_(source) {
    if (OLY_HAS_THREADS == 0) {
      threadCount = 0;
    }
    threads_.reserve(threadCount);
    for (uint32_t index = 0; index < threadCount; ++index) {
      threads_.emplace_back([this] { work(); });
    }
  }

  LoaderThreads::~LoaderThreads() {
    {
      const std::lock_guard<std::mutex> lock(mutex_);
      stopping_ = true;
    }
    requestReady_.notify_all();
    for (std::thread& thread : threads_) {
      thread.join();
    }
  }

  void LoaderThreads::submit(LoadRequest request) {
    {
      const std::lock_guard<std::mutex> lock(mutex_);
      requests_.push_back(std::move(request));
      ++submitted_;
    }
    requestReady_.notify_one();
  }

  std::vector<LoadResult> LoaderThreads::collect(bool waitForEveryRequest) {
    if (threads_.empty()) {
      runQueuedHere();
    }

    std::unique_lock<std::mutex> lock(mutex_);
    if (waitForEveryRequest) {
      resultReady_.wait(lock, [this] { return finished_ == submitted_; });
    }
    return std::exchange(results_, {});
  }

  void LoaderThreads::work() {
    for (;;) {
      std::unique_lock<std::mutex> lock(mutex_);
      requestReady_.wait(lock, [this] { return stopping_ || !requests_.empty(); });
      if (stopping_) {
        return;
      }
      const LoadRequest request = std::move(requests_.front());
      requests_.pop_front();
      lock.unlock();

      LoadResult result = run(request);

      lock.lock();
      results_.push_back(std::move(result));
      ++finished_;
      lock.unlock();
      resultReady_.notify_all();
    }
  }

  LoadResult LoaderThreads::run(const LoadRequest& request) {
    LoadResult result{request.sequence, request.handle, ErasedAsset(request.job.create(), request.job.destroy), {}, {}, false};
    LoadContext context(source_, request.path);

    result.succeeded = request.job.run(request.job.loader, context, result.asset.get());

    if (result.succeeded) {
      result.dependencies = context.takeDependencies();
    } else {
      result.asset.reset();
      result.error = context.error().empty() ? "the loader of \"" + request.path + "\" returned false without calling fail" : context.error();
    }
    return result;
  }

  void LoaderThreads::runQueuedHere() {
    while (!requests_.empty()) {
      const LoadRequest request = std::move(requests_.front());
      requests_.pop_front();
      LoadResult result = run(request);
      results_.push_back(std::move(result));
      ++finished_;
    }
  }
}
