/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Streams_TextToBinary_h_
#define _Stroika_Foundation_Streams_TextToBinary_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/CodeCvt.h"
#include "Stroika/Foundation/Characters/TextConvert.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Streams/OutputStream.h"

namespace Stroika::Foundation::Streams {
    using Characters::ByteOrderMark;
    using Characters::Character;
    using Characters::UnicodeExternalEncodings;
}

namespace Stroika::Foundation::Streams::TextToBinary {

    /**
     *  \brief TextToBinary::Writer writes text to a binary output stream, encoded as New says: by a CodeCvt (any encoding it
     *         supports - a Unicode one, a locale's, a code page), or in a Unicode encoding (by default UTF-8), with or without
     *         a byte order mark. Given an OutputStream<Character>, it passes the characters through unchanged.
     *
     *  It is not seekable: possible, but complicated and costly, and unlikely ever to be useful.
     *
     *  \note   This API was called TextOutputStreamAdapter
     *
     *  \note   Closing a TextToBinary::Writer closes the stream it writes to.
     *
     *  \par Example Usage
     *      \code
     *          Streams::TextToBinary::Writer::Ptr         textOut = Streams::TextToBinary::Writer::New (out, UnicodeExternalEncodings::eUTF8, ByteOrderMark::eInclude);
     *          textOut.Write ("{}\r\n"_f (headLine));
     *          ...
     *      \endcode
     *
     *  \par Example Usage
     *      \code
     *          Streams::TextToBinary::Writer::Ptr         textOut = Streams::TextToBinary::Writer::New (binOut);  // UTF-8, no byte order mark
     *          textOut.Write ("Hello World\n");
     *      \endcode
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter">C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter</a>
     */
    namespace Writer {

        /**
         *  \brief A text sink you Write () text to, which it writes on to the stream it wraps (typically a binary one)
         */
        using Ptr = Streams::OutputStream::Ptr<Character>;

        /**
         *  \brief A TextToBinary::Writer, writing to src as char2OutputConverter (or e and bom) encodes; not seekable
         */
        Ptr New (const Streams::OutputStream::Ptr<byte>& src, const Characters::CodeCvt<>& char2OutputConverter);
        Ptr New (const Streams::OutputStream::Ptr<byte>& src, UnicodeExternalEncodings e = UnicodeExternalEncodings::eDEFAULT,
                 ByteOrderMark bom = ByteOrderMark::eDontInclude); ///< \brief The same, encoding in e (by default UTF-8), with a byte order mark if bom says so
        Ptr New (const Streams::OutputStream::Ptr<Character>& src); ///< \brief Writing the characters on to src unchanged
        template <typename... ARGS>
        Ptr New (Execution::InternallySynchronized internallySynchronized, ARGS... args); ///< \brief The same, internally synchronized if internallySynchronized says so

    }

    namespace Reader {

        /**
         *  \brief A binary input stream you read text's bytes from: the text a TextToBinary::Reader wraps, as UTF-8
         */
        using Ptr = InputStream::Ptr<byte>;

        /**
         *  \brief Reads text - an InputStream<Character>, or any Iterable<Character>, such as a String - as its bytes: what
         *         TextToBinary::Writer does, but pulled rather than pushed
         *
         *  Always UTF-8, with no byte order mark: unlike TextToBinary::Writer, it takes no encoding yet.
         *
         *  A Read gives as many characters' bytes as surely fit in its buffer (a character takes at most 4 bytes in UTF-8);
         *  a buffer too small for one character's bytes gets them across Reads.
         *
         *  It is not seekable itself; with seekable eSeekable, New buffers what it reads (BufferedInputStream) so the result is.
         *
         *  \ens seekable != SeekableFlag::eSeekable or result.IsSeekable ()
         *
         *  @todo take a CodeCvt (or an encoding and ByteOrderMark), as TextToBinary::Writer::New does, to read text as bytes other
         *        than UTF-8
         */
        Ptr New (const InputStream::Ptr<Character>& srcStream, optional<SeekableFlag> seekable = {});
        Ptr New (const Traversal::Iterable<Character>& srcText); ///< \brief The same, of srcText, and always seekable: \ens result.IsSeekable ()

    }

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "TextToBinary.inl"

#endif /*_Stroika_Foundation_Streams_TextToBinary_h_*/
