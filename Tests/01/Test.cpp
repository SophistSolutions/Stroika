/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Caching
#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <iostream>
#include <random>
#include <thread>
#include <utility>

#include "Stroika/Foundation/Cache/BloomFilter.h"
#include "Stroika/Foundation/Cache/InlineCache.h"
#include "Stroika/Foundation/Cache/LRUCache.h"
#include "Stroika/Foundation/Cache/Memoizer.h"
#include "Stroika/Foundation/Cache/TimedCache.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Cryptography/Digest/Algorithm/SuperFastHash.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/TimingTrace.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/IO/Network/CIDR.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/Memory/Optional.h"
#include "Stroika/Foundation/Traversal/DiscreteRange.h"

#include "Stroika/Frameworks/Test/ArchtypeClasses.h"
#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Cache;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Frameworks;

#if qStroika_HasComponent_googletest
namespace {
    namespace Test1_Simple_Private_ {
        void T1_ ()
        {
            LRUCache<string, string> tmp{3};
            tmp.Add ("a", "1");
            tmp.Add ("b", "2");
            tmp.Add ("c", "3");
            tmp.Add ("d", "4");
            EXPECT_TRUE (not tmp.Lookup ("a").has_value ());
            EXPECT_EQ (tmp.Lookup ("b"), "2");
            EXPECT_EQ (tmp.Lookup ("d"), "4");

            LRUCache<string, string> tmp2 = tmp;
            EXPECT_TRUE (not tmp2.Lookup ("a").has_value ());
            EXPECT_EQ (tmp2.Lookup ("b"), "2");
            EXPECT_EQ (tmp2.Lookup ("d"), "4");
        }
        void T2_ ()
        {
            using CACHE = LRUCache<string, string, LRUCacheSupport::WithKeyHashTraits<LRUCacheSupport::DefaultTraits<string, string>>>;
            CACHE tmp{10, equal_to<string>{}, 10};
            tmp.Add ("a", "1");
            tmp.Add ("b", "2");
            tmp.Add ("c", "3");
            tmp.Add ("d", "4");

            EXPECT_TRUE (not tmp.Lookup ("a").has_value () or *tmp.Lookup ("a") == "1"); // could be missing or found but if found same value
            EXPECT_TRUE (tmp.Lookup ("b") == "2");
            EXPECT_TRUE (tmp.Lookup ("d") == "4");

            CACHE tmp2 = tmp;
            EXPECT_TRUE (not tmp2.Lookup ("a").has_value () or *tmp2.Lookup ("a") == "1"); // could be missing or found but if found same value
            EXPECT_EQ (tmp2.Lookup ("b"), "2");
            EXPECT_EQ (tmp2.Lookup ("d"), "4");
        }
        void T3_ ()
        {
            // using C++17 deduction guides
            //LRUCache tmp{pair<string, string>{}, 10, 10, hash<string>{}};
#if qCompilerAndStdLib_deduce_template_arguments_CTOR_Buggy
            auto tmp = Factory::LRUCache::Maker<string, string>{}(10, 10, hash<string>{});
#else
            LRUCache tmp = Factory::LRUCache::Maker<string, string>{}(10, 10, hash<string>{});
#endif
            tmp.Add ("a", "1");
            tmp.Add ("b", "2");
            tmp.Add ("c", "3");
            tmp.Add ("d", "4");

            EXPECT_TRUE (not tmp.Lookup ("a").has_value () or *tmp.Lookup ("a") == "1"); // could be missing or found but if found same value
            EXPECT_TRUE (tmp.Lookup ("b") == "2");
            EXPECT_TRUE (tmp.Lookup ("d") == "4");

            LRUCache tmp2 = tmp;
            EXPECT_TRUE (not tmp2.Lookup ("a").has_value () or *tmp2.Lookup ("a") == "1"); // could be missing or found but if found same value
            EXPECT_EQ (tmp2.Lookup ("b"), "2");
            EXPECT_EQ (tmp2.Lookup ("d"), "4");
        }
    }
    GTEST_TEST (Foundation_Caching, Simple_LRUCache_)
    {
        Debug::TraceContextBumper ctx{"Simple_LRUCache_"};
        Test1_Simple_Private_::T1_ ();
        Test1_Simple_Private_::T2_ ();
        Test1_Simple_Private_::T3_ ();
    }
}

namespace {
    GTEST_TEST (Foundation_Caching, LRUCache_ObjWithNoArgCTORs_)
    {
        Debug::TraceContextBumper ctx{"LRUCache_ObjWithNoArgCTORs_"};
        struct TNoCTOR_ {
            TNoCTOR_ (int)
            {
            }
            TNoCTOR_ () = delete;
            bool operator== ([[maybe_unused]] const TNoCTOR_& rhs) const
            {
                return true;
            }
        };
        LRUCache<TNoCTOR_, TNoCTOR_> test{10};
        test.Add (TNoCTOR_{1}, TNoCTOR_{1});
        (void)test.Lookup (TNoCTOR_{1});
    }
}

namespace {
    GTEST_TEST (Foundation_Caching, LRUCache_Elements_)
    {
        Debug::TraceContextBumper ctx{"LRUCache_Elements_"};
        LRUCache<string, string>  tmp{3};
        tmp.Add ("a", "1");
        tmp.Add ("b", "2");
        tmp.Add ("c", "3");
        tmp.Add ("d", "4");
        Containers::Mapping<string, string> x = tmp.Elements (); // subtle cuz converting traits type
        EXPECT_TRUE (x.length () <= 4);
        for (auto i : tmp.Elements ()) {
            EXPECT_TRUE (i.fKey == "a" or i.fKey == "b" or i.fKey == "c" or i.fKey == "d");
            EXPECT_TRUE (i.fValue == "1" or i.fValue == "2" or i.fValue == "3" or i.fValue == "4");
        }
    }
}

namespace {
    namespace Test4_TimedCache_Private_ {
        // FROM Example Usage in TimedCache<>
        using Characters::String;
        namespace Example1_ {
            struct DiskSpaceUsageType {
                int size;
            };
            // do the actual lookup part which maybe slow
            auto LookupDiskStats_ ([[maybe_unused]] const String& filename) -> DiskSpaceUsageType
            {
                return DiskSpaceUsageType{33};
            };

            using namespace Time;
            Cache::TimedCache<String, DiskSpaceUsageType> sDiskUsageCache_{5.0_duration};
            // explicitly caller maintaining the cache
            optional<DiskSpaceUsageType> LookupDiskStats_Try1 (String diskName)
            {
                optional<DiskSpaceUsageType> o = sDiskUsageCache_.Lookup (diskName);
                if (not o.has_value ()) {
                    o = LookupDiskStats_ (diskName);
                    if (o) {
                        sDiskUsageCache_.Add (diskName, *o);
                    }
                }
                return o;
            }
            // more automatic maintainance of that update pattern
            DiskSpaceUsageType LookupDiskStats_Try2 (String diskName)
            {
                return sDiskUsageCache_.LookupValue (diskName,
                                                     [] (String diskName) -> DiskSpaceUsageType { return LookupDiskStats_ (diskName); });
            }
            // or still simpler
            DiskSpaceUsageType LookupDiskStats_Try3 (String diskName)
            {
#if qCompilerAndStdLib_arm_ubsan_callDirectFunInsteadOfThruLamdba_Buggy
                if (Debug::kBuiltWithUndefinedBehaviorSanitizer) {
                    // Arm/Raspi g++-11 at least, broken here and generate either badcode for below, or more likely just spurious warning from ubsan...
                    // -- LGP 2023-11-08
                    return LookupDiskStats_Try2 (diskName);
                }
#endif
                return sDiskUsageCache_.LookupValue (diskName, LookupDiskStats_);
            }
            void DoIt ()
            {
                EXPECT_TRUE (Memory::NullCoalesce (LookupDiskStats_Try1 ("xx")).size == 33);
                EXPECT_TRUE (LookupDiskStats_Try2 ("xx").size == 33);
                EXPECT_TRUE (LookupDiskStats_Try3 ("xx").size == 33);
                [[maybe_unused]] auto n = sDiskUsageCache_.Elements ().size ();
                for (const auto& ci : sDiskUsageCache_.Elements ()) {
                    sDiskUsageCache_.Add (ci.fKey, ci.fValue, ci.fLastRefreshedAt);
                }
            }
        }
        namespace Example2_ {
            using Time::Duration;

            using ScanFolderKey_ = String;
            const Duration kAgeForScanPersistenceCache_{5min};
            struct FolderDetails_ {
                int size; // ...info to cache about a folder
            };

            struct CACHE_TRAITS_ : TimedCacheSupport::DefaultTraits<ScanFolderKey_, shared_ptr<FolderDetails_>> {
                static constexpr inline bool kAutomaticallyMarkDataAsRefreshedEachTimeAccessed = true; // override one value from default
            };
            TimedCache<ScanFolderKey_, shared_ptr<FolderDetails_>, CACHE_TRAITS_> sCachedScanFoldersDetails_{kAgeForScanPersistenceCache_};

            shared_ptr<FolderDetails_> AccessFolder_ (const ScanFolderKey_& folder)
            {
                if (optional<shared_ptr<FolderDetails_>> o = sCachedScanFoldersDetails_.Lookup (folder)) {
                    return *o;
                }
                else {
                    shared_ptr<FolderDetails_> fd = make_shared<FolderDetails_> (); // and fill in default values looking at disk
                    sCachedScanFoldersDetails_.Add (folder, fd);
                    return fd;
                }
            }

            void DoIt ()
            {
                auto f1      = AccessFolder_ ("folder1");
                auto f2      = AccessFolder_ ("folder2");
                auto f1again = AccessFolder_ ("folder1"); // if you trace through the debug code you'll see this is a cache hit
            }
        }
    }
    GTEST_TEST (Foundation_Caching, TimedCache_Basics)
    {
        Debug::TraceContextBumper ctx{"TimedCache_Basics"};
        Test4_TimedCache_Private_::Example1_::DoIt ();
        Test4_TimedCache_Private_::Example2_::DoIt ();
    }
}

namespace {
    GTEST_TEST (Foundation_Caching, TimedCache_void_result)
    {
        Debug::TraceContextBumper            ctx{"TimedCache_void_result"};
        TimedCache<Characters::String, void> validAccessKeyCache{30s};
        EXPECT_TRUE (validAccessKeyCache.GetExpiration ("fred") == nullopt);
        validAccessKeyCache.Add ("fred");
        EXPECT_TRUE (validAccessKeyCache.GetExpiration ("fred"));
    }
}

namespace {
    namespace Test5_Memoizer_Private_ {
        using namespace LRUCacheSupport;
        // use internally synchronized cache for memoizer
        template <typename K, typename V>
        using MyCache_ = LRUCache<K, V, InternallySynchronizedTraits<DefaultTraits<K, V>>>;
    }
    GTEST_TEST (Foundation_Caching, Memoizer_)
    {
        Debug::TraceContextBumper ctx{"Memoizer_"};
        {
            unsigned int                      totalCallsCount{};
            Memoizer<int, LRUCache, int, int> memoizer{[&totalCallsCount] (int a, int b) {
                totalCallsCount++;
                return a + b;
            }};
            EXPECT_TRUE (memoizer (1, 1) == 2 and totalCallsCount == 1);
            EXPECT_TRUE (memoizer (1, 1) == 2 and totalCallsCount == 1);
        }
#if 0
            {
                // https://github.com/SophistSolutions/Stroika/issues/944 (STK-812)
                // trying to figure out how to do...
                unsigned int totalCallsCount{};
                Memoizer     memoizer{[&totalCallsCount](int a, int b) { totalCallsCount++;  return a + b; }};
                EXPECT_TRUE (memoizer (1, 1) == 2 and totalCallsCount == 1);
                EXPECT_TRUE (memoizer (1, 1) == 2 and totalCallsCount == 1);
            }
#endif

        {
            unsigned int totalCallsCount{};
            Memoizer     memoizer = Factory::Memoizer::Make ([&totalCallsCount] (int a, int b) {
                totalCallsCount++;
                return a + b;
            });
            EXPECT_TRUE (memoizer (1, 1) == 2 and totalCallsCount == 1);
            EXPECT_TRUE (memoizer (1, 1) == 2 and totalCallsCount == 1);
        }
        {
            unsigned int totalCallsCount{};
            Memoizer     memoizer = Factory::Memoizer::Make<LRUCache> ([&totalCallsCount] (int a, int b) {
                totalCallsCount++;
                return a + b;
            });
            EXPECT_TRUE (memoizer (1, 1) == 2 and totalCallsCount == 1);
            EXPECT_TRUE (memoizer (1, 1) == 2 and totalCallsCount == 1);
        }
        {
            unsigned int totalCallsCount{};
            Memoizer     memoizer = Factory::Memoizer::Make<TimedCache> ([&totalCallsCount] (int a, int b) {
                totalCallsCount++;
                return a + b;
            });
            EXPECT_TRUE (memoizer (1, 1) == 2 and totalCallsCount == 1);
            EXPECT_TRUE (memoizer (1, 1) == 2 and totalCallsCount == 1);
        }
        {
            unsigned int totalCallsCount{};
            Memoizer     memoizer = Factory::Memoizer::Make<Test5_Memoizer_Private_::MyCache_> ([&totalCallsCount] (int a, int b) {
                totalCallsCount++;
                return a + b;
            });
            EXPECT_TRUE (memoizer (1, 1) == 2 and totalCallsCount == 1);
            EXPECT_TRUE (memoizer (1, 1) == 2 and totalCallsCount == 1);
        }
    }
}

namespace {
    namespace Test5b_MemoizerCopies_Private_ {
        struct Counted_ {
            static inline int sCopies{};
            int               fValue{};
            Counted_ (int v)
                : fValue{v}
            {
            }
            Counted_ (const Counted_& src)
                : fValue{src.fValue}
            {
                ++sCopies;
            }
            Counted_& operator= (const Counted_&)        = default;
            bool      operator== (const Counted_&) const = default;
        };
    }
    GTEST_TEST (Foundation_Caching, Memoizer_CopiesEachArgumentOnceOnAHit_)
    {
        using namespace Test5b_MemoizerCopies_Private_;
        Memoizer<int, LRUCache, Counted_> memoizer{[] (Counted_ c) { return c.fValue + 1; }};
        const Counted_                    arg{1};
        EXPECT_EQ (memoizer (arg), 2); // a miss: into the key, and into the function's argument
        Counted_::sCopies = 0;
        EXPECT_EQ (memoizer (arg), 2); // a hit
        EXPECT_EQ (Counted_::sCopies, 1) << "one copy: into the lookup key";
    }
}

namespace {
    GTEST_TEST (Foundation_Caching, Memoizer_FactoryMakeUsesTheCacheItIsGiven_)
    {
        auto f = [] (int a, int b) { return a + b; };
        // the Memoizer's type names its cache template, so a Make<CACHE> that ignored CACHE would be a different type
        EXPECT_TRUE ((same_as<decltype (Factory::Memoizer::Make (std::move (f))), Memoizer<int, LRUCache, int, int>>));
        EXPECT_TRUE ((same_as<decltype (Factory::Memoizer::Make<LRUCache> (std::move (f))), Memoizer<int, LRUCache, int, int>>));
        EXPECT_TRUE ((same_as<decltype (Factory::Memoizer::Make<TimedCache> (std::move (f))), Memoizer<int, TimedCache, int, int>>));
        EXPECT_TRUE ((same_as<decltype (Factory::Memoizer::Make<Test5_Memoizer_Private_::MyCache_> (std::move (f))),
                              Memoizer<int, Test5_Memoizer_Private_::MyCache_, int, int>>));
    }
    GTEST_TEST (Foundation_Caching, Memoizer_FactoryMakeTakesALambdaHeldInAVariable_)
    {
        unsigned int calls = 0;
        auto         f     = [&calls] (int a, int b) {
            ++calls;
            return a + b;
        };
        const auto cf = f;
        // an lvalue: Make (FUNCTION&&) deduces FUNCTION as a reference to the lambda (a const one, for cf)
        auto memoizer      = Factory::Memoizer::Make (f);
        auto constMemoizer = Factory::Memoizer::Make (cf);
        EXPECT_TRUE ((same_as<decltype (memoizer), Memoizer<int, LRUCache, int, int>>));
        EXPECT_TRUE ((same_as<decltype (constMemoizer), Memoizer<int, LRUCache, int, int>>));
        EXPECT_EQ (memoizer (1, 2), 3);
        EXPECT_EQ (memoizer (1, 2), 3);
        EXPECT_EQ (calls, 1u);
    }
}

namespace {
    namespace Test6_CallerStalenessCache_ {
        // FROM Example Usage in ???
        namespace Private_ {
            unsigned int  sCalls1_{0};
            optional<int> LookupExternalInternetAddress_ (optional<Time::DurationSeconds> allowedStaleness = {})
            {
                static TimedCache<void, optional<int>> sCache_;
                return sCache_.LookupValue (allowedStaleness.value_or (30s), [] () -> optional<int> {
                    sCalls1_++;
                    return 1;
                });
            }
            void Test_void_ ()
            {
                EXPECT_TRUE (LookupExternalInternetAddress_ () == 1 and Private_::sCalls1_ == 1);
                EXPECT_TRUE (LookupExternalInternetAddress_ () == 1 and Private_::sCalls1_ == 1);
            }
        }
        namespace Private_ {
            unsigned int  sCalls2_{0};
            optional<int> MapValue_ (int value, optional<Time::DurationSeconds> allowedStaleness = {})
            {
                static TimedCache<int, optional<int>> sCache_;
                return sCache_.LookupValue (value, allowedStaleness.value_or (30s), [=] (int v) -> optional<int> {
                    sCalls2_++;
                    return v;
                });
            }
            void Test_keyed_ ()
            {
                EXPECT_TRUE (MapValue_ (1) == 1 and sCalls2_ == 1);
                EXPECT_TRUE (MapValue_ (2) == 2 and sCalls2_ == 2);
                EXPECT_TRUE (MapValue_ (1) == 1 and sCalls2_ == 2);
                EXPECT_TRUE (MapValue_ (2) == 2 and sCalls2_ == 2);
            }
        }
        namespace Private_Sync_ {
            unsigned int  sCalls1_{0};
            optional<int> LookupExternalInternetAddress_ (optional<Time::DurationSeconds> allowedStaleness = {})
            {
                static SynchronizedTimedCache<void, optional<int>> sCache_;
                return sCache_.LookupValue (allowedStaleness.value_or (30s), [] () -> optional<int> {
                    sCalls1_++;
                    return 1;
                });
            }
            void Test_void_ ()
            {
                EXPECT_TRUE (LookupExternalInternetAddress_ () == 1 and sCalls1_ == 1);
                EXPECT_TRUE (LookupExternalInternetAddress_ () == 1 and sCalls1_ == 1);
            }
        }
        namespace Private_Sync_ {
            unsigned int  sCalls2_{0};
            optional<int> MapValue_ (int value, optional<Time::DurationSeconds> allowedStaleness = {})
            {
                static SynchronizedTimedCache<int, optional<int>> sCache_;
                return sCache_.LookupValue (value, allowedStaleness.value_or (30s), [=] (int v) -> optional<int> {
                    sCalls2_++;
                    return v;
                });
            }
            void Test_keyed_ ()
            {
                EXPECT_TRUE (MapValue_ (1) == 1 and sCalls2_ == 1);
                EXPECT_TRUE (MapValue_ (2) == 2 and sCalls2_ == 2);
                EXPECT_TRUE (MapValue_ (1) == 1 and sCalls2_ == 2);
                EXPECT_TRUE (MapValue_ (2) == 2 and sCalls2_ == 2);
            }
        }
    }
    GTEST_TEST (Foundation_Caching, CallerStalenessCache_)
    {
        Debug::TraceContextBumper ctx{"CallerStalenessCache_"};
        // CallerStaleness functionality - used to be separate C++ class - CallerStalenessCache,
        // but still makes sense to test separately (not crazy at least).
        using namespace Test6_CallerStalenessCache_;
        Private_::Test_void_ ();
        Private_::Test_keyed_ ();
        Private_Sync_::Test_void_ ();
        Private_Sync_::Test_keyed_ ();
    }
}

namespace {
    namespace Test7_BloomFilter_Private_ {
        void SimpleBasic ()
        {
            Debug::TraceContextBumper ctx{"SimpleBasic"};
            constexpr int             kTotalEntries_{1000};
            BloomFilter<int>          f{BloomFilter<int>{kTotalEntries_}};
            for (auto i : Traversal::DiscreteRange<int>{1, kTotalEntries_}) {
                if (i & 1) {
                    f.Add (i);
                }
            }
            unsigned int falsePositives{};
            for (auto i : Traversal::DiscreteRange<int>{1, kTotalEntries_}) {
                if (i & 1) {
                    EXPECT_TRUE (f.ProbablyContains (i));
                }
                else {
                    if (f.ProbablyContains (i)) {
                        falsePositives++;
                    }
                }
            }
            auto falsePositivesMax = kTotalEntries_ / 2; // total number that should be false
            DbgTrace ("stats: {}"_f, Characters::ToString (f.GetStatistics ()));
            DbgTrace ("Probability of false positives = {}"_f, f.ProbabilityOfFalsePositive (kTotalEntries_));
            DbgTrace ("false positives: {}, expected: {}"_f, falsePositives, falsePositivesMax * f.ProbabilityOfFalsePositive (kTotalEntries_));
            VerifyTestResultWarning (falsePositives < 100); // last measured was 75 (was 60 with old hash function) no matter how things change
            auto pfp = f.ProbabilityOfFalsePositive (kTotalEntries_);
            auto expectedFalsePositiveRange = falsePositivesMax * pfp * (Traversal::Range<double>{.1, 1.1, Traversal::eClosedOpen}); // my probs estimate not perfect, so add some wiggle around it
            DbgTrace ("expectedFalsePositiveRange: {}"_f, Characters::ToString (expectedFalsePositiveRange));
            VerifyTestResultWarning (expectedFalsePositiveRange.Contains (falsePositives));
        }
        void SimpleInternetAddressTest ()
        {
            Debug::TraceContextBumper ctx{"SimpleInternetAddressTest"};
            using Characters::String;
            using IO::Network::CIDR;
            using IO::Network::InternetAddress;
            CIDR cidr{"192.168.243.0/24"};
            BloomFilter<InternetAddress> f{BloomFilter<InternetAddress>{cidr.GetRange ().GetNumberOfContainedPoints ()}}; // way more than needed so SB small # of false positives
            Containers::Set<InternetAddress> oracle;
            for (const InternetAddress& ia : cidr.GetRange ()) {
                default_random_engine      gen (random_device{}()); //Standard mersenne_twister_engine seeded with rd()
                uniform_int_distribution<> uniformDist{0, 1};
                if (uniformDist (gen) == 0) {
                    f.Add (ia);
                    oracle.Add (ia);
                }
            }
            unsigned int falsePositives{};
            for (const InternetAddress& ia : cidr.GetRange ()) {
                if (oracle.Contains (ia)) {
                    EXPECT_TRUE (f.ProbablyContains (ia));
                }
                else {
                    if (f.ProbablyContains (ia)) {
                        falsePositives++;
                    }
                }
            }
            auto totalEntries      = cidr.GetRange ().GetNumberOfContainedPoints ();
            auto falsePositivesMax = totalEntries - oracle.size (); // total number that should be false
            DbgTrace ("stats: {}"_f, f.GetStatistics ());
            DbgTrace ("Probability of false positives = {}"_f, f.ProbabilityOfFalsePositive (totalEntries));
            DbgTrace ("false positives: {}, expected: {}"_f, falsePositives, falsePositivesMax * f.ProbabilityOfFalsePositive (totalEntries));
            VerifyTestResultWarning (falsePositives < 75); // typically 15, but anything over 75 probably buggy, no matter how things change
            auto pfp = f.ProbabilityOfFalsePositive (totalEntries);
            auto expectedFalsePositiveRange = falsePositivesMax * pfp * (Traversal::Range<double>{.1, 1.1, Traversal::eClosedOpen}); // my probs estimate not perfect, so add some wiggle around it
            DbgTrace ("expectedFalsePositiveRange: {}"_f, expectedFalsePositiveRange);
            VerifyTestResultWarning (expectedFalsePositiveRange.Contains (falsePositives));
        }
        void SimpleInternetAddressTestWithExplicitHash ()
        {
            Debug::TraceContextBumper ctx{"SimpleInternetAddressTestWithExplicitHash"};
            using Characters::String;
            using IO::Network::CIDR;
            using IO::Network::InternetAddress;
            auto hashFunction = [] (const InternetAddress& a) -> size_t { return hash<string>{}(a.As<String> ().AsUTF8<string> ()); };
            CIDR cidr{"192.168.243.0/24"};
            BloomFilter<InternetAddress> f{BloomFilter<InternetAddress>{cidr.GetRange ().GetNumberOfContainedPoints (), hashFunction}}; // way more than needed so SB small # of false positives
            Containers::Set<InternetAddress> oracle;
            for (const InternetAddress& ia : cidr.GetRange ()) {
                default_random_engine      gen{random_device{}()}; //Standard mersenne_twister_engine seeded with rd()
                uniform_int_distribution<> uniformDist{0, 1};
                if (uniformDist (gen) == 0) {
                    f.Add (ia);
                    oracle.Add (ia);
                }
            }
            unsigned int falsePositives{};
            for (const InternetAddress& ia : cidr.GetRange ()) {
                if (oracle.Contains (ia)) {
                    EXPECT_TRUE (f.ProbablyContains (ia));
                }
                else {
                    if (f.ProbablyContains (ia)) {
                        falsePositives++;
                    }
                }
            }
            auto totalEntries      = cidr.GetRange ().GetNumberOfContainedPoints ();
            auto falsePositivesMax = totalEntries - oracle.size (); // total number that should be false
            DbgTrace ("stats: {}"_f, Characters::ToString (f.GetStatistics ()));
            DbgTrace ("Probability of false positives = {}"_f, f.ProbabilityOfFalsePositive (totalEntries));
            DbgTrace ("false positives: {}, expected: {}"_f, falsePositives, falsePositivesMax * f.ProbabilityOfFalsePositive (totalEntries));
            VerifyTestResultWarning (falsePositives < 75); // typically 15, but anything over 75 probably buggy, no matter how things change
            auto pfp = f.ProbabilityOfFalsePositive (totalEntries);
            auto expectedFalsePositiveRange = falsePositivesMax * pfp * (Traversal::Range<double>{.1, 1.1, Traversal::eClosedOpen}); // my probs estimate not perfect, so add some wiggle around it
            DbgTrace ("expectedFalsePositiveRange: {}"_f, Characters::ToString (expectedFalsePositiveRange));
            VerifyTestResultWarning (expectedFalsePositiveRange.Contains (falsePositives));
        }
        void SimpleBloomTestWithStroikaDigester ()
        {
            Debug::TraceContextBumper ctx{"SimpleBloomTestWithStroikaDigester"};
            using namespace Cryptography::Digest;
            using Characters::String;
            using IO::Network::CIDR;
            using IO::Network::InternetAddress;
            auto hashFunction = [] (const InternetAddress& a) -> int {
                return Digester<Algorithm::SuperFastHash>{}(Memory::BLOB{a.As<vector<uint8_t>> ()});
            };
            CIDR                             cidr{"192.168.243.0/24"};
            BloomFilter<InternetAddress>     f{BloomFilter<InternetAddress>{cidr.GetRange ().GetNumberOfContainedPoints (), hashFunction}};
            Containers::Set<InternetAddress> oracle;
            for (const InternetAddress& ia : cidr.GetRange ()) {
                default_random_engine      gen (random_device{}()); //Standard mersenne_twister_engine seeded with rd()
                uniform_int_distribution<> uniformDist{0, 1};
                if (uniformDist (gen) == 0) {
                    f.Add (ia);
                    oracle.Add (ia);
                }
            }
            unsigned int falsePositives{};
            for (const InternetAddress& ia : cidr.GetRange ()) {
                if (oracle.Contains (ia)) {
                    EXPECT_TRUE (f.ProbablyContains (ia));
                }
                else {
                    if (f.ProbablyContains (ia)) {
                        falsePositives++;
                    }
                }
            }
            auto totalEntries      = cidr.GetRange ().GetNumberOfContainedPoints ();
            auto falsePositivesMax = totalEntries - oracle.size (); // total number that should be false
            DbgTrace ("stats: {}"_f, f.GetStatistics ());
            DbgTrace ("Probability of false positives = {}"_f, f.ProbabilityOfFalsePositive (totalEntries));
            DbgTrace ("false positives: {}, expected: {}"_f, falsePositives, falsePositivesMax * f.ProbabilityOfFalsePositive (totalEntries));
            VerifyTestResultWarning (falsePositives < 75); // typically around 14 (now 20)
            auto pfp = f.ProbabilityOfFalsePositive (totalEntries);
            auto expectedFalsePositiveRange = falsePositivesMax * pfp * (Traversal::Range<double>{.1, 1.1, Traversal::eClosedOpen}); // my probs estimate not perfect, so add some wiggle around it
            DbgTrace ("expectedFalsePositiveRange: {}"_f, Characters::ToString (expectedFalsePositiveRange));
            VerifyTestResultWarning (expectedFalsePositiveRange.Contains (falsePositives));
        }
        void TestSuggestionsForFilterSize ()
        {
            Debug::TraceContextBumper ctx{"TestSuggestionsForFilterSize"};
            using IO::Network::CIDR;
            using IO::Network::InternetAddress;
            using Traversal::DiscreteRange;

            auto runTest = [] (CIDR cidr, double runToProbOfFalsePositive, double runToFractionFull, double bitSizeFactor = 1.0) {
                Debug::TraceContextBumper        ctx{"runTest",
                                                     "cidr={}, runToProbOfFalsePositive={}, runToFractionFull={}, bitSizeFactor={}"_f,
                                                     cidr,
                                                     runToProbOfFalsePositive,
                                                     runToFractionFull,
                                                     bitSizeFactor};
                Containers::Set<InternetAddress> oracle;
                Traversal::DiscreteRange<InternetAddress> scanAddressRange = cidr.GetRange ();
                BloomFilter<InternetAddress>              addressesProbablyUsed{
                    BloomFilter<InternetAddress>{static_cast<size_t> (bitSizeFactor * scanAddressRange.GetNumberOfContainedPoints ())}};
                [[maybe_unused]] unsigned int nLoopIterations{};
                [[maybe_unused]] unsigned int nActualCollisions{};
                [[maybe_unused]] unsigned int nContainsMistakes{};
                while (true) {
                    nLoopIterations++;
                    auto bloomFilterStats = addressesProbablyUsed.GetStatistics ();
                    //DbgTrace (L"***addressesProbablyUsed.GetStatistics ()=%s", Characters::ToString (bloomFilterStats).c_str ());
                    if (bloomFilterStats.ProbabilityOfFalsePositive () < runToProbOfFalsePositive and
                        double (bloomFilterStats.fApparentlyDistinctAddCalls) / scanAddressRange.GetNumberOfContainedPoints () < runToFractionFull) {
                        static mt19937 sRng_{std::random_device{}()};
                        unsigned int selected = uniform_int_distribution<unsigned int>{1, scanAddressRange.GetNumberOfContainedPoints () - 2}(sRng_);
                        InternetAddress ia                    = scanAddressRange.GetLowerBound ().Offset (selected);
                        bool            wasAlreadyPresent     = oracle.Contains (ia);
                        bool            appearsAlreadyPresent = addressesProbablyUsed.ProbablyContains (ia);
                        if (wasAlreadyPresent != appearsAlreadyPresent) {
                            nContainsMistakes++;
                        }
                        if (wasAlreadyPresent) {
                            nActualCollisions++;
                        }
                        addressesProbablyUsed.Add (ia);
                        oracle.Add (ia);
                    }
                    else {
                        DbgTrace ("Completed full scan: nIterations={}, nActualCollisions={}, nContainsMistakes={}, pctActualCoverage={}"_f,
                                  nLoopIterations, nActualCollisions, nContainsMistakes,
                                  double (oracle.size ()) / scanAddressRange.GetNumberOfContainedPoints ());
                        DbgTrace ("addressesProbablyUsed.GetStatistics ()={}"_f, Characters::ToString (addressesProbablyUsed.GetStatistics ()));
                        break;
                    }
                }
            };
            runTest (CIDR{"192.168.243.0/24"}, .5, .5);
            runTest (CIDR{"192.168.243.0/24"}, .5, .6);
            runTest (CIDR{"192.168.243.0/24"}, .5, .7);
            runTest (CIDR{"192.168.243.0/24"}, .5, .5, 2);
            runTest (CIDR{"192.168.243.0/24"}, .5, .6, 2);
            runTest (CIDR{"192.168.243.0/24"}, .5, .7, 2);
            runTest (CIDR{"192.168.243.0/24"}, .5, .8, 2);
        }
    }
    GTEST_TEST (Foundation_Caching, BloomFilter_)
    {
        Debug::TraceContextBumper ctx{"BloomFilter_"};
        Test7_BloomFilter_Private_::SimpleBasic ();
        Test7_BloomFilter_Private_::SimpleInternetAddressTestWithExplicitHash ();
        Test7_BloomFilter_Private_::SimpleInternetAddressTest ();
        Test7_BloomFilter_Private_::SimpleBloomTestWithStroikaDigester ();
        Test7_BloomFilter_Private_::TestSuggestionsForFilterSize ();
    }
}

namespace {
    namespace Test8_NewLRUCacheConstructors_Private_ {
        void T_NoHashTableCTORs1_ ()
        {
            using namespace Characters;
            constexpr auto kStringCIComparer_ = String::EqualsComparer{eCaseInsensitive};
            {
                // explicit or defaulted params
                LRUCache<string, string> t0{};
                LRUCache<string, string> t1{3};
                LRUCache<String, string, LRUCacheSupport::WithKeyComparerTraits<LRUCacheSupport::DefaultTraits<String, string>, String::EqualsComparer>> t2{
                    3, kStringCIComparer_};
            }
            {
                // DEDUCTION using Factory approach
                auto t0{Factory::LRUCache::Maker<string, string>{}()};
                auto t1{Factory::LRUCache::Maker<string, string>{}(3)};
#if qCompilerAndStdLib_deduce_template_arguments_CTOR_Buggy
                auto t2{Factory::LRUCache::Maker<string, string>{}(3, kStringCIComparer_)};
#else
                LRUCache t2{Factory::LRUCache::Maker<string, string>{}(3, kStringCIComparer_)};
#endif
            }
        }
        void T_WithHashTableCTORs1_ ()
        {
            using namespace Characters;
            constexpr auto kStringCIComparer_ = String::EqualsComparer{eCaseInsensitive};
            auto           hashFunction       = [] (const String& a) -> size_t { return hash<string>{}(a.AsUTF8<string> ()); };

            {
                // explicit or defaulted params
                LRUCache<string, string, LRUCacheSupport::WithKeyHashTraits<LRUCacheSupport::DefaultTraits<string, string>>> t0{3, 3};
                LRUCache<string, string, LRUCacheSupport::WithKeyHashTraits<LRUCacheSupport::DefaultTraits<string, string>, decltype (hashFunction)>> t1{
                    3, 3, hashFunction};
                LRUCache<string, string, LRUCacheSupport::WithKeyHashTraits<LRUCacheSupport::DefaultTraits<string, string>>> t2{
                    3, equal_to<string>{}, 3};
            }
            {
                // DEDUCTION using Factory approach
                auto t0{Factory::LRUCache::Maker<string, string>{}(3, 3)};
                auto t1{Factory::LRUCache::Maker<String, string>{}(3, 3, hashFunction)};
#if !qCompilerAndStdLib_deduce_template_arguments_CTOR_Buggy
                LRUCache t2{Factory::LRUCache::Maker<String, string>{}(3, equal_to<String>{}, 3)};
                LRUCache t3{Factory::LRUCache::Maker<String, string, Execution::eNotKnownInternallySynchronized, Statistics::Stats_Basic>{}(
                    3, equal_to<String>{}, 3)}; // throw in stats object
#endif
                auto t4{Factory::LRUCache::Maker<String, string>{}(3, kStringCIComparer_, 3)}; // alt equality comparer
            }
        }
    }
    GTEST_TEST (Foundation_Caching, NewLRUCacheConstructors_)
    {
        Test8_NewLRUCacheConstructors_Private_::T_NoHashTableCTORs1_ ();
        Test8_NewLRUCacheConstructors_Private_::T_WithHashTableCTORs1_ ();
    }
}

namespace {
    GTEST_TEST (Foundation_Caching, ValuelessSentinalType)
    {
        using namespace Time;
        static Cache::TimedCache<int, Cache::ValuelessSentinalType> sFailedRecentlyCache_{Duration{5min}};
        EXPECT_FALSE (sFailedRecentlyCache_.Lookup (3));
        sFailedRecentlyCache_.Add (4);
    }
}

namespace {
    /*
     *  LookupDetails: the value - for a valueless cache, the stored key - with when it was last refreshed (tracking freshness)
     *  or when it expires (tracking expiration)
     */
    GTEST_TEST (Foundation_Caching, LookupDetails_)
    {
        using namespace TimedCacheSupport;
        using Time::DurationSeconds;
        const auto before = Time::GetTickCount ();
        {
            TimedCache<void, int> keyless;
            EXPECT_FALSE (keyless.LookupDetails (DurationSeconds{60}));
            keyless.Add (3);
            auto d = keyless.LookupDetails (DurationSeconds{60});
            ASSERT_TRUE (d);
            EXPECT_EQ (get<0> (*d), 3);
            EXPECT_GE (get<1> (*d), before);
            EXPECT_LE (get<1> (*d), Time::GetTickCount ());
            keyless.Add (3, before - DurationSeconds{30});
            EXPECT_TRUE (keyless.LookupDetails (DurationSeconds{60}));
            EXPECT_FALSE (keyless.LookupDetails (DurationSeconds{10})); // refreshed longer ago than that
        }
        {
            TimedCache<int, ValuelessSentinalType> valueless{DurationSeconds{60}};
            valueless.Add (4);
            EXPECT_FALSE (valueless.LookupDetails (3));
            auto d = valueless.LookupDetails (4);
            ASSERT_TRUE (d);
            EXPECT_EQ (get<0> (*d), 4);
            EXPECT_GE (get<1> (*d), before);
            EXPECT_LE (get<1> (*d), Time::GetTickCount ());
            const auto& constValueless = valueless;
            EXPECT_TRUE (constValueless.LookupDetails (4));
        }
        {
            TimedCache<int, ValuelessSentinalType, TrackExpirationTraits<DefaultTraits<int, ValuelessSentinalType>>> valueless;
            valueless.Add (4);
            auto d = valueless.LookupDetails (4);
            ASSERT_TRUE (d);
            EXPECT_EQ (get<0> (*d), 4);
            EXPECT_GT (get<1> (*d), Time::GetTickCount ()); // when it expires
        }
    }
}

namespace {
    /*
     *  A keyless cache's lookups find nothing in an empty cache: each is a miss, as a keyed cache's lookup of a key it lacks is
     */
    GTEST_TEST (Foundation_Caching, KeylessLookupStatistics_)
    {
        using Time::DurationSeconds;
        struct BasicStatsTraits_ : TimedCacheSupport::DefaultTraits<void, int> {
            using StatsType = Statistics::Stats_Basic;
        };
        TimedCache<void, int, BasicStatsTraits_> c;
        EXPECT_FALSE (c.Lookup ());
        EXPECT_FALSE (as_const (c).Lookup ());
        EXPECT_FALSE (c.Lookup (DurationSeconds{60}));
        EXPECT_FALSE (c.LookupDetails (DurationSeconds{60}));
        EXPECT_EQ (c.GetStats ().fCachedCollected_Misses.load (), 4u);
        c.Add (3);
        EXPECT_TRUE (c.Lookup ());
        EXPECT_EQ (c.GetStats ().fCachedCollected_Hits.load (), 1u);
        EXPECT_EQ (c.GetStats ().fCachedCollected_Misses.load (), 4u);
    }
}

namespace {
    /*
     *  A keyless cache's clear () and ClearExpiredData () drop its one value, as a keyed cache's drop its entries
     *  (https://github.com/SophistSolutions/Stroika/issues/1319: neither compiled for a keyless cache)
     */
    GTEST_TEST (Foundation_Caching, KeylessClear_)
    {
        using Time::DurationSeconds;
        TimedCache<void, int> c; // keeps a value 60 seconds (kDefaultMaxAge)
        c.Add (3);
        c.clear ();
        EXPECT_FALSE (c.LookupDetails (DurationSeconds{3600}));
        c.Add (4);
        c.ClearExpiredData (); // keeps a fresh value
        EXPECT_EQ (c.Lookup (), 4);
        c.Add (5, Time::GetTickCount () - DurationSeconds{120}); // refreshed longer ago than the cache keeps a value
        EXPECT_TRUE (c.LookupDetails (DurationSeconds{3600}));   // LookupDetails checks only the age it is given...
        c.ClearExpiredData ();
        EXPECT_FALSE (c.LookupDetails (DurationSeconds{3600})); // ... so this sees that ClearExpiredData dropped it

        SynchronizedTimedCache<void, int> s;
        s.Add (6);
        s.clear ();
        EXPECT_FALSE (s.Lookup ());
    }
}

namespace {
    GTEST_TEST (Foundation_Caching, Statistics_)
    {
        Statistics::Stats_Basic s;
        s.IncrementHits ();
        s.IncrementMisses ();
        EXPECT_EQ (s.ToString (), "{ hits: 1, misses: 1, hit%: 0.5 }");
    }
}

namespace {
    /*
     *  A SynchronizedTimedCache, used from several threads at once: each Lookup, LookupValue, GetExpiration and Add - keyless and
     *  keyed - takes the cache's lock. The values are Collections, whose Debug checks abort a read of one that overlaps a write;
     *  in a Release build an unlocked read could copy a rep another thread is freeing.
     */
    GTEST_TEST (Foundation_Caching, SynchronizedTimedCacheOnThreads_)
    {
        using Containers::Collection;
        using Time::DurationSeconds;
        SynchronizedTimedCache<void, Collection<int>> keyless;
        SynchronizedTimedCache<int, Collection<int>>  keyed;
        atomic<int>                                   fills{0};
        auto                                          filled = [&fills] () { return Collection<int>{1, 2, 3, ++fills}; };
        vector<std::thread>                           threads;
        for (int t = 0; t < 8; ++t) {
            threads.emplace_back ([&keyless, &keyed, &filled, key = t % 3] () {
                const auto stopAt = chrono::steady_clock::now () + 1s;
                while (chrono::steady_clock::now () < stopAt) {
                    (void)keyless.LookupValue (DurationSeconds{0.001}, filled);
                    (void)keyless.Lookup ();
                    (void)as_const (keyless).Lookup ();
                    (void)keyless.GetExpiration ();
                    keyless.Add (filled ());
                    (void)keyed.LookupValue (key, DurationSeconds{0.001}, [&filled] (int) { return filled (); });
                    (void)keyed.Lookup (key);
                    (void)keyed.Lookup (key, DurationSeconds{0.001});
                    (void)keyed.GetExpiration (key);
                    keyed.Add (key, filled ());
                }
            });
        }
        for (std::thread& th : threads) {
            th.join ();
        }
        EXPECT_GT (fills, 0);
    }
}

namespace {
    /*
     *  With kHoldWriteLockDuringCacheFill, LookupValue calls that miss together run the filler once - the others wait for the
     *  cache's lock, then find the value - for every LookupValue overload: keyless, keyed and valueless.
     */
    GTEST_TEST (Foundation_Caching, WriteLockDuringCacheFill_FillsOnce_)
    {
        using namespace TimedCacheSupport;
        using Time::DurationSeconds;
        // calls lookupValue (filler) on 8 threads at once, and returns how many times the filler ran
        auto fillsAtOnce = [] (auto&& lookupValue) {
            atomic<int> fills{0};
            // slow, so every thread misses before the first fill ends
            auto filler = [&fills] () {
                ++fills;
                this_thread::sleep_for (200ms);
                return 42;
            };
            vector<std::thread> threads;
            for (int t = 0; t < 8; ++t) {
                threads.emplace_back ([&] () { EXPECT_EQ (lookupValue (filler), 42); });
            }
            for (std::thread& th : threads) {
                th.join ();
            }
            return fills.load ();
        };
        SynchronizedTimedCache<void, int, WriteLockDuringCacheFillTraits<DefaultTraits<void, int>>> keyless1;
        SynchronizedTimedCache<void, int, WriteLockDuringCacheFillTraits<DefaultTraits<void, int>>> keyless2;
        SynchronizedTimedCache<int, int, WriteLockDuringCacheFillTraits<DefaultTraits<int, int>>>   keyed1;
        SynchronizedTimedCache<int, int, WriteLockDuringCacheFillTraits<DefaultTraits<int, int>>>   keyed2;
        SynchronizedTimedCache<int, ValuelessSentinalType, WriteLockDuringCacheFillTraits<DefaultTraits<int, ValuelessSentinalType>>> valueless;
        EXPECT_EQ (fillsAtOnce ([&] (auto filler) { return keyless1.LookupValue (filler); }), 1);
        EXPECT_EQ (fillsAtOnce ([&] (auto filler) { return keyless2.LookupValue (DurationSeconds{60}, filler); }), 1);
        EXPECT_EQ (fillsAtOnce ([&] (auto filler) { return keyed1.LookupValue (3, [&] (int) { return filler (); }); }), 1);
        EXPECT_EQ (fillsAtOnce ([&] (auto filler) { return keyed2.LookupValue (3, DurationSeconds{60}, [&] (int) { return filler (); }); }), 1);
        EXPECT_EQ (fillsAtOnce ([&] (auto filler) {
                       return valueless.LookupValue (42, [&] (int key) {
                           (void)filler ();
                           return key;
                       });
                   }),
                   1);
    }
}

namespace {
    /*
     *  A SynchronizedTimedCache's expired entries, looked up from several threads at once: the non-const Lookup and LookupDetails
     *  remove an expired entry they find, so they take the cache's exclusive lock - else two threads could both remove it.
     */
    GTEST_TEST (Foundation_Caching, SynchronizedTimedCacheExpiredOnThreads_)
    {
        using namespace TimedCacheSupport;
        using Time::DurationSeconds;
        SynchronizedTimedCache<int, int>                                                   freshness;
        SynchronizedTimedCache<int, int, TrackExpirationTraits<DefaultTraits<int, int>>>   expiration;
        SynchronizedTimedCache<void, int, TrackExpirationTraits<DefaultTraits<void, int>>> keylessExpiration;
        vector<std::thread>                                                                threads;
        for (int t = 0; t < 8; ++t) {
            threads.emplace_back ([&] () {
                const auto stopAt = chrono::steady_clock::now () + 1s;
                while (chrono::steady_clock::now () < stopAt) {
                    const auto longAgo = Time::GetTickCount () - DurationSeconds{24 * 60 * 60}; // so each entry added has expired
                    freshness.Add (1, 1, longAgo);
                    EXPECT_FALSE (freshness.Lookup (1));
                    freshness.Add (1, 1, longAgo);
                    EXPECT_FALSE (freshness.LookupDetails (1));
                    expiration.Add (1, 1, longAgo);
                    EXPECT_FALSE (expiration.Lookup (1));
                    expiration.Add (1, 1, longAgo);
                    EXPECT_FALSE (expiration.LookupDetails (1));
                    keylessExpiration.Add (1, longAgo);
                    EXPECT_FALSE (keylessExpiration.Lookup ());
                }
            });
        }
        for (std::thread& th : threads) {
            th.join ();
        }
    }
}
namespace {
    namespace Test9_InlineCache_Private_ {
        struct Span_ {
            int fBegin;
            int fEnd;
            int fOffset;
        };
        static_assert (is_trivially_destructible_v<InlineCache<string, 2>>, "a InlineCache is never destroyed");
        static_assert (is_trivially_destructible_v<InlineCache<Span_, 4>>);

        // an element that counts its destructions, and is movable only
        struct Counted_ {
            static inline atomic<int> sLive{};
            static inline atomic<int> sDestroyed{};
            int                       fValue{};
            Counted_ (int v)
                : fValue{v}
            {
                ++sLive;
            }
            Counted_ (Counted_&& src) noexcept
                : fValue{src.fValue}
            {
                ++sLive;
            }
            Counted_ (const Counted_&)            = delete;
            Counted_& operator= (const Counted_&) = delete;
            ~Counted_ ()
            {
                --sLive;
                ++sDestroyed;
            }
        };
        thread_local constinit InlineCache<Counted_, 2> tCounted_;

        // Used by the thread after its cache is gone: thread_locals are destroyed in the reverse order they were registered,
        // so this one - made before the cache's first Add () - is destroyed after its elements are
        struct UseAfterExit_ {
            atomic<int>* fComputed{};
            atomic<int>* fCachedAfterwards{};
            atomic<int>* fValue{};
            ~UseAfterExit_ ()
            {
                if (fComputed == nullptr) {
                    return;
                }
                int computed       = 0;
                int v              = tCounted_.LookupValue ([] (const Counted_& e) { return e.fValue == 77; },
                                                            [&] () {
                                                   ++computed;
                                                   return Counted_{77};
                                                            },
                                                            [] (const Counted_& e) { return e.fValue; });
                *fValue            = v;
                *fComputed         = computed;
                *fCachedAfterwards = tCounted_.Lookup ([] (const Counted_&) { return true; }) != nullptr;
            }
        };
        // function-local, so it is registered for destruction when first used - not with the file's other thread_locals, one of which
        // is the per-thread list that destroys cache elements
        UseAfterExit_& GetUseAfterExit_ ()
        {
            static thread_local UseAfterExit_ sUseAfterExit_;
            return sUseAfterExit_;
        }
    }
    GTEST_TEST (Foundation_Caching, InlineCache_)
    {
        Debug::TraceContextBumper ctx{"InlineCache_"};
        {
            // holds N; Add () replaces the oldest; lookup is by a test (here, a moment inside a span)
            using Test9_InlineCache_Private_::Span_;
            InlineCache<Span_, 3> c;
            EXPECT_TRUE (c.Lookup ([] (const Span_&) { return true; }) == nullptr);
            c.Add (Span_{0, 10, 100});
            c.Add (Span_{10, 20, 200});
            c.Add (Span_{20, 30, 300});
            auto at = [&] (int t) {
                const Span_* s = c.Lookup ([t] (const Span_& s) { return s.fBegin <= t and t < s.fEnd; });
                return s == nullptr ? -1 : s->fOffset;
            };
            EXPECT_EQ (at (5), 100);
            EXPECT_EQ (at (10), 200);
            EXPECT_EQ (at (29), 300);
            EXPECT_EQ (at (30), -1);
            c.Add (Span_{30, 40, 400}); // replaces the oldest: [0,10) (looking up does not renew an element)
            EXPECT_EQ (at (5), -1);
            EXPECT_EQ (at (35), 400);
            EXPECT_EQ (at (15), 200);
            c.Add (Span_{40, 50, 500}); // and now [10,20)
            EXPECT_EQ (at (15), -1);
            EXPECT_EQ (at (25), 300);
            if (Span_* s = c.Lookup ([] (const Span_& s) { return s.fOffset == 300; })) {
                s->fOffset = 301; // the non-const Lookup () can change what it finds
            }
            EXPECT_EQ (at (25), 301);
            c.clear ();
            EXPECT_EQ (at (25), -1);
            EXPECT_EQ (at (45), -1);
        }
        {
            // LookupValue () computes on a miss only, and returns the projection by value
            thread_local constinit InlineCache<string, 2> c; // (not an automatic variable: its elements are destroyed at thread exit)
            c.clear ();
            int  computed = 0;
            auto get      = [&] (const string& key) {
                return c.LookupValue ([&] (const string& e) { return e == key; },
                                      [&] () {
                                          ++computed;
                                          return key;
                                      },
                                      [] (const string& e) { return e.size (); });
            };
            EXPECT_EQ (get ("a"), 1u);
            EXPECT_EQ (get ("bb"), 2u);
            EXPECT_EQ (get ("a"), 1u);
            EXPECT_EQ (get ("bb"), 2u);
            EXPECT_EQ (computed, 2);
            EXPECT_EQ (get ("ccc"), 3u); // replaces "a"
            EXPECT_EQ (get ("a"), 1u);
            EXPECT_EQ (computed, 4);
            // an exception from compute () propagates and caches nothing
            EXPECT_THROW (c.LookupValue ([] (const string& e) { return e == "x"; }, [] () -> string { throw 1; },
                                         [] (const string& e) { return e.size (); }),
                          int);
            EXPECT_TRUE (c.Lookup ([] (const string& e) { return e == "x"; }) == nullptr);
        }
    }
    GTEST_TEST (Foundation_Caching, InlineCache_ElementsDestroyedAtThreadExit_)
    {
        Debug::TraceContextBumper ctx{"InlineCache_ElementsDestroyedAtThreadExit_"};
        using namespace Test9_InlineCache_Private_;
        Counted_::sLive      = 0;
        Counted_::sDestroyed = 0;
        atomic<int> liveBeforeExit{-1};
        atomic<int> computedAfterExit{-1};
        atomic<int> cachedAfterExit{-1};
        atomic<int> valueAfterExit{-1};
        std::thread th{[&] {
            // first use of it in this thread, before the cache's first Add ()
            UseAfterExit_& after    = GetUseAfterExit_ ();
            after.fComputed         = &computedAfterExit;
            after.fCachedAfterwards = &cachedAfterExit;
            after.fValue            = &valueAfterExit;
            tCounted_.Add (Counted_{1});
            tCounted_.Add (Counted_{2});
            tCounted_.Add (Counted_{3}); // replaces 1, which is destroyed now
            EXPECT_TRUE (tCounted_.Lookup ([] (const Counted_& e) { return e.fValue == 1; }) == nullptr);
            EXPECT_TRUE (tCounted_.Lookup ([] (const Counted_& e) { return e.fValue == 3; }) != nullptr);
            liveBeforeExit = Counted_::sLive.load ();
        }};
        th.join ();
        EXPECT_EQ (liveBeforeExit.load (), 2);
        EXPECT_EQ (Counted_::sLive.load (), 0) << "every element destroyed by the thread's exit";
        // after its exit the cache is gone: a LookupValue () computes, caches nothing, and Add () is ignored
        EXPECT_EQ (valueAfterExit.load (), 77);
        EXPECT_EQ (computedAfterExit.load (), 1);
        EXPECT_EQ (cachedAfterExit.load (), 0);
    }
    GTEST_TEST (Foundation_Caching, InlineCache_NothingToDestroyAtThreadExitForTriviallyDestructibleElements_)
    {
        // no per-thread cleanup list is needed: a trivially destructible element never registers one
        thread_local constinit InlineCache<int, 2> tInts;
        std::thread                                th{[] {
            tInts.Add (1);
            tInts.Add (2);
            tInts.Add (3);
            EXPECT_TRUE (tInts.Lookup ([] (int i) { return i == 1; }) == nullptr);
            EXPECT_TRUE (tInts.Lookup ([] (int i) { return i == 3; }) != nullptr);
        }};
        th.join ();
        EXPECT_TRUE (tInts.Lookup ([] (int) { return true; }) == nullptr); // this thread's own cache is unaffected by the other's
    }
}

#endif

int main (int argc, const char* argv[])
{
    Test::Setup (argc, argv);
#if qStroika_HasComponent_googletest
    return RUN_ALL_TESTS ();
#else
    cerr << "[  SKIPPED ] every test - Stroika regression tests require building with google test feature" << endl;
#endif
}
