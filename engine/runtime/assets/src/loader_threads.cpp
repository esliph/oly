#include "loader_threads.hpp"

#include <iterator>
#include <string_view>
#include <utility>

#include "oly/assets/loader.hpp"

namespace oly::assets::detail {
  LoaderThreads::LoaderThreads(uint32_t threadCount, uint32_t pollMilliseconds, AssetSource& source)
    : source_(source),
      pollInterval_(OLY_HAS_THREADS == 0 ? 0 : pollMilliseconds),
      nextPollWithoutThreads_(std::chrono::steady_clock::now() + pollInterval_) {
    if (OLY_HAS_THREADS == 0) {
      threadCount = 0;
    }
    threads_.reserve(threadCount);
    for (uint32_t index = 0; index < threadCount; ++index) {
      const bool polls = index == 0 && pollInterval_.count() > 0;
      threads_.emplace_back([this, polls] { work(polls); });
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

  void LoaderThreads::watch(std::vector<FileStamp> files) {
    const std::lock_guard<std::mutex> lock(mutex_);
    watchedFiles_ = std::move(files);
  }

  void LoaderThreads::pollNow() {
    std::vector<FileStamp> files;
    {
      const std::lock_guard<std::mutex> lock(mutex_);
      files = watchedFiles_;
    }

    std::vector<FileStamp> changed;
    for (FileStamp& file : files) {
      const std::optional<uint64_t> stamp = source_.modificationStamp(file.filePart);
      if (stamp != file.stamp) {
        changed.push_back(FileStamp{std::move(file.filePart), stamp});
      }
    }

    if (!changed.empty()) {
      const std::lock_guard<std::mutex> lock(mutex_);
      changedFiles_.insert(changedFiles_.end(), std::make_move_iterator(changed.begin()), std::make_move_iterator(changed.end()));
    }
  }

  std::vector<FileStamp> LoaderThreads::takeChangedFiles() {
    if (threads_.empty() && pollInterval_.count() > 0) {
      const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
      if (now >= nextPollWithoutThreads_) {
        pollNow();
        nextPollWithoutThreads_ = now + pollInterval_;
      }
    }

    const std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(changedFiles_, {});
  }

  void LoaderThreads::work(bool polls) {
    std::chrono::steady_clock::time_point nextPoll = std::chrono::steady_clock::now() + pollInterval_;
    const auto isWoken = [this] { return stopping_ || !requests_.empty(); };
    std::unique_lock<std::mutex> lock(mutex_);
    for (;;) {
      // Checked between loads too, so a long queue of loads does not hold polling back.
      if (polls && std::chrono::steady_clock::now() >= nextPoll) {
        lock.unlock();
        pollNow();
        nextPoll = std::chrono::steady_clock::now() + pollInterval_;
        lock.lock();
      }

      if (polls) {
        requestReady_.wait_until(lock, nextPoll, isWoken);
      } else {
        requestReady_.wait(lock, isWoken);
      }
      if (stopping_) {
        return;
      }
      if (requests_.empty()) {
        continue;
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
      lock.lock();
    }
  }

  LoadResult LoaderThreads::run(const LoadRequest& request) {
    LoadResult result{request.sequence, request.handle, ErasedAsset(request.job.create(), request.job.destroy), {}, {}, std::nullopt, false, request.reload};
    const std::string_view filePart = std::string_view(request.path).substr(0, request.path.find('#'));
    result.stamp = source_.modificationStamp(filePart);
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
