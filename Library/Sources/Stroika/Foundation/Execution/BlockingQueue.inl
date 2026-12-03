/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Streams/EOFException.h"

namespace Stroika::Foundation::Execution {

    /*
     ********************************************************************************
     ******************************** BlockingQueue<T> ******************************
     ********************************************************************************
     */

    template <typename T>
    BlockingQueue<T>::BlockingQueue (const Containers::Queue<T>& useQueue)
        : fState_{State_{.fQueue = useQueue}}
    {
        Require (useQueue.empty ()); // this constructor is only used to control the 'type' (data structure/backend) used by the Blocking Queue
    }
    template <typename T>
    inline bool BlockingQueue<T>::ItemOrEndOfInput_ (const State_& s)
    {
        return s.fEndOfInput or not s.fQueue.empty ();
    }
    template <typename T>
    inline void BlockingQueue<T>::AddTail (const T& e, Time::DurationSeconds /*timeout*/)
    {
        // Our locks are short-lived, so its safe to ignore the timeout - this will always be fast
        typename SynchronizedState_::WriteLock state{fState_};
        Require (not state->fEndOfInput);
        state->fQueue.AddTail (e);
    }
    template <typename T>
    inline void BlockingQueue<T>::SignalEndOfInput ()
    {
        fState_.rwget ()->fEndOfInput = true;
    }
    template <typename T>
    inline bool BlockingQueue<T>::EndOfInputHasBeenQueued () const
    {
        return fState_.cget ()->fEndOfInput;
    }
    template <typename T>
    inline bool BlockingQueue<T>::QAtEOF () const
    {
        typename SynchronizedState_::ReadLock state{fState_};
        return state->fEndOfInput and state->fQueue.empty ();
    }
    template <typename T>
    T BlockingQueue<T>::RemoveHead (Time::DurationSeconds timeout)
    {
        Thread::CheckForInterruption (); // a cancellation point even with an item ready, when nothing below waits
        typename SynchronizedState_::WriteLock state{fState_};
        if (not ItemOrEndOfInput_ (state.cref ())) {
            state.Wait (ItemOrEndOfInput_, timeout);
        }
        if (optional<T> item = state->fQueue.RemoveHeadIf ()) {
            return *item;
        }
        Execution::Throw (Streams::EOFException::kThe); // the end of input, and no items left
    }
    template <typename T>
    optional<T> BlockingQueue<T>::RemoveHeadIfPossible (Time::DurationSeconds timeout)
    {
        Thread::CheckForInterruption (); // a cancellation point even with an item ready, when nothing below waits
        typename SynchronizedState_::WriteLock state{fState_};
        if (not ItemOrEndOfInput_ (state.cref ()) and not state.WaitQuietly (ItemOrEndOfInput_, timeout)) {
            return nullopt; // timed out
        }
        return state->fQueue.RemoveHeadIf (); // nullopt - the end of input, and no items left
    }
    template <typename T>
    inline optional<T> BlockingQueue<T>::PeekHead () const
    {
        return fState_.cget ()->fQueue.HeadIf ();
    }
    template <typename T>
    inline bool BlockingQueue<T>::empty () const
    {
        return fState_.cget ()->fQueue.empty ();
    }
    template <typename T>
    inline size_t BlockingQueue<T>::size () const
    {
        return fState_.cget ()->fQueue.size ();
    }
    template <typename T>
    inline size_t BlockingQueue<T>::length () const
    {
        return size ();
    }
    template <typename T>
    inline Containers::Queue<T> BlockingQueue<T>::GetQueue () const
    {
        return fState_.cget ()->fQueue;
    }
    template <typename T>
    inline void BlockingQueue<T>::clear ()
    {
        fState_.rwget ()->fQueue.clear ();
    }

}
