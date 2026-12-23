#pragma once

namespace oly::native_host {

  // On a fatal signal (Linux) or an unhandled exception or abort (Windows) the handler writes crash-<date and time>.log, and the
  // process then ends as it would have without it. The folder is chosen here, since a crashed process cannot safely look for one:
  // the executable's, or the user's data folder when that cannot be written. A second call does nothing.
  void installCrashHandler();

}
