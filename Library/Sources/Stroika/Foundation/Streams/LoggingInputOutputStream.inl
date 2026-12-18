/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/InternallySynchronizedInputOutputStream.h"

namespace Stroika::Foundation::Streams::LoggingInputOutputStream {

    namespace Private_ {

        template <typename ELEMENT_TYPE>
        class Rep_ : public InputOutputStream::IRep<ELEMENT_TYPE> { // not final: InternallySynchronizedInputOutputStream derives from it
        public:
            Rep_ (const typename InputOutputStream::Ptr<ELEMENT_TYPE>& realStream, const typename OutputStream::Ptr<ELEMENT_TYPE>& logInput,
                  const typename OutputStream::Ptr<ELEMENT_TYPE>& logOutput)
                : fRealStream_{realStream}
                , fLogInput_{logInput}
                , fLogOutput_{logOutput}
            {
                Require (not realStream.IsSeekable () or (logInput.IsSeekable () and logOutput.IsSeekable ())); // since may need to delegate seeks
            }

            // Streams::_IRep<ELEMENT_TYPE>
        public:
            virtual bool IsSeekable () const override
            {
                return fRealStream_.IsSeekable ();
            }

            // InputStream::IRep
        public:
            virtual void CloseRead () override
            {
                if (IsOpenRead ()) {
                    fRealStream_.CloseRead ();
                    fLogInput_.Close ();
                }
                Ensure (not IsOpenRead ());
            }
            virtual bool IsOpenRead () const override
            {
                return fRealStream_.IsOpenRead ();
            }
            virtual SeekOffsetType GetReadOffset () const override
            {
                return fRealStream_.GetReadOffset ();
            }
            virtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekRead (Whence whence, SignedSeekOffsetType offset,
                                                                                       NoDataAvailableHandling blockFlag) override
            {
                auto result = blockFlag == NoDataAvailableHandling::eDontBlock
                                  ? fRealStream_.SeekNonBlocking (whence, offset)
                                  : Common::StdCompat::expected<SeekOffsetType, EWouldBlock>{fRealStream_.SeekRead (whence, offset)};
                // @todo - perhaps should seek the fLogInput_ stream? But not clear by how much
                // DEFINITELY should or read logging will produce weird ansers - and least write SOME SORT OF NOTE that a seek happened! (like seeked from pos X to Y in stream)
                return result;
            }
            virtual optional<size_t> AvailableToRead () override
            {
                return fRealStream_.AvailableToRead ();
            }
            virtual Common::StdCompat::expected<span<ELEMENT_TYPE>, EWouldBlock> Read (span<ELEMENT_TYPE> intoBuffer, NoDataAvailableHandling blockFlag) override
            {
                auto result = fRealStream_.Read (intoBuffer, blockFlag);
                if (result) {
                    fLogInput_.Write (*result);
                }
                return result;
            }

            // OutputStream::IRep
        public:
            virtual void CloseWrite () override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                if (IsOpenWrite ()) {
                    fRealStream_.CloseWrite ();
                    fLogOutput_.Close ();
                }
                Ensure (not IsOpenWrite ());
            }
            virtual bool IsOpenWrite () const override
            {
                Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
                return fRealStream_.IsOpenWrite ();
            }
            virtual SeekOffsetType GetWriteOffset () const override
            {
                Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
                return fRealStream_.GetWriteOffset ();
            }
            virtual SeekOffsetType SeekWrite (Whence whence, SignedSeekOffsetType offset) override
            {
                Require (IsOpenWrite ());
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                SeekOffsetType                                           o1 = fRealStream_.SeekWrite (whence, offset);
                [[maybe_unused]] SeekOffsetType o2 = fLogOutput_.Seek (whence, offset); // @todo - not sure if/how mcuh to see - since not totally in sync
                return o1;
            }
            virtual void Flush () override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenWrite ());
                fRealStream_.Flush ();
            }
            // pointer must refer to valid memory at least bufSize long, and cannot be nullptr. BufSize must always be >= 1.
            // Writes always succeed fully or throw.
            virtual void Write (span<const ELEMENT_TYPE> elts) override
            {
                Require (not elts.empty ()); // for OutputStream<byte> - this function requires non-empty write
                Require (IsOpenWrite ());
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                fRealStream_.Write (elts);
                fLogOutput_.Write (elts);
            }

        private:
            typename InputOutputStream::Ptr<ELEMENT_TYPE> fRealStream_;
            typename OutputStream::Ptr<ELEMENT_TYPE>      fLogInput_;
            typename OutputStream::Ptr<ELEMENT_TYPE>      fLogOutput_;
            // last: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;
        };
    }

    /*
     ********************************************************************************
     **************** Streams::LoggingInputOutputStream::Rep_ ***********************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    inline Ptr<ELEMENT_TYPE> New (const typename InputOutputStream::Ptr<ELEMENT_TYPE>& realStream,
                                  const typename OutputStream::Ptr<ELEMENT_TYPE>& logInput, const typename OutputStream::Ptr<ELEMENT_TYPE>& logOutput)
    {
        return Ptr<ELEMENT_TYPE>{Memory::MakeSharedPtr<Private_::Rep_<ELEMENT_TYPE>> (realStream, logInput, logOutput)};
    }
    template <typename ELEMENT_TYPE>
    inline Ptr<ELEMENT_TYPE> New (Execution::InternallySynchronized internallySynchronized, const typename InputOutputStream::Ptr<ELEMENT_TYPE>& realStream,
                                  const typename OutputStream::Ptr<ELEMENT_TYPE>& logInput, const typename OutputStream::Ptr<ELEMENT_TYPE>& logOutput)
    {
        switch (internallySynchronized) {
            case Execution::eInternallySynchronized:
                return InternallySynchronizedInputOutputStream::New<Private_::Rep_<ELEMENT_TYPE>> ({}, realStream, logInput, logOutput);
            case Execution::eNotKnownInternallySynchronized:
                return New<ELEMENT_TYPE> (realStream, logInput, logOutput);
            default:
                RequireNotReached ();
                return nullptr;
        }
    }

}
