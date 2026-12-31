#ifndef _DMGFILE_H
#define _DMGFILE_H

#include <circle/device.h>
#include <circle/fs/partitionmanager.h>
#include <circle/types.h>
#include <fatfs/ff.h>
#include <zlib.h>

#include "dmgparser.h"
#include "imagedevice.h"

class CDmgFileDevice : public IImageDevice {
public:
    explicit CDmgFileDevice(FIL* pFile, MEDIA_TYPE mediaType = MEDIA_TYPE::CD);
    ~CDmgFileDevice() override;

    bool Init();

    int Read(void* pBuffer, size_t nCount) override;
    int Write(const void* pBuffer, size_t nCount) override;

    u64 Seek(u64 ullOffset) override;
    u64 GetSize() const override;
    u64 Tell() const override;
    u64 GetByteOffsetForLBA(u32 lba) const override;

    MEDIA_TYPE GetMediaType() const override { return m_mediaType; }
    FileType GetFileType() const override;
    int GetNumTracks() const override;
    u32 GetTrackStart(int track) const override;
    u32 GetTrackLength(int track) const override;
    bool IsAudioTrack(int track) const override;
    const char* GetCueSheet() const override;

private:
    static constexpr u32 SectorSize = 2048;
    static constexpr size_t CacheSize = 128 * 1024;
    static constexpr size_t DecompressInputSize = 16 * 1024;
    // Logical sizes above CD capacity cannot be CDs; Init() presents them
    // as DVD unless the filename hint already selected DVD.
    static constexpr u64 CdMaxBytes = 1024ull * 1024 * 1024;

    static bool ReadFile(void* pContext, uint64_t nOffset, void* pBuffer,
                         size_t nLength);

    bool FindPayload();
    bool ReadPvd();
    bool ReadHfsSignature();
    bool ReadLogical(u64 nOffset, void* pBuffer, size_t nLength);
    bool ReadRun(const CDmgParser::BlockRun& run, u64 nOffset,
                 void* pBuffer, size_t nLength);
    bool ReadRaw(const CDmgParser::BlockRun& run, u64 nOffset,
                 void* pBuffer, size_t nLength);
    bool ReadZlib(const CDmgParser::BlockRun& run, u64 nOffset,
                  void* pBuffer, size_t nLength);
    bool ReadLzfse(const CDmgParser::BlockRun& run, u64 nOffset,
                   void* pBuffer, size_t nLength);
    bool FillCache(u64 nOffset);

    FIL* m_pFile = nullptr;
    MEDIA_TYPE m_mediaType = MEDIA_TYPE::CD;
    CDmgParser m_parser;
    u64 m_nLogicalPos = 0;
    u64 m_nLogicalSize = 0;
    bool m_bInitialized = false;
    char* m_pCueSheet = nullptr;

    u8* m_pCache = nullptr;
    u64 m_nCacheStart = 0;
    size_t m_nCacheLength = 0;
};

#endif
