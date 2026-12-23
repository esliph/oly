#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <utility>
#include <vector>

#include "oly/core/job_pool.hpp"

namespace oly::app::detail {

  // The constraint edges among the systems of one segment of a phase, by slot within the segment.
  struct SegmentGraph {
    uint32_t firstSlot = 0;
    std::vector<uint32_t> predecessorCount;
    std::vector<std::vector<uint32_t>> successors;
  };

  // A ready queue over a segment: a piece is a system whose predecessors in the segment have finished. Taking the smallest
  // ready slot on one thread reproduces the dispatch order, because the dispatch order is a topological order of the graph.
  class PhaseJob final : public core::Job {
   public:
    using Body = void (*)(void* context, uint32_t slot, uint32_t thread);

   private:
    struct Finish {
      PhaseJob& job;
      uint32_t local;
      bool succeeded = false;

      ~Finish() {
        job.finish(local, succeeded);
      }
    };

    const SegmentGraph& graph_;
    Body body_ = nullptr;
    void* context_ = nullptr;
    std::mutex mutex_;
    std::vector<uint32_t> remaining_;
    std::vector<uint32_t> ready_; // a min-heap of slots within the segment
    uint32_t started_ = 0;
    bool cancelled_ = false;
    std::atomic<uint32_t> finished_{0};
    std::atomic<uint32_t> target_{0};

   public:
    explicit PhaseJob(const SegmentGraph& graph)
      : graph_(graph) {
      remaining_.reserve(graph.predecessorCount.size());
      ready_.reserve(graph.predecessorCount.size());
    }

    // Before core::JobPool::run, on one thread: body(context, slot, thread) runs one system, slot counted in the phase.
    void begin(Body body, void* context) {
      body_ = body;
      context_ = context;
      remaining_ = graph_.predecessorCount;
      ready_.clear();
      started_ = 0;
      cancelled_ = false;
      finished_.store(0, std::memory_order_relaxed);
      target_.store(static_cast<uint32_t>(remaining_.size()), std::memory_order_relaxed);

      for (uint32_t local = 0; local < remaining_.size(); ++local) {
        if (remaining_[local] == 0) {
          ready_.push_back(local);
        }
      }

      std::make_heap(ready_.begin(), ready_.end(), std::greater<uint32_t>());
    }

    bool tryRunOne(uint32_t thread) override {
      uint32_t local;

      {
        std::lock_guard<std::mutex> lock(mutex_);

        if (cancelled_ || ready_.empty()) {
          return false;
        }

        std::pop_heap(ready_.begin(), ready_.end(), std::greater<uint32_t>());
        local = ready_.back();
        ready_.pop_back();
        ++started_;
      }

      Finish finish{*this, local};
      body_(context_, graph_.firstSlot + local, thread);
      finish.succeeded = true;

      return true;
    }

    bool done() const noexcept override {
      return finished_.load(std::memory_order_acquire) == target_.load(std::memory_order_acquire);
    }

    // A system that threw still counts as finished, and releases no successor: the pieces started are the ones done() waits for.
    void cancel() noexcept override {
      std::lock_guard<std::mutex> lock(mutex_);

      cancelled_ = true;
      ready_.clear();
      target_.store(started_, std::memory_order_release);
    }

   private:
    void finish(uint32_t local, bool succeeded) noexcept {
      {
        std::lock_guard<std::mutex> lock(mutex_);

        if (!succeeded) {
          cancelled_ = true;
          ready_.clear();
          target_.store(started_, std::memory_order_release);
        } else if (!cancelled_) {
          for (const uint32_t successor : graph_.successors[local]) {
            if (--remaining_[successor] == 0) {
              ready_.push_back(successor);
              std::push_heap(ready_.begin(), ready_.end(), std::greater<uint32_t>());
            }
          }
        }
      }

      finished_.fetch_add(1, std::memory_order_release);
    }
  };

  struct PhaseSegment {
    uint32_t firstSlot;
    uint32_t count;
    bool alone; // a system with `allocates` or `exclusive`: it runs on the frame thread, with no other system running
    SegmentGraph graph;
    PhaseJob job;

    PhaseSegment(uint32_t firstSlot, uint32_t count, bool alone, SegmentGraph graph)
      : firstSlot(firstSlot),
        count(count),
        alone(alone),
        graph(std::move(graph)),
        job(this->graph) {}
  };

  struct PhaseRuns {
    std::vector<std::deque<PhaseSegment>> segments; // [PhaseId]
  };

}
