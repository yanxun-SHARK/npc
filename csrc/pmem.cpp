#include <cstdint>
#include <cstdio>
#include <cstring>
#include <time.h>
#include <sys/time.h>
#include "autoconf.h"
#include "common.h"

#define PMEM_SIZE 0x8000000
void log_mtrace(paddr_t addr, int len, word_t data);
uint8_t pmem[PMEM_SIZE];

#define SERIAL_MMIO    0x10000000
#define RTC_MMIO       0x10000004
#define UPTIME_LO_MMIO 0x10000008
#define UPTIME_HI_MMIO 0x1000000C

static uint64_t uptime_us() {
    static struct timeval boot;
    static int boot_valid = 0;
    struct timeval now;
    gettimeofday(&now, NULL);
    if (!boot_valid) {
        boot = now;
        boot_valid = 1;
        return 0;
    }
    return (uint64_t)(now.tv_sec - boot.tv_sec) * 1000000ull
         + (uint64_t)(now.tv_usec - boot.tv_usec);
}

IFDEF(CONFIG_DIFFTEST, extern bool npc_in_exec;)
IFDEF(CONFIG_DIFFTEST, void difftest_skip_ref();)

extern "C" size_t pmem_load(const char* filename) {
    FILE* f = fopen(filename, "rb");
    if (f) {
        memset(pmem, 0, sizeof(pmem));
        size_t n = fread(pmem, 1, sizeof(pmem), f);
        printf("[pmem] Loaded %zu bytes from %s\n", n, filename);
        fclose(f);
        return n;
    } else {
        printf("[pmem] ERROR: Cannot open %s\n", filename);
        return 0;
    }
    
}

extern "C" int pmem_read(int raddr) {
    if (unlikely(raddr == RTC_MMIO)) {
        IFDEF(CONFIG_DIFFTEST, if (npc_in_exec) difftest_skip_ref();)
        return (int)time(NULL);
    }
    if (unlikely(raddr == UPTIME_LO_MMIO || raddr == UPTIME_HI_MMIO)) {
        IFDEF(CONFIG_DIFFTEST, if (npc_in_exec) difftest_skip_ref();)
        uint64_t us = uptime_us();
        return (raddr == UPTIME_LO_MMIO) ? (int)(uint32_t)us
                                         : (int)(uint32_t)(us >> 32);
    }
    uint32_t a = (uint32_t)(raddr & ~0x3u) & (PMEM_SIZE - 1);
    return (int)(pmem[a] | (pmem[a+1] << 8) | (pmem[a+2] << 16) | (pmem[a+3] << 24));
}

extern "C" void pmem_write(int waddr, int wdata, char wmask) {
    if (unlikely(waddr == SERIAL_MMIO)) { 
        IFDEF(CONFIG_DIFFTEST, if (npc_in_exec) difftest_skip_ref();)
        putchar(wdata & 0xFF);
        fflush(stdout);
        return;
    }
    IFDEF(CONFIG_MTRACE,log_mtrace(waddr, 4, wdata));
    uint32_t a = (uint32_t)(waddr & ~0x3u) & (PMEM_SIZE - 1);
    if (wmask & 0x1) pmem[a]   = (uint8_t)(wdata);
    if (wmask & 0x2) pmem[a+1] = (uint8_t)(wdata >> 8);
    if (wmask & 0x4) pmem[a+2] = (uint8_t)(wdata >> 16);
    if (wmask & 0x8) pmem[a+3] = (uint8_t)(wdata >> 24);
}
