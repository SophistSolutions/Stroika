/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "InlineCache.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Cache;

namespace {
    /*
     *  Set when this thread's cleanup list begins running. Trivially destructible, so still readable afterwards - while the
     *  thread's other thread_locals are destroyed, and on the main thread while static destructors run.
     */
    thread_local bool tExited_{false};

    struct CleanupList_ {
        Private_::InlineCacheCleanupNode_* fHead{};
        ~CleanupList_ ()
        {
            tExited_ = true; // so an element's destructor, or one running later, finds the caches gone
            for (Private_::InlineCacheCleanupNode_* n = fHead; n != nullptr;) {
                Private_::InlineCacheCleanupNode_* next  = n->fNext;
                void*                              cache = n->fCache;
                n->fCache                                = nullptr; // not on a list: a later Add () registers again, and is refused
                n->fClear (cache);
                n = next;
            }
        }
    };
}

/*
 ********************************************************************************
 ************************* Private_::RegisterForThreadExit_ *********************
 ********************************************************************************
 */

bool Private_::RegisterForThreadExit_ (InlineCacheCleanupNode_* node)
{
    if (tExited_) [[unlikely]] {
        return false;
    }
    static thread_local CleanupList_ sList_; // made on a thread's first call: that registers its destructor
    node->fNext  = sList_.fHead;
    sList_.fHead = node;
    return true;
}
