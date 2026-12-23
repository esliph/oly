#include "oly/native_host/crash_handler.hpp"

#if defined(_WIN32)

// tlhelp32.h needs the types of windows.h declared before it, which the sorted order would break.
// clang-format off
#include <windows.h>
#include <tlhelp32.h>
// clang-format on

#include <atomic>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "oly/app/build_info.hpp"
#include "oly/native_host/detail/crash_log.hpp"
#include "oly/native_host/detail/distribution.hpp"

namespace oly::native_host {

  namespace {

    constexpr size_t MaxModules = 128;
    constexpr size_t MaxFrames = 64;
    constexpr size_t NameCapacity = 128;
    constexpr size_t HeaderCapacity = 1024;
    constexpr size_t BodyCapacity = 16 * 1024;
    constexpr size_t FolderCapacity = 2048;
    constexpr size_t NameBufferCapacity = 64;
    constexpr size_t BuildIdCapacity = 33;
    constexpr unsigned MaxNameAttempts = 99;
    constexpr ULONG StackGuaranteeBytes = 64 * 1024;

    struct Module {
      uint64_t begin;
      uint64_t end;
      char name[NameCapacity];
    };

    Module modules[MaxModules];
    size_t moduleCount = 0;
    char mainModuleName[NameCapacity] = "unknown";
    char buildId[BuildIdCapacity] = "";
    char header[HeaderCapacity];
    size_t headerSize = 0;
    wchar_t folder[FolderCapacity];
    size_t folderLength = 0;
    char body[BodyCapacity];
    LPTOP_LEVEL_EXCEPTION_FILTER previousFilter = nullptr;
    void (*previousAbortHandler)(int) = nullptr;
    std::atomic<bool> installed{false};
    std::atomic<DWORD> writingThread{0};
    std::atomic<bool> finished{false};

    void collectModules() {
      const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);

      if (snapshot == INVALID_HANDLE_VALUE) {
        return;
      }

      MODULEENTRY32W entry;
      entry.dwSize = sizeof(entry);

      for (BOOL more = Module32FirstW(snapshot, &entry); more && moduleCount < MaxModules; more = Module32NextW(snapshot, &entry)) {
        Module& module = modules[moduleCount++];

        module.begin = reinterpret_cast<uint64_t>(entry.modBaseAddr);
        module.end = module.begin + entry.modBaseSize;

        WideCharToMultiByte(CP_UTF8, 0, entry.szModule, -1, module.name, static_cast<int>(NameCapacity), nullptr, nullptr);
        module.name[NameCapacity - 1] = '\0';
      }

      CloseHandle(snapshot);

      const uint64_t main = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr));

      for (size_t index = 0; index < moduleCount; ++index) {
        if (modules[index].begin == main) {
          std::strncpy(mainModuleName, modules[index].name, NameCapacity);
        }
      }
    }

    // The GUID of the RSDS entry, with its first three fields as integers: the way objdump -p prints it.
    void readBuildId() {
      static constexpr char Hex[] = "0123456789abcdef";

      const auto* base = reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
      const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
      const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
      const IMAGE_DATA_DIRECTORY& directory = headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];

      for (size_t index = 0; index < directory.Size / sizeof(IMAGE_DEBUG_DIRECTORY); ++index) {
        const auto* entry = reinterpret_cast<const IMAGE_DEBUG_DIRECTORY*>(base + directory.VirtualAddress) + index;

        if (entry->Type != IMAGE_DEBUG_TYPE_CODEVIEW) {
          continue;
        }

        const unsigned char* data = base + entry->AddressOfRawData;

        if (std::memcmp(data, "RSDS", 4) != 0) {
          continue;
        }

        uint32_t first;
        uint16_t second;
        uint16_t third;
        std::memcpy(&first, data + 4, sizeof(first));
        std::memcpy(&second, data + 8, sizeof(second));
        std::memcpy(&third, data + 10, sizeof(third));

        size_t length = 0;

        for (int shift = 28; shift >= 0; shift -= 4) {
          buildId[length++] = Hex[(first >> shift) & 0xf];
        }

        for (int shift = 12; shift >= 0; shift -= 4) {
          buildId[length++] = Hex[(second >> shift) & 0xf];
        }

        for (int shift = 12; shift >= 0; shift -= 4) {
          buildId[length++] = Hex[(third >> shift) & 0xf];
        }

        for (size_t byte = 0; byte < 8; ++byte) {
          buildId[length++] = Hex[data[12 + byte] >> 4];
          buildId[length++] = Hex[data[12 + byte] & 0xf];
        }

        buildId[length] = '\0';

        return;
      }
    }

    void writeFrameLine(detail::LogBuffer& buffer, unsigned index, uint64_t address) {
      // A frame above the first holds a return address, which can be the first byte after the module when the call ends it.
      const uint64_t lookup = index == 0 ? address : address - 1;

      for (size_t position = 0; position < moduleCount; ++position) {
        if (lookup >= modules[position].begin && lookup < modules[position].end) {
          detail::writeCrashFrame(buffer, index, modules[position].name, address - modules[position].begin);
          return;
        }
      }

      detail::writeCrashFrame(buffer, index, "unknown", address);
    }

    size_t walk(CONTEXT context, uint64_t* frames) {
      size_t count = 0;

      while (count < MaxFrames && context.Rip != 0) {
        frames[count++] = context.Rip;

        DWORD64 imageBase = 0;
        RUNTIME_FUNCTION* function = RtlLookupFunctionEntry(context.Rip, &imageBase, nullptr);

        if (function == nullptr) {
          // A leaf function: its return address is at the top of the stack.
          context.Rip = *reinterpret_cast<const DWORD64*>(context.Rsp);
          context.Rsp += sizeof(DWORD64);
        } else {
          void* handlerData = nullptr;
          DWORD64 establisherFrame = 0;

          RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, context.Rip, function, &context, &handlerData, &establisherFrame, nullptr);
        }
      }

      return count;
    }

    HANDLE createLog(const detail::CrashTime& time) {
      if (folderLength == 0) {
        return INVALID_HANDLE_VALUE;
      }

      wchar_t path[FolderCapacity + NameBufferCapacity];
      std::memcpy(path, folder, folderLength * sizeof(wchar_t));

      for (unsigned attempt = 1; attempt <= MaxNameAttempts; ++attempt) {
        char name[NameBufferCapacity];
        const size_t length = detail::crashLogName(name, sizeof(name), time, attempt);

        if (length == 0) {
          return INVALID_HANDLE_VALUE;
        }

        for (size_t index = 0; index <= length; ++index) {
          path[folderLength + index] = static_cast<wchar_t>(name[index]);
        }

        const HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);

        if (file != INVALID_HANDLE_VALUE || GetLastError() != ERROR_FILE_EXISTS) {
          return file;
        }
      }

      return INVALID_HANDLE_VALUE;
    }

    void writeAll(HANDLE file, const char* data, size_t size) {
      while (size > 0) {
        DWORD written = 0;

        if (!WriteFile(file, data, static_cast<DWORD>(size), &written, nullptr) || written == 0) {
          return;
        }

        data += written;
        size -= written;
      }
    }

    void writeLog(const char* error, uint64_t errorCode, bool hasCode, uint64_t address, const uint64_t* frames, size_t frameCount) {
      detail::LogBuffer buffer(body, BodyCapacity);
      const detail::CrashTime time = detail::crashClock();

      detail::writeCrashDate(buffer, time);

      buffer.text("error: ");
      buffer.text(error);

      if (hasCode) {
        buffer.hex(errorCode);
        buffer.text(" at ");
        buffer.hex(address);
      }

      buffer.endLine();

      detail::writeCrashThread(buffer, GetCurrentThreadId());

      for (size_t index = 0; index < frameCount; ++index) {
        writeFrameLine(buffer, static_cast<unsigned>(index), frames[index]);
      }

      const HANDLE file = createLog(time);

      if (file != INVALID_HANDLE_VALUE) {
        writeAll(file, header, headerSize);
        writeAll(file, body, buffer.size());
        CloseHandle(file);
      }
    }

    // True when this thread is the one that writes the log. Under Wine the filter runs twice for one crash, so a crash that
    // already has its log, or that happens inside the handler, writes nothing.
    bool becomeWriter() {
      const DWORD thread = GetCurrentThreadId();
      DWORD expected = 0;

      if (writingThread.compare_exchange_strong(expected, thread)) {
        return true;
      }

      if (expected == thread) {
        return false;
      }

      while (!finished.load()) {
        Sleep(10);
      }

      return false;
    }

    LONG WINAPI handleException(EXCEPTION_POINTERS* pointers) {
      if (becomeWriter()) {
        uint64_t frames[MaxFrames];
        const size_t frameCount = walk(*pointers->ContextRecord, frames);
        const EXCEPTION_RECORD& record = *pointers->ExceptionRecord;

        writeLog("exception ", record.ExceptionCode, true, reinterpret_cast<uint64_t>(record.ExceptionAddress), frames, frameCount);

        finished.store(true);
        SetUnhandledExceptionFilter(previousFilter);
      }

      return EXCEPTION_CONTINUE_SEARCH;
    }

    void handleAbort(int signalNumber) {
      if (becomeWriter()) {
        CONTEXT context;
        RtlCaptureContext(&context);

        uint64_t frames[MaxFrames];
        const size_t frameCount = walk(context, frames);
        // The first frame is this handler.
        const size_t callerCount = frameCount > 0 ? frameCount - 1 : 0;

        writeLog("abort", 0, false, 0, frames + 1, callerCount);

        finished.store(true);
        std::signal(SIGABRT, previousAbortHandler);
        std::raise(signalNumber);
      }
    }

  }

  void installCrashHandler() {
    if (installed.exchange(true)) {
      return;
    }

    const oly::app::BuildInfo& info = oly::app::buildInfo();

    collectModules();
    readBuildId();

    const detail::CrashLogInfo logInfo{info.game, info.gameVersion, info.engineVersion, info.engineCommit, "windows-x64", mainModuleName, buildId};

    detail::LogBuffer headerBuffer(header, HeaderCapacity);

    detail::writeCrashHeader(headerBuffer, logInfo);

    headerSize = headerBuffer.size();

    const std::filesystem::path chosen = detail::chooseCrashFolder(detail::executableFolder(), info.game);
    const std::wstring& native = chosen.native();

    if (!native.empty() && native.size() + 2 < FolderCapacity) {
      std::memcpy(folder, native.data(), native.size() * sizeof(wchar_t));
      folderLength = native.size();

      if (folder[folderLength - 1] != L'\\' && folder[folderLength - 1] != L'/') {
        folder[folderLength++] = L'\\';
      }
    }

    ULONG guarantee = StackGuaranteeBytes;

    SetThreadStackGuarantee(&guarantee);

    previousFilter = SetUnhandledExceptionFilter(&handleException);
    previousAbortHandler = std::signal(SIGABRT, &handleAbort);
  }

}

#endif
