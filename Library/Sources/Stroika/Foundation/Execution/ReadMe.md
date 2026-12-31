# Stroika::[Foundation](../)::Execution

This folder contains all the Stroika Library [Foundation](../)::Execution source code.

## Overview

Execution pattern classes (external process runner, exception handling support, synchronization patterns, blocking queue, thread pools, and much more).

## Modules

- [Activity.h](Activity.h)
- [BlockingQueue.h](BlockingQueue.h)
- [CallbackRegistry.h](CallbackRegistry.h) - the callbacks an object calls from its own thread: added, removed by ID (not running once removed), called holding no lock
- [CommandLine.h](CommandLine.h) - parse command lines
- [Common.h](Common.h)
- [ConditionVariable.h](ConditionVariable.h) - support use of std::condition_variable
- [Console.h](Console.h) - the console window this program runs in: closing the one Windows opened just for it
- [DLLSupport.h](DLLSupport.h)
- [DefaultApplication.h](DefaultApplication.h) - open a web address or document in the application the user has for it
- [Exceptions.h](Exceptions.h)
- [FeatureNotSupportedException.h](FeatureNotSupportedException.h)
- [Finally.h](Finally.h) - very handy - try/finally like support
- [Function.h](Function.h) - DEPRECATED (since v3.0d25): std::function<> but comparable, by identity - use std::function, and CallbackRegistry.h for callbacks to remove later
- [Logger.h](Logger.h)
- [Module.h](Module.h)
- [ModuleGetterSetter.h](ModuleGetterSetter.h)
- [NullLock.h](NullLock.h)
- [OperationNotSupportedException.h](OperationNotSupportedException.h)
- [PIDLoop.h](PIDLoop.h)
- [Platform/](Platform/)
- [Process.h](Process.h)
- [ProcessRunner.h](ProcessRunner.h) - invoke process, hookup stdin/stdout to streams
- [ProgressMonitor.h](ProgressMonitor.h)
- [RequiredComponentMissingException.h](RequiredComponentMissingException.h)
- [RequiredComponentVersionMismatchException.h](RequiredComponentVersionMismatchException.h)
- [Resources/](Resources/)
- [SharedStaticData.h](SharedStaticData.h)
- [SignalHandlers.h](SignalHandlers.h)
- [Signals.h](Signals.h)
- [SilentException.h](SilentException.h)
- [Sleep.h](Sleep.h)
- [SpinLock.h](SpinLock.h)
- [Synchronized.h](Synchronized.h) - very useful pattern - like java/c# synchronized/lock - wrap object with its lock
- [Thread.h](Thread.h) - very helpful wrapper on std::thread supporting cancellation
- [ThreadPool.h](ThreadPool.h) - queue tasks and run them on a fixed size set of threads as the threads become ready
- [TimedLock.h](TimedLock.h) - acquire a lock with a deadline, throwing on timeout
- [Timeout.h](Timeout.h) - how Stroika reports a timeout, and the helpers that raise one
- [UpdatableWaitForIOReady.h](UpdatableWaitForIOReady.h)
- [UserCanceledException.h](UserCanceledException.h)
- [Users.h](Users.h)
- [VirtualLockable.h](VirtualLockable.h)
- [WaitableEvent.h](WaitableEvent.h)
- [WaitForIOReady.h](WaitForIOReady.h)
- [WhenTimeExceeded.h](WhenTimeExceeded.h)
