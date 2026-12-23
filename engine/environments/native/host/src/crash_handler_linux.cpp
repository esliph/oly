#include "oly/native_host/crash_handler.hpp"

#if defined(__linux__)

#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <signal.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include <unwind.h>

#include <atomic>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "oly/app/build_info.hpp"
#include "oly/native_host/detail/crash_log.hpp"
#include "oly/native_host/detail/distribution.hpp"

namespace oly::native_host {

  namespace {

    constexpr size_t MaxModules = 64;
    constexpr size_t MaxFrames = 64;
    constexpr size_t NameCapacity = 128;
    constexpr size_t HeaderCapacity = 1024;
    constexpr size_t BodyCapacity = 16 * 1024;
    constexpr size_t FolderCapacity = 4096;
    constexpr size_t AlternateStackSize = 64 * 1024;
    constexpr size_t BuildIdCapacity = 129;
    constexpr unsigned MaxNameAttempts = 99;
    constexpr int HandledSignals[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};
    constexpr size_t HandledSignalCount = sizeof(HandledSignals) / sizeof(HandledSignals[0]);

    struct Module {
      uintptr_t begin;
      uintptr_t end;
      uintptr_t bias;
      char name[NameCapacity];
    };

    struct Trace {
      uintptr_t frames[MaxFrames];
      size_t count;
    };

    Module modules[MaxModules];
    size_t moduleCount = 0;
    char mainModuleName[NameCapacity] = "unknown";
    char buildId[BuildIdCapacity] = "";
    char header[HeaderCapacity];
    size_t headerSize = 0;
    char folder[FolderCapacity];
    size_t folderLength = 0;
    char body[BodyCapacity];
    alignas(16) char alternateStack[AlternateStackSize];
    struct sigaction previousActions[HandledSignalCount];
    std::atomic<bool> installed{false};
    std::atomic<pid_t> writingThread{0};

    void copyName(char* destination, const char* source) {
      const char* base = source;

      for (const char* cursor = source; *cursor != '\0'; ++cursor) {
        if (*cursor == '/') {
          base = cursor + 1;
        }
      }

      const size_t length = strnlen(base, NameCapacity - 1);

      std::memcpy(destination, base, length);
      destination[length] = '\0';
    }

    void readBuildId(const dl_phdr_info& info) {
      static constexpr char Hex[] = "0123456789abcdef";

      for (size_t index = 0; index < info.dlpi_phnum; ++index) {
        const ElfW(Phdr) & segment = info.dlpi_phdr[index];

        if (segment.p_type != PT_NOTE) {
          continue;
        }

        const unsigned char* cursor = reinterpret_cast<const unsigned char*>(info.dlpi_addr + segment.p_vaddr);
        const unsigned char* end = cursor + segment.p_filesz;

        while (cursor + sizeof(ElfW(Nhdr)) <= end) {
          const ElfW(Nhdr)* note = reinterpret_cast<const ElfW(Nhdr)*>(cursor);
          const unsigned char* name = cursor + sizeof(ElfW(Nhdr));
          const unsigned char* descriptor = name + ((note->n_namesz + 3) & ~3u);

          const bool isUsableBuildId = note->n_type == NT_GNU_BUILD_ID && note->n_namesz == 4 && std::memcmp(name, "GNU", 4) == 0 && note->n_descsz * 2 + 1 <= BuildIdCapacity;

          if (isUsableBuildId) {
            for (size_t byte = 0; byte < note->n_descsz; ++byte) {
              buildId[byte * 2] = Hex[descriptor[byte] >> 4];
              buildId[byte * 2 + 1] = Hex[descriptor[byte] & 0xf];
            }

            buildId[note->n_descsz * 2] = '\0';

            return;
          }

          cursor = descriptor + ((note->n_descsz + 3) & ~3u);
        }
      }
    }

    int collectModule(dl_phdr_info* info, size_t, void*) {
      if (moduleCount == MaxModules) {
        return 1;
      }

      uintptr_t begin = UINTPTR_MAX;
      uintptr_t end = 0;

      for (size_t index = 0; index < info->dlpi_phnum; ++index) {
        const ElfW(Phdr) & segment = info->dlpi_phdr[index];

        if (segment.p_type == PT_LOAD) {
          begin = segment.p_vaddr < begin ? segment.p_vaddr : begin;
          end = segment.p_vaddr + segment.p_memsz > end ? segment.p_vaddr + segment.p_memsz : end;
        }
      }

      Module& module = modules[moduleCount];

      module.bias = info->dlpi_addr;
      module.begin = begin + info->dlpi_addr;
      module.end = end + info->dlpi_addr;

      if (moduleCount == 0) {
        readBuildId(*info);
        std::strncpy(module.name, mainModuleName, NameCapacity);
      } else {
        copyName(module.name, info->dlpi_name);
      }

      ++moduleCount;

      return 0;
    }

    void findMainModuleName() {
      char path[FolderCapacity];
      const ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);

      if (length > 0) {
        path[length] = '\0';
        copyName(mainModuleName, path);
      }
    }

    const Module* findModule(uintptr_t address) {
      for (size_t index = 0; index < moduleCount; ++index) {
        if (address >= modules[index].begin && address < modules[index].end) {
          return &modules[index];
        }
      }

      return nullptr;
    }

    _Unwind_Reason_Code collectFrame(_Unwind_Context* context, void* argument) {
      Trace& trace = *static_cast<Trace*>(argument);

      if (trace.count == MaxFrames) {
        return _URC_END_OF_STACK;
      }

      int beforeInstruction = 0;

      trace.frames[trace.count++] = _Unwind_GetIPInfo(context, &beforeInstruction);

      return _URC_NO_REASON;
    }

    void writeFrameLine(detail::LogBuffer& buffer, unsigned index, uintptr_t address) {
      // A frame above the first holds a return address, which can be the first byte after the module when the call ends it.
      const Module* module = findModule(index == 0 ? address : address - 1);

      if (module == nullptr) {
        detail::writeCrashFrame(buffer, index, "unknown", address);
      } else {
        detail::writeCrashFrame(buffer, index, module->name, address - module->bias);
      }
    }

    void writeAll(int descriptor, const char* data, size_t size) {
      while (size > 0) {
        const ssize_t written = write(descriptor, data, size);

        if (written < 0 && errno == EINTR) {
          continue;
        }

        if (written <= 0) {
          return;
        }

        data += written;
        size -= static_cast<size_t>(written);
      }
    }

    int createLog(const detail::CrashTime& time) {
      if (folderLength == 0) {
        return -1;
      }

      char path[FolderCapacity + 64];
      std::memcpy(path, folder, folderLength);

      for (unsigned attempt = 1; attempt <= MaxNameAttempts; ++attempt) {
        if (detail::crashLogName(path + folderLength, sizeof(path) - folderLength, time, attempt) == 0) {
          return -1;
        }

        const int descriptor = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);

        if (descriptor >= 0 || errno != EEXIST) {
          return descriptor;
        }
      }

      return -1;
    }

    void restorePreviousHandlers() {
      for (size_t index = 0; index < HandledSignalCount; ++index) {
        sigaction(HandledSignals[index], &previousActions[index], nullptr);
      }
    }

    // The walk starts inside the signal handler and crosses the signal frame: the crash site is the frame at the interrupted
    // instruction.
    size_t findCrashFrame(const Trace& trace, uintptr_t crashAddress) {
      size_t crashFrame = 0;

      while (crashFrame < trace.count && trace.frames[crashFrame] != crashAddress) {
        ++crashFrame;
      }

      if (crashFrame == trace.count) {
        return trace.count < 2 ? trace.count : 1;
      }

      return crashFrame;
    }

    void writeLog(int signalNumber, siginfo_t* information, void* contextPointer) {
      uintptr_t crashAddress = 0;

#if defined(__x86_64__)
      crashAddress = static_cast<uintptr_t>(static_cast<ucontext_t*>(contextPointer)->uc_mcontext.gregs[REG_RIP]);
#else
      (void)contextPointer;
#endif

      Trace trace;
      trace.count = 0;

      _Unwind_Backtrace(&collectFrame, &trace);

      const size_t crashFrame = findCrashFrame(trace, crashAddress);

      detail::LogBuffer buffer(body, BodyCapacity);
      const detail::CrashTime time = detail::crashClock();

      detail::writeCrashDate(buffer, time);

      buffer.text("error: signal ");
      buffer.decimal(static_cast<uint64_t>(signalNumber));
      buffer.text(" at ");
      buffer.hex(reinterpret_cast<uintptr_t>(information->si_addr));
      buffer.endLine();

      detail::writeCrashThread(buffer, static_cast<uint64_t>(syscall(SYS_gettid)));
      writeFrameLine(buffer, 0, crashAddress);

      // The walk ends with a frame at address 0.
      for (size_t index = crashFrame + 1; index < trace.count && trace.frames[index] != 0; ++index) {
        writeFrameLine(buffer, static_cast<unsigned>(index - crashFrame), trace.frames[index]);
      }

      const int descriptor = createLog(time);

      if (descriptor >= 0) {
        writeAll(descriptor, header, headerSize);
        writeAll(descriptor, body, buffer.size());
        close(descriptor);
      }
    }

    void handleSignal(int signalNumber, siginfo_t* information, void* contextPointer) {
      const pid_t thread = static_cast<pid_t>(syscall(SYS_gettid));
      pid_t expected = 0;

      if (!writingThread.compare_exchange_strong(expected, thread)) {
        if (expected == thread) {
          restorePreviousHandlers();
          return;
        }

        // Another thread writes the log and then ends the process.
        for (;;) {
          const timespec pause{1, 0};

          nanosleep(&pause, nullptr);
        }
      }

      writeLog(signalNumber, information, contextPointer);
      restorePreviousHandlers();
      raise(signalNumber);
    }

  }

  void installCrashHandler() {
    if (installed.exchange(true)) {
      return;
    }

    const oly::app::BuildInfo& info = oly::app::buildInfo();

    findMainModuleName();
    dl_iterate_phdr(&collectModule, nullptr);

    const detail::CrashLogInfo logInfo{info.game, info.gameVersion, info.engineVersion, info.engineCommit, "linux-x64", mainModuleName, buildId};

    detail::LogBuffer headerBuffer(header, HeaderCapacity);

    detail::writeCrashHeader(headerBuffer, logInfo);

    headerSize = headerBuffer.size();

    const std::filesystem::path chosen = detail::chooseCrashFolder(detail::executableFolder(), info.game);
    const std::string& native = chosen.native();

    if (!native.empty() && native.size() + 2 < FolderCapacity) {
      std::memcpy(folder, native.data(), native.size());
      folderLength = native.size();

      if (folder[folderLength - 1] != '/') {
        folder[folderLength++] = '/';
      }
    }

    // The first walk loads what the unwinder needs, which the handler could not safely do.
    Trace warmUp;
    warmUp.count = 0;

    _Unwind_Backtrace(&collectFrame, &warmUp);

    stack_t stack{};
    stack.ss_sp = alternateStack;
    stack.ss_size = AlternateStackSize;

    sigaltstack(&stack, nullptr);

    struct sigaction action{};
    action.sa_sigaction = &handleSignal;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&action.sa_mask);

    for (size_t index = 0; index < HandledSignalCount; ++index) {
      sigaction(HandledSignals[index], &action, &previousActions[index]);
    }
  }

}

#endif
