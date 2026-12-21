#pragma once

namespace oly::native_host {
  // Installs the handler that writes crash-<date and time>.log when the process dies of a fatal signal (Linux) or an unhandled
  // exception or abort (Windows). The log goes beside the executable, or in the user's data folder when that cannot be written;
  // the folder is chosen here, since a crashed process cannot safely look for one. After the log the process ends as it would
  // have without the handler. Works in any build; a second call does nothing. runGame calls it in a distribution.
  void installCrashHandler();
}
