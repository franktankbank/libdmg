#pragma once

#include <array>
#include <cstdint>

constexpr uint16_t HFS_SIGNATURE = 0x4244U;

#pragma pack(1)

struct HFSExtentDescriptor {
    uint16_t startBlock;
    uint16_t blockCount;
};
using HFSExtentRecord = std::array<HFSExtentDescriptor, 3>;

struct HFSMasterDirectoryBlock {
    uint16_t drSigWord;
    uint32_t drCrDate;
    uint32_t drLsMod;
    uint16_t drAtrb;
    uint16_t drNmFls;
    uint16_t drVBMSt;
    uint16_t drAllocPtr;
    uint16_t drNmAlBlks;
    uint32_t drAlBlkSiz;
    uint32_t drClpSiz;
    uint16_t drAlBlSt;
    uint32_t drNxtCNID;
    uint16_t drFreeBks;
    std::array<uint8_t, 28> drVN;
    uint32_t drVolBkUp;
    uint16_t drVSeqNum;
    uint32_t drWrCnt;
    uint32_t drXTClpSiz;
    uint32_t drCTClpSiz;
    uint16_t drNmRtDirs;
    uint32_t drFilCnt;
    uint32_t drDirCnt;
    std::array<uint32_t, 8> drFndrInfo;
    uint16_t drEmbedSigWord;
    HFSExtentDescriptor drEmbedExtent;
    uint32_t drXTFlSize;
    HFSExtentRecord drXTExtRec;
    uint32_t drCTFlSize;
    HFSExtentRecord drCTExtRec;
};

#pragma pack()
