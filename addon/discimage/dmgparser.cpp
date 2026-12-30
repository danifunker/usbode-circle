#include "dmgparser.h"

#include <string.h>

namespace {

const uint32_t UDIF_MAGIC = 0x6B6F6C79u;
const uint32_t UDIF_BLOCK_TABLE_MAGIC = 0x6D697368u;
// UDIF chunk types. Type 0 is zero fill (nothing stored), type 1 is stored
// raw sectors (UDRW/UDRO), type 2 is unused space that reads as zeros.
// Compressed types: 0x80000004 ADC, 0x80000005 zlib, 0x80000006 bzip2,
// 0x80000007 LZFSE, 0x80000008 LZMA.
const uint32_t UDIF_ZERO = 0x00000000u;
const uint32_t UDIF_RAW = 0x00000001u;
const uint32_t UDIF_UNUSED = 0x00000002u;
const uint32_t UDIF_ZLIB = 0x80000005u;
const uint32_t UDIF_LZFSE = 0x80000007u;
const uint32_t UDIF_END = 0xFFFFFFFFu;

uint32_t ReadBE32(const uint8_t* pData)
{
    return (static_cast<uint32_t>(pData[0]) << 24) |
           (static_cast<uint32_t>(pData[1]) << 16) |
           (static_cast<uint32_t>(pData[2]) << 8) |
           pData[3];
}

uint64_t ReadBE64(const uint8_t* pData)
{
    return (static_cast<uint64_t>(ReadBE32(pData)) << 32) |
           ReadBE32(pData + 4);
}

bool IsBase64(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
           (c >= 'A' && c <= 'Z') || c == '+' || c == '/' || c == '=';
}

bool AddOverflow(uint64_t a, uint64_t b, uint64_t& result)
{
    if (a > UINT64_MAX - b) {
        return false;
    }
    result = a + b;
    return true;
}

bool MulOverflow(uint64_t a, uint64_t b, uint64_t& result)
{
    if (a != 0 && b > UINT64_MAX / a) {
        return false;
    }
    result = a * b;
    return true;
}

bool RangeContains(uint64_t offset, uint64_t length, uint64_t limit)
{
    uint64_t end = 0;
    return !AddOverflow(offset, length, end) ? false : end <= limit;
}

bool FindStringElementBefore(const char* pXml, size_t nEnd,
                             const char* pKey, char*& pValue)
{
    pValue = nullptr;
    const size_t nKeyLength = strlen(pKey);
    const char* pKeyPosition = nullptr;
    const char* pSearch = pXml;
    while (pSearch < pXml + nEnd) {
        const char* pFound = strstr(pSearch, pKey);
        if (pFound == nullptr || pFound >= pXml + nEnd) {
            break;
        }
        pKeyPosition = pFound;
        pSearch = pFound + nKeyLength;
    }
    if (pKeyPosition == nullptr) {
        return false;
    }

    const char* pString = strstr(pKeyPosition + nKeyLength, "<string>");
    const char* pStringEnd = pString == nullptr ? nullptr : strstr(pString, "</string>");
    if (pString == nullptr || pStringEnd == nullptr ||
        pStringEnd > pXml + nEnd) {
        return false;
    }

    const size_t nValueLength = static_cast<size_t>(pStringEnd - pString - 8);
    pValue = new char[nValueLength + 1];
    memcpy(pValue, pString + 8, nValueLength);
    pValue[nValueLength] = '\0';
    return true;
}

} // namespace

CDmgParser::CDmgParser()
    : m_pRuns(nullptr),
      m_nRunCount(0),
      m_nBlockMapCount(0),
      m_nSelectedBlockMap(MAX_BLOCK_RUNS),
      m_ppBlockMapNames(nullptr),
      m_nLogicalSize(0),
      m_nLogicalSectorSize(DEFAULT_LOGICAL_SECTOR_SIZE),
      m_pError(nullptr)
{
}

CDmgParser::~CDmgParser()
{
    Reset();
}

void CDmgParser::Reset()
{
    delete[] m_pRuns;
    m_pRuns = nullptr;
    if (m_ppBlockMapNames != nullptr) {
        for (size_t i = 0; i < m_nBlockMapCount; ++i) {
            delete[] m_ppBlockMapNames[i];
        }
        delete[] m_ppBlockMapNames;
    }
    m_ppBlockMapNames = nullptr;
    m_nRunCount = 0;
    m_nBlockMapCount = 0;
    m_nSelectedBlockMap = MAX_BLOCK_RUNS;
    m_nLogicalSize = 0;
    m_nLogicalSectorSize = DEFAULT_LOGICAL_SECTOR_SIZE;
    delete[] m_pError;
    m_pError = nullptr;
}

bool CDmgParser::SetError(const char* pMessage)
{
    delete[] m_pError;
    m_pError = nullptr;
    size_t nLength = strlen(pMessage);
    m_pError = new char[nLength + 1];
    memcpy(m_pError, pMessage, nLength + 1);
    return false;
}

bool CDmgParser::Parse(ReadCallback pRead, void* pContext, uint64_t nFileSize,
                       uint32_t nLogicalSectorSize)
{
    Reset();
    if (pRead == nullptr) {
        return SetError("DMG parser: null read callback");
    }
    if (nFileSize < 512) {
        return SetError("DMG parser: file is smaller than the UDIF footer");
    }
    if (nLogicalSectorSize == 0 ||
        nLogicalSectorSize % UDIF_SECTOR_SIZE != 0) {
        return SetError("DMG parser: logical sector size must be a positive multiple of 512");
    }

    m_nLogicalSectorSize = nLogicalSectorSize;
    m_pRuns = new BlockRun[MAX_BLOCK_RUNS];
    m_ppBlockMapNames = new char*[MAX_BLOCK_RUNS];
    memset(m_ppBlockMapNames, 0, sizeof(char*) * MAX_BLOCK_RUNS);

    uint64_t nXmlOffset = 0;
    uint64_t nXmlLength = 0;
    uint64_t nDataForkOffset = 0;
    if (!ReadFooter(pRead, pContext, nFileSize, nXmlOffset, nXmlLength,
                    nDataForkOffset)) {
        return false;
    }
    if (!ParseBlockMaps(pRead, pContext, nXmlOffset, nXmlLength,
                        nDataForkOffset)) {
        return false;
    }
    if (m_nRunCount == 0) {
        return SetError("DMG parser: no block runs found in UDIF block maps");
    }

    uint64_t nMaxLogicalEnd = 0;
    for (size_t i = 0; i < m_nRunCount; ++i) {
        uint64_t nEnd = 0;
        if (!AddOverflow(m_pRuns[i].nLogicalOffset,
                         m_pRuns[i].nLogicalLength, nEnd)) {
            return SetError("DMG parser: logical run end overflow");
        }
        if (nEnd > nMaxLogicalEnd) {
            if (!AddOverflow(m_pRuns[i].nLogicalOffset,
                             m_pRuns[i].nLogicalLength, nEnd)) {
                return SetError("DMG parser: logical run end overflow");
            }
            nMaxLogicalEnd = nEnd;
        }
    }
    uint64_t nSectorRemainder = nMaxLogicalEnd % m_nLogicalSectorSize;
    if (nSectorRemainder != 0) {
        uint64_t nPadding = m_nLogicalSectorSize - nSectorRemainder;
        if (!AddOverflow(nMaxLogicalEnd, nPadding, m_nLogicalSize)) {
            return SetError("DMG parser: logical size alignment overflow");
        }
    } else {
        m_nLogicalSize = nMaxLogicalEnd;
    }
    return true;
}

bool CDmgParser::ReadFooter(ReadCallback pRead, void* pContext,
                            uint64_t nFileSize, uint64_t& nXmlOffset,
                            uint64_t& nXmlLength,
                            uint64_t& nDataForkOffset)
{
    uint8_t footer[512];
    uint64_t nFooterOffset = nFileSize - sizeof(footer);
    if (!pRead(pContext, nFooterOffset, footer, sizeof(footer))) {
        return SetError("DMG parser: failed to read UDIF footer");
    }
    if (ReadBE32(footer) != UDIF_MAGIC) {
        return SetError("DMG parser: invalid UDIF Koly footer magic");
    }
    if (ReadBE32(footer + 4) != 4) {
        return SetError("DMG parser: unsupported UDIF footer version");
    }

    nDataForkOffset = ReadBE64(footer + 24);
    nXmlOffset = ReadBE64(footer + 216);
    nXmlLength = ReadBE64(footer + 224);
    if (nXmlLength == 0) {
        return SetError("DMG parser: UDIF plist length is zero");
    }
    if (!RangeContains(nXmlOffset, nXmlLength, nFileSize)) {
        return SetError("DMG parser: UDIF plist range is outside the file");
    }
    return true;
}

bool CDmgParser::ParseBlockMaps(ReadCallback pRead, void* pContext,
                                uint64_t nXmlOffset, uint64_t nXmlLength,
                                uint64_t nDataForkOffset)
{
    if (nXmlLength > 8u * 1024u * 1024u) {
        return SetError("DMG parser: UDIF plist is too large");
    }

    char* pXml = new char[static_cast<size_t>(nXmlLength) + 1];
    if (!pRead(pContext, nXmlOffset, pXml,
               static_cast<size_t>(nXmlLength))) {
        delete[] pXml;
        return SetError("DMG parser: failed to read UDIF plist");
    }
    pXml[nXmlLength] = '\0';

    bool foundBlockMap = false;
    size_t nXmlSize = static_cast<size_t>(nXmlLength);
    size_t nSearch = 0;
    const char* pBlxKey = "<key>blkx</key>";
    const size_t nBlxKeyLength = strlen(pBlxKey);

    while (nSearch < nXmlSize) {
        const char* pKey = static_cast<const char*>(
            memchr(pXml + nSearch, '<', nXmlSize - nSearch));
        if (pKey == nullptr) {
            break;
        }
        size_t nKeyOffset = static_cast<size_t>(pKey - pXml);
        if (nXmlSize - nKeyOffset < nBlxKeyLength ||
            memcmp(pKey, pBlxKey, nBlxKeyLength) != 0) {
            nSearch = nKeyOffset + 1;
            continue;
        }

        const char* pDataTag = "<data>";
        const char* pDataEndTag = "</data>";
        const size_t nDataTagLength = strlen(pDataTag);
        const size_t nDataEndTagLength = strlen(pDataEndTag);
        size_t nCursor = static_cast<size_t>(pKey - pXml) + nBlxKeyLength;

        while (nCursor < nXmlSize) {
            const char* pNext = static_cast<const char*>(
                memchr(pXml + nCursor, '<', nXmlSize - nCursor));
            if (pNext == nullptr) {
                break;
            }
            size_t nNextOffset = static_cast<size_t>(pNext - pXml);
            if (nXmlSize - nNextOffset >= nBlxKeyLength &&
                memcmp(pNext, pBlxKey, nBlxKeyLength) == 0) {
                break;
            }
            const char* pArrayEndTag = "</array>";
            const size_t nArrayEndTagLength = strlen(pArrayEndTag);
            if (nXmlSize - nNextOffset >= nArrayEndTagLength &&
                memcmp(pNext, pArrayEndTag, nArrayEndTagLength) == 0) {
                break;
            }
            if (nXmlSize - nNextOffset >= nDataTagLength &&
                memcmp(pNext, pDataTag, nDataTagLength) == 0) {
                size_t nPayloadStart = nNextOffset + nDataTagLength;
                const char* pEnd = static_cast<const char*>(
                    memchr(pXml + nPayloadStart, '<',
                           nXmlSize - nPayloadStart));
                if (pEnd == nullptr ||
                    static_cast<size_t>(pEnd - pXml) + nDataEndTagLength > nXmlSize ||
                    memcmp(pEnd, pDataEndTag, nDataEndTagLength) != 0) {
                    delete[] pXml;
                    return SetError("DMG parser: malformed blkx data element");
                }

                size_t nPayloadLength = static_cast<size_t>(pEnd - pXml) - nPayloadStart;
                size_t nDecodedLength = nPayloadLength / 4u * 3u;
                if (nDecodedLength < 204u) {
                    delete[] pXml;
                    return SetError("DMG parser: blkx data is too small");
                }
                uint8_t* pDecoded = new uint8_t[nDecodedLength];
                size_t nDecoded = 0;
                size_t nIndex = 0;
                bool validBase64 = true;
                while (nIndex < nPayloadLength) {
                    char quartet[4] = {'=', '=', '=', '='};
                    size_t nQuartetLength = 0;
                    while (nIndex < nPayloadLength && nQuartetLength < 4) {
                        char c = pXml[nPayloadStart + nIndex++];
                        if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
                            continue;
                        }
                        if (!IsBase64(c)) {
                            validBase64 = false;
                            break;
                        }
                        quartet[nQuartetLength++] = c;
                    }
                    if (!validBase64) {
                        break;
                    }
                    if (nQuartetLength == 0) {
                        break;
                    }
                    if (nQuartetLength < 4) {
                        validBase64 = false;
                        break;
                    }

                    int values[4];
                    for (size_t j = 0; j < 4; ++j) {
                        char c = quartet[j];
                        if (c == '+') values[j] = 62;
                        else if (c == '/') values[j] = 63;
                        else if (c >= 'A' && c <= 'Z') values[j] = c - 'A';
                        else if (c >= 'a' && c <= 'z') values[j] = c - 'a' + 26;
                        else if (c >= '0' && c <= '9') values[j] = c - '0' + 52;
                        else if (c == '=') values[j] = 0;
                        else {
                            validBase64 = false;
                            break;
                        }
                    }
                    if (!validBase64) {
                        break;
                    }

                    pDecoded[nDecoded++] = static_cast<uint8_t>(
                        (values[0] << 2) | (values[1] >> 4));
                    if (quartet[2] != '=') {
                        pDecoded[nDecoded++] = static_cast<uint8_t>(
                            (values[1] << 4) | (values[2] >> 2));
                    }
                    if (quartet[3] != '=') {
                        pDecoded[nDecoded++] = static_cast<uint8_t>(
                            (values[2] << 6) | values[3]);
                    }
                }

                if (!validBase64) {
                    delete[] pDecoded;
                    delete[] pXml;
                    return SetError("DMG parser: invalid base64 in blkx data");
                }

                foundBlockMap = true;
                const size_t nBlockMapIndex = m_nBlockMapCount++;
                char* pMapName = nullptr;
                FindStringElementBefore(pXml, nNextOffset,
                                        "<key>CFName</key>", pMapName);
                m_ppBlockMapNames[nBlockMapIndex] = pMapName;
                bool ok = ParseBlockTable(pDecoded, nDecoded,
                                          nDataForkOffset, nBlockMapIndex);
                delete[] pDecoded;
                if (!ok) {
                    delete[] pXml;
                    return false;
                }
                nCursor = static_cast<size_t>(pEnd - pXml) + nDataEndTagLength;
                continue;
            }
            nCursor = nNextOffset + 1;
        }

        nSearch = nKeyOffset + nBlxKeyLength;
    }

    delete[] pXml;
    if (!foundBlockMap) {
        return SetError("DMG parser: UDIF plist has no blkx block maps");
    }
    return true;
}

bool CDmgParser::ParseBlockTable(const uint8_t* pData, size_t nLength,
                                uint64_t nDataForkOffset,
                                size_t nBlockMapIndex)
{
    if (nLength < 204) {
        return SetError("DMG parser: blkx block table is too short");
    }
    if (ReadBE32(pData) != UDIF_BLOCK_TABLE_MAGIC) {
        return SetError("DMG parser: invalid mish block table magic");
    }

    uint32_t nEntryCount = ReadBE32(pData + 200);
    if (nEntryCount > (nLength - 204) / 40) {
        return SetError("DMG parser: mish block entry count exceeds table bounds");
    }
    if (nEntryCount > MAX_BLOCK_RUNS - m_nRunCount) {
        return SetError("DMG parser: too many DMG block runs");
    }

    for (uint32_t i = 0; i < nEntryCount; ++i) {
        const uint8_t* pEntry = pData + 204 + static_cast<size_t>(i) * 40;
        uint32_t nType = ReadBE32(pEntry);
        uint64_t nSectorStart = ReadBE64(pEntry + 8);
        uint64_t nSectorCount = ReadBE64(pEntry + 16);
        uint64_t nCompOffset = ReadBE64(pEntry + 24);
        uint64_t nCompLength = ReadBE64(pEntry + 32);

        if (nType == UDIF_END) {
            break;
        }
        if (nType == UDIF_RAW && nCompLength == 0) {
            return SetError("DMG parser: raw block run has zero compressed length");
        }

        uint64_t nSectorEnd = 0;
        if (!AddOverflow(nSectorStart, nSectorCount, nSectorEnd)) {
            return SetError("DMG parser: UDIF sector range overflow");
        }
        uint64_t nLogicalOffset = 0;
        uint64_t nLogicalLength = 0;
        if (!MulOverflow(nSectorStart, UDIF_SECTOR_SIZE, nLogicalOffset) ||
            !MulOverflow(nSectorCount, UDIF_SECTOR_SIZE, nLogicalLength)) {
            return SetError("DMG parser: UDIF logical range overflow");
        }

        BlockRun run;
        uint64_t nBlockFileOffset = 0;
        if ((nType == UDIF_RAW || nType == UDIF_ZLIB || nType == UDIF_LZFSE) &&
            !AddOverflow(nDataForkOffset, nCompOffset, nBlockFileOffset)) {
            return SetError("DMG parser: block file offset overflow");
        }

        run.nLogicalOffset = nLogicalOffset;
        run.nLogicalLength = nLogicalLength;
        run.nFileOffset = nBlockFileOffset;
        run.nBlockMapIndex = nBlockMapIndex;
        run.nCompressedLength = nCompLength;

        if (nType == UDIF_RAW) {
            run.kind = RunKind::RAW;
        } else if (nType == UDIF_ZLIB) {
            run.kind = RunKind::ZLIB;
        } else if (nType == UDIF_LZFSE) {
            run.kind = RunKind::LZFSE;
        } else if (nType == UDIF_ZERO || nType == UDIF_UNUSED) {
            run.kind = RunKind::ZERO;
            run.nFileOffset = 0;
            run.nCompressedLength = 0;
        } else {
            // ADC, bzip2, LZMA and comment runs are not supported.
            continue;
        }

        if (nSectorEnd == 0 || run.nLogicalLength == 0) {
            continue;
        }

        if ((run.kind == RunKind::RAW || run.kind == RunKind::ZLIB ||
             run.kind == RunKind::LZFSE) &&
            !RangeContains(nCompOffset, nCompLength, UINT64_MAX)) {
            return SetError("DMG parser: block run file range overflow");
        }

        if (!AddRun(run)) {
            return false;
        }
    }
    return true;
}

bool CDmgParser::AddRun(const BlockRun& run)
{
    if (m_nRunCount >= MAX_BLOCK_RUNS) {
        return SetError("DMG parser: block run limit exceeded");
    }
    m_pRuns[m_nRunCount++] = run;
    return true;
}

bool CDmgParser::SelectBlockMap(size_t nMapIndex)
{
    if (nMapIndex >= m_nBlockMapCount) {
        return false;
    }

    uint64_t nMaxLogicalEnd = 0;
    for (size_t i = 0; i < m_nRunCount; ++i) {
        if (m_pRuns[i].nBlockMapIndex != nMapIndex) {
            continue;
        }
        uint64_t nEnd = 0;
        if (!AddOverflow(m_pRuns[i].nLogicalOffset,
                         m_pRuns[i].nLogicalLength, nEnd)) {
            return false;
        }
        if (nEnd > nMaxLogicalEnd) {
            nMaxLogicalEnd = nEnd;
        }
    }
    if (nMaxLogicalEnd == 0) {
        return false;
    }

    m_nSelectedBlockMap = nMapIndex;
    m_nLogicalSize = nMaxLogicalEnd;
    const uint64_t nRemainder = m_nLogicalSize % m_nLogicalSectorSize;
    if (nRemainder != 0) {
        const uint64_t nPadding = m_nLogicalSectorSize - nRemainder;
        if (!AddOverflow(m_nLogicalSize, nPadding, m_nLogicalSize)) {
            return false;
        }
    }
    return true;
}

const char* CDmgParser::GetBlockMapName(size_t nMapIndex) const
{
    if (nMapIndex >= m_nBlockMapCount || m_ppBlockMapNames == nullptr) {
        return nullptr;
    }
    return m_ppBlockMapNames[nMapIndex];
}

bool CDmgParser::MapOffset(uint64_t nOffset, BlockRun& run) const
{
    for (size_t i = 0; i < m_nRunCount; ++i) {
        if (m_nSelectedBlockMap != MAX_BLOCK_RUNS &&
            m_pRuns[i].nBlockMapIndex != m_nSelectedBlockMap) {
            continue;
        }
        uint64_t nEnd = 0;
        if (AddOverflow(m_pRuns[i].nLogicalOffset,
                        m_pRuns[i].nLogicalLength, nEnd) &&
            nOffset >= m_pRuns[i].nLogicalOffset && nOffset < nEnd) {
            run = m_pRuns[i];
            return true;
        }
    }
    return false;
}

const CDmgParser::BlockRun* CDmgParser::GetRun(size_t nIndex) const
{
    if (nIndex >= m_nRunCount) {
        return nullptr;
    }
    return &m_pRuns[nIndex];
}
