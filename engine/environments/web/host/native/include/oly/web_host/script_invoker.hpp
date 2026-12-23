#pragma once

#include "oly/capi/c_api.h"
#include "oly/capi/engine_api.h"

extern "C" {
// The invoker calls Module.olyInvokeScript(engine, kind, id, events, eventCount): that JS function must exist before the
// first script call. The TS client calls this right after olyEngineCreate.
OLY_API void olyWebHostInstallScriptInvoker(OlyEngine* engine);
}
