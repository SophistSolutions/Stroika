/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Execution_ThreadPool_h_
#define _Stroika_Foundation_Execution_ThreadPool_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <exception>
#include <functional>
#include <list>
#include <mutex>

#include "Stroika/Foundation/Common/UniqueID.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Execution/ConditionVariable.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Thread.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 *  TODO:
 *      @todo   https://github.com/SophistSolutions/Stroika/issues/1293 - task groups (strands): tasks of one group never run at once
 */

namespace Stroika::Foundation::Execution {

    /**
     *  The ThreadPool class creates a small fixed number of Thread objects, and lets you use them
     *  as if there were many more. You submit a task (a std::function) - named by the TaskID AddTask returns - and it gets
     *  eventually executed.
     *
     *  If as Task in the thread pool raises an exception - this will be IGNORED (except for the
     *  special case of Thread::AbortException which is used internally to end the threadpool or
     *  remove some threads). Because of this, your submitted runnable should take care of its own
     *  error handling internally.
     *
     *  ThreadPool mainly useful for servicing lost-cost calls/threads, where the overhead
     *  of constructing the thread is significant compared to the cost of performing the action,
     *  and where the priority & stacksize can all be predetermined and 'shared'.
     *  Also - where you want to CONTROL the level of thread creation (possibly to avoid
     *  denial-of-service (DOS) attacks or just accidental overloading).
     *
     *  \pre     Debug::AppearsDuringMainLifetime (); during the lifetime of the ThreadPool
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     *          all methods can be freely used from any thread, and they will block internally as needed.
     * 
     *  \note pointless to ever create threadpool and not use, so [[nodiscard]] appropriate
     */
    class [[nodiscard]] ThreadPool {
    public:
        /**
         *  Affects behavior of AddTask command. If a max provided, then attempts to Add
         *  will check this versus the actual pending Q length, and wait/throw if insufficient space.
         * 
         *  Use this overload to assure  thread pools don't 'blow up' with too many tasks.
         * 
         *  \note - often only provide QMax::fLength, since the default to not blocking - just throwing cuz Q full - is quite reasonable.
         */
        struct QMax {
            size_t fLength{0};

            /**
             *  Zero timeout means never wait (AddTask either adds or throws but doesn't wait for Q to empty enuf).
             */
            Time::DurationSeconds fAddBlockTimeout{0s};
        };

        /**
         */
        struct Options {
            /**
             *  number of threads allocated to service tasks.
             */
            unsigned int fThreadCount{thread::hardware_concurrency ()};

            /**
             *  Name used in various debug messages.
             */
            optional<Characters::String> fThreadPoolName;

            /**
             *  Default to no max Q - infinite queue size. Note, a value of fLength=fThreadCount, or some small mutiple, would often be reasonable.
             */
            optional<QMax> fQMax;

            /**
             *  defaults false;
             */
            bool fCollectStatistics{false};
        };

    public:
        /**
         *  \par Example Usage
         *      \code
         *          ThreadPool p{ThreadPool::Options{.fThreadCount = 3}};
         *          p.AddTask ([&q, &counter] () {
         *              ..dostuff..
         *          });
         *          p.WaitForTasksDone ();  // to let the tasks finish: destroying p aborts any incomplete tasks
         *      \endcode
         */
        ThreadPool ();
        ThreadPool (const Options& options);
        ThreadPool (ThreadPool&&)      = delete;
        ThreadPool (const ThreadPool&) = delete;

    public:
        nonvirtual ThreadPool& operator= (ThreadPool&&)      = delete;
        nonvirtual ThreadPool& operator= (const ThreadPool&) = delete;

    public:
        /**
         *  Destroying a threadpool aborts the tasks running, drops those not yet started, and waits for its threads to finish;
         *  it does not wait for tasks to complete - call WaitForTasksDone () first for that. Errors are eaten (cannot rethrow).
         *
         *  Abort, not wait, so destroying the pool (and whatever owns it) does not wait on work that may never finish - a
         *  task waiting for an event that never comes.
         *
         *  \note - ThreadPool used to have explicit abort methods, but there was no point. When aborting, you must wait for them all to
         *          shut down to destroy the object. And since you cannot restart the object, there is no point in ever aborting without destroying.
         *          so KISS - just destroy the ThreadPool object.
         */
        ~ThreadPool ();

    public:
        /**
         *  \note   It is important (required) that all tasks added to a ThreadPool respond in a timely manner to Thread Abort.
         *          ThreadPool counts on that for clean shutdown.
         * 
         *          This means periodically calling CheckForInterruption () and that any waits respect thread cancellation (stop_token).
         * 
         *          Tasks may exit via exception, but nothing will be done with that exception (beyond DbgTrace logging). So generally
         *          not a good idea, except for ThreadAbort handling.
         */
        using TaskType = function<void ()>;

    public:
        /**
         *  \brief Names a task AddTask added - for AbortTask, IsPresent, IsRunning and WaitForTask. No two the same in a process, so
         *         one from another ThreadPool names none of this one's; nor does TaskID{}.
         *
         *  \note Why an ID, and not the task, to name one by: @see CallbackRegistry (and the same task can be added twice, too).
         */
        using TaskID = Common::UniqueID<ThreadPool>;

    public:
        /**
         *  These options have have been modified by various APIs, and reflect the current state of options, not necessarily those that the
         *  ThreadPool  was created with.
         */
        nonvirtual Options GetOptions () const;

    public:
        /**
         *  This returns the number of threads in the pool (not the number of tasks). Note 0 is a legal size.
         */
        nonvirtual unsigned int GetPoolSize () const;

    public:
        /**
         *  Adds threads, or removes them, so the pool has poolSize. Note - 0 is a legal size.
         *
         *  Shrinking removes idle threads first. A busy thread chosen to go runs no further task, and goes once its running task
         *  ends - SetPoolSize waits for that, so it can wait as long as that task runs. GetPoolSize () reports the new size at
         *  once.
         *
         *  \note   ***Cancellation Point*** - aborted while it waits, the threads chosen still go, at the next SetPoolSize ().
         */
        nonvirtual void SetPoolSize (unsigned int poolSize);

    public:
        /**
         *  Add the given task to the queue (possibly blocking til space in the Q or throwing if no space in Q, but does NOT block waiting for Q to till).
         *
         *  \par Example Usage
         *      \code
         *          ThreadPool p;
         *          p.AddTask ([] () {doIt ();});
         *      \endcode
         * 
         *  if qmax is provided, it takes precedence over any default value associated with the ThreadPool (constructor). If neither
         *  provided (as an argument or associated with the pool, this is treated as no max, and the addition just proceeds.
         * 
         *  If qMax provided (even indirectly), assure task q length doesn't exceed argument by waiting up to the qMax
         *  duration, and either timing out, or successfully add the task.
         *
         *  Returns the TaskID naming the task added - for AbortTask, IsPresent, IsRunning and WaitForTask.
         */
        nonvirtual TaskID AddTask (const TaskType& task, const optional<Characters::String>& name = nullopt);
        nonvirtual TaskID AddTask (const TaskType& task, QMax qmax, const optional<Characters::String>& name = nullopt); ///< \brief ... waiting for (or throwing if no) room in the queue, per qmax

    private:
        nonvirtual TaskID AddTask_ (const TaskType& task, const optional<QMax>& qmax, const optional<Characters::String>& name);

    public:
        /**
         *  \brief What AddTaskWithResult returns: the task's ID, and - once the task is done - its result. Copies share the result.
         *
         *  Like a std::shared_future, except that waiting for the result is a cancellation point.
         */
        template <typename R>
        class TaskWithResult {
        public:
            /**
             *  What GetResult () returns: the task's result, or void
             */
            using ResultType = conditional_t<is_void_v<R>, void, add_lvalue_reference_t<const R>>;

        public:
            /**
             */
            nonvirtual TaskID GetID () const;

        public:
            /**
             *  \brief true once the task is done - so GetResult () returns, or throws, at once
             */
            nonvirtual bool IsDone () const;

        public:
            /**
             *  \brief Waits until the task is done, then returns what it returned - or rethrows what it threw
             *
             *  A task aborted (AbortTask, AbortTasks, the pool's destruction) while it ran, or removed before it ran, throws an
             *  errc::operation_canceled SystemErrorException here - not Thread::AbortException, which would read as an abort of
             *  the thread calling this. For a removed one that comes once nothing holds the task any more - including a TaskInfo
             *  copy of it (GetTasks, GetTaskInfo).
             *
             *  Throws errc::timed_out (@see ThrowError) if the task is not done in time.
             *
             *  \note   ***Cancellation Point*** - unlike std::future's get ()
             */
            nonvirtual ResultType GetResult (Time::DurationSeconds timeout = Time::kInfinity) const;

        public:
            /**
             *  \brief GetResult (), waiting until timeoutAt
             *
             *  \note   ***Cancellation Point***
             */
            nonvirtual ResultType GetResultUntil (Time::TimePointSeconds timeoutAt) const;

        private:
            struct Rep_;
            TaskWithResult (TaskID id, const shared_ptr<Rep_>& rep);

        private:
            TaskID           fID_;
            shared_ptr<Rep_> fRep_;

        private:
            friend class ThreadPool;
        };

    public:
        /**
         *  \brief AddTask, for a task whose result the caller wants - the value it returns, or the exception it throws: from
         *         GetResult () on what this returns
         *
         *  Unlike AddTask's, an exception the task throws is not dropped: GetResult () rethrows it.
         *
         *  \par Example Usage
         *      \code
         *          ThreadPool p;
         *          auto       r = p.AddTaskWithResult ([] () { return 6 * 7; });
         *          EXPECT_EQ (r.GetResult (), 42);
         *      \endcode
         */
        template <invocable F>
        nonvirtual TaskWithResult<invoke_result_t<F>> AddTaskWithResult (F&& task, const optional<Characters::String>& name = nullopt);
        template <invocable F>
        nonvirtual TaskWithResult<invoke_result_t<F>> AddTaskWithResult (F&& task, QMax qmax, const optional<Characters::String>& name = nullopt); ///< \brief ... waiting for (or throwing if no) room in the queue, per qmax

    private:
        template <invocable F>
        nonvirtual TaskWithResult<invoke_result_t<F>> AddTaskWithResult_ (F&& task, const optional<QMax>& qmax,
                                                                          const optional<Characters::String>& name);

    public:
        /**
         *  It is NOT an error to call this with a task that is not in the Queue
         *  (since it would be a race to try to find out if it was already executed).
         *
         *  It can cancel a task if it has not yet been started, or EVEN if its already in
         *  progress (see Thread::Abort - it sends abort signal)
         *
         *  A running task is aborted by aborting its thread, which the pool replaces with a new one: a thread's abort is one-way
         *  (as a std::stop_token's stop request is), so that thread cannot go on to run another task.
         *
         *  The function doesn't return until the task has been successfully cancelled, or it throws if timeout.
         */
        nonvirtual void AbortTask (TaskID task, Time::DurationSeconds timeout = Time::kInfinity);

    public:
        /**
         *  See AbortTask () - it aborts all tasks - if any: the pending ones are dropped, and each pool thread is aborted (so its
         *  running task, if any, with it) and replaced by a new one. Returns once the aborted threads are done, or throws when they
         *  are not, by timeout - one timeout for all of them.
         */
        nonvirtual void AbortTasks (Time::DurationSeconds timeout = Time::kInfinity);

    public:
        /**
         *  returns true if queued OR actively running.
         */
        nonvirtual bool IsPresent (TaskID task) const;

    public:
        /**
         *  returns true actively running
         */
        nonvirtual bool IsRunning (TaskID task) const;

    public:
        /**
         *  throws if timeout. Returns when task has completed (or if not in task q)
         *
         *  \note   The task has then run, but what it captured may not be destroyed yet: its thread does that just after. The same goes
         *          for WaitForTasksDone. Destroying the ThreadPool waits for that too.
         */
        nonvirtual void WaitForTask (TaskID task, Time::DurationSeconds timeout = Time::kInfinity) const;

    public:
        /**
         */
        struct TaskInfo {
            TaskID                           fID;
            TaskType                         fTask;
            optional<Characters::String>     fName;
            optional<Time::TimePointSeconds> fRunningSince; // if missing, cuz not running

            nonvirtual bool IsRunning () const;
        };

    public:
        /**
         *  \brief returns GetPendingTasks () + GetRunningTasks () - but also some extra information about each task
         */
        nonvirtual Containers::Collection<TaskInfo> GetTasks () const;

    public:
        /**
         *  \brief The given task's TaskInfo, as GetTasks () gives it - or nullopt if it is not present: done (or aborted), or
         *         never added
         */
        nonvirtual optional<TaskInfo> GetTaskInfo (TaskID task) const;

    public:
        /**
         *  return all tasks which are queued, but haven't yet been assigned to a thread.
         */
        nonvirtual Containers::Collection<TaskID> GetPendingTasks () const;

    public:
        /**
         *  return all tasks which are currently running (assigned to some thread  in the thread pool).
         *  \note - this is a snapshot in time of something which is often rapidly changing, so by the time
         *  you look at it, it may have changed (but since we use shared_ptrs, its always safe to look at).
         */
        nonvirtual Containers::Collection<TaskID> GetRunningTasks () const;

    public:
        /**
         *  \brief return total number of tasks, either pending, or currently running.
         * 
         *  This is GetRunningTasks().size () + GetPendingTasks ().size (), or alternatively GetTasks.size (), but more efficient.
         */
        nonvirtual size_t GetTasksCount () const;

    public:
        /**
         *  \brief return GetPendingTasks ().size (), except probably much more efficient
         */
        nonvirtual size_t GetPendingTasksCount () const;

    public:
        /**
         *  Wait for the given amount of time for all (either given argument or all tasks in this thread pool) to be done.
         *
         *   When called with a specific set of tasks, this procedure waits for exactly those tasks. When called with no task
         *   argument, it waits until GetTaskCount () == 0.
         *
         *   \note For the all-tasks overload, if new tasks are added to the thread pool, those are waited for too.
         *         But - its perfectly legal to add new tasks after this returns, so the task count could increase (if tasks were added) after
         *         this returns without exception (obviously there are likely more tasks if it returns with a timeout exception).
         *
         *  \note ***Cancellation Point***
         */
        nonvirtual void WaitForTasksDone (const Traversal::Iterable<TaskID>& tasks, Time::DurationSeconds timeout = Time::kInfinity) const;
        nonvirtual void WaitForTasksDone (Time::DurationSeconds timeout = Time::kInfinity) const;

    public:
        /**
         *  Wait for the given amount of time for all (either given argument or all tasks in this thread pool) to be done.
         *
         *   When called with a specific set of tasks, this procedure waits for exactly those tasks. When called with no task
         *   argument, it waits until GetTaskCount () == 0.
         *
         *   \note For the all-tasks overload, if new tasks are added to the thread pool, those are waited for too.
         *         But - its perfectly legal to add new tasks after this returns, so the task count could increase (if tasks were added) after
         *         this returns without exception (obviously there are likely more tasks if it returns with a timeout exception).
         *
         *  \note ***Cancellation Point***
         */
        nonvirtual void WaitForTasksDoneUntil (const Traversal::Iterable<TaskID>& tasks, Time::TimePointSeconds timeoutAt) const;
        nonvirtual void WaitForTasksDoneUntil (Time::TimePointSeconds timeoutAt) const;

    public:
        /**
         *  NOTE - see https://github.com/SophistSolutions/Stroika/issues/1127 (STK-995) for how we might cheaply significantly improve these stats
         */
        struct Statistics {
            unsigned int fNumberOfTasksAdded{0};

            /**
             *  Reports number of tasks that ran to completion, possibly with exceptions, possibly without
             */
            unsigned int fNumberOfTasksCompleted{0};

            /**
             *  This is the divisor for fTotalTimeConsumed, and may not include all tasks for a variety of reasons (canceled etc).
             *  It doesn't contain tasks not yet run. Number of tasks reporting COULD exceed number added (since you can reset counters
             *  while there are tasks in queue).
             */
            unsigned int fNumberOfTasksReporting{0};

            Time::DurationSeconds fTotalTimeConsumed{0.0};

            /**
             *
             */
            optional<Time::DurationSeconds> GetMeanTimeConsumed () const;

            /**
             *  See Characters::ToString ()
             */
            nonvirtual Characters::String ToString () const;
        };

    public:
        /**
         *  \pre (GetOptions ().fCollectStatistics);
         */
        nonvirtual void ResetStatistics ();

    public:
        /**
         *  \pre (GetOptions ().fCollectStatistics);
         */
        nonvirtual Statistics GetCurrentStatistics () const;

    public:
        /**
         *  a helpful debug dump of the ThreadPool status
         */
        nonvirtual Characters::String ToString () const;

    private:
        bool       fCollectStatistics_{false};
        Statistics fCollectedTaskStats_;

    private:
        nonvirtual void Abort_ () noexcept;

    private:
        nonvirtual void AbortAndWaitForDone_ () noexcept;

    private:
        class MyRunnable_;

    private:
        struct TPInfo_ {
            Thread::Ptr             fThread;
            shared_ptr<MyRunnable_> fRunnable;
        };

    private:
        struct PendingTaskInfo_ {
            TaskID                       fID;
            TaskType                     fTask;
            optional<Characters::String> fName;
        };

    private:
        // Called internally from threadpool tasks - to wait until there is a new task for this thread (runnable) to run, put in
        // its fCurTask. This will not return UNTIL it has one (except via exception like Thread::AbortException) - never, for a
        // thread chosen to go (SetPoolSize), which it aborts
        nonvirtual void    WaitForNextTask_ (MyRunnable_& runnable);
        nonvirtual TPInfo_ mkThread_ ();

    private:
        // With fCriticalSection_.fMutex held: is the task pending or running; how many tasks are
        nonvirtual bool   IsPresent_ (TaskID task) const;
        nonvirtual size_t GetTasksCount_ () const;

    private:
        // With fCriticalSection_.fMutex held, after a task is taken, finished or removed: wakes the waits for that - AddTask with a
        // QMax, WaitForTask, WaitForTasksDoneUntil - if any
        nonvirtual void NotifyProgress_ () const;

    private:
        /*
         *  fCriticalSection_.fMutex protects fThreads_, fPendingTasks_, fProgressWaiters_ and the fields of each thread's
         *  MyRunnable_ - each a very short critical section, except for SetPoolSize (). Its condition variable is notified when a
         *  task is added (a pool thread waits for one), and - only while fProgressWaiters_ - when one is taken, finished or removed.
         */
        mutable ConditionVariable<>     fCriticalSection_;
        mutable unsigned int            fProgressWaiters_{0}; // the waits for a task to be taken, finished or removed, under way
        atomic<bool>                    fAborted_{false};
        optional<QMax>                  fDefaultQMax_;
        Containers::Collection<TPInfo_> fThreads_; // all threads, and a data member for thread object, and one for running task, if any
        list<PendingTaskInfo_>          fPendingTasks_; // tasks not yet running - somewhat like a queue, but allow remove from middle
        atomic<unsigned int>            fNextThreadEntryNumber_{1};
        optional<Characters::String>    fThreadPoolName_;

    private:
        friend class MyRunnable_; // So MyRunnable_ can call WaitForNextTask_()

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d5 use Options")]] ThreadPool (unsigned int tc, const optional<Characters::String>& name = nullopt)
            : ThreadPool{Options{tc, name}}
        {
        }
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "ThreadPool.inl"

#endif /*_Stroika_Foundation_Execution_ThreadPool_h_*/
