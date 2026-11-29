#include "WindowActivation.h"

#import <AppKit/AppKit.h>

namespace DiffScopeBridge {

    void yieldWindowActivation(std::uint32_t processId) {
        if (@available(macOS 14.0, *)) {
            if ([NSApp isActive]) {
                auto *application = [NSRunningApplication runningApplicationWithProcessIdentifier:static_cast<pid_t>(processId)];
                if (application)
                    [NSApp yieldActivationToApplication:application];
            }
        }
    }

}
