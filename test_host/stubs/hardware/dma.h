#pragma once
extern int g_firstFreeDma;
inline int dma_claim_unused_channel(bool) { return g_firstFreeDma; }
inline void dma_channel_unclaim(int) {}
