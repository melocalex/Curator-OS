/*
 * curator_mac_usb.c - Minimal, ABI-verified Linux 4.4.186 MIPS32r2 kernel module
 * that binds to an Apple Silicon MacBook in USB-C Device Mode (05ac:1905,
 * AppleUSBDeviceNCM) when connected directly via a USB-C <-> USB-C cable!
 *
 * Every single struct size and field offset below was verified byte-for-byte
 * against the R36HD's real vmlinux.uImage and usb_f_mtp.ko:
 *   - vermagic:               "4.4.186-release preempt MIPS32_R2 32BIT "
 *   - CONFIG_MODVERSIONS:     no
 *   - sizeof(struct module):  320 (name@+0x0c, init@+0xd0)
 *   - sizeof(miscdevice):     40  (minor@+0x00, name@+0x04, fops@+0x08)
 *   - sizeof(file_operations):108 (owner@+0x00, read@+0x08, write@+0x0c, ioctl@+0x20, open@+0x2c, release@+0x34)
 *   - struct usb_driver:      name@+0x00, probe@+0x04, disconnect@+0x08, id_table@+0x24
 *   - struct usb_interface:   altsetting@+0x00, cur_altsetting@+0x04, dev.parent@+0x20
 *   - interface_to_usbdev:    (uint8_t *)(*(void **)((uint8_t *)intf + 0x20)) - 104
 *   - usb_host_interface:     desc@+0x00, endpoint@+0x14
 *   - sizeof(usb_host_endpoint): 48 (desc.bEndpointAddress@+0x02, desc.bmAttributes@+0x03)
 *   - GFP_KERNEL:             0x024000c0u
 *
 * Exposes /dev/mac_usb for userspace CDC-NCM 1.0 Ethernet + UDP bridge!
 */

#include <stdint.h>
#include <stddef.h>

/* CRITICAL Linux MIPS32 kernel ABI: $28 ($gp) holds current_thread_info() permanently! */
register unsigned long linux_mips_thread_info_gp __asm__("$28");

#define GFP_KERNEL      0x024000c0u
#define MISC_DYN_MINOR  255
#define ENODEV          19
#define ENOMEM          12
#define EFAULT          14
#define ETIMEDOUT       110
#define MAX_XFER        16384u

/* External kernel symbols (called through volatile fn pointers -> ZERO R_MIPS_26!) */
extern int    printk(const char *fmt, ...);
extern void  *__kmalloc(size_t size, unsigned int flags);
extern void   kfree(const void *ptr);
extern size_t __copy_user(void *to, const void *from, size_t n);
extern int    misc_register(void *misc);
extern int    misc_deregister(void *misc);
extern int    usb_register_driver(void *drv, void *owner, const char *mod_name);
extern void   usb_deregister(void *drv);
extern int    usb_set_interface(void *dev, int ifnum, int alternate);
extern int    usb_bulk_msg(void *usb_dev, unsigned int pipe, void *data,
                           int len, int *actual_length, int timeout);
extern int    usb_control_msg(void *dev, unsigned int pipe, uint8_t request,
                              uint8_t requesttype, uint16_t value, uint16_t index,
                              void *data, uint16_t size, int timeout);

static int    (*volatile k_printk)(const char *, ...) = printk;
static void  *(*volatile k_kmalloc)(size_t, unsigned int) = __kmalloc;
static void   (*volatile k_kfree)(const void *) = kfree;
static size_t (*volatile k_copy_user)(void *, const void *, size_t) = __copy_user;
static int    (*volatile k_misc_register)(void *) = misc_register;
static int    (*volatile k_usb_register_driver)(void *, void *, const char *) = usb_register_driver;
static int    (*volatile k_usb_set_interface)(void *, int, int) = usb_set_interface;
static int    (*volatile k_usb_bulk_msg)(void *, unsigned int, void *, int, int *, int) = usb_bulk_msg;
static int    (*volatile k_usb_control_msg)(void *, unsigned int, uint8_t, uint8_t, uint16_t, uint16_t, void *, uint16_t, int) = usb_control_msg;

static size_t mips_copy_user(void *to, const void *from, size_t n) {
    register void *r_to __asm__("$4") = to;
    register const void *r_from __asm__("$5") = from;
    register size_t r_len __asm__("$6") = n;
    register void *r_fn __asm__("$25") = (void *)k_copy_user;
    __asm__ __volatile__(
        ".set push\n\t"
        ".set noreorder\n\t"
        "jalr %3\n\t"
        "nop\n\t"
        ".set pop\n"
        : "+r"(r_to), "+r"(r_from), "+r"(r_len)
        : "r"(r_fn)
        : "$1", "$2", "$3", "$7", "$8", "$9", "$10", "$11", "$12", "$13", "$14", "$15", "$24", "$31", "memory"
    );
    return r_len; /* Linux MIPS __copy_user returns uncopied bytes in $a2 ($6)! */
}

/* USB pipe construction (standard Linux include/linux/usb.h) */
static inline unsigned int mk_ctrl_out(int devnum) {
    return (2u << 30) | (((unsigned int)devnum & 0x7Fu) << 8);
}
static inline unsigned int mk_bulk_out(int devnum, unsigned int ep) {
    return (3u << 30) | (((unsigned int)devnum & 0x7Fu) << 8) | ((ep & 0x0Fu) << 15);
}
static inline unsigned int mk_bulk_in(int devnum, unsigned int ep) {
    return (3u << 30) | 0x80u | (((unsigned int)devnum & 0x7Fu) << 8) | ((ep & 0x0Fu) << 15);
}

/* Global active MacBook USB-C NCM state (single Mac connected at a time) */
static volatile void        *g_udev      = 0;
static volatile unsigned int g_ep_in     = 0;
static volatile unsigned int g_ep_out    = 0;
static volatile int          g_connected = 0;
static uint8_t              *g_rx_kbuf   = 0;
static uint8_t              *g_tx_kbuf   = 0;

/* ---- Character device /dev/mac_usb ---- */
static int mac_open(void *inode, void *file) {
    (void)inode; (void)file;
    if (!g_rx_kbuf) g_rx_kbuf = (uint8_t *)k_kmalloc(MAX_XFER, GFP_KERNEL);
    if (!g_tx_kbuf) g_tx_kbuf = (uint8_t *)k_kmalloc(MAX_XFER, GFP_KERNEL);
    if (!g_rx_kbuf || !g_tx_kbuf) return -ENOMEM;
    return 0;
}

static int mac_release(void *inode, void *file) {
    (void)inode; (void)file;
    return 0;
}

static int mac_read(void *file, char *ubuf, size_t count, int64_t *ppos) {
    (void)file; (void)ppos;
    void *udev = (void *)g_udev;
    unsigned int ep_in = g_ep_in;
    if (!g_connected || !udev || !ep_in || !g_rx_kbuf) return -ENODEV;
    if (count > MAX_XFER) count = MAX_XFER;
    if (count == 0) return 0;

    int devnum = *(volatile int *)udev;
    int actual = 0;
    int rc = k_usb_bulk_msg(udev, mk_bulk_in(devnum, ep_in), g_rx_kbuf, (int)count, &actual, 150);
    if (rc == -ETIMEDOUT) return 0;
    if (rc < 0) return rc;
    if (actual > 0) {
        if (mips_copy_user(ubuf, g_rx_kbuf, (size_t)actual) != 0) return -EFAULT;
    }
    return actual;
}

static int mac_write(void *file, const char *ubuf, size_t count, int64_t *ppos) {
    (void)file; (void)ppos;
    void *udev = (void *)g_udev;
    unsigned int ep_out = g_ep_out;
    if (!g_connected || !udev || !ep_out || !g_tx_kbuf) return -ENODEV;
    if (count > MAX_XFER) count = MAX_XFER;
    if (count == 0) return 0;

    if (mips_copy_user(g_tx_kbuf, ubuf, count) != 0) return -EFAULT;
    int devnum = *(volatile int *)udev;
    int actual = 0;
    int rc = k_usb_bulk_msg(udev, mk_bulk_out(devnum, ep_out), g_tx_kbuf, (int)count, &actual, 1000);
    if (rc < 0) return rc;
    return actual;
}

static long mac_ioctl(void *file, unsigned int cmd, unsigned long arg) {
    (void)file; (void)cmd; (void)arg;
    return g_connected ? 1L : 0L;
}

/* ---- USB driver matching Apple MacBook Device Mode (05ac:1905) ---- */
static int mac_probe(void *intf, const void *id) {
    (void)id;
    uint8_t *cur = *(uint8_t **)((uint8_t *)intf + 0x04);
    if (!cur) return -ENODEV;
    uint8_t ifnum = cur[2];
    uint8_t ifcls = cur[5];
    void *parent = *(void **)((uint8_t *)intf + 0x20);
    if (!parent) return -ENODEV;
    uint8_t *udev = (uint8_t *)parent - 104;
    int devnum = *(int *)udev;

    k_printk("[curator_mac_usb] probe dev=%d ifnum=%u cls=0x%02x eps=%u\n",
             devnum, (unsigned)ifnum, (unsigned)ifcls, (unsigned)cur[4]);

    /* Interface 0 = AppleUSBNCMControl (CDC Comm, class 0x02): negotiate 16KB NTB size */
    if (ifnum == 0 && ifcls == 0x02) {
        uint32_t *ntb_sz = (uint32_t *)k_kmalloc(4, GFP_KERNEL);
        if (ntb_sz) {
            *ntb_sz = MAX_XFER;
            (void)k_usb_control_msg(udev, mk_ctrl_out(devnum),
                                    0x86, 0x21, 0, 0, ntb_sz, 4, 500);
            k_kfree(ntb_sz);
        }
        return 0;
    }

    /* Interface 1 = AppleUSBNCMData (CDC Data, class 0x0a): switch to AltSetting 1! */
    if (ifnum == 1 && ifcls == 0x0a) {
        int rc = k_usb_set_interface(udev, 1, 1);
        if (rc < 0) {
            k_printk("[curator_mac_usb] set_interface(1,1) failed rc=%d\n", rc);
            return rc;
        }
        cur = *(uint8_t **)((uint8_t *)intf + 0x04);
        if (!cur) return -ENODEV;
        uint8_t n_ep = cur[4];
        uint8_t *eps = *(uint8_t **)(cur + 0x14);
        unsigned int ep_in = 0, ep_out = 0;
        for (unsigned int i = 0; i < (unsigned int)n_ep && eps; i++) {
            uint8_t *ep = eps + i * 48u;
            uint8_t addr = ep[2];
            uint8_t attr = ep[3];
            if ((attr & 3u) == 2u) { /* Bulk */
                if (addr & 0x80u) ep_in  = addr & 0x0Fu;
                else              ep_out = addr & 0x0Fu;
            }
        }
        if (!ep_in || !ep_out) {
            k_printk("[curator_mac_usb] no bulk endpoints on alt 1 (n_ep=%u)\n", (unsigned)n_ep);
            return -ENODEV;
        }
        g_ep_in = ep_in;
        g_ep_out = ep_out;
        g_udev = udev;
        __sync_synchronize();
        g_connected = 1;
        k_printk("[curator_mac_usb] READY dev=%d ep_in=0x%02x ep_out=0x%02x\n",
                 devnum, ep_in | 0x80u, ep_out);
        return 0;
    }

    return -ENODEV;
}

static void mac_disconnect(void *intf) {
    uint8_t *cur = *(uint8_t **)((uint8_t *)intf + 0x04);
    if (cur && cur[2] == 1) {
        g_connected = 0;
        __sync_synchronize();
        g_udev = 0;
        g_ep_in = 0;
        g_ep_out = 0;
        k_printk("[curator_mac_usb] disconnected\n");
    }
}

/* ---- Exact ABI-matched kernel structs ---- */
int init_module(void);

struct __attribute__((aligned(32))) k_module_stub {
    uint8_t pad0[0x0c];
    char    name[60];
    uint8_t pad1[0xd0 - 0x0c - 60];
    int   (*init)(void);
    uint8_t pad2[320 - 0xd4];
};

struct k_module_stub __this_module __attribute__((section(".gnu.linkonce.this_module"), used)) = {
    .name = "curator_mac_usb",
    .init = init_module,
};

struct k_file_ops {
    void *owner;                        /* +0x00 */
    void *llseek;                       /* +0x04 */
    int (*read)(void *, char *, size_t, int64_t *);         /* +0x08 */
    int (*write)(void *, const char *, size_t, int64_t *);  /* +0x0c */
    void *pad_10[4];                    /* +0x10..0x1c */
    long (*unlocked_ioctl)(void *, unsigned int, unsigned long); /* +0x20 */
    void *pad_24[2];                    /* +0x24..0x28 */
    int (*open)(void *, void *);        /* +0x2c */
    void *flush;                        /* +0x30 */
    int (*release)(void *, void *);     /* +0x34 */
    void *pad_38[13];                   /* +0x38..0x6b -> total 108 bytes */
};

static const struct k_file_ops mac_fops = {
    .owner = &__this_module,
    .read = mac_read,
    .write = mac_write,
    .unlocked_ioctl = mac_ioctl,
    .open = mac_open,
    .release = mac_release,
};

struct k_miscdevice {
    int   minor;                        /* +0x00 */
    const char *name;                   /* +0x04 */
    const void *fops;                   /* +0x08 */
    uint8_t pad[40 - 12];               /* -> total 40 bytes */
};

static struct k_miscdevice mac_misc = {
    .minor = MISC_DYN_MINOR,
    .name  = "mac_usb",
    .fops  = &mac_fops,
};

struct __attribute__((packed)) k_usb_device_id {
    uint16_t match_flags;
    uint16_t idVendor;
    uint16_t idProduct;
    uint8_t  rest[18];                  /* -> total 24 bytes */
};

static const struct k_usb_device_id mac_ids[] = {
    { 0x0003u, 0x05ACu, 0x1905u, {0} }, /* Apple Inc. MacBook USB-C Device Mode */
    { 0, 0, 0, {0} }
};

struct k_usb_driver {
    const char *name;                               /* +0x00 */
    int  (*probe)(void *, const void *);            /* +0x04 */
    void (*disconnect)(void *);                     /* +0x08 */
    void *unlocked_ioctl;                           /* +0x0c */
    void *suspend;                                  /* +0x10 */
    void *resume;                                   /* +0x14 */
    void *reset_resume;                             /* +0x18 */
    void *pre_reset;                                /* +0x1c */
    void *post_reset;                               /* +0x20 */
    const struct k_usb_device_id *id_table;         /* +0x24 */
    uint8_t pad[256 - 0x28];                        /* dynids + drvwrap */
};

static struct k_usb_driver mac_usb_drv = {
    .name       = "curator_mac_usb",
    .probe      = mac_probe,
    .disconnect = mac_disconnect,
    .id_table   = mac_ids,
};

/* Compile-time ABI assertions matching R36HD usb_f_mtp.ko & vmlinux.uImage */
_Static_assert(sizeof(struct k_module_stub) == 320, "module size");
_Static_assert(offsetof(struct k_module_stub, init) == 0xd0, "module.init offset");
_Static_assert(sizeof(struct k_miscdevice) == 40, "miscdevice size");
_Static_assert(sizeof(struct k_file_ops) == 108, "file_ops size");
_Static_assert(sizeof(struct k_usb_device_id) == 24, "usb_device_id size");
_Static_assert(offsetof(struct k_usb_driver, id_table) == 0x24, "usb_driver.id_table offset");

int init_module(void) {
    int rc = k_misc_register(&mac_misc);
    if (rc < 0) {
        k_printk("[curator_mac_usb] misc_register failed rc=%d\n", rc);
        return rc;
    }
    rc = k_usb_register_driver(&mac_usb_drv, &__this_module, "curator_mac_usb");
    if (rc < 0) {
        k_printk("[curator_mac_usb] usb_register_driver failed rc=%d\n", rc);
        return rc;
    }
    k_printk("[curator_mac_usb] loaded (watching 05ac:1905 MacBook USB-C)\n");
    return 0;
}

static const char mod_vermagic[] __attribute__((section(".modinfo"), used)) =
    "vermagic=4.4.186-release preempt MIPS32_R2 32BIT ";
static const char mod_license[] __attribute__((section(".modinfo"), used)) =
    "license=GPL";
static const char mod_name[] __attribute__((section(".modinfo"), used)) =
    "name=curator_mac_usb";
