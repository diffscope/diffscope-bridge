#ifndef DIFFSCOPE_BRIDGE_WINDOWACTIVATION_H
#define DIFFSCOPE_BRIDGE_WINDOWACTIVATION_H

#include <cstdint>

namespace DiffScopeBridge {

#if defined(_WIN32) || defined(__APPLE__)
    void yieldWindowActivation(std::uint32_t processId);
#else
    inline void yieldWindowActivation(std::uint32_t) {
    }
#endif

}

#endif
