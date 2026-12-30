#include "dmgfile.h"

#include <circle/logger.h>
#include <lzfse.h>
#include <stdio.h>
#include <string.h>

LOGMODULE("CDmgFileDevice");

namespace {

bool ReadExact(FIL* pFile, u64 nOffset, void* pBuffer, size_t nLength)
{
    if (pFile == nullptr || nLength == 0) {
        return false;
    }

    if (f_lseek(pFile, static_cast<FSIZE_t>(nOffset)) != FR_OK) {
        return false;
    }

    UINT nRead = 0;
    return f_read(pFile, pBuffer, static_cast<UINT>(nLength), &nRead) == FR_OK &&
           nRead == nLength;
}

} // namespace

CDmgFileDevice::CDmgFileDevice(FIL* pFile, MEDIA_TYPE mediaType)
    : m_pFile(pFile),
      m_mediaType(mediaType)
{
}

CDmgFileDevice::~CDmgFileDevice()
{
    delete[] m_pCache;
    delete[] m_pCueSheet;

    if (m_pFile != nullptr) {
        f_close(m_pFile);
        delete m_pFile;
        m_pFile = nullptr;
    }
}

bool CDmgFileDevice::Init()
{
    if (m_bInitialized) {
        return true;
    }
    if (m_pFile == nullptr) {
        LOGERR("DMG device has no input file");
        return false;
    }

    const u64 nFileSize = static_cast<u64>(f_size(m_pFile));
    if (!m_parser.Parse(ReadFile, this, nFileSize, SectorSize)) {
        LOGERR("DMG parser failed: %s", m_parser.GetError());
        return false;
    }

    if (!FindPayload()) {
        LOGERR("DMG payload has no supported ISO9660 or HFS/HFS+ filesystem");
        return false;
    }

    m_nLogicalSize = m_parser.GetLogicalSize();
    if (m_mediaType == MEDIA_TYPE::CD && m_nLogicalSize > CdMaxBytes) {
        m_mediaType = MEDIA_TYPE::DVD;
    }
    m_pCache = new u8[CacheSize];

    const u64 nSectors = m_nLogicalSize / SectorSize;
    const size_t cueSize = 128;
    m_pCueSheet = new char[cueSize];
    snprintf(m_pCueSheet, cueSize,
             "FILE \"image.dmg\" BINARY\n"
             "  TRACK 01 MODE1/2048\n"
             "    INDEX 01 00:00:00\n");

    LOGNOTE("Opened DMG: %llu logical bytes, %llu sectors",
            static_cast<unsigned long long>(m_nLogicalSize),
            static_cast<unsigned long long>(nSectors));
    m_bInitialized = true;
    return true;
}

bool CDmgFileDevice::ReadFile(void* pContext, uint64_t nOffset,
                              void* pBuffer, size_t nLength)
{
    CDmgFileDevice* pDevice = static_cast<CDmgFileDevice*>(pContext);
    return ReadExact(pDevice->m_pFile, nOffset, pBuffer, nLength);
}

bool CDmgFileDevice::FindPayload()
{
    for (size_t i = 0; i < m_parser.GetBlockMapCount(); ++i) {
        if (!m_parser.SelectBlockMap(i)) {
            continue;
        }

        // ReadLogical() bounds-checks against m_nLogicalSize, so it must be
        // set from the currently selected block map before probing payloads.
        m_nLogicalSize = m_parser.GetLogicalSize();

        const char* pMapName = m_parser.GetBlockMapName(i);
        if (ReadPvd()) {
            return true;
        }

        if (pMapName != nullptr &&
            (strstr(pMapName, "Apple_HFS") != nullptr ||
             strstr(pMapName, "HFS") != nullptr)) {
            if (ReadHfsSignature()) {
                return true;
            }
        }
    }
    return false;
}

bool CDmgFileDevice::ReadPvd()
{
    u8 pvd[SectorSize];
    if (m_parser.GetLogicalSize() < static_cast<u64>(17) * SectorSize ||
        !ReadLogical(static_cast<u64>(16) * SectorSize, pvd, sizeof(pvd))) {
        return false;
    }

    return memcmp(pvd + 1, "CD001", 5) == 0 && pvd[0] == 1;
}

bool CDmgFileDevice::ReadHfsSignature()
{
    u8 header[512];
    if (m_parser.GetLogicalSize() < 1024 + sizeof(header) ||
        !ReadLogical(1024, header, sizeof(header))) {
        LOGERR("Could not read HFS volume header at byte 1024");
        return false;
    }

    return (header[0] == 'H' &&
            (header[1] == '+' || header[1] == 'X')) ||
           (header[0] == 'B' && header[1] == 'D');
}

bool CDmgFileDevice::ReadLogical(u64 nOffset, void* pBuffer, size_t nLength)
{
    if (nOffset > m_nLogicalSize || nLength > m_nLogicalSize - nOffset) {
        return false;
    }

    u8* pOutput = static_cast<u8*>(pBuffer);
    size_t nDone = 0;
    while (nDone < nLength) {
        CDmgParser::BlockRun run;
        if (!m_parser.MapOffset(nOffset + nDone, run)) {
            return false;
        }

        const u64 nRunEnd = run.nLogicalOffset + run.nLogicalLength;
        const u64 nRequestOffset = nOffset + nDone;
        const u64 nAvailable = nRunEnd - nRequestOffset;
        size_t nPart = static_cast<size_t>(nLength - nDone);
        if (static_cast<u64>(nPart) > nAvailable) {
            nPart = static_cast<size_t>(nAvailable);
        }

        if (!ReadRun(run, nRequestOffset - run.nLogicalOffset,
                     pOutput + nDone, nPart)) {
            return false;
        }
        nDone += nPart;
    }
    return true;
}

bool CDmgFileDevice::ReadRun(const CDmgParser::BlockRun& run, u64 nOffset,
                             void* pBuffer, size_t nLength)
{
    switch (run.kind) {
    case CDmgParser::RunKind::RAW:
        return ReadRaw(run, nOffset, pBuffer, nLength);
    case CDmgParser::RunKind::ZLIB:
        return ReadZlib(run, nOffset, pBuffer, nLength);
    case CDmgParser::RunKind::LZFSE:
        return ReadLzfse(run, nOffset, pBuffer, nLength);
    case CDmgParser::RunKind::ZERO:
        memset(pBuffer, 0, nLength);
        return true;
    }
    return false;
}

bool CDmgFileDevice::ReadRaw(const CDmgParser::BlockRun& run, u64 nOffset,
                             void* pBuffer, size_t nLength)
{
    if (nOffset > run.nCompressedLength ||
        static_cast<u64>(nLength) > run.nCompressedLength - nOffset) {
        return false;
    }
    return ReadExact(m_pFile, run.nFileOffset + nOffset, pBuffer, nLength);
}

bool CDmgFileDevice::ReadZlib(const CDmgParser::BlockRun& run, u64 nOffset,
                              void* pBuffer, size_t nLength)
{
    if (nOffset > run.nLogicalLength ||
        static_cast<u64>(nLength) > run.nLogicalLength - nOffset ||
        run.nLogicalLength > SIZE_MAX) {
        return false;
    }

    u8* pDecompressed = new u8[static_cast<size_t>(run.nLogicalLength)];
    z_stream stream;
    memset(&stream, 0, sizeof(stream));
    stream.next_out = pDecompressed;
    stream.avail_out = static_cast<uInt>(run.nLogicalLength);
    if (inflateInit(&stream) != Z_OK) {
        delete[] pDecompressed;
        return false;
    }

    u8 input[DecompressInputSize];
    u64 nCompressedRead = 0;
    bool bSuccess = false;

    while (nCompressedRead < run.nCompressedLength) {
        const u64 nRemaining = run.nCompressedLength - nCompressedRead;
        const size_t nPart = nRemaining < sizeof(input)
                                 ? static_cast<size_t>(nRemaining)
                                 : sizeof(input);
        if (!ReadExact(m_pFile, run.nFileOffset + nCompressedRead,
                       input, nPart)) {
            break;
        }
        nCompressedRead += nPart;
        stream.next_in = input;
        stream.avail_in = static_cast<uInt>(nPart);

        while (stream.avail_in != 0) {
            const int nResult = inflate(&stream, Z_NO_FLUSH);
            if (nResult == Z_STREAM_END) {
                bSuccess = true;
                break;
            }
            if (nResult != Z_OK) {
                break;
            }
            if (stream.avail_out == 0) {
                break;
            }
        }

        if (bSuccess) {
            break;
        }
    }

    const uLong nDecompressed = run.nLogicalLength - stream.avail_out;
    inflateEnd(&stream);
    if (bSuccess && nDecompressed == run.nLogicalLength) {
        memcpy(pBuffer, pDecompressed + static_cast<size_t>(nOffset), nLength);
    } else {
        bSuccess = false;
    }
    delete[] pDecompressed;
    return bSuccess;
}

bool CDmgFileDevice::ReadLzfse(const CDmgParser::BlockRun& run, u64 nOffset,
                              void* pBuffer, size_t nLength)
{
    if (nOffset > run.nLogicalLength ||
        static_cast<u64>(nLength) > run.nLogicalLength - nOffset ||
        run.nLogicalLength > SIZE_MAX ||
        run.nCompressedLength > SIZE_MAX) {
        return false;
    }

    u8* pCompressed = new u8[static_cast<size_t>(run.nCompressedLength)];
    if (!ReadExact(m_pFile, run.nFileOffset, pCompressed,
                   static_cast<size_t>(run.nCompressedLength))) {
        delete[] pCompressed;
        return false;
    }

    u8* pDecompressed = new u8[static_cast<size_t>(run.nLogicalLength)];
    u8* pScratch = new u8[lzfse_decode_scratch_size()];

    const size_t nDecoded = lzfse_decode_buffer(
        pDecompressed, static_cast<size_t>(run.nLogicalLength),
        pCompressed, static_cast<size_t>(run.nCompressedLength),
        pScratch);

    delete[] pScratch;
    delete[] pCompressed;

    bool bSuccess = nDecoded == run.nLogicalLength;
    if (bSuccess) {
        memcpy(pBuffer, pDecompressed + static_cast<size_t>(nOffset), nLength);
    }
    delete[] pDecompressed;
    return bSuccess;
}

bool CDmgFileDevice::FillCache(u64 nOffset)
{
    m_nCacheStart = nOffset;
    m_nCacheLength = 0;

    const u64 nRemaining = m_nLogicalSize - nOffset;
    size_t nLength = nRemaining < CacheSize
                         ? static_cast<size_t>(nRemaining)
                         : CacheSize;
    if (nLength == 0) {
        return false;
    }

    m_nCacheLength = nLength;
    if (!ReadLogical(nOffset, m_pCache, nLength)) {
        m_nCacheLength = 0;
        return false;
    }
    return true;
}

int CDmgFileDevice::Read(void* pBuffer, size_t nCount)
{
    if (!m_bInitialized || pBuffer == nullptr) {
        return -1;
    }

    u8* pOutput = static_cast<u8*>(pBuffer);
    size_t nDone = 0;
    while (nDone < nCount) {
        const u64 nOffset = m_nLogicalPos;
        if (nOffset >= m_nLogicalSize) {
            break;
        }

        const u64 nCacheEnd = m_nCacheStart + m_nCacheLength;
        if (nOffset < m_nCacheStart || nOffset >= nCacheEnd) {
            if (!FillCache(nOffset)) {
                return nDone > 0 ? static_cast<int>(nDone) : -1;
            }
        }

        const size_t nCacheOffset = static_cast<size_t>(nOffset - m_nCacheStart);
        size_t nPart = nCount - nDone;
        const size_t nAvailable = m_nCacheLength - nCacheOffset;
        if (nPart > nAvailable) {
            nPart = nAvailable;
        }

        memcpy(pOutput + nDone, m_pCache + nCacheOffset, nPart);
        nDone += nPart;
        m_nLogicalPos += nPart;
    }

    return static_cast<int>(nDone);
}

int CDmgFileDevice::Write(const void*, size_t)
{
    return -1;
}

u64 CDmgFileDevice::Seek(u64 ullOffset)
{
    m_nLogicalPos = ullOffset > m_nLogicalSize ? m_nLogicalSize : ullOffset;
    return m_nLogicalPos;
}

u64 CDmgFileDevice::GetSize() const
{
    return m_nLogicalSize;
}

u64 CDmgFileDevice::Tell() const
{
    return m_nLogicalPos;
}

u64 CDmgFileDevice::GetByteOffsetForLBA(u32 lba) const
{
    return static_cast<u64>(lba) * SectorSize;
}

FileType CDmgFileDevice::GetFileType() const
{
    return FileType::DMG;
}

int CDmgFileDevice::GetNumTracks() const
{
    return m_bInitialized ? 1 : 0;
}

u32 CDmgFileDevice::GetTrackStart(int track) const
{
    return track == 0 ? 0 : 0;
}

u32 CDmgFileDevice::GetTrackLength(int track) const
{
    if (track != 0 || m_nLogicalSize < SectorSize) {
        return 0;
    }
    const u64 nSectors = m_nLogicalSize / SectorSize;
    return nSectors > UINT32_MAX ? UINT32_MAX : static_cast<u32>(nSectors);
}

bool CDmgFileDevice::IsAudioTrack(int track) const
{
    return track == 0 ? false : false;
}

const char* CDmgFileDevice::GetCueSheet() const
{
    return m_pCueSheet;
}
