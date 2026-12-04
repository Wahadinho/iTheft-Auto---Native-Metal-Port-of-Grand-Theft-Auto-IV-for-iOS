/* Linux helper for the Windows build under Wine.
 *
 * Wine 8+ uses syscall user dispatch, so a syscall instruction inside the exe is delivered
 * to ntdll as a Windows syscall. This ELF library runs outside that region: its constructor
 * publishes reliberty_map_physical, and the exe calls it to map the three physical views
 * with memfd the same way the native Linux build does.
 *
 *   gcc -shared -fPIC -O2 -o libreliberty_alias.so tools/wine/alias.c
 *   LD_PRELOAD=.../libreliberty_alias.so wine reliberty.exe
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

// The exe uses the Windows x64 calling convention (first argument in rcx). This file is otherwise System V.
__attribute__((ms_abi))
int reliberty_map_physical(void* base)
{
    const size_t physical = 0x20000000;
    const int fd = (int)syscall(SYS_memfd_create, "liberty-physical", 0);
    if (fd < 0 || ftruncate(fd, physical) != 0)
    {
        if (fd >= 0)
            close(fd);
        return -1;
    }
    const struct { size_t guest; off_t offset; size_t size; } views[] = {
        { 0xA0000000, 0x0000, physical },
        { 0xC0000000, 0x0000, physical },
        { 0xE0000000, 0x1000, physical - 0x1000 },
    };
    int failed = 0;
    for (size_t i = 0; i < 3; i++)
    {
        void* mapped = mmap((uint8_t*)base + views[i].guest, views[i].size,
            PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, views[i].offset);
        if (mapped == MAP_FAILED)
            failed = 1;
    }
    close(fd);
    return failed ? -1 : 0;
}

__attribute__((constructor))
static void Publish(void)
{
    char value[32];
    snprintf(value, sizeof(value), "%lx", (unsigned long)(uintptr_t)reliberty_map_physical);
    setenv("RELIBERTY_MAP_PHYSICAL", value, 1);
}
