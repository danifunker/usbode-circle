#include <dmgparser.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace {

void WriteBE32(uint8_t* pData, uint32_t nValue)
{
    pData[0] = static_cast<uint8_t>(nValue >> 24);
    pData[1] = static_cast<uint8_t>(nValue >> 16);
    pData[2] = static_cast<uint8_t>(nValue >> 8);
    pData[3] = static_cast<uint8_t>(nValue);
}

void WriteBE64(uint8_t* pData, uint64_t nValue)
{
    WriteBE32(pData, static_cast<uint32_t>(nValue >> 32));
    WriteBE32(pData + 4, static_cast<uint32_t>(nValue));
}

void Base64Encode(const uint8_t* pInput, size_t nInputLength,
                  char* pOutput)
{
    static const char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t nRead = 0;
    size_t nWrite = 0;
    while (nRead + 3 <= nInputLength) {
        uint32_t nValue = (static_cast<uint32_t>(pInput[nRead]) << 16) |
                          (static_cast<uint32_t>(pInput[nRead + 1]) << 8) |
                          pInput[nRead + 2];
        pOutput[nWrite++] = kAlphabet[(nValue >> 18) & 63];
        pOutput[nWrite++] = kAlphabet[(nValue >> 12) & 63];
        pOutput[nWrite++] = kAlphabet[(nValue >> 6) & 63];
        pOutput[nWrite++] = kAlphabet[nValue & 63];
        nRead += 3;
    }

    if (nRead < nInputLength) {
        uint32_t nValue = static_cast<uint32_t>(pInput[nRead]) << 16;
        if (nRead + 1 < nInputLength) {
            nValue |= static_cast<uint32_t>(pInput[nRead + 1]) << 8;
        }
        pOutput[nWrite++] = kAlphabet[(nValue >> 18) & 63];
        pOutput[nWrite++] = kAlphabet[(nValue >> 12) & 63];
        pOutput[nWrite++] = kAlphabet[(nValue >> 6) & 63];
        pOutput[nWrite++] = nRead + 1 < nInputLength ? kAlphabet[nValue & 63] : '=';
    }
    pOutput[nWrite] = '\0';
}

struct Fixture {
    uint8_t pData[8192];
    size_t nSize;
};

bool ReadFixture(void* pContext, uint64_t nOffset, void* pBuffer,
                 size_t nLength)
{
    Fixture* pFixture = static_cast<Fixture*>(pContext);
    if (nOffset > pFixture->nSize || nLength > pFixture->nSize - nOffset) {
        return false;
    }
    memcpy(pBuffer, pFixture->pData + nOffset, nLength);
    return true;
}

// Build a fixture DMG around a raw mish block table.
bool BuildFixtureWithTable(Fixture& fixture, const uint8_t* pTable,
                           size_t nTableLength)
{
    memset(&fixture, 0, sizeof(fixture));
    const uint64_t nDataForkOffset = 512;
    const uint64_t nXmlOffset = 2048;

    char* pBase64 = new char[((nTableLength + 2) / 3) * 4 + 1];
    Base64Encode(pTable, nTableLength, pBase64);

    char pXml[2048];
    const int nXmlLength = snprintf(
        pXml, sizeof(pXml),
        "<?xml version=\"1.0\"?><plist><dict><key>blkx</key><array>"
        "<dict><key>Data</key><data>%s</data></dict></array></dict></plist>",
        pBase64);
    delete[] pBase64;
    if (nXmlLength <= 0 || static_cast<size_t>(nXmlLength) >= sizeof(pXml)) {
        return false;
    }

    memcpy(fixture.pData + nXmlOffset, pXml, static_cast<size_t>(nXmlLength));

    const uint64_t nFooterOffset = 4096;
    uint8_t* pFooter = fixture.pData + nFooterOffset;
    WriteBE32(pFooter, 0x6B6F6C79u);
    WriteBE32(pFooter + 4, 4);
    WriteBE64(pFooter + 24, nDataForkOffset);
    WriteBE64(pFooter + 216, nXmlOffset);
    WriteBE64(pFooter + 224, static_cast<uint64_t>(nXmlLength));
    fixture.nSize = nFooterOffset + 512;
    return true;
}

bool BuildFixture(Fixture& fixture, uint32_t nBlockType)
{
    uint8_t pTable[244];
    memset(pTable, 0, sizeof(pTable));
    WriteBE32(pTable, 0x6D697368u);
    WriteBE32(pTable + 200, 1);
    WriteBE32(pTable + 204, nBlockType);
    WriteBE64(pTable + 212, 0);
    WriteBE64(pTable + 220, 4);
    WriteBE64(pTable + 228, 0);
    WriteBE64(pTable + 236, 2048);
    return BuildFixtureWithTable(fixture, pTable, sizeof(pTable));
}

bool TestRawMapping()
{
    Fixture fixture;
    if (!BuildFixture(fixture, 1)) {
        return false;
    }

    CDmgParser parser;
    if (!parser.Parse(ReadFixture, &fixture, fixture.nSize, 2048)) {
        fprintf(stderr, "raw parse failed: %s\n", parser.GetError());
        return false;
    }

    CDmgParser::BlockRun run;
    if (!parser.MapOffset(1024, run) || run.kind != CDmgParser::RunKind::RAW ||
        run.nLogicalOffset != 0 || run.nLogicalLength != 2048 ||
        run.nFileOffset != 512 || run.nCompressedLength != 2048) {
        fprintf(stderr, "raw mapping mismatch\n");
        return false;
    }
    return parser.GetLogicalSize() == 2048;
}

bool TestZlibMapping()
{
    Fixture fixture;
    if (!BuildFixture(fixture, 0x80000005u)) {
        return false;
    }

    CDmgParser parser;
    if (!parser.Parse(ReadFixture, &fixture, fixture.nSize, 2048)) {
        fprintf(stderr, "zlib parse failed: %s\n", parser.GetError());
        return false;
    }

    CDmgParser::BlockRun run;
    return parser.MapOffset(2047, run) &&
           run.kind == CDmgParser::RunKind::ZLIB &&
           run.nFileOffset == 512 &&
           parser.GetLogicalSize() == 2048;
}

// Chunk types: 0 = zeros (nothing stored), 1 = stored raw sectors,
// 2 = unused space that reads as zeros. Type 0 with zero stored length
// parses as zero fill.
bool TestChunkTypeMapping()
{
    uint8_t pTable[204 + 4 * 40];
    memset(pTable, 0, sizeof(pTable));
    WriteBE32(pTable, 0x6D697368u);
    WriteBE32(pTable + 200, 4);
    // entry 0: type 0, zero fill, 2 sectors
    WriteBE32(pTable + 204, 0);
    WriteBE64(pTable + 212, 0);
    WriteBE64(pTable + 220, 2);
    // entry 1: type 1, stored raw sectors, 2 sectors at compressed offset 1000
    WriteBE32(pTable + 244, 1);
    WriteBE64(pTable + 252, 2);
    WriteBE64(pTable + 260, 2);
    WriteBE64(pTable + 268, 1000);
    WriteBE64(pTable + 276, 1024);
    // entry 2: type 2, unused space, 2 sectors
    WriteBE32(pTable + 284, 2);
    WriteBE64(pTable + 292, 4);
    WriteBE64(pTable + 300, 2);
    // entry 3: end of table
    WriteBE32(pTable + 324, 0xFFFFFFFFu);

    Fixture fixture;
    if (!BuildFixtureWithTable(fixture, pTable, sizeof(pTable))) {
        return false;
    }

    CDmgParser parser;
    if (!parser.Parse(ReadFixture, &fixture, fixture.nSize, 2048)) {
        fprintf(stderr, "chunk type parse failed: %s\n", parser.GetError());
        return false;
    }
    if (parser.GetRunCount() != 3) {
        fprintf(stderr, "chunk type run count mismatch: %zu\n",
                parser.GetRunCount());
        return false;
    }

    CDmgParser::BlockRun run;
    if (!parser.MapOffset(0, run) ||
        run.kind != CDmgParser::RunKind::ZERO ||
        run.nLogicalOffset != 0 || run.nLogicalLength != 1024) {
        fprintf(stderr, "type 0 should map to zero fill\n");
        return false;
    }
    if (!parser.MapOffset(1024, run) ||
        run.kind != CDmgParser::RunKind::RAW ||
        run.nLogicalOffset != 1024 || run.nLogicalLength != 1024 ||
        run.nFileOffset != 512 + 1000 || run.nCompressedLength != 1024) {
        fprintf(stderr, "type 1 should map to stored raw sectors\n");
        return false;
    }
    if (!parser.MapOffset(2048, run) ||
        run.kind != CDmgParser::RunKind::ZERO ||
        run.nLogicalOffset != 2048 || run.nLogicalLength != 1024) {
        fprintf(stderr, "type 2 should map to unused zero fill\n");
        return false;
    }
    return !parser.MapOffset(3072, run);
}

// Real blkx table captured from InstallOS-10.12.dmg ("GPT Header (Primary GPT
// Header : 1)" partition). Its base64 form contains digit characters, which
// exercise the base64 decoder's digit path: '0'-'9' are values 52-61, not 0-9.
static const uint8_t kRealGptHeaderTable[] = {
    0x6d, 0x69, 0x73, 0x68, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x08,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x20,
    0x6a, 0xcf, 0xb5, 0xca, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02,
    0x80, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x4b, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x69,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

bool TestRealWorldTable()
{
    Fixture fixture;
    if (!BuildFixtureWithTable(fixture, kRealGptHeaderTable,
                               sizeof(kRealGptHeaderTable))) {
        return false;
    }

    CDmgParser parser;
    if (!parser.Parse(ReadFixture, &fixture, fixture.nSize, 2048)) {
        fprintf(stderr, "real table parse failed: %s\n", parser.GetError());
        return false;
    }

    // The table holds one zlib run (512 logical bytes from compressed offset
    // 30, length 75) plus the end marker.
    CDmgParser::BlockRun run;
    if (!parser.MapOffset(0, run) ||
        run.kind != CDmgParser::RunKind::ZLIB ||
        run.nLogicalOffset != 0 ||
        run.nLogicalLength != 512 ||
        run.nFileOffset != 512 + 30 ||
        run.nCompressedLength != 75) {
        fprintf(stderr, "real table run mismatch\n");
        return false;
    }
    if (parser.MapOffset(512, run)) {
        fprintf(stderr, "real table: unexpected run beyond first entry\n");
        return false;
    }
    return parser.GetLogicalSize() == 2048;
}

} // namespace

int main()
{
    if (!TestRawMapping() || !TestZlibMapping() || !TestChunkTypeMapping() ||
        !TestRealWorldTable()) {
        return 1;
    }
    puts("DMG parser tests passed");
    return 0;
}
