/* READ ONLY. Asks an iPod in disk mode who it is, by SCSI INQUIRY through
 * macOS's own iPod driver (iPodSBCDriver, SCSITaskLib). Sends nothing else.
 *   ipod_id OUTDIR   writes inquiry.bin, page-XX.bin, SysInfoExtended.xml */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/scsi/SCSITaskLib.h>
#include <stdio.h>
#include <string.h>

static SCSITaskDeviceInterface **dev;

static int inquiry(int evpd, int page, unsigned char *b, int len)
{
    SCSITaskInterface **t = (*dev)->CreateSCSITask(dev);
    if (!t) return -1;
    SCSICommandDescriptorBlock cdb = { 0x12, evpd, page, 0, len, 0 };
    SCSITaskSGElement sg = { (mach_vm_address_t)(uintptr_t)b, (mach_vm_size_t)len };
    SCSI_Sense_Data sense; SCSITaskStatus st = 0xff; UInt64 n = 0;
    memset(b, 0, len); memset(&sense, 0, sizeof sense);
    (*t)->SetCommandDescriptorBlock(t, cdb, 6);
    (*t)->SetScatterGatherEntries(t, &sg, 1, len, kSCSIDataTransfer_FromTargetToInitiator);
    (*t)->SetTimeoutDuration(t, 5000);
    IOReturn r = (*t)->ExecuteTaskSync(t, &sense, &st, &n);
    (*t)->Release(t);
    if (r != kIOReturnSuccess || st != kSCSITaskStatus_GOOD) {
        printf("  page %02x: result %08x status %02x\n", page, r, st);
        return -1;
    }
    return (int)n;
}

static void save(const char *dir, const char *name, const void *b, size_t n, const char *mode)
{
    char p[1024]; snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, mode); if (f) { fwrite(b, 1, n, f); fclose(f); }
}

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    CFMutableDictionaryRef m = CFDictionaryCreateMutable(0, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFMutableDictionaryRef p = CFDictionaryCreateMutable(0, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(p, CFSTR("SCSITaskDeviceCategory"), CFSTR("iPodUserClientDevice"));
    CFDictionarySetValue(m, CFSTR("IOPropertyMatch"), p);
    io_service_t s = IOServiceGetMatchingService(kIOMainPortDefault, m);
    if (!s) { puts("No iPod in disk mode here"); return 1; }
    IOCFPlugInInterface **pl; SInt32 score;
    IOReturn r = IOCreatePlugInInterfaceForService(s, kIOSCSITaskDeviceUserClientTypeID,
        kIOCFPlugInInterfaceID, &pl, &score);
    if (r) { printf("The iPod driver refuses (%08x)\n", r); return 1; }
    (*pl)->QueryInterface(pl, CFUUIDGetUUIDBytes(kIOSCSITaskDeviceInterfaceID), (void **)&dev);
    if (!dev) { puts("No interface from the driver"); return 1; }
    /* no exclusive access: INQUIRY changes nothing, the disk stays in use */
    unsigned char b[256], dir[256], pg0[256]; int n = inquiry(0, 0, b, 96);
    if (n < 36) { puts("The iPod did not answer"); return 1; }
    save(argv[1], "inquiry.bin", b, n, "wb");
    printf("name: [%.8s] [%.16s] [%.4s], %d bytes\n", b + 8, b + 16, b + 32, n);
    if ((n = inquiry(1, 0, pg0, 255)) > 0) save(argv[1], "page-00.bin", pg0, n, "wb");
    for (int i = 0; i < pg0[3]; i++) {      /* every other page it lists */
        char nm[32]; int g = pg0[4 + i];
        if (g == 0 || g == 0xc0 || g >= 0xc2) continue;
        snprintf(nm, sizeof nm, "page-%02X.bin", g);
        if ((n = inquiry(1, g, b, 255)) > 0) save(argv[1], nm, b, n, "wb");
    }
    if ((n = inquiry(1, 0xc0, dir, 255)) < 4) { puts("no description (page C0)"); return 1; }
    save(argv[1], "page-C0.bin", dir, n, "wb");
    save(argv[1], "SysInfoExtended.xml", "", 0, "wb");
    int total = 0, bad = 0;
    for (int i = 0; i < dir[3]; i++) {
        char nm[32]; int g = dir[4 + i];
        if ((n = inquiry(1, g, b, 255)) < 4) { bad++; continue; }
        snprintf(nm, sizeof nm, "page-%02X.bin", g); save(argv[1], nm, b, n, "wb");
        if (g >= 0xc2) { save(argv[1], "SysInfoExtended.xml", b + 4, b[3], "ab"); total += b[3]; }
    }
    printf("pages: %d, unread: %d, description: %d bytes\n", dir[3], bad, total);
    return bad != 0;
}
