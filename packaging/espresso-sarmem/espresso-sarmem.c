// SPDX-License-Identifier: MIT
//
// espresso-sarmem: read one 32-bit word of the OMAP4 SAR RAM.
//
// Samsung's bootloader (Sbl) reads a "why did we reset" handshake from SAR
// RAM, an always-on scratch memory: a 4-character command at 0x4A326FF4 and
// a flag word at 0x4A326FF8. Kernel patch 0012 (espresso-reboot) writes it
// at the very end of a restart. This tool only reads, to inspect it.
//
// It is read-only on purpose. A write from userspace froze the tablet:
// mainline keeps the L2 cache settings in those same words, and the ROM code
// reloads them whenever a CPU wakes up from deep idle.
//
// /dev/mem only allows read() on normal RAM, so device memory has to be
// mapped with mmap(). The tool refuses any address outside the first 4 KiB
// page of SAR RAM.
//
// Usage: espresso-sarmem ADDR    print the word at ADDR (0x... hex, aligned)

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define SAR_PAGE 0x4A326000UL
#define PAGE_LEN 0x1000UL

static int parse(const char *s, unsigned long *out)
{
	char *end;

	errno = 0;
	*out = strtoul(s, &end, 0);
	return errno == 0 && end != s && *end == '\0';
}

static void print_word(unsigned long addr, uint32_t v)
{
	char text[5];

	// The command word is ASCII in memory order (little endian), e.g. "RESE".
	for (int i = 0; i < 4; i++) {
		char c = (char)((v >> (8 * i)) & 0xff);
		text[i] = (c >= 0x20 && c < 0x7f) ? c : '.';
	}
	text[4] = '\0';
	printf("0x%08lX = 0x%08X \"%s\"\n", addr, (unsigned)v, text);
}

int main(int argc, char **argv)
{
	unsigned long addr;

	if (argc != 2 || !parse(argv[1], &addr)) {
		fprintf(stderr, "usage: %s ADDR\n", argv[0]);
		return 2;
	}
	if (addr < SAR_PAGE || addr > SAR_PAGE + PAGE_LEN - 4 || addr % 4) {
		fprintf(stderr, "refusing 0x%08lX: only aligned words in 0x%08lX-0x%08lX\n",
			addr, SAR_PAGE, SAR_PAGE + PAGE_LEN - 1);
		return 2;
	}

	int fd = open("/dev/mem", O_RDONLY | O_SYNC);
	if (fd < 0) {
		perror("open /dev/mem");
		return 1;
	}
	void *map = mmap(NULL, PAGE_LEN, PROT_READ, MAP_SHARED, fd, (off_t)SAR_PAGE);
	if (map == MAP_FAILED) {
		perror("mmap");
		close(fd);
		return 1;
	}
	volatile uint32_t *word = (volatile uint32_t *)((char *)map + (addr - SAR_PAGE));

	print_word(addr, *word);

	munmap(map, PAGE_LEN);
	close(fd);
	return 0;
}
