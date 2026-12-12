#include <stdint.h>
#include <stddef.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef u32      dma_addr_t;
typedef u32      gfp_t;

#define GFP_ATOMIC  0x20u
#define GFP_KERNEL  0xd0u
#define USB_SPEED_SUPER 5

struct list_head {
    struct list_head *next, *prev;
};

struct usb_ctrlrequest {
    u8  bRequestType;
    u8  bRequest;
    u16 wValue;
    u16 wIndex;
    u16 wLength;
} __attribute__((packed));

struct usb_ep;
struct usb_request;
struct usb_gadget;
struct usb_gadget_driver;

struct usb_ep_ops {
    int  (*enable)(struct usb_ep *ep, const void *desc);
    int  (*disable)(struct usb_ep *ep);
    struct usb_request *(*alloc_request)(struct usb_ep *ep, gfp_t gfp_flags);
    void (*free_request)(struct usb_ep *ep, struct usb_request *req);
    int  (*queue)(struct usb_ep *ep, struct usb_request *req, gfp_t gfp_flags);
    int  (*dequeue)(struct usb_ep *ep, struct usb_request *req);
    int  (*set_halt)(struct usb_ep *ep, int value);
    int  (*set_wedge)(struct usb_ep *ep);
    int  (*fifo_status)(struct usb_ep *ep);
    void (*fifo_flush)(struct usb_ep *ep);
};

/* Offsets verified directly against libcomposite.ko and vmlinux.bin */
struct usb_ep {
    void *driver_data;              /* +0x00 */
    const char *name;               /* +0x04 */
    const struct usb_ep_ops *ops;   /* +0x08 */
    struct list_head ep_list;       /* +0x0c */
    u16 maxpacket;                  /* +0x14 */
    u16 max_streams;                /* +0x16 */
    u16 reserved;                   /* +0x18 */
    u8  mult_maxburst;              /* +0x1a: bits 6:2 = maxburst (dwc3 subtracts 1) */
    u8  address;                    /* +0x1b */
    const void *desc;               /* +0x1c */
    const void *comp_desc;          /* +0x20 */
};

struct usb_request {
    void *buf;                      /* +0x00 */
    unsigned length;                /* +0x04 */
    dma_addr_t dma;                 /* +0x08 */
    void *sg;                       /* +0x0c */
    unsigned num_sgs;               /* +0x10 */
    unsigned num_mapped_sgs;        /* +0x14 */
    u16 stream_id;                  /* +0x18 */
    u8  flags;                      /* +0x1a: bit1 = zero */
    u8  pad;                        /* +0x1b */
    void (*complete)(struct usb_ep *ep, struct usb_request *req); /* +0x1c */
    void *context;                  /* +0x20 */
    struct list_head list;          /* +0x24 */
    int status;                     /* +0x2c */
    unsigned actual;                /* +0x30 */
};

struct usb_gadget {
    struct work_struct_pad { u32 w[4]; } work; /* +0x00..0x0f */
    const void *ops;                /* +0x10 */
    struct usb_ep *ep0;             /* +0x14 */
    struct list_head ep_list;       /* +0x18 */
    int speed;                      /* +0x20 */
    int max_speed;                  /* +0x24 */
    int state;                      /* +0x28 */
    const char *name;               /* +0x2c */
    u8  dev_and_rest[128];          /* +0x30: struct device dev */
};

/* 88 bytes (0x58) verified against usb_composite_probe */
struct usb_gadget_driver {
    const char *function;           /* +0x00 */
    int max_speed;                  /* +0x04 */
    int (*bind)(struct usb_gadget *, struct usb_gadget_driver *); /* +0x08 */
    void (*unbind)(struct usb_gadget *);                          /* +0x0c */
    int (*setup)(struct usb_gadget *, const struct usb_ctrlrequest *); /* +0x10 */
    void (*disconnect)(struct usb_gadget *);                      /* +0x14 */
    void (*suspend)(struct usb_gadget *);                         /* +0x18 */
    void (*resume)(struct usb_gadget *);                          /* +0x1c */
    struct {
        const char *name;           /* +0x20 */
        void *bus;                  /* +0x24 */
        void *owner;                /* +0x28 */
        u8 rest[44];                /* +0x2c..0x57 */
    } driver;
};

/* Kernel exports */
extern int  usb_gadget_probe_driver(struct usb_gadget_driver *driver);
extern int  usb_gadget_unregister_driver(struct usb_gadget_driver *driver);
extern int  printk(const char *fmt, ...);
extern void *__kmalloc(size_t size, gfp_t flags);
extern void kfree(const void *objp);
extern void *__arm_ioremap(unsigned long phys_addr, size_t size, unsigned int mtype);
extern void __iounmap(volatile void *addr);
extern void msleep(unsigned int msecs);
extern void *kthread_create_on_node(int (*threadfn)(void *data), void *data, int node, const char *namefmt, ...);
extern int  wake_up_process(void *p);
extern void __migrate_disable(void);
extern void __migrate_enable(void);
extern void rt_spin_lock(void *lock);
extern void rt_spin_unlock(void *lock);
extern void *memcpy(void *dst, const void *src, size_t n);
extern void *memset(void *s, int c, size_t n);

int init_module(void);
void cleanup_module(void);

/* 316 bytes (0x13c) matching g_mass_storage.ko */
struct raw_module_layout {
    u32 pad0[3];
    char name[60];
    u8 pad1[116];   /* 0x48..0xbb */
    int (*init)(void);  /* 0xbc */
    u8 pad2[116];   /* 0xc0..0x133 */
    void (*exit)(void); /* 0x134 */
    u32 pad3;       /* 0x138 */
} __this_module __attribute__((section(".gnu.linkonce.this_module"), aligned(4))) = {
    .name = "raw_usb3",
    .init = init_module,
    .exit = cleanup_module,
};

static const char __modinfo_license[] __attribute__((section(".modinfo"), used)) = "license=GPL";
static const char __modinfo_vermagic[] __attribute__((section(".modinfo"), used)) =
    "vermagic=3.0.27_nl-rt106+ SMP preempt mod_unload ARMv7 ";

#define MAX_REQS  16
#define BUF_SIZE  (1024 * 1024)

static struct usb_gadget *g_gadget;
static struct usb_ep *g_ep_in;
static struct usb_request *g_ep0_req;
static u8 *g_ep0_buf;

static struct usb_request *g_reqs[MAX_REQS];
static u8 *g_bufs[MAX_REQS];
static dma_addr_t g_saved_dma[MAX_REQS];
static u32 g_n_reqs = 0;
static u32 g_buf_size = BUF_SIZE;
static volatile int g_use_fast_queue = 0;
static volatile int g_streaming = 0;
static volatile int g_configured = 0;
static volatile u32 g_completed_urbs = 0;
static volatile u8 *g_dwc3_regs = NULL;

/* Descriptors */
static u8 dev_desc[18] = {
    18,         /* bLength */
    0x01,       /* bDescriptorType: DEVICE */
    0x00, 0x03, /* bcdUSB: 3.00 */
    0x00,       /* bDeviceClass */
    0x00,       /* bDeviceSubClass */
    0x00,       /* bDeviceProtocol */
    9,          /* bMaxPacketSize0: 512 (2^9) for SS */
    0x09, 0x12, /* idVendor: 0x1209 (pid.codes test) */
    0x30, 0x5A, /* idProduct: 0x5A30 */
    0x00, 0x01, /* bcdDevice: 1.00 */
    1,          /* iManufacturer */
    2,          /* iProduct */
    3,          /* iSerialNumber */
    1           /* bNumConfigurations */
};

static const u8 bos_desc[22] = {
    /* BOS */
    5, 0x0F, 22, 0, 2,
    /* USB 2.0 Extension */
    7, 0x10, 0x02, 0x02, 0x00, 0x00, 0x00,
    /* SuperSpeed Device Capability */
    10, 0x10, 0x03, 0x00, 0x0E, 0x00, 0x03, 0x0A, 0xFF, 0x07
};

static u8 ss_cfg_desc[31] = {
    /* Configuration */
    9, 0x02, 31, 0, 1, 1, 0, 0x80, 50,
    /* Interface */
    9, 0x04, 0, 0, 1, 0xFF, 0x00, 0x00, 0,
    /* Endpoint IN */
    7, 0x05, 0x81, 0x02, 0x00, 0x04, 0x00,
    /* SS Endpoint Companion: bMaxBurst = 15 (16 packets/burst) */
    6, 0x30, 15, 0, 0, 0
};

static u8 hs_cfg_desc[25] = {
    /* Configuration */
    9, 0x02, 25, 0, 1, 1, 0, 0x80, 50,
    /* Interface */
    9, 0x04, 0, 0, 1, 0xFF, 0x00, 0x00, 0,
    /* Endpoint IN */
    7, 0x05, 0x81, 0x02, 0x00, 0x02, 0x00
};

static const u8 str_lang[4] = { 4, 0x03, 0x09, 0x04 };
static const u8 str_mfg[10] = { 10, 0x03, 'S',0,'o',0,'n',0,'y',0 };
static const u8 str_prod[18] = { 18, 0x03, 'R',0,'a',0,'w',0,'U',0,'S',0,'B',0,'3',0,'0',0 };
static const u8 str_ser[10] = { 10, 0x03, '0',0,'0',0,'0',0,'1',0 };

/* MS OS 1.0 String Descriptor (index 0xEE) + Extended Compat ID */
static const u8 str_msft[18] = {
    18, 0x03, 'M',0,'S',0,'F',0,'T',0,'1',0,'0',0,'0',0, 0x20, 0x00
};
static const u8 ms_compat_id[40] = {
    40, 0, 0, 0,        /* dwLength */
    0x00, 0x01,         /* bcdVersion = 1.00 */
    0x04, 0x00,         /* wIndex = 4 (Extended Compat ID) */
    1, 0,0,0,0,0,0,0,   /* bCount = 1 */
    0, 1,               /* bFirstInterfaceNumber = 0, reserved = 1 */
    'W','I','N','U','S','B',0,0, /* compatibleID */
    0,0,0,0,0,0,0,0,    /* subCompatibleID */
    0,0,0,0,0,0         /* reserved */
};

static void tune_dwc3_regs(void) {
    if (!g_dwc3_regs) return;
    *(volatile u32 *)(g_dwc3_regs + 0xc100) = 0x0000000f; /* GSBUSCFG0: INCR4/8/16 */
    *(volatile u32 *)(g_dwc3_regs + 0xc104) = 0x00000f00; /* GSBUSCFG1: PIPETRANSLIMIT=15 */
    *(volatile u32 *)(g_dwc3_regs + 0xc304) = 0x00420700; /* GTXFIFOSIZ(1): 14336 B */
    *(volatile u32 *)(g_dwc3_regs + 0xc308) = 0x07420042;
    *(volatile u32 *)(g_dwc3_regs + 0xc30c) = 0x07840042;
}

static void ep0_complete(struct usb_ep *ep, struct usb_request *req) {
    (void)ep; (void)req;
}

static int fast_ep_queue(struct usb_ep *ep, struct usb_request *req) {
    u8 *dep = (u8 *)ep;
    u8 *dreq = (u8 *)req;
    u8 *dwc = *(u8 **)(dep + 0x48);
    void *lock;
    struct list_head *req_list = (struct list_head *)(dep + 0x24);
    struct list_head *r_node = (struct list_head *)(dreq + 0x34);
    struct list_head *tail;
    u32 flags;
    int rc = 0;
    int (*kick)(void *dep, u16 frame, int start_new) = (int (*)(void *, u16, int))0x602b4cc8ul;

    if (!*(void **)(dep + 0x1c)) return -108;
    if (!*(u32 *)(dwc + 0x170)) return -108;

    lock = dwc + 0x70;
    __migrate_disable();
    rt_spin_lock(lock);

    if (!*(void **)(dep + 0x1c)) {
        rc = -108;
        goto out;
    }

    *(u32 *)(dreq + 0x30) = 0;     /* actual = 0 */
    *(int *)(dreq + 0x2c) = -115;  /* status = -EINPROGRESS */
    {
        u8 dir = (*(u8 *)(dep + 0x70)) & 1u;
        *(u8 *)(dreq + 0x50) = (*(u8 *)(dreq + 0x50) & ~1u) | dir;
    }
    *(u8 *)(dreq + 0x44) = *(u8 *)(dep + 0x54); /* epnum */

    /* list_add_tail(&dreq->list, &dep->request_list) */
    tail = req_list->prev;
    req_list->prev = r_node;
    r_node->next = req_list;
    r_node->prev = tail;
    tail->next = r_node;

    flags = *(u32 *)(dep + 0x4c);
    if (!(flags & 0x10u)) {
        rc = kick(dep, 0, 1);
    } else if (flags & 0x20u) {
        rc = kick(dep, 0, 1);
        if (rc == 0) {
            *(u32 *)(dep + 0x4c) &= ~0x20u;
        }
    }
    if (rc == -16) rc = 0;
out:
    rt_spin_unlock(lock);
    __migrate_enable();
    return rc;
}

static void bulk_in_complete(struct usb_ep *ep, struct usb_request *req) {
    u32 idx = (u32)(uintptr_t)req->context;
    if (req->status != 0 || !g_streaming) {
        return;
    }
    g_completed_urbs++;
    req->length = g_buf_size;
    if (g_use_fast_queue && g_saved_dma[idx]) {
        req->dma = g_saved_dma[idx];
        fast_ep_queue(ep, req);
    } else {
        req->dma = 0;
        ep->ops->queue(ep, req, GFP_ATOMIC);
    }
}

static void stop_streaming(void) {
    g_streaming = 0;
    if (g_configured && g_ep_in) {
        g_ep_in->ops->disable(g_ep_in);
        g_configured = 0;
    }
}

static int start_streaming(void) {
    u32 i;
    int rc;
    int is_ss = (g_gadget->speed >= USB_SPEED_SUPER);
    const u8 *ep_desc = is_ss ? &ss_cfg_desc[18] : &hs_cfg_desc[18];

    if (g_configured) {
        stop_streaming();
    }

    /* CRITICAL: force ep->maxburst = 16 -> dwc3 DEPCFG0.BurstSize = 15 */
    g_ep_in->maxpacket = is_ss ? 1024 : 512;
    g_ep_in->mult_maxburst = (16u << 2);
    g_ep_in->desc = ep_desc;
    g_ep_in->comp_desc = is_ss ? &ss_cfg_desc[25] : NULL;

    rc = g_ep_in->ops->enable(g_ep_in, ep_desc);
    if (rc < 0) {
        printk("raw_usb3: ep enable failed %d\n", rc);
        return rc;
    }

    tune_dwc3_regs();
    g_configured = 1;
    g_streaming = 1;
    g_completed_urbs = 0;

    for (i = 0; i < g_n_reqs; i++) {
        g_reqs[i]->buf = g_bufs[i];
        g_reqs[i]->dma = 0;
        g_reqs[i]->length = g_buf_size;
        g_reqs[i]->complete = bulk_in_complete;
        g_reqs[i]->context = (void *)(uintptr_t)i;
        g_reqs[i]->flags = 0;
        rc = g_ep_in->ops->queue(g_ep_in, g_reqs[i], GFP_ATOMIC);
        if (rc < 0) {
            printk("raw_usb3: queue[%u] failed %d\n", i, rc);
            break;
        }
        g_saved_dma[i] = g_reqs[i]->dma;
    }
    printk("raw_usb3: streaming started speed=%d n_reqs=%u buf=%u dma0=0x%08x\n",
           g_gadget->speed, g_n_reqs, g_buf_size, g_saved_dma[0]);
    return 0;
}

static int raw_setup(struct usb_gadget *gadget, const struct usb_ctrlrequest *ctrl) {
    const void *src = NULL;
    u32 len = 0;
    u16 wValue = ctrl->wValue;
    u16 wIndex = ctrl->wIndex;
    u16 wLength = ctrl->wLength;

    if ((ctrl->bRequestType & 0x60) == 0x00) {
        /* Standard request */
        switch (ctrl->bRequest) {
        case 0x06: { /* GET_DESCRIPTOR */
            u8 dtype = (u8)(wValue >> 8);
            u8 didx  = (u8)(wValue & 0xFF);
            if (dtype == 0x01) { /* DEVICE */
                if (gadget->speed >= USB_SPEED_SUPER) {
                    dev_desc[2] = 0x00; dev_desc[3] = 0x03; dev_desc[7] = 9;
                } else {
                    dev_desc[2] = 0x00; dev_desc[3] = 0x02; dev_desc[7] = 64;
                }
                src = dev_desc; len = sizeof(dev_desc);
            } else if (dtype == 0x02) { /* CONFIG */
                if (gadget->speed >= USB_SPEED_SUPER) {
                    src = ss_cfg_desc; len = sizeof(ss_cfg_desc);
                } else {
                    src = hs_cfg_desc; len = sizeof(hs_cfg_desc);
                }
            } else if (dtype == 0x0F) { /* BOS */
                src = bos_desc; len = sizeof(bos_desc);
            } else if (dtype == 0x03) { /* STRING */
                if (didx == 0)      { src = str_lang; len = sizeof(str_lang); }
                else if (didx == 1) { src = str_mfg;  len = sizeof(str_mfg); }
                else if (didx == 2) { src = str_prod; len = sizeof(str_prod); }
                else if (didx == 3) { src = str_ser;  len = sizeof(str_ser); }
                else if (didx == 0xEE) { src = str_msft; len = sizeof(str_msft); }
            }
            break;
        }
        case 0x09: /* SET_CONFIGURATION */
            if (wValue == 0) {
                stop_streaming();
            } else {
                start_streaming();
            }
            g_ep0_req->buf = g_ep0_buf;
            g_ep0_req->dma = 0;
            g_ep0_req->length = 0;
            g_ep0_req->flags = 0;
            return gadget->ep0->ops->queue(gadget->ep0, g_ep0_req, GFP_ATOMIC);
        case 0x0B: /* SET_INTERFACE */
            g_ep0_req->buf = g_ep0_buf;
            g_ep0_req->dma = 0;
            g_ep0_req->length = 0;
            g_ep0_req->flags = 0;
            return gadget->ep0->ops->queue(gadget->ep0, g_ep0_req, GFP_ATOMIC);
        default:
            break;
        }
    } else if ((ctrl->bRequestType & 0x60) == 0x40) {
        /* Vendor requests */
        if (ctrl->bRequestType == 0xC0 && ctrl->bRequest == 0x20 && wIndex == 0x0004) {
            src = ms_compat_id; len = sizeof(ms_compat_id);
        } else if (ctrl->bRequestType == 0x40 && ctrl->bRequest == 0x22 && g_dwc3_regs) {
            /* Set GTXTHRCFG (0xc108) = ((u32)wValue << 16) | wIndex */
            u32 val = ((u32)wValue << 16) | (u32)wIndex;
            *(volatile u32 *)(g_dwc3_regs + 0xc108) = val;
            g_ep0_req->buf = g_ep0_buf;
            g_ep0_req->dma = 0;
            g_ep0_req->length = 0;
            g_ep0_req->flags = 0;
            return gadget->ep0->ops->queue(gadget->ep0, g_ep0_req, GFP_ATOMIC);
        } else if (ctrl->bRequestType == 0x40 && ctrl->bRequest == 0x23) {
            /* Toggle fast_queue (wValue & 1) */
            g_use_fast_queue = (wValue & 1) ? 1 : 0;
            g_ep0_req->buf = g_ep0_buf;
            g_ep0_req->dma = 0;
            g_ep0_req->length = 0;
            g_ep0_req->flags = 0;
            return gadget->ep0->ops->queue(gadget->ep0, g_ep0_req, GFP_ATOMIC);
        } else if (ctrl->bRequestType == 0xC0 && ctrl->bRequest == 0x24 && g_dwc3_regs) {
            /* Return 32 bytes telemetry + DWC3 registers */
            static u32 info[8];
            info[0] = g_completed_urbs;
            info[1] = g_buf_size;
            info[2] = g_n_reqs;
            info[3] = *(volatile u32 *)(g_dwc3_regs + 0xc100);
            info[4] = *(volatile u32 *)(g_dwc3_regs + 0xc104);
            info[5] = *(volatile u32 *)(g_dwc3_regs + 0xc108);
            info[6] = *(volatile u32 *)(g_dwc3_regs + 0xc2c0);
            info[7] = *(volatile u32 *)(g_dwc3_regs + 0xc304);
            src = info; len = sizeof(info);
        }
    }

    if (!src) {
        return -95; /* -EOPNOTSUPP */
    }
    if (len > wLength) len = wLength;
    memcpy(g_ep0_buf, src, len);
    g_ep0_req->buf = g_ep0_buf;
    g_ep0_req->dma = 0;
    g_ep0_req->length = len;
    g_ep0_req->flags = (len < wLength) ? 0x02 : 0x00; /* zero bit */
    return gadget->ep0->ops->queue(gadget->ep0, g_ep0_req, GFP_ATOMIC);
}

static void raw_disconnect(struct usb_gadget *gadget) {
    (void)gadget;
    stop_streaming();
}

static int str_has_in(const char *s) {
    /* match ep1in / ep2in etc, skip ep0 */
    if (!s || (s[0] == 'e' && s[1] == 'p' && s[2] == '0')) return 0;
    while (*s) {
        if (s[0] == 'i' && s[1] == 'n' && s[2] == '\0') return 1;
        s++;
    }
    return 0;
}

static int alloc_pool_buffers(void) {
    static const u32 cfg_reqs[8]  = { 4, 2, 8, 4, 8, 4, 16, 16 };
    static const u32 cfg_sizes[8] = {
        1024*1024, 1024*1024, 512*1024, 512*1024,
        256*1024, 256*1024, 128*1024, 64*1024
    };
    int c, ok = 0;
    u32 idx;
    if (g_bufs[0]) return 0;
    g_ep0_buf = (u8 *)__kmalloc(4096, GFP_KERNEL);
    if (!g_ep0_buf) return -12;
    for (c = 0; c < 8; c++) {
        g_n_reqs = cfg_reqs[c];
        g_buf_size = cfg_sizes[c];
        ok = 1;
        for (idx = 0; idx < g_n_reqs; idx++) {
            g_bufs[idx] = (u8 *)__kmalloc(g_buf_size, GFP_KERNEL);
            if (!g_bufs[idx]) {
                ok = 0;
                break;
            }
        }
        if (ok) break;
        for (idx = 0; idx < g_n_reqs; idx++) {
            if (g_bufs[idx]) {
                kfree(g_bufs[idx]);
                g_bufs[idx] = NULL;
            }
        }
    }
    if (!ok) return -12;
    for (idx = 0; idx < g_n_reqs; idx++) {
        memset(g_bufs[idx], 0x5A, g_buf_size);
    }
    return 0;
}

static int raw_bind(struct usb_gadget *gadget, struct usb_gadget_driver *driver) {
    struct list_head *pos;
    u32 idx;
    (void)driver;

    g_gadget = gadget;
    if (!g_dwc3_regs) {
        g_dwc3_regs = (volatile u8 *)__arm_ioremap(0xf0200000ul, 0x10000, 0);
    }

    if (alloc_pool_buffers() < 0) {
        printk("raw_usb3: kmalloc failed\n");
        return -12;
    }
    g_ep0_req = gadget->ep0->ops->alloc_request(gadget->ep0, GFP_KERNEL);
    if (!g_ep0_req) return -12;
    g_ep0_req->complete = ep0_complete;

    for (pos = gadget->ep_list.next; pos != &gadget->ep_list; pos = pos->next) {
        struct usb_ep *ep = (struct usb_ep *)((u8 *)pos - offsetof(struct usb_ep, ep_list));
        if (str_has_in(ep->name)) {
            g_ep_in = ep;
            break;
        }
    }
    if (!g_ep_in) {
        printk("raw_usb3: no bulk IN ep found\n");
        return -19;
    }

    /* Patch endpoint address in descriptors (parse from ep->name if address==0) */
    {
        u8 ep_num = g_ep_in->address & 0x0f;
        if (ep_num == 0 && g_ep_in->name && g_ep_in->name[2] >= '1' && g_ep_in->name[2] <= '9') {
            ep_num = (u8)(g_ep_in->name[2] - '0');
        }
        if (ep_num == 0) ep_num = 1;
        g_ep_in->address = ep_num | 0x80;
        g_ep_in->driver_data = g_ep_in;
        ss_cfg_desc[20] = ep_num | 0x80;
        hs_cfg_desc[20] = ep_num | 0x80;
    }

    for (idx = 0; idx < g_n_reqs; idx++) {
        g_reqs[idx] = g_ep_in->ops->alloc_request(g_ep_in, GFP_KERNEL);
        if (!g_reqs[idx]) return -12;
    }

    /* DWC3 tuning deferred until SET_CONFIGURATION (start_streaming) */
    printk("raw_usb3: bound ep=%s addr=0x%02x n_reqs=%u buf_size=%u\n",
           g_ep_in->name, g_ep_in->address | 0x80, g_n_reqs, g_buf_size);
    return 0;
}

static void raw_unbind(struct usb_gadget *gadget) {
    u32 i;
    (void)gadget;
    stop_streaming();
    for (i = 0; i < MAX_REQS; i++) {
        if (g_reqs[i] && g_ep_in) g_ep_in->ops->free_request(g_ep_in, g_reqs[i]);
        if (g_bufs[i]) kfree(g_bufs[i]);
        g_reqs[i] = NULL;
        g_bufs[i] = NULL;
        g_saved_dma[i] = 0;
    }
    if (g_ep0_req && g_gadget) g_gadget->ep0->ops->free_request(g_gadget->ep0, g_ep0_req);
    if (g_ep0_buf) kfree(g_ep0_buf);
    g_ep0_buf = NULL;
    if (g_dwc3_regs) __iounmap(g_dwc3_regs);
    g_dwc3_regs = NULL;
}

static struct usb_gadget_driver raw_driver = {
    .function   = "raw_usb3",
    .max_speed  = USB_SPEED_SUPER,
    .bind       = raw_bind,
    .unbind     = raw_unbind,
    .setup      = raw_setup,
    .disconnect = raw_disconnect,
    .driver     = {
        .name  = "raw_usb3",
        .owner = &__this_module,
    },
};

#define GADGETCORE_DRV_ADDR 0x60522facul
#define UDC_LIST_ADDR       0x604ed244ul

static struct usb_gadget_driver g_saved_gc_drv;
static int g_hooked_gc = 0;

static int dwc3_run_stop(void *dwc, int is_on) {
    int (*fn)(void *dwc, int is_on) = (int (*)(void *, int))0x602b2df4ul;
    return fn(dwc, is_on);
}

static int raw_switch_thread(void *unused) {
    struct list_head *udc_list = (struct list_head *)UDC_LIST_ADDR;
    struct list_head *pos;
    struct usb_gadget *gadget = NULL;
    struct usb_gadget_driver *gc = (struct usb_gadget_driver *)GADGETCORE_DRV_ADDR;
    u8 *dwc;
    int rc;
    (void)unused;

    msleep(3000);

    if (udc_list->next == udc_list) {
        printk("raw_usb3: udc_list empty\n");
        return -19;
    }
    {
        u8 *udc = (u8 *)udc_list->next - 0x128;
        gadget = *(struct usb_gadget **)(udc + 0x04);
    }
    if (!gadget || !gadget->ops || !gadget->ep0) {
        printk("raw_usb3: invalid gadget %p\n", gadget);
        return -19;
    }
    dwc = (u8 *)gadget - 0x150;

    printk("raw_usb3: taking over gadget %p (%s) speed=%d\n",
           gadget, gadget->name ? gadget->name : "?", gadget->speed);

    /* 1. Pre-allocate RAM buffers before disconnecting USB (without touching live ep->driver_data!) */
    rc = alloc_pool_buffers();
    if (rc < 0) {
        printk("raw_usb3: alloc_pool_buffers failed %d\n", rc);
        return rc;
    }

    /* 2. Stop DCTL.RUN_STOP without disabling EP0; wait 900ms for clean xHCI disconnect */
    rc = dwc3_run_stop(dwc, 0);
    printk("raw_usb3: run_stop(0) rc=%d\n", rc);
    msleep(900);

    /* 3. Disable any bulk endpoints left enabled by previous gadget */
    for (pos = gadget->ep_list.next; pos != &gadget->ep_list; pos = pos->next) {
        struct usb_ep *ep = (struct usb_ep *)((u8 *)pos - offsetof(struct usb_ep, ep_list));
        if (ep->desc && ep->ops && ep->ops->disable) {
            ep->ops->disable(ep);
            ep->desc = NULL;
            ep->comp_desc = NULL;
        }
    }

    /* 4. Now safely bind ep1in and requests */
    rc = raw_bind(gadget, &raw_driver);
    if (rc < 0) {
        printk("raw_usb3: raw_bind failed %d\n", rc);
        dwc3_run_stop(dwc, 1);
        return rc;
    }

    /* 5. Redirect usb_gadgetcore dispatcher table at 0x60522fac */
    memcpy(&g_saved_gc_drv, gc, sizeof(g_saved_gc_drv));
    gc->bind = raw_bind;
    gc->unbind = raw_unbind;
    gc->setup = raw_setup;
    gc->disconnect = raw_disconnect;
    gc->suspend = NULL;
    gc->resume = NULL;
    g_hooked_gc = 1;

    /* 5. Reset USB address (SS conndone does NOT fire USBRST!), state, and EP0 state */
    if (g_dwc3_regs) {
        u32 dcfg = *(volatile u32 *)(g_dwc3_regs + 0xc700);
        dcfg &= ~0x3f8u; /* clear DCFG.DEVADDR[9:3] so DWC3 listens on Address 0 */
        *(volatile u32 *)(g_dwc3_regs + 0xc700) = dcfg;
    }
    *(u32 *)(dwc + 0x178) = 5; /* gadget->state = USB_STATE_DEFAULT (not CONFIGURED=7) */
    *(u32 *)(dwc + 0x2e0) = 1; /* dwc->ep0state = EP0_SETUP_PHASE */
    *(u8 *)(dwc + 0x2d8) &= ~((1u << 2) | (1u << 4) | (1u << 5)); /* clear three_stage/bounced/delayed */
    {
        u8 *ep0out = *(u8 **)(dwc + 0xd0);
        u32 e0f = ep0out ? *(u32 *)(ep0out + 0x4c) : 0;
        u32 dcfg_now = g_dwc3_regs ? *(volatile u32 *)(g_dwc3_regs + 0xc700) : 0;
        printk("raw_usb3: pre-run dcfg=0x%08x ep0out_flags=0x%08x st=%u ep0st=%u\n",
               dcfg_now, e0f, *(u32 *)(dwc + 0x178), *(u32 *)(dwc + 0x2e0));
        if (ep0out && !(e0f & 0x10u)) {
            void (*ep0_start)(void *dwc) = (void (*)(void *))0x602b6eb4ul;
            ep0_start(dwc);
        }
    }
    msleep(50);
    rc = dwc3_run_stop(dwc, 1);
    printk("raw_usb3: run_stop(1) rc=%d\n", rc);
    return 0;
}

int init_module(void) {
    void *t = kthread_create_on_node(raw_switch_thread, NULL, -1, "raw_usb3_sw");
    if ((unsigned long)t >= (unsigned long)-4095L) {
        return (int)(long)t;
    }
    wake_up_process(t);
    printk("raw_usb3: scheduled switch in 3s\n");
    return 0;
}

void cleanup_module(void) {
    if (g_hooked_gc && g_gadget) {
        struct usb_gadget_driver *gc = (struct usb_gadget_driver *)GADGETCORE_DRV_ADDR;
        u8 *dwc = (u8 *)g_gadget - 0x150;
        dwc3_run_stop(dwc, 0);
        raw_unbind(g_gadget);
        memcpy(gc, &g_saved_gc_drv, sizeof(g_saved_gc_drv));
        g_hooked_gc = 0;
        dwc3_run_stop(dwc, 1);
    } else {
        usb_gadget_unregister_driver(&raw_driver);
    }
    printk("raw_usb3: exit urbs=%u\n", g_completed_urbs);
}
