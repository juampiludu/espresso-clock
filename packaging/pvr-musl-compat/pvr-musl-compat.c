// SPDX-License-Identifier: MIT
//
// pvr-musl-compat: lets TI's glibc-built SGX userspace call mmap() on musl.
//
// TI's binaries were built for 32-bit ARM glibc without large file support,
// so they call mmap() with a 32-bit off_t. musl only has a 64-bit off_t.
// Under the ARM EABI the 6th argument then sits in a different stack slot:
//
//   glibc32: [sp+0] fd  [sp+4] off32
//   musl:    [sp+0] fd  [sp+4] pad   [sp+8] off64 low  [sp+12] off64 high
//
// so musl reads garbage, sees an unaligned offset and fails with EINVAL
// before reaching the kernel (TI: "PVRSRVMapDmaBuf: Failed to acquire user
// CPU mapping (errno 22)").
//
// Symbols are global, so this mmap() serves the whole process. It checks
// which library called it: calls from TI's libraries use the 32-bit layout,
// and every other caller (Mesa, libdrm, the app) uses musl's. Both end up in
// the mmap2 syscall. Load it with LD_PRELOAD, so that it comes before libc
// in the symbol search order.

#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

#define PAGE_SHIFT 12
#define MAP_FAILED_PTR ((void *)-1)

// Library name prefixes of TI's glibc builds (ti-sgx-um).
static const char *const glibc32_libs[] = {
	"libsrv_um.so", "libsrv_init.so", "libpvr_dri_support.so", "libdbm.so",
	"libusc.so", "libglslcompiler.so", "libpvr2d.so", "libPVRScopeServices.so",
	"libGLESv1_PVR_MESA.so", "libGLESv2_PVR_MESA.so",
};

static int called_from_glibc32(const void *return_address)
{
	Dl_info info;
	if (!dladdr(return_address, &info) || !info.dli_fname)
		return 0;
	const char *base = strrchr(info.dli_fname, '/');
	base = base ? base + 1 : info.dli_fname;
	for (size_t i = 0; i < sizeof(glibc32_libs) / sizeof(*glibc32_libs); i++)
		if (strncmp(base, glibc32_libs[i], strlen(glibc32_libs[i])) == 0)
			return 1;
	return 0;
}

static void *do_mmap(void *addr, size_t len, int prot, int flags, int fd, int64_t off)
{
	if (off & ((1 << PAGE_SHIFT) - 1)) {
		errno = EINVAL;
		return MAP_FAILED_PTR;
	}
	if (len >= PTRDIFF_MAX) {
		errno = ENOMEM;
		return MAP_FAILED_PTR;
	}
	return (void *)syscall(SYS_mmap2, addr, len, prot, flags, fd,
			       (unsigned long)((uint64_t)off >> PAGE_SHIFT));
}

// Declared with three extra stack words so that both layouts can be read.
// Not declared through <sys/mman.h> on purpose: the prototype differs.
__attribute__((visibility("default")))
void *mmap(void *addr, size_t len, int prot, int flags, int fd,
	   uint32_t s1, uint32_t s2, uint32_t s3)
{
	if (called_from_glibc32(__builtin_return_address(0)))
		return do_mmap(addr, len, prot, flags, fd, (int32_t)s1);
	return do_mmap(addr, len, prot, flags, fd, (int64_t)(((uint64_t)s3 << 32) | s2));
}
