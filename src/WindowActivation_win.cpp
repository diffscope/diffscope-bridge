#include "WindowActivation.h"

#include <windows.h>

namespace DiffScopeBridge {

    void yieldWindowActivation(std::uint32_t processId) {
        if (processId != ASFW_ANY)
            AllowSetForegroundWindow(processId);
    }

}
