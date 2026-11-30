/*
 * Copyright (c) 2026 Altera Corporation
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Minimal DMA shell (fill / read / verify / m2m)
 */

#include <stdlib.h>
#include <string.h>
#include <zephyr/cache.h>
#include <zephyr/devicetree.h>
#include <zephyr/device.h>
#include <zephyr/drivers/dma.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>

/* Fixed descriptor / transfer defaults (not exposed on the shell). */
#define DMA_SHELL_DATA_WIDTH 4U
#define DMA_SHELL_BURST_LEN  4U
#define DMA_SHELL_TIMEOUT_MS 1000U
#define DMA_SHELL_MAX_DUMP   256U

/*
 * On Agilex5, allow only the MMU-mapped window of low_ddr (see
 * soc/.../agilex5/mmu_regions.c). Full DT low_ddr is larger; only the
 * first 32 MiB is mapped for CPU fill/read/verify.
 */
#if DT_NODE_EXISTS(DT_NODELABEL(low_ddr))
#define DMA_SHELL_MEM_BASE ((uint64_t)DT_REG_ADDR(DT_NODELABEL(low_ddr)))
#define DMA_SHELL_MEM_SIZE 0x2000000ULL /* 32 MiB mapped window */
#define DMA_SHELL_MEM_END  (DMA_SHELL_MEM_BASE + DMA_SHELL_MEM_SIZE)
#else
#define DMA_SHELL_MEM_BASE 0ULL
#define DMA_SHELL_MEM_SIZE 0ULL
#define DMA_SHELL_MEM_END  0ULL
#endif

/*
 *   dma m2m <device> <channel> <source> <dest> <size>
 *             ^        ^         ^        ^      ^
 *           ARGV_DEV ARGV_CHN  ARGV_SRC ARGV_DST ARGV_SIZE
 *
 *   source = address DMA reads from
 *   dest   = address DMA writes to
 */
#define ARGV_DEV  1
#define ARGV_CHN  2
#define ARGV_SRC  3
#define ARGV_DST  4
#define ARGV_SIZE 5

#ifdef CONFIG_DMA_64BIT
typedef uint64_t dma_shell_addr_t;
#else
typedef uint32_t dma_shell_addr_t;
#endif

static struct k_sem dma_shell_sem;
static volatile int dma_shell_status;
static bool dma_shell_sem_ready;

static void dma_shell_callback(const struct device *dev, void *user_data, uint32_t channel,
			       int status)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(user_data);
	ARG_UNUSED(channel);

	dma_shell_status = status;
	(void)k_sem_give(&dma_shell_sem);
}

static int dma_shell_sem_init(void)
{
	int ret;

	if (dma_shell_sem_ready) {
		return 0;
	}

	ret = k_sem_init(&dma_shell_sem, 0, 1);
	if (ret == 0) {
		dma_shell_sem_ready = true;
	}

	return ret;
}

static bool device_is_dma(const struct device *dev)
{
	return DEVICE_API_IS(dma, dev);
}

static void device_name_get(size_t idx, struct shell_static_entry *entry)
{
	const struct device *dev = shell_device_filter(idx, device_is_dma);

	entry->syntax = (dev != NULL) ? dev->name : NULL;
	entry->handler = NULL;
	entry->help = NULL;
	entry->subcmd = NULL;
}

SHELL_DYNAMIC_CMD_CREATE(dsub_device_name, device_name_get);

static int parse_device(const struct shell *sh, char *name, const struct device **dev)
{
	*dev = shell_device_get_binding(name);
	if (*dev == NULL) {
		shell_error(sh, "DMA: Device driver %s not found.", name);
		return -ENODEV;
	}

	if (!device_is_ready(*dev)) {
		shell_error(sh, "DMA: Device %s is not ready.", name);
		return -ENODEV;
	}

	if (!device_is_dma(*dev)) {
		shell_error(sh, "DMA: %s is not a DMA device.", name);
		return -EINVAL;
	}

	return 0;
}

static int parse_u32(const struct shell *sh, const char *str, uint32_t *val)
{
	int err = 0;
	unsigned long tmp = shell_strtoul(str, 0, &err);

	if (err != 0) {
		shell_error(sh, "DMA: Invalid number: %s", str);
		return -EINVAL;
	}

	*val = (uint32_t)tmp;
	return 0;
}

static int parse_addr(const struct shell *sh, const char *str, dma_shell_addr_t *addr)
{
	char *end = NULL;
	unsigned long long tmp = strtoull(str, &end, 0);

	if (end == str || *end != '\0') {
		shell_error(sh, "DMA: Invalid address: %s", str);
		return -EINVAL;
	}

	*addr = (dma_shell_addr_t)tmp;
	return 0;
}

static int parse_byte(const struct shell *sh, const char *str, uint8_t *val)
{
	int err = 0;
	unsigned long tmp = shell_strtoul(str, 16, &err);

	if (err != 0 || tmp > 0xffU) {
		shell_error(sh, "DMA: Invalid byte: %s (expect hex 00..ff)", str);
		return -EINVAL;
	}

	*val = (uint8_t)tmp;
	return 0;
}

static void *addr_to_ptr(dma_shell_addr_t addr)
{
	return (void *)(uintptr_t)addr;
}

static int check_mem_range(const struct shell *sh, const char *what, dma_shell_addr_t addr,
			   uint32_t size)
{
#if DT_NODE_EXISTS(DT_NODELABEL(low_ddr))
	uint64_t start = (uint64_t)addr;
	uint64_t end;

	if (size == 0U) {
		shell_error(sh, "DMA: %s size must be > 0", what);
		return -EINVAL;
	}

	end = start + (uint64_t)size;
	if (end < start) {
		shell_error(sh, "DMA: %s address/size overflow", what);
		return -EINVAL;
	}

	if (start < DMA_SHELL_MEM_BASE || end > DMA_SHELL_MEM_END) {
		shell_error(sh,
			    "DMA: %s 0x%llx+0x%x outside low_ddr "
			    "[0x%llx .. 0x%llx)",
			    what, (unsigned long long)start, size,
			    (unsigned long long)DMA_SHELL_MEM_BASE,
			    (unsigned long long)DMA_SHELL_MEM_END);
		return -EINVAL;
	}

	return 0;
#else
	ARG_UNUSED(sh);
	ARG_UNUSED(what);
	ARG_UNUSED(addr);
	ARG_UNUSED(size);
	return 0;
#endif
}

/* dma fill <addr> <size> <pattern> */
static int cmd_dma_fill(const struct shell *sh, size_t argc, char **argv)
{
	dma_shell_addr_t addr;
	uint32_t size;
	uint8_t pattern;
	uint8_t *buf;
	int err;

	ARG_UNUSED(argc);

	err = parse_addr(sh, argv[1], &addr);
	if (err != 0) {
		return err;
	}

	err = parse_u32(sh, argv[2], &size);
	if (err != 0) {
		return err;
	}

	err = parse_byte(sh, argv[3], &pattern);
	if (err != 0) {
		return err;
	}

	err = check_mem_range(sh, "addr", addr, size);
	if (err != 0) {
		return err;
	}

	buf = addr_to_ptr(addr);
	memset(buf, pattern, size);
	(void)sys_cache_data_flush_range(buf, size);

	shell_print(sh, "DMA: Filled 0x%llx..+0x%x with 0x%02x", (unsigned long long)addr, size,
		    pattern);
	return 0;
}

/* dma read <addr> <size> — hexdump one region (inspect contents) */
static int cmd_dma_read(const struct shell *sh, size_t argc, char **argv)
{
	dma_shell_addr_t addr;
	uint32_t size;
	uint8_t *buf;
	uint32_t i;
	int err;

	ARG_UNUSED(argc);

	err = parse_addr(sh, argv[1], &addr);
	if (err != 0) {
		return err;
	}

	err = parse_u32(sh, argv[2], &size);
	if (err != 0) {
		return err;
	}

	if (size == 0U || size > DMA_SHELL_MAX_DUMP) {
		shell_error(sh, "DMA: Size must be 1..%u", DMA_SHELL_MAX_DUMP);
		return -EINVAL;
	}

	err = check_mem_range(sh, "addr", addr, size);
	if (err != 0) {
		return err;
	}

	buf = addr_to_ptr(addr);
	(void)sys_cache_data_invd_range(buf, size);

	shell_fprintf_normal(sh, "0x%llx:", (unsigned long long)addr);
	for (i = 0; i < size; i++) {
		if ((i % 16U) == 0U) {
			shell_fprintf_normal(sh, "\n%08x:", i);
		}
		shell_fprintf_normal(sh, " %02x", buf[i]);
	}
	shell_print(sh, "");
	return 0;
}

/* dma verify <source> <dest> <size> — memcmp two regions (pass/fail) */
static int cmd_dma_verify(const struct shell *sh, size_t argc, char **argv)
{
	dma_shell_addr_t src;
	dma_shell_addr_t dst;
	uint32_t size;
	uint8_t *src_buf;
	uint8_t *dst_buf;
	uint32_t i;
	int err;

	ARG_UNUSED(argc);

	err = parse_addr(sh, argv[1], &src);
	if (err != 0) {
		return err;
	}

	err = parse_addr(sh, argv[2], &dst);
	if (err != 0) {
		return err;
	}

	err = parse_u32(sh, argv[3], &size);
	if (err != 0) {
		return err;
	}

	err = check_mem_range(sh, "source", src, size);
	if (err != 0) {
		return err;
	}

	err = check_mem_range(sh, "dest", dst, size);
	if (err != 0) {
		return err;
	}

	src_buf = addr_to_ptr(src);
	dst_buf = addr_to_ptr(dst);
	(void)sys_cache_data_invd_range(src_buf, size);
	(void)sys_cache_data_invd_range(dst_buf, size);

	if (memcmp(src_buf, dst_buf, size) == 0) {
		shell_print(sh, "DMA: PASS source 0x%llx matches dest 0x%llx (%u bytes)",
			    (unsigned long long)src, (unsigned long long)dst, size);
		return 0;
	}

	for (i = 0; i < size; i++) {
		if (src_buf[i] != dst_buf[i]) {
			shell_error(sh,
				    "DMA: FAIL at offset %u: source=0x%02x dest=0x%02x", i,
				    src_buf[i], dst_buf[i]);
			break;
		}
	}

	return -EIO;
}

/* dma m2m <device> <channel> <source> <dest> <size> */
static int cmd_dma_m2m(const struct shell *sh, size_t argc, char **argv)
{
	const struct device *dev;
	struct dma_config dma_cfg = {0};
	struct dma_block_config blk = {0};
	dma_shell_addr_t src;
	dma_shell_addr_t dst;
	uint32_t channel;
	uint32_t size;
	int err;

	ARG_UNUSED(argc);

	err = parse_device(sh, argv[ARGV_DEV], &dev);
	if (err != 0) {
		return err;
	}

	err = parse_u32(sh, argv[ARGV_CHN], &channel);
	if (err != 0) {
		return err;
	}

	err = parse_addr(sh, argv[ARGV_SRC], &src);
	if (err != 0) {
		return err;
	}

	err = parse_addr(sh, argv[ARGV_DST], &dst);
	if (err != 0) {
		return err;
	}

	err = parse_u32(sh, argv[ARGV_SIZE], &size);
	if (err != 0) {
		return err;
	}

	err = check_mem_range(sh, "source", src, size);
	if (err != 0) {
		return err;
	}

	err = check_mem_range(sh, "dest", dst, size);
	if (err != 0) {
		return err;
	}

	if (size % DMA_SHELL_DATA_WIDTH != 0U) {
		shell_error(sh, "DMA: Size (%u) must be a multiple of data width (%u)", size,
			    DMA_SHELL_DATA_WIDTH);
		return -EINVAL;
	}

	if (src % DMA_SHELL_DATA_WIDTH != 0U || dst % DMA_SHELL_DATA_WIDTH != 0U) {
		shell_error(sh, "DMA: source/dest must be aligned to data width (%u)",
			    DMA_SHELL_DATA_WIDTH);
		return -EINVAL;
	}

	err = dma_shell_sem_init();
	if (err != 0) {
		shell_error(sh, "DMA: Failed to init completion semaphore (err %d)", err);
		return err;
	}

	while (k_sem_take(&dma_shell_sem, K_NO_WAIT) == 0) {
	}

	dma_shell_status = 0;

	blk.block_size = size;
	blk.source_address = src;
	blk.dest_address = dst;
	blk.source_addr_adj = DMA_ADDR_ADJ_INCREMENT;
	blk.dest_addr_adj = DMA_ADDR_ADJ_INCREMENT;

	dma_cfg.channel_direction = MEMORY_TO_MEMORY;
	dma_cfg.source_data_size = DMA_SHELL_DATA_WIDTH;
	dma_cfg.dest_data_size = DMA_SHELL_DATA_WIDTH;
	dma_cfg.source_burst_length = DMA_SHELL_BURST_LEN;
	dma_cfg.dest_burst_length = DMA_SHELL_BURST_LEN;
	dma_cfg.block_count = 1;
	dma_cfg.head_block = &blk;
	dma_cfg.complete_callback_en = 0;
	dma_cfg.error_callback_dis = 0;
	dma_cfg.dma_callback = dma_shell_callback;

	err = dma_config(dev, channel, &dma_cfg);
	if (err != 0) {
		shell_error(sh, "DMA: dma_config failed (err %d)", err);
		return err;
	}

	(void)sys_cache_data_flush_range(addr_to_ptr(src), size);

	err = dma_start(dev, channel);
	if (err != 0) {
		shell_error(sh, "DMA: dma_start failed (err %d)", err);
		return err;
	}

	err = k_sem_take(&dma_shell_sem, K_MSEC(DMA_SHELL_TIMEOUT_MS));
	if (err == -EAGAIN) {
		shell_error(sh, "DMA: Transfer timed out after %u ms", DMA_SHELL_TIMEOUT_MS);
		(void)dma_stop(dev, channel);
		return -ETIMEDOUT;
	}

	if (dma_shell_status < 0) {
		shell_error(sh, "DMA: Transfer error status %d", dma_shell_status);
		return dma_shell_status;
	}

	(void)sys_cache_data_invd_range(addr_to_ptr(dst), size);

	shell_print(sh, "DMA: M2M complete %s ch%u source 0x%llx -> dest 0x%llx (%u bytes)",
		    dev->name, channel, (unsigned long long)src, (unsigned long long)dst, size);
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(sub_dma,
			       SHELL_CMD_ARG(fill, NULL,
					     "Fill memory with a pattern byte\n"
					     "Usage: fill <addr> <size> <pattern>",
					     cmd_dma_fill, 4, 0),
			       SHELL_CMD_ARG(read, NULL,
					     "Hexdump memory\n"
					     "Usage: read <addr> <size>",
					     cmd_dma_read, 3, 0),
			       SHELL_CMD_ARG(verify, NULL,
					     "Compare source and dest memory regions\n"
					     "Usage: verify <source> <dest> <size>",
					     cmd_dma_verify, 4, 0),
			       SHELL_CMD_ARG(m2m, &dsub_device_name,
					     "Memory-to-memory DMA transfer\n"
					     "Usage: m2m <device> <channel> <source> <dest> <size>\n"
					     "  source = address DMA reads from\n"
					     "  dest   = address DMA writes to",
					     cmd_dma_m2m, 6, 0),
			       SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(dma, &sub_dma, "DMA commands", NULL);
