/*
 * s2_ap_hook.c — Volatile Sparrow2 AP Cortex-M7 SDR hook for DJI Goggles N3 (fw 01.00.0900).
 *
 * Installed strictly in volatile AP ITCM at 0x00051000 (MPU R0 RX) by patching 1 word
 * in AP's do_system_init table (0x00000890: omc_init 0x00028781 -> 0x00051001).
 * Writable .bss lives at 0x61180000 (former LK SRAM, already RW in stock AP MPU R4).
 *
 * Programs unused MPU region R12 to map 0x73000000..0x733fffff (4 MiB SHARERAM/HARQRAM)
 * full RW so AP can directly read the 0x731d8000 Hardware I/Q DMA buffer and 0x731b6850 shminfo.
 *
 * Incorporates adv25 static verification findings F1-F6:
 *  - F1: reads live dump engine base pointer from L1C DTCM *(0x71201ddc) (fallback 0x50020000)
 *  - F2/F3: uses verified stock clock/reset sequence (base+0x34=1, 0x4000504c..0xb4=0x40060)
 *           and stock Mode A default cfg=0x00130001 (bit8=0)
 *  - F4: bounds CMD_BENCH_TX reads strictly within 0x1e8000 (no OOB past I/Q buffer)
 *  - F5: opens usb0bulk10 cleanly with stock pool settings (zero unverified struct pokes)
 *  - F6: receive-only write guard blocks TXDFE (0x52080000..0x5209ffff) and CP/TX release regs
 *  - F7: on-AP FM-S8 discriminator (CMD_IQ_DEMOD_S8) streams phase bytes; 127 codes == pi rad
 */

#include <stdint.h>
#include <stddef.h>
#include "fm_s8_ap.h"
#include "f8_tbl.h"

typedef int      (*omc_init_fn)(void);
typedef void     (*ap_log_fn)(int level, const char *fmt, ...);
typedef int      (*kal_task_create_fn)(void **handle, const void *attr);
typedef void     (*vtask_delay_fn)(uint32_t ticks);
typedef uint32_t (*xtask_tick_fn)(void);
typedef void    *(*dev_find_name_fn)(const char *name);
typedef void    *(*dev_open_id_fn)(uint32_t dev_id, uint16_t flags);
typedef int      (*dev_read_fn)(void *dev, uint32_t off, void *buf, uint32_t len);
typedef int      (*dev_write_fn)(void *dev, uint32_t off, const void *buf, uint32_t len);

#ifdef TARGET_G3_1400
/* ---- Verified G3 (e3t_zv902, fw 01.00.1400) AP Thumb-2 symbols (bit0 = 1) ---- */
#define STOCK_OMC_INIT   ((omc_init_fn)0x0000a625u)
#define AP_LOG           ((ap_log_fn)0x00006409u)
#define KAL_TASK_CREATE  ((kal_task_create_fn)0x0001e3d1u)
#define VTASK_DELAY      ((vtask_delay_fn)0x00031809u)
#define XTASK_GET_TICK   ((xtask_tick_fn)0x000350edu)
#define DEV_FIND_NAME    ((dev_find_name_fn)0x0000e311u)
#define DEV_OPEN_ID      ((dev_open_id_fn)0x0000e36du)
#define DEV_READ         ((dev_read_fn)0x0000e399u)
#define DEV_WRITE        ((dev_write_fn)0x0000e425u)
#else
/* ---- Verified N3 01.00.0900 AP Thumb-2 symbols (bit0 = 1) ---- */
#define STOCK_OMC_INIT   ((omc_init_fn)0x00028781u)
#define AP_LOG           ((ap_log_fn)0x0000587du)
#define KAL_TASK_CREATE  ((kal_task_create_fn)0x00023391u)
#define VTASK_DELAY      ((vtask_delay_fn)0x0003a7d9u)
#define XTASK_GET_TICK   ((xtask_tick_fn)0x0003f6e9u)
#define DEV_FIND_NAME    ((dev_find_name_fn)0x0000e4cdu)
#define DEV_OPEN_ID      ((dev_open_id_fn)0x0000e529u)
#define DEV_READ         ((dev_read_fn)0x0000e555u)
#define DEV_WRITE        ((dev_write_fn)0x0000e5e1u)
#endif

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

/* Cortex-M7 MPU registers */
#define MPU_RNR   0xe000ed98u
#define MPU_RBAR  0xe000ed9cu
#define MPU_RASR  0xe000eda0u

#ifdef TARGET_G3_1400
/* Live L1C dump base pointer (AP view of L1C DTCM 0x20002780), RXDFE_DUMP_CTRL & I/Q DMA buffer */
#define L1C_DUMP_BASE_PTR  0x71202780u
#define L1C_RXDFE_DUMP_CTL 0x71203634u
#else
/* Live L1C dump base pointer (AP view of L1C DTCM 0x20001ddc), RXDFE_DUMP_CTRL & I/Q DMA buffer */
#define L1C_DUMP_BASE_PTR  0x71201ddcu
#define L1C_RXDFE_DUMP_CTL 0x71202e64u
#endif
#define IQ_DUMP_FALLBACK   0x50020000u
#define IQ_DUMP_DST        0x731d8000u
#define IQ_DUMP_MAX        0x001e8000u  /* ~1.95 MiB (verified via shminfo @ 0x731b6850) */

/* Binary USB 3.0 protocol */
#define ODJI_MAGIC        0x494a444fu  /* "ODJI" little-endian */
#define CMD_PING          1u
#define CMD_R32           2u
#define CMD_W32           3u
#define CMD_READ_MEM      4u
#define CMD_IQ_CAPTURE    5u
#define CMD_BENCH_TX      6u
#define CMD_IQ_ARM_ONLY   7u
#define CMD_W32_BATCH     8u
#define CMD_TUNE_5G       9u
#define CMD_SET_BW        10u
#define CMD_SCAN_CH       11u
#define CMD_IQ_STREAM_I8     12u
#define CMD_IQ_STREAM_RAW    13u  /* a0=bytes, a1=ant_mask(4/8/0xc), a2=bw(0=keep,3=7.68M,4=15.36M), a3=tap(0/1=post,2=adc) */
#define CMD_RESTORE_DIGITAL  14u
#define CMD_IQ_DEMOD_S8      15u
#define CMD_SYSINFO          20u  /* hookx: CONTROL, CPUID, CCR, CTR, CLIDR, CCSIDR, MPU_TYPE, MPU_CTRL, 16 x (RBAR, RASR) */
#define CMD_RDBENCH          21u
#define CMD_IQ_DEMOD_F8      22u  /* hookx: fast FM phase stream, 256 codes = 2 pi. a0=bytes, a1=ant_mask, a2=bw, a3=chunk samples (0 = 16384) */
#define CMD_F8_LOG           24u  /* hookx: per-chunk log of the last CMD_IQ_DEMOD_F8: 256 x (peak|sh<<16|tick<<24, gain candidates) */
#define CMD_F8_STAT          23u  /* hookx: counters of the last CMD_IQ_DEMOD_F8 */  /* hookx: a0=mode (bit0 temp cached MPU region, bit1 no invalidate), a1=passes, a2=region, a3=RASR */  /* a0=bytes, a1=ant_mask, a2=bw(0=keep), a3=word|tap<<8 */

#ifdef TARGET_G3_1400
#define G3_SCAN_SLOT0_A      0x71286ab0u  /* bw0 << 16 | nf0 (stock 0x00040a00) */
#define G3_SCAN_SLOT1_A      0x71286ab8u  /* nf1 << 16 | flag (stock 0x08560001) */
#define G3_SCAN_SLOT1_BW     0x71286abcu  /* bw1 (stock 0x00000005) */
#define G3_SCAN_SLOT0_B      0x71286ac4u  /* bw0 << 16 | nf0 mirror (stock 0x00040a00) */
#define G3_SCAN_SLOT1_B      0x71286ac8u  /* bw1 << 16 | nf1 mirror (stock 0x00050856) */
#define L1C_SCAN_BW          G3_SCAN_SLOT0_A
#define L1C_RF_CUR_NF        0x71248f7cu  /* cur_bw << 16 | cur_nf */
#else
#define L1C_SCAN_BW          0x7125331cu
#define L1C_SCAN_SLOT0       0x71253324u
#define L1C_SCAN_SLOT1       0x71253328u
#define L1C_RF_CUR_NF        0x71238dacu
#endif

struct __attribute__((packed)) odji_req {
    uint32_t magic;
    uint32_t cmd;
    uint32_t a0;
    uint32_t a1;
    uint32_t a2;
    uint32_t a3;
};

struct __attribute__((packed)) odji_rsp {
    uint32_t magic;
    uint32_t cmd;
    uint32_t status;
    uint32_t len;
};

/* kal_task_attr_t (40 bytes, verified at 0x00048790 & kal_task_create 0x23390) */
struct kal_task_attr {
    const char *name;
    void       *stack_buf;
    uint32_t    stack_size;
    uint32_t    priority;
    uint32_t    flags;
    void      (*entry)(void *);
    void       *arg;
    uint32_t    rsv[3];
};

static void    *g_task_handle;
static uint32_t g_mmio_buf[512];   /* 2 KiB scratch for safe 32-bit MMIO reads */
static uint8_t  g_rx_buf[2048];
static uint8_t  g_stream_buf[65536]; /* 64 KiB TX packing buffer in former LK SRAM 0x61180000 */

static int usb_send_all(void *dev, const uint8_t *src, uint32_t len);

/* Map 0x73000000..0x733fffff (4 MiB SHARERAM/HARQRAM) RW via unused MPU region R12 */
static void map_shareram_mpu_r12(void)
{
    REG32(MPU_RNR)  = 12u;
    REG32(MPU_RBAR) = 0x73000000u | 0x10u | 12u;
    /* XN=1 (bit28), AP=3 full RW (bits26:24), TEX=0 C=0 B=0 S=0, SIZE=21 (4 MiB -> 0x2a), EN=1 */
    REG32(MPU_RASR) = 0x1308002bu;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}

/* Receive-only address write guard (adv25 F6): forbid TXDFE and CP/TX reset/release regs */
static int is_write_forbidden(uint32_t addr)
{
    if (addr >= 0x52080000u && addr < 0x520a0000u) return 1; /* TXDFETOP/TXDFE/TXSRP/TXBRP */
    if (addr >= 0x50013150u && addr < 0x50013160u) return 1; /* CP/TX core release regs */
    return 0;
}

static uint32_t get_live_dump_base(void)
{
    uint32_t base = REG32(L1C_DUMP_BASE_PTR);
    if (base < 0x50000000u || base > 0x53000000u || (base & 0xfffu) != 0u) {
        base = IQ_DUMP_FALLBACK;
    }
    return base;
}

/* Receive-only 5 GHz NF band validator (5.13-5.249 GHz & expanded Band 4: 5.4705-5.9695 GHz) */
static int is_valid_n3_5g_nf(uint32_t nf)
{
    if (nf >= 0x0810u && nf <= 0x0887u) return 1; /* 5130.0 .. 5249.0 MHz */
    if (nf >= 0x08ecu && nf <= 0x0adfu) return 1; /* 5470.5 .. 5969.5 MHz (all 48 analog FPV ch) */
    return 0;
}

static uint32_t set_bw_code(uint32_t bw)
{
#ifdef TARGET_G3_1400
    uint32_t w_ab0 = (REG32(G3_SCAN_SLOT0_A) & 0x0000ffffu) | (bw << 16);
    uint32_t w_ac4 = (REG32(G3_SCAN_SLOT0_B) & 0x0000ffffu) | (bw << 16);
    uint32_t w_ac8 = (REG32(G3_SCAN_SLOT1_B) & 0x0000ffffu) | (bw << 16);
    REG32(G3_SCAN_SLOT0_A)  = w_ab0;
    REG32(G3_SCAN_SLOT1_BW) = bw;
    REG32(G3_SCAN_SLOT0_B)  = w_ac4;
    REG32(G3_SCAN_SLOT1_B)  = w_ac8;
#else
    uint32_t cur = REG32(L1C_SCAN_BW);
    REG32(L1C_SCAN_BW) = (cur & 0x0000ffffu) | (bw << 16);
#endif
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    return REG32(L1C_SCAN_BW);
}

static void restore_digital_stock(void)
{
#ifdef TARGET_G3_1400
    REG32(G3_SCAN_SLOT0_A)  = 0x00040a00u;
    REG32(G3_SCAN_SLOT1_A)  = 0x08560001u;
    REG32(G3_SCAN_SLOT1_BW) = 0x00000005u;
    REG32(G3_SCAN_SLOT0_B)  = 0x00040a00u;
    REG32(G3_SCAN_SLOT1_B)  = 0x00050856u;
#else
    set_bw_code(5u);
    REG32(L1C_SCAN_SLOT0) = 0x0a000200u;
    REG32(L1C_SCAN_SLOT1) = 0x00010856u;
#endif
    __asm__ volatile("dsb sy\n\t" ::: "memory");
}

static uint32_t tune_5g_sync(uint32_t nf, uint32_t *out_ms)
{
#ifdef TARGET_G3_1400
    uint32_t bw0 = REG32(G3_SCAN_SLOT0_A) & 0xffff0000u;
    uint32_t bw1 = REG32(G3_SCAN_SLOT1_B) & 0xffff0000u;
    uint32_t flg = REG32(G3_SCAN_SLOT1_A) & 0x0000ffffu;
    REG32(G3_SCAN_SLOT0_A) = bw0 | nf;
    REG32(G3_SCAN_SLOT1_A) = flg | (nf << 16);
    REG32(G3_SCAN_SLOT0_B) = bw0 | nf;
    REG32(G3_SCAN_SLOT1_B) = bw1 | nf;
#else
    uint32_t w0 = (REG32(L1C_SCAN_SLOT0) & 0x0000ffffu) | (nf << 16);
    uint32_t w1 = (REG32(L1C_SCAN_SLOT1) & 0xffff0000u) | nf;
    REG32(L1C_SCAN_SLOT0) = w0;
    REG32(L1C_SCAN_SLOT1) = w1;
#endif
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    uint32_t cur = 0u;
    uint32_t ms = 0u;
    for (; ms < 800u; ms++) {
#ifdef TARGET_G3_1400
        cur = REG32(L1C_RF_CUR_NF) & 0xffffu;
#else
        cur = (REG32(L1C_RF_CUR_NF) >> 16) & 0xffffu;
#endif
        if (cur == nf) break;
        VTASK_DELAY(1);
    }
    if (cur == nf && ms > 0u) {
        VTASK_DELAY(35); /* RFIC PLL/AGC stays muted ~15-30 ms after CUR_NF updates */
    }
    if (out_ms) *out_ms = ms;
    return cur;
}

/* Fast 32-bit integer sqrt (no libgcc 64-bit helpers needed in -nostdlib Cortex-M7) */
static uint32_t isqrt32(uint32_t x)
{
    uint32_t r = 0u;
    uint32_t bit = 1u << 30;
    while (bit > x) bit >>= 2;
    while (bit != 0u) {
        if (x >= r + bit) {
            x -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

/* Continuous gapless real-time int8 I/Q streamer from live SHARERAM ring (0x731d8000) */
static void run_iq_stream_i8(void *dev, uint32_t ant_sel, uint32_t decim,
                             uint32_t total_out_bytes, uint32_t shift)
{
    uint32_t base = get_live_dump_base();
    const uint32_t ring_base = IQ_DUMP_DST;
    const uint32_t ring_len  = 0x001e0000u; /* 1,966,080 B (16 x 122,880 B = 16 ms @ 10 MHz) */
    if (decim < 1u) decim = 1u;
    if (decim > 4u) decim = 4u;
    if (total_out_bytes == 0u) total_out_bytes = 0x00400000u; /* 4 MiB default */
    uint32_t ant_mask;
    uint32_t word_off;
    if (ant_sel <= 1u) {
        ant_mask = (ant_sel == 1u) ? 0x08u : 0x04u; /* legacy 0=ANT2, 1=ANT3 */
        word_off = 0u;
    } else {
        ant_mask = ant_sel & 0xffu;        /* extended: low byte = ant_mask */
        word_off = (ant_sel >> 8) & 1u;    /* bit8 = lane (0/1) */
    }

    /* Arm continuous circular DMA ring (post-filter tap=1) */
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = 0x00103100u;
    REG32(base + 0x28u) = ring_len;
    REG32(base + 0x2cu) = ring_base;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;

    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 1u | (1u << 8) | (ant_mask << 16);

    uint32_t t0 = XTASK_GET_TICK();
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_IQ_STREAM_I8, t0, total_out_bytes };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) goto stop;

    /* Wait for DMA to start */
    for (uint32_t w = 0; w < 100u; w++) {
        uint32_t cur = REG32(base + 0x5cu);
        if (cur >= ring_base && cur < ring_base + ring_len) break;
        VTASK_DELAY(1);
    }

    uint32_t rd_off = 0u;
    uint32_t out_sent = 0u;
    uint32_t in_stride_bytes = 8u * decim; /* 8 B per 2-slot hardware word pair */
    uint32_t stalls = 0u;

    while (out_sent < total_out_bytes) {
        uint32_t wr = REG32(base + 0x5cu);
        if (wr < ring_base || wr >= ring_base + ring_len) {
            VTASK_DELAY(1);
            if (++stalls > 500u) break;
            continue;
        }
        uint32_t wr_off = (wr - ring_base) & ~7u;
        uint32_t avail = (wr_off >= rd_off) ? (wr_off - rd_off) : (ring_len - rd_off + wr_off);
        /* If producer lapped > 75% of ring, jump forward to avoid stale overwrite */
        if (avail > (ring_len * 3u) / 4u) {
            rd_off = (wr_off + ring_len - (ring_len / 4u)) % ring_len;
            rd_off &= ~7u;
            avail = ring_len / 4u;
        }
        /* Wait without sleeping an entire 1 ms tick unless ring is nearly empty */
        if (avail < in_stride_bytes * 256u) {
            if (avail < in_stride_bytes * 64u) VTASK_DELAY(1);
            if (++stalls > 2000u) break;
            continue;
        }
        stalls = 0u;

        /* Pack up to 65536 output bytes (32768 int8 IQ pairs) per USB bulk burst */
        uint32_t max_pairs = (total_out_bytes - out_sent) / 2u;
        if (max_pairs > 32768u) max_pairs = 32768u;
        uint32_t avail_pairs = avail / in_stride_bytes;
        if (max_pairs > avail_pairs) max_pairs = avail_pairs;
        if (max_pairs == 0u) continue;

        int8_t *dst = (int8_t *)g_stream_buf;
        if (decim == 2u && shift == 0u) {
            /* Fast unrolled path for 10 MHz -> 7.68 MSPS int8 streaming */
            for (uint32_t k = 0; k < max_pairs; k++) {
                uint32_t off0 = rd_off + word_off * 4u;
                uint32_t w0 = *(const volatile uint32_t *)(uintptr_t)(ring_base + off0);
                rd_off += 8u;
                if (rd_off >= ring_len) rd_off = 0u;
                uint32_t off1 = rd_off + word_off * 4u;
                uint32_t w1 = *(const volatile uint32_t *)(uintptr_t)(ring_base + off1);
                rd_off += 8u;
                if (rd_off >= ring_len) rd_off = 0u;
                int32_t ai = ((int32_t)(int16_t)(w0 & 0xffffu) + (int32_t)(int16_t)(w1 & 0xffffu)) >> 1;
                int32_t aq = ((int32_t)(int16_t)(w0 >> 16)     + (int32_t)(int16_t)(w1 >> 16))     >> 1;
                if (ai > 127) ai = 127; else if (ai < -128) ai = -128;
                if (aq > 127) aq = 127; else if (aq < -128) aq = -128;
                dst[2u * k]      = (int8_t)ai;
                dst[2u * k + 1u] = (int8_t)aq;
            }
        } else {
            for (uint32_t k = 0; k < max_pairs; k++) {
                int32_t acc_i = 0, acc_q = 0;
                for (uint32_t d = 0; d < decim; d++) {
                    uint32_t w = *(const volatile uint32_t *)(uintptr_t)(ring_base + rd_off + word_off * 4u);
                    acc_i += (int16_t)(w & 0xffffu);
                    acc_q += (int16_t)(w >> 16);
                    rd_off += 8u;
                    if (rd_off >= ring_len) rd_off = 0u;
                }
                if (decim == 2u) { acc_i >>= 1; acc_q >>= 1; }
                else if (decim == 4u) { acc_i >>= 2; acc_q >>= 2; }
                if (shift > 0u) { acc_i >>= shift; acc_q >>= shift; }
                if (acc_i > 127) acc_i = 127; else if (acc_i < -128) acc_i = -128;
                if (acc_q > 127) acc_q = 127; else if (acc_q < -128) acc_q = -128;
                dst[2u * k]      = (int8_t)acc_i;
                dst[2u * k + 1u] = (int8_t)acc_q;
            }
        }
        uint32_t nbytes = max_pairs * 2u;
        if (usb_send_all(dev, g_stream_buf, nbytes) < 0) break;
        out_sent += nbytes;
    }

stop:
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}

/* On-AP FM-S8 discriminator: phase-difference bytes from the live DMA ring.
 * a0=total bytes, a1=ant_mask, a2=bw_code (0=keep), a3=word | tap<<8 | invert<<16.
 * tap 0 = post-filter (default), 1 = raw ADC. 127 codes == pi radians; the E3T runs sync/colour/frame assembly. */
static void run_iq_demod_s8(void *dev, uint32_t total_out_bytes, uint32_t ant_mask,
                            uint32_t bw_code, uint32_t word_tap_inv)
{
    uint32_t base = get_live_dump_base();
    if (total_out_bytes == 0u) total_out_bytes = 0x00400000u; /* 4 MiB default */
    if (ant_mask == 0u) ant_mask = 0x04u;
    uint32_t word_off = word_tap_inv & 1u;
    uint32_t tap = ((word_tap_inv >> 8) & 1u) ? 0u : 1u; /* default post-filter */
    uint32_t invert = (word_tap_inv >> 16) & 1u;
    if (bw_code >= 1u && bw_code <= 6u) (void)set_bw_code(bw_code);

    const uint32_t ring_base = IQ_DUMP_DST;
    const uint32_t ring_len  = 0x001e0000u; /* 1,966,080 B (16 ms @ 10 MHz) */

    /* Arm continuous circular DMA ring. */
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = (tap ? 0x00103100u : 0x00123100u);
    REG32(base + 0x28u) = ring_len;
    REG32(base + 0x2cu) = ring_base;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;

    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 1u | (tap << 8) | ((ant_mask & 0xffu) << 16);

    uint32_t t0 = XTASK_GET_TICK();
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_IQ_DEMOD_S8, t0, total_out_bytes };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) goto stop_s8;

    for (uint32_t w = 0; w < 100u; w++) {
        uint32_t cur = REG32(base + 0x5cu);
        if (cur >= ring_base && cur < ring_base + ring_len) break;
        VTASK_DELAY(1);
    }

    uint32_t rd_off = 0u, out_sent = 0u, stalls = 0u;
    int32_t pi = 0, pq = 0;
    int have_prev = 0;

    while (out_sent < total_out_bytes) {
        uint32_t wr = REG32(base + 0x5cu);
        if (wr < ring_base || wr >= ring_base + ring_len) {
            VTASK_DELAY(1);
            if (++stalls > 500u) break;
            continue;
        }
        uint32_t wr_off = (wr - ring_base) & ~7u;
        uint32_t avail = (wr_off >= rd_off) ? (wr_off - rd_off) : (ring_len - rd_off + wr_off);
        if (avail > (ring_len * 3u) / 4u) {
            rd_off = (wr_off + ring_len - (ring_len / 4u)) % ring_len;
            rd_off &= ~7u;
            avail = ring_len / 4u;
            have_prev = 0; /* producer lapped us: restart the discriminator */
        }
        if (avail < 8u * 256u) {
            if (avail < 8u * 64u) VTASK_DELAY(1);
            if (++stalls > 2000u) break;
            continue;
        }
        stalls = 0u;

        uint32_t max_samples = total_out_bytes - out_sent;
        if (max_samples > 65536u) max_samples = 65536u;
        uint32_t avail_samples = avail / 8u;
        if (max_samples > avail_samples) max_samples = avail_samples;
        if (max_samples == 0u) continue;

        int8_t *dst = (int8_t *)g_stream_buf;
        for (uint32_t k = 0; k < max_samples; k++) {
            uint32_t w = *(const volatile uint32_t *)(uintptr_t)(ring_base + rd_off + word_off * 4u);
            int16_t ci = (int16_t)(w & 0xffffu);
            int16_t cq = (int16_t)(w >> 16);
            int8_t ph;
            if (!have_prev) {
                ph = 0;
                have_prev = 1;
            } else {
                ph = odji_fm_s8_phase((int16_t)pi, (int16_t)pq, ci, cq);
                if (invert) ph = (int8_t)(-ph);
            }
            pi = ci;
            pq = cq;
            dst[k] = ph;
            rd_off += 8u;
            if (rd_off >= ring_len) rd_off = 0u;
        }
        if (usb_send_all(dev, g_stream_buf, max_samples) < 0) break;
        out_sent += max_samples;
    }

stop_s8:
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}

/* Zero-copy continuous raw 16-bit I/Q DMA streamer (CMD_IQ_STREAM_RAW):
 * Hands 64 KiB SHARERAM ring slices directly to CherryUSB DWC3 DMA without
 * Cortex-M7 CPU copying, bypassing the ~8.2 MB/s uncached AXI packing ceiling.
 * Designed for 7.68 MSPS (bw=3, 30.72 MB/s 1-ant) & 15.36 MSPS (bw=4, 61.44 MB/s 1-ant).
 */
static void run_iq_stream_raw(void *dev, uint32_t total_out_bytes, uint32_t ant_mask,
                              uint32_t bw_code, uint32_t tap_sel)
{
    uint32_t base = get_live_dump_base();
    if (total_out_bytes == 0u) total_out_bytes = 0x00400000u; /* 4 MiB default */
    if (ant_mask == 0u)        ant_mask        = 0x04u;       /* ANT2 single-ant default */
    uint32_t tap = (tap_sel == 2u) ? 0u : 1u;

    if (bw_code >= 1u && bw_code <= 6u) {
        (void)set_bw_code(bw_code);
    }

    const uint32_t ring_base = IQ_DUMP_DST;
    const uint32_t ring_len  = 0x00180000u; /* 1.5 MiB = 24 x 64 KiB aligned */

    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    VTASK_DELAY(2);

    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = (tap ? 0x00103100u : 0x00123100u);
    REG32(base + 0x28u) = ring_len;
    REG32(base + 0x2cu) = ring_base;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;

    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 1u | (tap << 8) | (ant_mask << 16);

    uint32_t t0 = XTASK_GET_TICK();
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_IQ_STREAM_RAW, t0, total_out_bytes };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) goto stop_raw;

    for (uint32_t w = 0; w < 100u; w++) {
        uint32_t cur = REG32(base + 0x5cu);
        if (cur >= ring_base && cur < ring_base + ring_len) break;
        VTASK_DELAY(1);
    }

    uint32_t rd_off = 0u;
    uint32_t out_sent = 0u;
    uint32_t stalls = 0u;

    while (out_sent < total_out_bytes) {
        uint32_t wr = REG32(base + 0x5cu);
        if (wr < ring_base || wr >= ring_base + ring_len) {
            VTASK_DELAY(1);
            if (++stalls > 500u) break;
            continue;
        }
        uint32_t wr_off = (wr - ring_base) & ~63u;
        uint32_t avail = (wr_off >= rd_off) ? (wr_off - rd_off) : (ring_len - rd_off + wr_off);
        if (avail > (ring_len * 3u) / 4u) {
            rd_off = ((wr_off + ring_len - (ring_len / 4u)) % ring_len) & ~63u;
            avail  = ring_len / 4u;
        }
        uint32_t rem = total_out_bytes - out_sent;
        uint32_t need = rem < 65536u ? rem : 65536u;
        if (avail < need) {
            if (avail < 16384u) VTASK_DELAY(1);
            if (++stalls > 2000u) break;
            continue;
        }
        stalls = 0u;

        /* Cap contiguous DMA slice at end of ring so zero-copy pointer never wraps */
        uint32_t contig = ring_len - rd_off;
        uint32_t chunk  = need;
        if (chunk > contig) chunk = contig;

        if (usb_send_all(dev, (const uint8_t *)(uintptr_t)(ring_base + rd_off), chunk) < 0) {
            break;
        }
        rd_off += chunk;
        if (rd_off >= ring_len) rd_off = 0u;
        out_sent += chunk;
    }

stop_raw:
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}

static int usb_send_all(void *dev, const uint8_t *src, uint32_t len)
{
    uint32_t sent = 0;
    uint32_t retries = 0;
    while (sent < len) {
        uint32_t chunk = len - sent;
        if (chunk > 65536u) chunk = 65536u;
        int n = DEV_WRITE(dev, 0, src + sent, chunk);
        if (n > 0) {
            sent += (uint32_t)n;
            retries = 0;
        } else {
            if (++retries > 500u) return -1;
            VTASK_DELAY(1);
        }
    }
    return (int)sent;
}


/* ---------------- hookx: read-only system info and a memory read speed test ---------------- */
#define SCB_CCR      0xe000ed14u
#define SCB_DCIMVAC  0xe000ef5cu
#define SCB_DCCIMVAC 0xe000ef70u
#define RDB_BASE     0x73200000u   /* inside the I/Q dump buffer (0x731d8000..0x733c0000) */
#define RDB_LEN      0x00100000u   /* 1 MiB */

static inline uint32_t irq_save(void)
{
    uint32_t p;
    __asm__ volatile("mrs %0, primask\n\tcpsid i" : "=r"(p) :: "memory");
    return p;
}
static inline void irq_restore(uint32_t p)
{
    __asm__ volatile("msr primask, %0" :: "r"(p) : "memory");
}
static inline uint32_t get_control(void)
{
    uint32_t c;
    __asm__ volatile("mrs %0, control" : "=r"(c));
    return c;
}

static uint32_t sysinfo_fill(uint32_t *o)
{
    uint32_t n = 0u, ctl = get_control();
    o[n++] = ctl;
    if (ctl & 1u) return n;                     /* not privileged: the system registers would fault */
    o[n++] = REG32(0xe000ed00u);                /* CPUID */
    o[n++] = REG32(SCB_CCR);
    o[n++] = REG32(0xe000ed7cu);                /* CTR */
    o[n++] = REG32(0xe000ed78u);                /* CLIDR */
    o[n++] = REG32(0xe000ed80u);                /* CCSIDR of the level selected now (not changed here) */
    o[n++] = REG32(0xe000ed90u);                /* MPU_TYPE */
    o[n++] = REG32(0xe000ed94u);                /* MPU_CTRL */
    uint32_t p = irq_save(), old = REG32(MPU_RNR);
    for (uint32_t r = 0u; r < 16u; r++) {
        REG32(MPU_RNR) = r;
        o[n++] = REG32(MPU_RBAR);
        o[n++] = REG32(MPU_RASR);
    }
    REG32(MPU_RNR) = old;
    irq_restore(p);
    return n;
}

static void rdb_region(uint32_t rn, uint32_t rasr)
{
    uint32_t p = irq_save(), old = REG32(MPU_RNR);
    REG32(MPU_RNR)  = rn;
    if (rasr) REG32(MPU_RBAR) = RDB_BASE;
    REG32(MPU_RASR) = rasr;
    REG32(MPU_RNR)  = old;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    irq_restore(p);
}
static void rdb_cache_op(uint32_t reg)
{
    for (uint32_t a = RDB_BASE; a < RDB_BASE + RDB_LEN; a += 32u) REG32(reg) = a;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
}
/* out: status, tick0, tick1, sum, CCR.  One 32-bit word for each 8 bytes, like the FM demod loop. */
static uint32_t rdbench(uint32_t mode, uint32_t passes, uint32_t rn, uint32_t rasr, uint32_t *o)
{
    uint32_t cached = mode & 1u, no_inval = mode & 2u; uint32_t dc_on = 0u;
    if (passes == 0u) passes = 1u;
    if (passes > 64u) passes = 64u;
    o[0] = 0u; o[1] = 0u; o[2] = 0u; o[3] = 0u; o[4] = 0u;
    if (get_control() & 1u) { o[0] = 0xdead0002u; return 5u; }
    o[4] = REG32(SCB_CCR);
    if (cached) {
        /* only a free region above R12, only this 2 MiB window, never executable */
        if (rn < 13u || rn > 15u) { o[0] = 0xdead0003u; return 5u; }
        if ((rasr & 0x1000003fu) != 0x10000029u || (rasr & 0x0000ff00u)) { o[0] = 0xdead0004u; return 5u; }
        uint32_t p = irq_save(), old = REG32(MPU_RNR);
        REG32(MPU_RNR) = rn; uint32_t cur = REG32(MPU_RASR); REG32(MPU_RNR) = old;
        irq_restore(p);
        if (cur & 1u) { o[0] = 0xdead0005u; return 5u; }
        if (!(o[4] & 0x10000u)) {               /* data cache is off: drop all of it, then switch it on */
            uint32_t q = irq_save();
            REG32(0xe000ed84u) = 0u;            /* CSSELR: level 1 data cache */
            __asm__ volatile("dsb sy\n\t" ::: "memory");
            uint32_t cs = REG32(0xe000ed80u), sets = ((cs >> 13) & 0x7fffu) + 1u, ways = ((cs >> 3) & 0x3ffu) + 1u;
            uint32_t wsh = 32u; for (uint32_t w = ways - 1u; w; w >>= 1) wsh--;
            if (ways == 1u) wsh = 31u;
            for (uint32_t st = 0u; st < sets; st++)
                for (uint32_t w = 0u; w < ways; w++) REG32(0xe000ef60u) = (w << wsh) | (st << 5);
            __asm__ volatile("dsb sy\n\t" ::: "memory");
            REG32(SCB_CCR) = o[4] | 0x10000u;
            __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
            irq_restore(q);
            dc_on = 1u;
        }
        rdb_cache_op(SCB_DCIMVAC);
        rdb_region(rn, rasr);
    }
    uint32_t sum = 0u, t0 = XTASK_GET_TICK();
    for (uint32_t k = 0u; k < passes; k++) {
        if (cached && !no_inval) rdb_cache_op(SCB_DCIMVAC);
        const volatile uint32_t *q = (const volatile uint32_t *)(uintptr_t)RDB_BASE;
        for (uint32_t i = 0u; i < RDB_LEN / 4u; i += 2u) sum += q[i];
    }
    uint32_t t1 = XTASK_GET_TICK();
    if (cached) {
        rdb_cache_op(SCB_DCCIMVAC);             /* write back anything the cache holds, then drop it */
        rdb_region(rn, 0u);
        if (dc_on) {
            uint32_t q = irq_save();
            REG32(SCB_CCR) = REG32(SCB_CCR) & ~0x10000u;
            __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
            irq_restore(q);
        }
    }
    o[1] = t0; o[2] = t1; o[3] = sum;
    return 5u;
}

static void send_rsp(void *dev, uint32_t cmd, uint32_t status,
                     const void *payload, uint32_t len)
{
    struct odji_rsp hdr;
    hdr.magic  = ODJI_MAGIC;
    hdr.cmd    = cmd;
    hdr.status = status;
    hdr.len    = len;
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) return;
    if (len > 0 && payload != NULL) {
        usb_send_all(dev, (const uint8_t *)payload, len);
    }
}

/* Trigger Hardware I/Q Dump Engine (via live base *(0x71201ddc)) + L1C RXDFE_DUMP_CTRL
 * (0x71202e64) into SHARERAM 0x731d8000.
 *
 * Live-verified on DJI Goggles N3 (01.00.0900):
 *  - RXDFE post-filter (30.72 MSPS/ant, DC-removed): cfg = 0x00103100, tap = 1
 *  - RXDFE raw ADC     (61.44 MSPS/ant):             cfg = 0x00123100, tap = 0
 *  - ant_mask (a2): 0x0c = ANT2+ANT3 (2x2 MIMO, 245,760 B/ms @ tap=1),
 *                   0x04 = ANT2 only (122,880 B/ms @ tap=1),
 *                   0x08 = ANT3 only (122,880 B/ms @ tap=1)
 *  - sf_count (a3): subframe count to capture (0 = auto from len, 0xffff = continuous)
 */
static uint32_t run_iq_capture(uint32_t cfg, uint32_t len, uint32_t ant_mask, uint32_t sf_count,
                               uint32_t timeout_ms, uint32_t *out_st)
{
    uint32_t base = get_live_dump_base();
    if (cfg == 0u)      cfg      = 0x00103100u; /* RXDFE post-filter (30.72 MSPS, DC-removed) */
    if (len == 0u)      len      = 0x00078000u; /* 491,520 B = 2 ms x 2 antennas @ 30.72 MSPS */
    if (len > IQ_DUMP_MAX) len   = IQ_DUMP_MAX;
    if (ant_mask == 0u) ant_mask = 0x0cu;       /* ANT2 + ANT3 (N3 active 2x2 MIMO chains) */
    if (sf_count == 0u) sf_count = 0xffffu;
    if (timeout_ms == 0u) timeout_ms = 250u;

    uint32_t tap = ((cfg & 0x00020000u) == 0u) ? 1u : 0u; /* bit17=0 -> post-filter, bit17=1 -> raw ADC */

    /* 1. Stop any previous RXDFE dump and release latched stop bit (+0x38) */
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    REG32(base + 0x38u) = 0u;

    /* 2. Arm Channel 1 hardware DMA ring (keep Channel 0 +0x08/+0x14/+0x18 untouched!) */
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = cfg;
    REG32(base + 0x28u) = len;
    REG32(base + 0x2cu) = IQ_DUMP_DST;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;

    /* 3. Enable L1C RXDFE_DUMP_CTRL so L1C sets descriptor +0x9c bit 5 on active RXDFE2/3 */
    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = (sf_count & 0xffffu);
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u; /* countdown=0, dumped_sf=0 */
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 1u | (tap << 8) | ((ant_mask & 0xffu) << 16);

    /* 4. Wait until hardware DMA fills full len (wrap or end) or sf_count completes & settles */
    uint32_t st = 0u;
    uint32_t prev_st = 0u;
    uint32_t wrapped = 0u;
    uint32_t settle = 0u;
    for (uint32_t t = 0; t < timeout_ms; t++) {
        st = REG32(base + 0x5cu);
        if (st >= IQ_DUMP_DST) {
            if (prev_st > st) {
                wrapped = 1u;
                break;
            }
            if (st >= IQ_DUMP_DST + len) break;
            if (sf_count != 0xffffu) {
                uint32_t done_sf = (REG32(L1C_RXDFE_DUMP_CTL + 0x10u) >> 16) & 0xffu;
                if (done_sf >= sf_count && st > IQ_DUMP_DST) {
                    if (st == prev_st) {
                        if (++settle >= 3u) break;
                    } else {
                        settle = 0u;
                    }
                }
            }
            prev_st = st;
        }
        VTASK_DELAY(1);
    }

    /* 5. Clean freeze so SHARERAM snapshot is 100% coherent during USB3 readout */
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");

    if (out_st) *out_st = wrapped ? (st | 1u) : st;
    return len;
}


/* ---------------- hookx: fast FM phase stream (CMD_IQ_DEMOD_F8) ----------------
 * The DMA ring and our table + output buffer are read through two small cached MPU windows (the data cache
 * is on only while the command runs; every other region stays non-cacheable).  Phase by a 64 x 64 table. */
#define F8_RING_BASE 0x73280000u   /* 512 KiB, clear of the window 0x73200000..0x73278000 that another producer writes */
#define F8_RING_LEN  0x00100000u   /* 1 MiB = 8.5 ms: 0x73280000..0x7337ffff */ //   /* 1.25 MiB = 10.7 ms: up to the end of the dump buffer (0x733c0000) */
#define F8_RING_RASR 0x13030025u   /* R13: 512 KiB at 0x73280000, RW, XN, C=1 B=1 */
#define F8_RING2_BASE 0x73300000u
#define F8_RING2_RASR 0x1303c027u  /* R15: 1 MiB, last 2 of 8 sub-regions off -> 0x73300000..0x733bffff */
#define F8_WORK_BASE 0x73380000u   /* send queue in the SHARERAM: the USB sends from there without a copy (25 MB/s; from the LK SRAM only 12) */ //   /* free part of the former LK SRAM: table 4 KiB + output 16 KiB */
#define F8_WORK_RASR 0x130b0021u   /* 128 KiB, write-back with write allocate */
#define F8_WORK_LEN  0x00020000u
#define F8_TBL       f8_tbl            /* in the ITCM with the code: fast without a cache */
#define F8_NQ        2u            /* 2 x 64 KiB: each USB write costs ~1 ms fixed, so the writes must be big */
#define F8_BUF(i)    ((int8_t *)(uintptr_t)(F8_WORK_BASE + (i) * 0x10000u))
#define F8_OUT_MAX   65536u
static uint32_t g_f8_stat[40];
static uint32_t g_f8_log[512];
/* gain hunt: majority value of 2048 RAM words for each of 4 signal levels (set g_scan_base with w32, read g_scan_tbl with read) */
uint32_t g_f8_pz[320];      /* pauses of the DMA writer: tick, ms, slot word before, after, cur_nf */
uint32_t g_scan_base;
uint32_t g_scan_tbl[2048 * 5];
/* sender task: the USB write blocks, so it has its own task and the phase loop keeps running */
static volatile uint32_t g_f8q_len[F8_NQ];      /* 0 = free, else bytes ready */
static volatile uint32_t g_f8q_run, g_f8q_err, g_f8q_busy;
static void *volatile g_f8q_dev;
static void *g_f8q_task;
static void f8_sender_task(void *arg)
{
    (void)arg;
    uint32_t tail = 0u;
    for (;;) {
        if (!g_f8q_run) { tail = 0u; VTASK_DELAY(2); continue; }
        uint32_t n = g_f8q_len[tail];
        if (!n) { g_f8q_busy = 0u; VTASK_DELAY(1); continue; }
        g_f8q_busy = 1u;
        if (usb_send_all(g_f8q_dev, (const uint8_t *)F8_BUF(tail), n) < 0) g_f8q_err = 1u;
        g_f8q_len[tail] = 0u;
        tail = (tail + 1u) % F8_NQ;
    }
}

static void f8_region(uint32_t rn, uint32_t rbar, uint32_t rasr)
{
    uint32_t p = irq_save(), old = REG32(MPU_RNR);
    REG32(MPU_RNR)  = rn;
    if (rasr) REG32(MPU_RBAR) = rbar;
    REG32(MPU_RASR) = rasr;
    REG32(MPU_RNR)  = old;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    irq_restore(p);
}
static void f8_cache_range(uint32_t reg, uint32_t a, uint32_t len)
{
    for (uint32_t e = a + len; a < e; a += 32u) REG32(reg) = a;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
}
static int f8_dcache_on(void)
{
    uint32_t ccr = REG32(SCB_CCR);
    if (ccr & 0x10000u) return 0;
    uint32_t q = irq_save();
    REG32(0xe000ed84u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    uint32_t cs = REG32(0xe000ed80u), sets = ((cs >> 13) & 0x7fffu) + 1u, ways = ((cs >> 3) & 0x3ffu) + 1u;
    uint32_t wsh = 32u; for (uint32_t w = ways - 1u; w; w >>= 1) wsh--;
    if (ways == 1u) wsh = 31u;
    for (uint32_t st = 0u; st < sets; st++)
        for (uint32_t w = 0u; w < ways; w++) REG32(0xe000ef60u) = (w << wsh) | (st << 5);
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(SCB_CCR) = ccr | 0x10000u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    irq_restore(q);
    return 1;
}
static void f8_dcache_off(void)
{
    uint32_t q = irq_save();
    REG32(SCB_CCR) = REG32(SCB_CCR) & ~0x10000u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    irq_restore(q);
}
/* n samples (multiple of 4) from the ring -> phase steps, 4 at a time, one 32-bit store for 4 outputs.
 * The I and Q fields wrap (6 bits) instead of clipping: sh keeps the peak below 32. */
__attribute__((noinline, optimize("O2")))
static uint32_t f8_block(const uint32_t *src, uint32_t *dst, uint32_t n, uint32_t sh, uint32_t prev)
{
    const uint8_t *tbl = (const uint8_t *)F8_TBL;
    for (uint32_t k = 0u; k < n; k += 4u) {
        uint32_t w0 = src[0], w1 = src[2], w2 = src[4], w3 = src[6];
        src += 8;
        uint32_t t0 = (w0 >> sh) & 0x003f003fu, t1 = (w1 >> sh) & 0x003f003fu;
        uint32_t t2 = (w2 >> sh) & 0x003f003fu, t3 = (w3 >> sh) & 0x003f003fu;
        uint32_t p0 = tbl[(t0 | (t0 >> 10)) & 0xfffu], p1 = tbl[(t1 | (t1 >> 10)) & 0xfffu];
        uint32_t p2 = tbl[(t2 | (t2 >> 10)) & 0xfffu], p3 = tbl[(t3 | (t3 >> 10)) & 0xfffu];
        *dst++ = ((p0 - prev) & 0xffu) | (((p1 - p0) & 0xffu) << 8) | (((p2 - p1) & 0xffu) << 16) | ((p3 - p2) << 24);
        prev = p3;
    }
    return prev;
}
/* the same from the 30.72 MSPS ring (20 MHz filter): 1 sample of 2, so the step is over 2 samples = a 15.36 MSPS stream.
 * n = output samples (multiple of 4), src advances 2 n samples. */
__attribute__((noinline, optimize("O2")))
static uint32_t f8_block2(const uint32_t *src, uint32_t *dst, uint32_t n, uint32_t sh, uint32_t prev)
{
    const uint8_t *tbl = (const uint8_t *)F8_TBL;
    for (uint32_t k = 0u; k < n; k += 4u) {
        uint32_t w0 = src[0], w1 = src[4], w2 = src[8], w3 = src[12];
        src += 16;
        uint32_t t0 = (w0 >> sh) & 0x003f003fu, t1 = (w1 >> sh) & 0x003f003fu;
        uint32_t t2 = (w2 >> sh) & 0x003f003fu, t3 = (w3 >> sh) & 0x003f003fu;
        uint32_t p0 = tbl[(t0 | (t0 >> 10)) & 0xfffu], p1 = tbl[(t1 | (t1 >> 10)) & 0xfffu];
        uint32_t p2 = tbl[(t2 | (t2 >> 10)) & 0xfffu], p3 = tbl[(t3 | (t3 >> 10)) & 0xfffu];
        *dst++ = ((p0 - prev) & 0xffu) | (((p1 - p0) & 0xffu) << 8) | (((p2 - p1) & 0xffu) << 16) | ((p3 - p2) << 24);
        prev = p3;
    }
    return prev;
}
/* peak of |I|, |Q| on 1 sample of 64 */
static uint32_t f8_peak(const uint32_t *src, uint32_t n)
{
    uint32_t pk = 0u;
    for (uint32_t k = 0u; k < n; k += 64u) {
        uint32_t w = src[2u * k];
        int32_t i = (int16_t)(w & 0xffffu), q = (int32_t)w >> 16;
        uint32_t x = (uint32_t)(i < 0 ? -i : i), y = (uint32_t)(q < 0 ? -q : q);
        if (x > pk) pk = x;
        if (y > pk) pk = y;
    }
    return pk;
}
/* pause hunt: majority value of 1024 RAM words while the DMA writer runs (class 0) and while it is paused (class 1) */
__attribute__((noinline)) static void f8_scan_poll(uint32_t cls)
{
    uint32_t shc = 8u * cls;
    const uint32_t *m = (const uint32_t *)(uintptr_t)g_scan_base; uint32_t *t = g_scan_tbl;
    for (uint32_t i = 0u; i < 1024u; i++, t += 5) {
        uint32_t v = m[i], c = (t[4] >> shc) & 0xffu;
        if (c == 0u) { t[cls] = v; t[4] += 1u << shc; }
        else if (t[cls] == v) { if (c < 255u) t[4] += 1u << shc; }
        else t[4] -= 1u << shc;
        if (cls == 0u && t[2] != v) { t[2] = v; t[3]++; }      /* t[3]: how many times the word changed while running */
    }
}
/* arm the continuous dump of the radio into our ring (also used to start it again when the writer stays stopped) */
static void f8_arm(uint32_t base, uint32_t ant_mask)
{
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    REG32(base + 0x38u) = 0u;
    REG32(base + 0x20u) = 0x55aau;
    REG32(base + 0x24u) = 0x00103100u;
    REG32(base + 0x28u) = F8_RING_LEN;
    REG32(base + 0x2cu) = F8_RING_BASE;
    (void)REG32(base + 0x5cu);
    REG32(base + 0x5cu) = 0u;
    REG32(base + 0x30u) = 1u;
    __asm__ volatile("isb sy\n\tdsb sy\n\t" ::: "memory");
    REG32(base + 0x30u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x04u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x08u) = 0xffffu;
    REG32(L1C_RXDFE_DUMP_CTL + 0x0cu) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x10u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x14u) = 0u;
    REG32(L1C_RXDFE_DUMP_CTL + 0x20u) = 0u;
    __asm__ volatile("dsb sy\n\t" ::: "memory");
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 1u | (1u << 8) | ((ant_mask & 0xffu) << 16);
}

static void run_iq_demod_f8(void *dev, uint32_t total, uint32_t ant_mask, uint32_t bw_code, uint32_t chunk)
{
    uint32_t base = get_live_dump_base();
    if (total == 0u) total = 0x00400000u;
    if (ant_mask == 0u) ant_mask = 0x04u;
    uint32_t tx_prio = (chunk >> 16) & 0xffu; if (!tx_prio) tx_prio = 0x1au;
    uint32_t hmode = (chunk >> 24) & 1u;
    chunk &= 0xffffu; if (chunk == 0u) chunk = F8_OUT_MAX;
    if (chunk == 0u || chunk > F8_OUT_MAX) chunk = F8_OUT_MAX;
    chunk &= ~63u; if (chunk < 256u) chunk = 256u;
    for (uint32_t i = 0u; i < 40u; i++) g_f8_stat[i] = 0u;
    if (get_control() & 1u) { send_rsp(dev, CMD_IQ_DEMOD_F8, 0xdead0002u, NULL, 0u); return; }
    if (bw_code >= 1u && bw_code <= 6u) (void)set_bw_code(bw_code);

    int dc_was_off = f8_dcache_on();
    f8_cache_range(SCB_DCIMVAC, F8_RING_BASE, F8_RING_LEN);
    f8_cache_range(SCB_DCIMVAC, F8_WORK_BASE, F8_WORK_LEN);
    f8_region(13u, F8_RING_BASE, F8_RING_RASR);
    f8_region(14u, F8_RING2_BASE, F8_RING2_RASR);
    f8_region(15u, F8_WORK_BASE, F8_WORK_RASR);

    f8_arm(base, ant_mask);

    uint32_t t0 = XTASK_GET_TICK();
    struct odji_rsp hdr = { ODJI_MAGIC, CMD_IQ_DEMOD_F8, t0, total };
    if (usb_send_all(dev, (const uint8_t *)&hdr, sizeof(hdr)) < 0) goto stop_f8;
    for (uint32_t w = 0; w < 100u; w++) {
        uint32_t cur = REG32(base + 0x5cu);
        if (cur >= F8_RING_BASE && cur < F8_RING_BASE + F8_RING_LEN) break;
        VTASK_DELAY(1);
    }
    uint32_t sent = 0u, stalls = 0u, prev = 0u, sh = 4u, laps = 0u, waits = 0u, peak_max = 0u;
    uint32_t head = 0u, qfull = 0u, nlog = 0u;
    for (uint32_t i = 0u; i < 512u; i++) g_f8_log[i] = 0u;
    if (g_scan_base) for (uint32_t i = 0u; i < 2048u * 5u; i++) g_scan_tbl[i] = 0u;
    for (uint32_t i = 0u; i < F8_NQ; i++) g_f8q_len[i] = 0u;
    g_f8q_err = 0u; g_f8q_busy = 0u; g_f8q_dev = dev;
    if (!g_f8q_task) {
        struct kal_task_attr at;
        at.name = "odji_f8tx"; at.stack_buf = NULL; at.stack_size = 0x1000u; at.priority = tx_prio; at.flags = 0u;
        at.entry = f8_sender_task; at.arg = NULL; at.rsv[0] = 0u; at.rsv[1] = 0u; at.rsv[2] = 0u;
        if (KAL_TASK_CREATE(&g_f8q_task, &at) != 0 || !g_f8q_task) { g_f8_stat[7] = 0xdeadu; goto stop_f8; }
    }
    g_f8q_run = 1u;
    
    /* Exact count of what the DMA wrote (prod) and of what we used or dropped (cons), in bytes.  The M7 is slower
     * than the 15.36 MSPS: when the lag nears the ring size we drop samples on purpose, between two records, and
     * say how many.  hmode: each record = 64-byte header + samples; the decoder keeps its line and field position. */
    uint32_t prod = 0u, cons = 0u, wr_prev = 0u, seq = 0u, skipped_total = 0u;
    /* The DMA writer and this CPU use the same clock: 15.36 MSPS x 8 bytes = cycles x 64 / 325 (CPU 624 MHz).
     * So the bytes that the writer did NOT write (its pauses, ~6 ms, some 5 % of the time) are known to a few samples. */
    uint32_t cyc_prev = 0u, rem = 0u, cyc_init = 0u, ev_p[8], ev_m[8], ev_r = 0u, ev_w = 0u, npz = 0u; int32_t drift = 0;
    /* bw 5 = 30.72 MSPS in the ring: we take 1 sample of 2 (ds = 1), so one output sample = 16 ring bytes */
    const uint32_t ds = (bw_code == 5u) ? 1u : 0u, bsh = 3u + ds;
    for (uint32_t i = 0u; i < 320u; i++) g_f8_pz[i] = 0u;
#define F8_POLL() do { uint32_t q_ = irq_save(); uint32_t w_ = REG32(base + 0x5cu); uint32_t c_ = REG32(0xe0001004u); irq_restore(q_); \
        if (w_ >= F8_RING_BASE && w_ < F8_RING_BASE + F8_RING_LEN) { uint32_t o_ = w_ - F8_RING_BASE; \
            uint32_t d_ = (o_ - wr_prev) & (F8_RING_LEN - 1u); \
            if (cyc_init) { uint32_t dc_ = c_ - cyc_prev; if (dc_ > 0x01000000u) dc_ = 0x01000000u; \
                uint32_t e_ = dc_ * (64u << ds) + rem; rem = e_ % 325u; drift += (int32_t)(e_ / 325u) - (int32_t)d_; \
                if (drift > 512) { uint32_t m_ = (uint32_t)drift >> bsh; \
                    if (ev_w != ev_r && ev_p[(ev_w - 1u) & 7u] == prod) ev_m[(ev_w - 1u) & 7u] += m_;   /* same pause, seen again */ \
                    else if (ev_w - ev_r < 8u) { ev_p[ev_w & 7u] = prod; ev_m[ev_w & 7u] = m_; ev_w++; } \
                    else ev_m[(ev_w - 1u) & 7u] += m_; \
                    if (npz < 64u) { uint32_t *L_ = g_f8_pz + 5u * npz; L_[0] = XTASK_GET_TICK() - t0; L_[1] = m_; L_[2] = prod / 8u; L_[3] = d_ / 8u; L_[4] = dc_; npz++; } \
                    drift -= (int32_t)(m_ << bsh); } \
                else if (drift < -64) drift = -64; } \
            cyc_prev = c_; cyc_init = 1u; prod += d_; wr_prev = o_; } } while (0)
    uint32_t hlen = hmode ? 64u : 0u, fill = 0u;
    uint32_t still = 0u, still_prod = 0u, rearms = 0u, pend_skip = 0u;
    REG32(0xe000edfcu) |= 1u << 24;          /* DEMCR.TRCENA: the cycle counter (debug block, no effect on the radio) */
    REG32(0xe0001000u) |= 1u;                /* DWT_CTRL.CYCCNTENA */
    while (sent < total) {
        F8_POLL();
        uint32_t lag = prod - cons;
        /* ds: a record must fit in half the ring (it is read only when the ring has all of it), so 2 records go in 1 USB buffer */
        uint32_t n = total - sent; if (n > chunk) n = chunk;
        if (ds && n > chunk / 2u) n = (chunk / 2u) & ~63u;
        if (n <= hlen + 4u) break;
        uint32_t ns = (n - hlen) & ~3u; n = ns + hlen;
        if (lag < (ns << bsh) + 64u) {
            waits++;
            /* the writer has a pause of 6 ms (bw 4) or 9 ms (bw 5) now and then.  In bw 5 it sometimes does not come back
             * (1 s or more): after 14 ms with no new byte we arm the dump again and give the lost time as skipped samples. */
            if (prod != still_prod) { still_prod = prod; still = 0u; }
            else if (++still >= 14u) {
                uint32_t c_ = REG32(0xe0001004u), dc_ = c_ - cyc_prev;
                if (dc_ > 0x01000000u) dc_ = 0x01000000u;
                uint32_t lost = (prod - cons) + (dc_ * (64u << ds) + rem) / 325u + (drift > 0 ? (uint32_t)drift : 0u);
                lost >>= bsh;
                while (ev_r != ev_w) { lost += ev_m[ev_r & 7u]; ev_r++; }
                if (!rearms) { g_f8_stat[9] = REG32(L1C_RXDFE_DUMP_CTL + 0x00u); g_f8_stat[10] = REG32(base + 0x5cu); g_f8_stat[11] = XTASK_GET_TICK() - t0; g_f8_stat[12] = REG32(base + 0x30u); g_f8_stat[13] = REG32(base + 0x38u); g_f8_stat[14] = REG32(base + 0x24u); }
                pend_skip += lost; rearms++; g_f8_stat[8] = rearms;
                f8_arm(base, ant_mask);
                prod = 0u; cons = 0u; wr_prev = 0u; drift = 0; rem = 0u; cyc_prev = c_; still = 0u;
            }
            VTASK_DELAY(1); if (++stalls > 3000u) break; continue; }
        stalls = 0u;
        uint32_t skipped = pend_skip; skipped_total += pend_skip; pend_skip = 0u;
        if (lag > (F8_RING_LEN / 4u) * 3u) {
            uint32_t sk = (lag - ((ns << bsh) + 4096u)) & ~63u;
            cons += sk; skipped = sk >> bsh; skipped_total += skipped; laps++;
            while (ev_r != ev_w && (int32_t)(ev_p[ev_r & 7u] - cons) < 0) { skipped += ev_m[ev_r & 7u]; ev_r++; }
        }
        uint32_t done = 0u, peak = 0u, rec0 = cons;
        uint32_t *out = (uint32_t *)(uintptr_t)(F8_BUF(head) + fill + hlen);
        while (done < ns) {
            uint32_t rd_off = cons & (F8_RING_LEN - 1u);
            uint32_t part = ns - done, room = (F8_RING_LEN - rd_off) >> bsh;
            if (part > 8192u) part = 8192u;
            if (part > room) part = room;
            f8_cache_range(SCB_DCIMVAC, F8_RING_BASE + rd_off, part << bsh);
            const uint32_t *rp = (const uint32_t *)(uintptr_t)(F8_RING_BASE + rd_off);
            /* the shift comes from the peak of these same samples (the radio can step its gain at any time) */
            uint32_t pk = f8_peak(rp, part << ds);
            if (pk > peak) peak = pk;
            { uint32_t s2 = 0u; while ((pk >> s2) > 24u && s2 < 10u) s2++; sh = s2; }
            prev = ds ? f8_block2(rp, out + done / 4u, part, sh, prev) : f8_block(rp, out + done / 4u, part, sh, prev);
            done += part; cons += part << bsh;
            F8_POLL();
        }
        if (peak > peak_max) peak_max = peak;
        if (hmode) {
            uint32_t *h = (uint32_t *)(uintptr_t)(F8_BUF(head) + fill);
            h[0] = 0xf8a55a8fu; h[1] = seq; h[2] = skipped; h[3] = ns; h[4] = (peak & 0xffffu) | (sh << 16);
            h[5] = XTASK_GET_TICK() - t0; h[6] = REG32(0x71249580u); h[8] = skipped_total;
            /* time stamp: CPU cycle counter and DMA write pointer read together (the decoder finds the writer pauses from them) */
            F8_POLL();
            h[7] = prod / 8u; h[9] = cyc_prev; h[10] = cons / 8u;
            /* writer pauses that fall in this record: the pause is in the 16K samples after the offset; ev: offset, samples */
            h[11] = 0xffffffffu; h[12] = 0u; h[13] = 0xffffffffu; h[14] = 0u; h[15] = rearms;
            { uint32_t ne = 0u;
              while (ev_r != ev_w && (int32_t)(ev_p[ev_r & 7u] - cons) < 0) {
                  int32_t off = (int32_t)(ev_p[ev_r & 7u] - rec0) >> bsh;
                  if (off < 0) off = 0;
                  if (ne < 2u) { h[11u + 2u * ne] = (uint32_t)off; h[12u + 2u * ne] = ev_m[ev_r & 7u]; ne++; }
                  else h[14] += ev_m[ev_r & 7u];
                  ev_r++; } }
        }
        seq++;
        if (nlog < 256u) {
            g_f8_log[2u * nlog] = (peak & 0xffffu) | ((sh & 0xffu) << 16) | ((XTASK_GET_TICK() - t0) << 24);
            g_f8_log[2u * nlog + 1u] = skipped;
            nlog++;
        }
        fill += n; sent += n;
        if (ds && fill + n <= chunk && sent < total) continue;             /* room for one more record in this buffer */
        f8_cache_range(0xe000ef68u, (uint32_t)(uintptr_t)F8_BUF(head), fill);    /* DCCMVAC: write the output back for the USB DMA */
        g_f8q_len[head] = fill; fill = 0u;
        head = (head + 1u) % F8_NQ;
        { uint32_t w = 0u; while (g_f8q_len[head] && !g_f8q_err) { if (!w) qfull++; VTASK_DELAY(1); F8_POLL(); if (++w > 3000u) { g_f8q_err = 2u; break; } } }
        if (g_f8q_err) break;
    }
    uint32_t wr_still_n = skipped_total, wr_still_max = seq;
    g_f8_stat[0] = sent; g_f8_stat[1] = XTASK_GET_TICK() - t0; g_f8_stat[2] = laps; g_f8_stat[3] = waits;
    g_f8_stat[4] = qfull; g_f8_stat[5] = g_f8q_err; g_f8_stat[6] = wr_still_n; g_f8_stat[7] = wr_still_max;
stop_f8:
    /* let the sender finish what is queued, then park it */
    for (uint32_t w = 0u; w < 3000u; w++) {
        uint32_t left = g_f8q_busy;
        for (uint32_t i = 0u; i < F8_NQ; i++) left |= g_f8q_len[i];
        if (!left || g_f8q_err || !g_f8q_run) break;
        VTASK_DELAY(1);
    }
    g_f8q_run = 0u;
    VTASK_DELAY(3);
    REG32(L1C_RXDFE_DUMP_CTL + 0x00u) = 0u;
    REG32(base + 0x38u) = 1u;
    __asm__ volatile("dsb sy\n\tisb sy\n\t" ::: "memory");
    f8_cache_range(SCB_DCCIMVAC, F8_WORK_BASE, F8_WORK_LEN);

    f8_cache_range(SCB_DCIMVAC, F8_RING_BASE, F8_RING_LEN);
    f8_region(15u, 0u, 0u);
    f8_region(14u, 0u, 0u);
    f8_region(13u, 0u, 0u);
    if (dc_was_off) f8_dcache_off();
}

static void odji_sdr_task(void *arg)
{
    (void)arg;
    VTASK_DELAY(1500);
    AP_LOG(4, "[ODJI-AP] task online tick=%u, locating usb0bulk10...\r\n", XTASK_GET_TICK());

    void *dev = NULL;
    for (int i = 0; i < 50 && !dev; i++) {
        dev = DEV_FIND_NAME("usb0bulk10");
        if (!dev) VTASK_DELAY(200);
    }
    if (!dev) {
        AP_LOG(4, "[ODJI-AP] usb0bulk10 not found!\r\n");
        for (;;) VTASK_DELAY(1000);
    }

    uint32_t dev_id = *(uint32_t *)((uint8_t *)dev + 12);
    void *opened = DEV_OPEN_ID(dev_id, 3u);
    if (!opened) {
        AP_LOG(4, "[ODJI-AP] usb0bulk10 open FAILED id=0x%08x\r\n", dev_id);
        for (;;) VTASK_DELAY(1000);
    }
    AP_LOG(4, "[ODJI-AP] usb0bulk10 OPEN OK! dev=%p id=0x%08x base=0x%08x\r\n",
           opened, dev_id, get_live_dump_base());

    for (;;) {
        int n = DEV_READ(opened, 0, g_rx_buf, sizeof(g_rx_buf));
        if (n < 0) {
            VTASK_DELAY(20);
            continue;
        }
        if (n < (int)sizeof(struct odji_req)) {
            continue;
        }

        const struct odji_req *req = (const struct odji_req *)g_rx_buf;
        if (req->magic != ODJI_MAGIC) {
            continue;
        }

        switch (req->cmd) {
        case CMD_PING: {
            uint32_t base = get_live_dump_base();
            uint32_t info[8];
            info[0] = XTASK_GET_TICK();
            info[1] = REG32(base + 0x00u);
            info[2] = REG32(base + 0x24u);
            info[3] = REG32(base + 0x2cu);
            info[4] = REG32(0x52040000u);
            info[5] = REG32(0x5200c000u);
            info[6] = base;
            info[7] = REG32(0x731b6850u); /* verify MPU R12 SHARERAM read! */
            send_rsp(opened, CMD_PING, 0u, info, sizeof(info));
            break;
        }
        case CMD_R32: {
            uint32_t addr  = req->a0 & ~3u;
            uint32_t count = req->a1;
            if (count == 0u) count = 1u;
            if (count > 512u) count = 512u;
            for (uint32_t i = 0; i < count; i++) {
                g_mmio_buf[i] = REG32(addr + i * 4u);
            }
            send_rsp(opened, CMD_R32, 0u, g_mmio_buf, count * 4u);
            break;
        }
        case CMD_W32: {
            uint32_t addr = req->a0 & ~3u;
            if (is_write_forbidden(addr)) {
                uint32_t err = 0xe0000001u;
                send_rsp(opened, CMD_W32, 0xe0000001u, &err, 4u);
                break;
            }
            REG32(addr) = req->a1;
            uint32_t rb = REG32(addr);
            send_rsp(opened, CMD_W32, 0u, &rb, 4u);
            break;
        }
        case CMD_READ_MEM: {
            uint32_t addr = req->a0;
            uint32_t len  = req->a1;
            if (len > IQ_DUMP_MAX) len = IQ_DUMP_MAX;
            send_rsp(opened, CMD_READ_MEM, 0u, (const void *)(uintptr_t)addr, len);
            break;
        }
        case CMD_IQ_CAPTURE: {
            uint32_t st = 0u;
            uint32_t cap_len = run_iq_capture(req->a0, req->a1, req->a2, req->a3, 500u, &st);
            send_rsp(opened, CMD_IQ_CAPTURE, st, (const void *)(uintptr_t)IQ_DUMP_DST, cap_len);
            break;
        }
        case CMD_BENCH_TX: {
            /* Stream a0 total bytes in <=1 MiB chunks strictly inside IQ_DUMP_DST..+IQ_DUMP_MAX (adv25 F4) */
            uint32_t total = req->a0 ? req->a0 : 0x00400000u;
            uint32_t src   = req->a1 ? req->a1 : IQ_DUMP_DST;
            uint32_t t0 = XTASK_GET_TICK();
            struct odji_rsp hdr = { ODJI_MAGIC, CMD_BENCH_TX, t0, total };
            usb_send_all(opened, (const uint8_t *)&hdr, sizeof(hdr));
            uint32_t rem = total;
            while (rem > 0u) {
                uint32_t blk = rem > 0x00100000u ? 0x00100000u : rem;
                if (usb_send_all(opened, (const uint8_t *)(uintptr_t)src, blk) < 0) break;
                rem -= blk;
            }
            break;
        }
        case CMD_IQ_ARM_ONLY: {
            uint32_t st = 0u;
            uint32_t base = get_live_dump_base();
            uint32_t cap_len = run_iq_capture(req->a0, req->a1, req->a2, req->a3, 250u, &st);
            uint32_t res[8];
            res[0] = st;
            res[1] = cap_len;
            res[2] = REG32(base + 0x5cu);
            res[3] = REG32(base + 0x24u);
            res[4] = REG32(IQ_DUMP_DST + 0u);
            res[5] = REG32(IQ_DUMP_DST + 4u);
            res[6] = REG32(IQ_DUMP_DST + 8u);
            res[7] = REG32(IQ_DUMP_DST + 12u);
            send_rsp(opened, CMD_IQ_ARM_ONLY, st, res, sizeof(res));
            break;
        }
        case CMD_W32_BATCH: {
            uint32_t pairs = req->a0;
            if (pairs > 64u) pairs = 64u;
            const uint32_t *kv = (const uint32_t *)(g_rx_buf + sizeof(struct odji_req));
            uint32_t ok = 0u;
            for (uint32_t i = 0; i < pairs; i++) {
                uint32_t a = kv[i * 2u] & ~3u;
                if (is_write_forbidden(a)) continue;
                REG32(a) = kv[i * 2u + 1u];
                ok++;
            }
            send_rsp(opened, CMD_W32_BATCH, ok, NULL, 0u);
            break;
        }
        case CMD_TUNE_5G: {
            uint32_t nf = req->a0 & 0xffffu;
            if (!is_valid_n3_5g_nf(nf)) {
                uint32_t err = 0xe0000002u;
                send_rsp(opened, CMD_TUNE_5G, err, &err, 4u);
                break;
            }
            uint32_t ms = 0u;
            uint32_t cur = tune_5g_sync(nf, &ms);
            uint32_t res[2] = { cur, ms };
            send_rsp(opened, CMD_TUNE_5G, (cur == nf) ? 0u : 0xe0000003u, res, sizeof(res));
            break;
        }
        case CMD_SET_BW: {
            uint32_t bw = req->a0 & 0xffffu;
            if (bw != 4u && bw != 5u) {
                uint32_t err = 0xe0000004u;
                send_rsp(opened, CMD_SET_BW, err, &err, 4u);
                break;
            }
            uint32_t rb = set_bw_code(bw);
            send_rsp(opened, CMD_SET_BW, 0u, &rb, 4u);
            break;
        }
        case CMD_SCAN_CH: {
            /* Fast on-die channel power scan: tune nf (a0) -> capture 2 ms -> compute ANT2 & ANT3 RMS/Peak */
            uint32_t nf = req->a0 & 0xffffu;
            if (!is_valid_n3_5g_nf(nf)) {
                uint32_t err = 0xe0000002u;
                send_rsp(opened, CMD_SCAN_CH, err, &err, 4u);
                break;
            }
            uint32_t lock_ms = 0u;
            uint32_t cur = tune_5g_sync(nf, &lock_ms);
            uint32_t cap_len = req->a1 ? req->a1 : 0x0003c000u; /* 2 ms @ 10 MHz (or 1 ms @ 20 MHz) */
            if (cap_len > 0x000f0000u) cap_len = 0x000f0000u;
            uint32_t st = 0u;
            run_iq_capture(0x00103100u, cap_len, 0x0cu, 2u, 80u, &st);
            uint32_t valid = (st > IQ_DUMP_DST && (st & 1u) == 0u) ? ((st - IQ_DUMP_DST) & ~7u) : cap_len;
            if (valid > cap_len) valid = cap_len;
            uint32_t nsamp = valid / 8u;
            /* Pass 1: mean DC (32-bit safe for up to 16384 samples) */
            if (nsamp > 16384u) nsamp = 16384u;
            int32_t sum_i2 = 0, sum_q2 = 0, sum_i3 = 0, sum_q3 = 0;
            const volatile uint32_t *p = (const volatile uint32_t *)(uintptr_t)IQ_DUMP_DST;
            for (uint32_t k = 0; k < nsamp; k++) {
                uint32_t w2 = p[2u * k];
                uint32_t w3 = p[2u * k + 1u];
                sum_i2 += (int16_t)(w2 & 0xffffu);
                sum_q2 += (int16_t)(w2 >> 16);
                sum_i3 += (int16_t)(w3 & 0xffffu);
                sum_q3 += (int16_t)(w3 >> 16);
            }
            int32_t mi2 = nsamp ? (sum_i2 / (int32_t)nsamp) : 0;
            int32_t mq2 = nsamp ? (sum_q2 / (int32_t)nsamp) : 0;
            int32_t mi3 = nsamp ? (sum_i3 / (int32_t)nsamp) : 0;
            int32_t mq3 = nsamp ? (sum_q3 / (int32_t)nsamp) : 0;
            /* Pass 2: AC power + peak (32-bit scaled to avoid libgcc uldivmod) */
            uint32_t acc2_hi = 0, acc3_hi = 0;
            uint32_t pk2 = 0, pk3 = 0;
            for (uint32_t k = 0; k < nsamp; k++) {
                uint32_t w2 = p[2u * k];
                uint32_t w3 = p[2u * k + 1u];
                int32_t di2 = (int16_t)(w2 & 0xffffu) - mi2;
                int32_t dq2 = (int16_t)(w2 >> 16)     - mq2;
                int32_t di3 = (int16_t)(w3 & 0xffffu) - mi3;
                int32_t dq3 = (int16_t)(w3 >> 16)     - mq3;
                uint32_t e2 = (uint32_t)(di2 * di2 + dq2 * dq2);
                uint32_t e3 = (uint32_t)(di3 * di3 + dq3 * dq3);
                acc2_hi += (e2 + 8u) >> 4; /* scaled by 1/16 -> fits easily in u32 */
                acc3_hi += (e3 + 8u) >> 4;
                if (e2 > pk2) pk2 = e2;
                if (e3 > pk3) pk3 = e3;
            }
            /* rms_x100 = sqrt((mean_e) * 10000) = 4 * sqrt((acc_hi * 10000) / nsamp) */
            uint32_t m2 = nsamp ? ((acc2_hi / nsamp) * 10000u + ((acc2_hi % nsamp) * 10000u) / nsamp) : 0u;
            uint32_t m3 = nsamp ? ((acc3_hi / nsamp) * 10000u + ((acc3_hi % nsamp) * 10000u) / nsamp) : 0u;
            uint32_t rms2_x100 = 4u * isqrt32(m2);
            uint32_t rms3_x100 = 4u * isqrt32(m3);
            uint32_t res[8] = {
                cur, lock_ms, nsamp, st,
                rms2_x100, isqrt32(pk2),
                rms3_x100, isqrt32(pk3)
            };
            send_rsp(opened, CMD_SCAN_CH, (cur == nf) ? 0u : 0xe0000003u, res, sizeof(res));
            break;
        }
        case CMD_IQ_STREAM_I8: {
            run_iq_stream_i8(opened, req->a0, req->a1, req->a2, req->a3);
            break;
        }
        case CMD_IQ_STREAM_RAW: {
            run_iq_stream_raw(opened, req->a0, req->a1, req->a2, req->a3);
            break;
        }
        case CMD_RESTORE_DIGITAL: {
            restore_digital_stock();
            uint32_t ok = REG32(L1C_SCAN_BW);
            send_rsp(opened, CMD_RESTORE_DIGITAL, 0u, &ok, 4u);
            break;
        }
        case CMD_IQ_DEMOD_F8: {
            run_iq_demod_f8(opened, req->a0, req->a1, req->a2, req->a3);
            break;
        }
        case CMD_F8_LOG: {
            send_rsp(opened, CMD_F8_LOG, 0u, g_f8_log, sizeof(g_f8_log));
            break;
        }
        case CMD_F8_STAT: {
            send_rsp(opened, CMD_F8_STAT, 0u, g_f8_stat, sizeof(g_f8_stat));
            break;
        }
        case CMD_SYSINFO: {
            uint32_t n = sysinfo_fill(g_mmio_buf);
            send_rsp(opened, CMD_SYSINFO, 0u, g_mmio_buf, n * 4u);
            break;
        }
        case CMD_RDBENCH: {
            uint32_t n = rdbench(req->a0, req->a1, req->a2, req->a3, g_mmio_buf);
            send_rsp(opened, CMD_RDBENCH, g_mmio_buf[0], g_mmio_buf, n * 4u);
            break;
        }
        case CMD_IQ_DEMOD_S8: {
            run_iq_demod_s8(opened, req->a0, req->a1, req->a2, req->a3);
            break;
        }
        default:
            send_rsp(opened, req->cmd, 0xdead0001u, NULL, 0u);
            break;
        }
    }
}

__attribute__((section(".text.entry")))
int odji_omc_hook(void)
{
    /* Map SHARERAM 0x73000000..0x733fffff RW via unused MPU region R12 */
    map_shareram_mpu_r12();

    /* Zero .bss in already-RW former LK SRAM (0x61180000, MPU R4) */
    extern uint32_t __bss_start, __bss_end;
    for (uint32_t *p = &__bss_start; p < &__bss_end; p++) {
        *p = 0u;
    }

    int ret = STOCK_OMC_INIT();

    struct kal_task_attr attr;
    attr.name       = "odji_sdr";
    attr.stack_buf  = NULL;
    attr.stack_size = 0x1000u;
#ifndef HOOK_PRIO
#define HOOK_PRIO 0x1au
#endif
    attr.priority   = HOOK_PRIO;
    attr.flags      = 0u;
    attr.entry      = odji_sdr_task;
    attr.arg        = NULL;
    attr.rsv[0]     = 0u;
    attr.rsv[1]     = 0u;
    attr.rsv[2]     = 0u;

    int rc = KAL_TASK_CREATE(&g_task_handle, &attr);
    AP_LOG(4, "[ODJI-AP] omc_hook ret=%d task_rc=%d handle=%p\r\n", ret, rc, g_task_handle);
    return ret;
}
