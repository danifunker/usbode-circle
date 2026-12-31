#ifndef USBODE_DMGPARSER_H
#define USBODE_DMGPARSER_H

#include <stddef.h>
#include <stdint.h>

class CDmgParser {
public:
    typedef bool (*ReadCallback)(void* pContext, uint64_t nOffset,
                                 void* pBuffer, size_t nLength);

    enum class RunKind {
        RAW,
        ZLIB,
        LZFSE,
        ZERO
    };

    struct BlockRun {
        RunKind kind = RunKind::ZERO;
        uint64_t nLogicalOffset = 0;
        uint64_t nLogicalLength = 0;
        uint64_t nFileOffset = 0;
        uint64_t nCompressedLength = 0;
        size_t nBlockMapIndex = 0;
    };

    static constexpr uint32_t UDIF_SECTOR_SIZE = 512;
    static constexpr uint32_t DEFAULT_LOGICAL_SECTOR_SIZE = 2048;
    static constexpr size_t MAX_BLOCK_RUNS = 65536;

    CDmgParser();
    ~CDmgParser();

    bool Parse(ReadCallback pRead, void* pContext, uint64_t nFileSize,
               uint32_t nLogicalSectorSize = DEFAULT_LOGICAL_SECTOR_SIZE);
    void Reset();

    bool MapOffset(uint64_t nOffset, BlockRun& run) const;
    bool SelectBlockMap(size_t nMapIndex);
    size_t GetBlockMapCount() const { return m_nBlockMapCount; }
    const char* GetBlockMapName(size_t nMapIndex) const;
    uint64_t GetLogicalSize() const { return m_nLogicalSize; }
    size_t GetRunCount() const { return m_nRunCount; }
    const BlockRun* GetRun(size_t nIndex) const;
    const char* GetError() const { return m_pError; }

private:
    BlockRun* m_pRuns;
    size_t m_nRunCount;
    size_t m_nBlockMapCount;
    size_t m_nSelectedBlockMap;
    char** m_ppBlockMapNames;
    uint64_t m_nLogicalSize;
    uint32_t m_nLogicalSectorSize;
    char* m_pError;

    bool SetError(const char* pMessage);
    bool ReadFooter(ReadCallback pRead, void* pContext, uint64_t nFileSize,
                    uint64_t& nXmlOffset, uint64_t& nXmlLength,
                    uint64_t& nDataForkOffset);
    bool ParseBlockMaps(ReadCallback pRead, void* pContext,
                        uint64_t nXmlOffset, uint64_t nXmlLength,
                        uint64_t nDataForkOffset);
    bool ParseBlockTable(const uint8_t* pData, size_t nLength,
                         uint64_t nDataForkOffset, size_t nBlockMapIndex);
    bool AddRun(const BlockRun& run);
};

#endif
