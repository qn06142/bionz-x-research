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

struct usb_ep {
    void *driver_data;              /* +0x00 */
    const char *name;               /* +0x04 */
    const struct usb_ep_ops *ops;   /* +0x08 */
    struct list_head ep_list;       /* +0x0c */
    u16 maxpacket;                  /* +0x14 */
    u16 max_streams;                /* +0x16 */
    u16 reserved;                   /* +0x18 */
    u8  mult_maxburst;              /* +0x1a: bits 6:2 = maxburst */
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
    struct work_struct_pad { u32 w[4]; } work;
    const void *ops;                /* +0x10 */
    struct usb_ep *ep0;             /* +0x14 */
    struct list_head ep_list;       /* +0x18 */
    int speed;                      /* +0x20 */
    int max_speed;                  /* +0x24 */
    int state;                      /* +0x28 */
    const char *name;               /* +0x2c */
    u8  dev_and_rest[128];          /* +0x30 */
};

struct usb_gadget_driver {
    const char *function;           /* +0x00 */
    int max_speed;                  /* +0x04 */
    int (*bind)(struct usb_gadget *, struct usb_gadget_driver *);
    void (*unbind)(struct usb_gadget *);
    int (*setup)(struct usb_gadget *, const struct usb_ctrlrequest *);
    void (*disconnect)(struct usb_gadget *);
    void (*suspend)(struct usb_gadget *);
    void (*resume)(struct usb_gadget *);
    struct {
        const char *name;           /* +0x20 */
        void *bus;                  /* +0x24 */
        void *owner;                /* +0x28 */
        u8 rest[44];                /* +0x2c..0x57 */
    } driver;
};

/* Kernel exports */
extern int  usb_gadget_unregister_driver(struct usb_gadget_driver *driver);
extern int  printk(const char *fmt, ...);
extern void *__kmalloc(size_t size, gfp_t flags);
extern void kfree(const void *objp);
extern void *__arm_ioremap(unsigned long phys_addr, size_t size, unsigned int mtype);
extern void __iounmap(volatile void *addr);
extern void msleep(unsigned int msecs);
extern void *kthread_create_on_node(int (*threadfn)(void *data), void *data, int node, const char *namefmt, ...);
extern int  wake_up_process(void *p);
extern void *memcpy(void *dst, const void *src, size_t n);
extern void *memset(void *s, int c, size_t n);
extern void __migrate_disable(void);
extern void __migrate_enable(void);
extern void rt_spin_lock(void *lock);
extern void rt_spin_unlock(void *lock);

int init_module(void);
void cleanup_module(void);

struct raw_module_layout {
    u32 pad0[3];
    char name[60];
    u8 pad1[116];
    int (*init)(void);
    u8 pad2[116];
    void (*exit)(void);
    u32 pad3;
} __this_module __attribute__((section(".gnu.linkonce.this_module"), aligned(4))) = {
    .name = "raw_uvc",
    .init = init_module,
    .exit = cleanup_module,
};

static const char __modinfo_license[] __attribute__((section(".modinfo"), used)) = "license=GPL";
static const char __modinfo_vermagic[] __attribute__((section(".modinfo"), used)) =
    "vermagic=3.0.27_nl-rt106+ SMP preempt mod_unload ARMv7 ";

/* Supports 1280x720 YUY2 @ 240fps (4 chunks) and 1920x1080 YUY2 @ 100fps (9 chunks) via 460,812B SG payloads */
#define CHUNK_DATA      460800u
#define SEG_BYTES       57600u    /* 8 * 57600 = 460,800; fits order:4 (64KB) */
#define NUM_SEGS        8u
#define NUM_BUFS        16u       /* 2 banks of 8 * 57,600 = 921,600 B total */
#define UVC_HDR_LEN     12u
#define PAYLOAD_BYTES   (UVC_HDR_LEN + CHUNK_DATA) /* 460,812 */
#define N_INFLIGHT      3u        /* 3 * (1 + 8) = 27 TRBs <= 31 DWC3 TRBs */

struct scatterlist {
    u32 page_link;   /* +0x00: bit1 = SG_END (2) */
    u32 offset;      /* +0x04 */
    u32 length;      /* +0x08 */
    u32 dma_address; /* +0x0c */
};

static struct usb_gadget *g_gadget;
static struct usb_ep *g_ep_in;
static struct usb_request *g_ep0_req;
static u8 *g_ep0_buf;

static struct usb_request *g_reqs[N_INFLIGHT];
static volatile u8 g_in_flight[N_INFLIGHT];
static u8 *g_bufs[NUM_BUFS];
static dma_addr_t g_buf_dma[NUM_BUFS];
static u8 *g_hdrs[4];
static dma_addr_t g_hdr_dma[4];
static struct scatterlist g_sg[8][1u + NUM_SEGS];
static u32 g_sel_chunks = 4u;
static u32 g_chunks_per_frm = 4u;
static u32 g_next_chunk = 0;
static volatile int g_streaming = 0;
static volatile int g_configured = 0;
static volatile u32 g_completed_urbs = 0;
static volatile u32 g_ep0_pending_action = 0; /* 1=probe_set, 2=commit_set */
static volatile u8 *g_dwc3_regs = NULL;

/* Device Descriptor */
static u8 dev_desc[18] = {
    18,         /* bLength */
    0x01,       /* DEVICE */
    0x00, 0x03, /* bcdUSB: 3.00 */
    0xEF,       /* bDeviceClass: Misc */
    0x02,       /* bDeviceSubClass: Common */
    0x01,       /* bDeviceProtocol: IAD */
    9,          /* bMaxPacketSize0: 512 (2^9) */
    0x09, 0x12, /* idVendor: 0x1209 */
    0x31, 0x5A, /* idProduct: 0x5A31 (RawUVC30) */
    0x00, 0x01, /* bcdDevice: 1.00 */
    1, 2, 3, 1
};

static const u8 bos_desc[22] = {
    5, 0x0F, 22, 0, 2,
    7, 0x10, 0x02, 0x02, 0x00, 0x00, 0x00,
    10, 0x10, 0x03, 0x00, 0x0E, 0x00, 0x03, 0x0A, 0xFF, 0x07
};

/*
 * UVC 1.1 SuperSpeed Configuration Descriptor (Bulk VideoStreaming)
 *   Config (9) + IAD (8) + VC Iface (9) + VC[Header(13)+IT(17)+PU(12)+OT(9) = 51]
 *   + VS Iface (9) + VS[Hdr(14)+Fmt(27)+Frm720p(30)+Frm1080p(30)+Color(6) = 107]
 *   + EP IN (7) + SS Comp (6) = 206 bytes (HS = 200 bytes)
 */
#define VS_HDR_EP_OFF 92
#define SS_EP_OFF     193
#define SS_COMP_OFF   200
static u8 ss_cfg_desc[206] = {
    /* Configuration (9) */
    9, 0x02, 206, 0, 2, 1, 0, 0x80, 50,
    /* IAD (8) */
    8, 0x0B, 0, 2, 0x0E, 0x03, 0x00, 2,
    /* Interface 0: VideoControl (9) */
    9, 0x04, 0, 0, 0, 0x0E, 0x01, 0x00, 2,
    /* VC Header (13): bcdUVC=1.10, wTotalLength=51, 48MHz */
    13, 0x24, 0x01, 0x10, 0x01, 51, 0, 0x00, 0x6C, 0xDC, 0x02, 1, 1,
    /* Input Terminal: ITT_CAMERA (17) */
    17, 0x24, 0x02, 1, 0x01, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0,
    /* Processing Unit (12 bytes for UVC 1.1): ID=3, SourceID=1, bControlSize=2, bmControls=0, iProcessing=0, bmVideoStandards=0 */
    12, 0x24, 0x05, 3, 1, 0x00, 0x00, 2, 0x00, 0x00, 0, 0,
    /* Output Terminal: TT_STREAMING (9): ID=2, SourceID=3 */
    9, 0x24, 0x03, 2, 0x01, 0x01, 0, 3, 0,
    /* Interface 1 Alt 0: VideoStreaming Bulk (9) */
    9, 0x04, 1, 0, 1, 0x0E, 0x02, 0x00, 0,
    /* VS Input Header (14): wTotalLength=107, bEndpointAddress=0x81 @ offset 92, bTerminalLink=2 */
    14, 0x24, 0x01, 1, 107, 0, 0x81, 0, 2, 0, 0, 0, 1, 0,
    /* VS Format Uncompressed (27): YUY2 16bpp, bNumFrameDescriptors=2 */
    27, 0x24, 0x04, 1, 2,
    'Y','U','Y','2', 0x00,0x00, 0x10,0x00, 0x80,0x00, 0x00,0xAA,0x00,0x38,0x9B,0x71,
    16, 1, 0, 0, 0, 0,
    /* VS Frame 1 (30): 1280x720 @ 240fps (41666) */
    30, 0x24, 0x05, 1, 0x00,
    0x00, 0x05, 0xD0, 0x02, /* 1280 x 720 */
    0x00, 0x00, 0x80, 0x0E, /* dwMinBitRate */
    0x00, 0x00, 0xF0, 0xD2, /* dwMaxBitRate */
    0x00, 0x20, 0x1C, 0x00, /* dwMaxVideoFrameBufferSize: 1,843,200 */
    0xC2, 0xA2, 0x00, 0x00, /* dwDefaultFrameInterval: 41666 (240 fps) */
    1,
    0xC2, 0xA2, 0x00, 0x00,
    /* VS Frame 2 (30): 1920x1080 @ 100fps (100000) */
    30, 0x24, 0x05, 2, 0x00,
    0x80, 0x07, 0x38, 0x04, /* 1920 x 1080 */
    0x00, 0x00, 0x80, 0x0E, /* dwMinBitRate */
    0x00, 0x00, 0xC1, 0xC5, /* dwMaxBitRate */
    0x00, 0x48, 0x3F, 0x00, /* dwMaxVideoFrameBufferSize: 4,147,200 */
    0xA0, 0x86, 0x01, 0x00, /* dwDefaultFrameInterval: 100000 (100 fps) */
    1,
    0xA0, 0x86, 0x01, 0x00,
    /* Color Matching (6) */
    6, 0x24, 0x0D, 1, 1, 4,
    /* Endpoint IN (7) @ SS_EP_OFF=193 */
    7, 0x05, 0x81, 0x02, 0x00, 0x04, 0x00,
    /* SS Endpoint Companion (6) @ SS_COMP_OFF=200: bMaxBurst=15 */
    6, 0x30, 15, 0, 0, 0
};

#define HS_EP_OFF 193
static u8 hs_cfg_desc[200] = {
    9, 0x02, 200, 0, 2, 1, 0, 0x80, 50,
    8, 0x0B, 0, 2, 0x0E, 0x03, 0x00, 2,
    9, 0x04, 0, 0, 0, 0x0E, 0x01, 0x00, 2,
    13, 0x24, 0x01, 0x10, 0x01, 51, 0, 0x00, 0x6C, 0xDC, 0x02, 1, 1,
    17, 0x24, 0x02, 1, 0x01, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0,
    12, 0x24, 0x05, 3, 1, 0x00, 0x00, 2, 0x00, 0x00, 0, 0,
    9, 0x24, 0x03, 2, 0x01, 0x01, 0, 3, 0,
    9, 0x04, 1, 0, 1, 0x0E, 0x02, 0x00, 0,
    14, 0x24, 0x01, 1, 107, 0, 0x81, 0, 2, 0, 0, 0, 1, 0,
    27, 0x24, 0x04, 1, 2,
    'Y','U','Y','2', 0x00,0x00, 0x10,0x00, 0x80,0x00, 0x00,0xAA,0x00,0x38,0x9B,0x71,
    16, 1, 0, 0, 0, 0,
    30, 0x24, 0x05, 1, 0x00,
    0x00, 0x05, 0xD0, 0x02,
    0x00, 0x00, 0x80, 0x0E,
    0x00, 0x00, 0xF0, 0xD2,
    0x00, 0x20, 0x1C, 0x00,
    0xC2, 0xA2, 0x00, 0x00,
    1,
    0xC2, 0xA2, 0x00, 0x00,
    30, 0x24, 0x05, 2, 0x00,
    0x80, 0x07, 0x38, 0x04,
    0x00, 0x00, 0x80, 0x0E,
    0x00, 0x00, 0xC1, 0xC5,
    0x00, 0x48, 0x3F, 0x00,
    0xA0, 0x86, 0x01, 0x00,
    1,
    0xA0, 0x86, 0x01, 0x00,
    6, 0x24, 0x0D, 1, 1, 4,
    7, 0x05, 0x81, 0x02, 0x00, 0x02, 0x00
};

static const u8 str_lang[4]  = { 4, 0x03, 0x09, 0x04 };
static const u8 str_mfg[10]  = { 10, 0x03, 'S',0,'o',0,'n',0,'y',0 };
static const u8 str_prod[18] = { 18, 0x03, 'R',0,'a',0,'w',0,'U',0,'V',0,'C',0,'3',0,'0',0 };
static const u8 str_ser[10]  = { 10, 0x03, '0',0,'0',0,'0',0,'2',0 };

/* UVC 1.1 Probe/Commit control block (26 bytes) */
static u8 g_uvc_ctrl[26] = {
    0x01, 0x00,             /* bmHint = dwFrameInterval */
    1,                      /* bFormatIndex */
    1,                      /* bFrameIndex */
    0xC2, 0xA2, 0x00, 0x00, /* dwFrameInterval = 41666 (240 fps) */
    0x00, 0x00,
    0x00, 0x00,
    0x00, 0x00,
    0x00, 0x00,
    0x00, 0x00,
    0x00, 0x20, 0x1C, 0x00, /* dwMaxVideoFrameSize = 1,843,200 */
    (u8)(PAYLOAD_BYTES & 0xFFu),
    (u8)((PAYLOAD_BYTES >> 8) & 0xFFu),
    (u8)((PAYLOAD_BYTES >> 16) & 0xFFu),
    (u8)((PAYLOAD_BYTES >> 24) & 0xFFu) /* dwMaxPayloadTransferSize = 460,812 */
};

static void tune_dwc3_regs(void) {
    if (!g_dwc3_regs) return;
    *(volatile u32 *)(g_dwc3_regs + 0xc100) = 0x0000000f; /* GSBUSCFG0: INCR4/8/16 */
    *(volatile u32 *)(g_dwc3_regs + 0xc104) = 0x00000f00; /* GSBUSCFG1: PIPETRANSLIMIT=15 */
    *(volatile u32 *)(g_dwc3_regs + 0xc108) = 0x24100000; /* GTXTHRCFG: TX thr enable */
    *(volatile u32 *)(g_dwc3_regs + 0xc304) = 0x00420700; /* GTXFIFOSIZ(1): 14336 B */
    *(volatile u32 *)(g_dwc3_regs + 0xc308) = 0x07420042;
    *(volatile u32 *)(g_dwc3_regs + 0xc30c) = 0x07840042;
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

    *(u32 *)(dreq + 0x30) = 0;
    *(int *)(dreq + 0x2c) = -115;
    {
        u8 dir = (*(u8 *)(dep + 0x70)) & 1u;
        *(u8 *)(dreq + 0x50) = (*(u8 *)(dreq + 0x50) & ~1u) | dir;
    }
    *(u8 *)(dreq + 0x44) = *(u8 *)(dep + 0x54);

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

static int start_streaming(void);
static void stop_streaming(void);
static void bulk_in_complete(struct usb_ep *ep, struct usb_request *req);

static void ep0_complete(struct usb_ep *ep, struct usb_request *req) {
    u32 act = g_ep0_pending_action;
    g_ep0_pending_action = 0;
    (void)ep;
    if (req->status != 0) return;
    if (act == 1 && req->actual >= 22) {
        /* Host Probe SET_CUR: support Frame 1 (1280x720@240) and Frame 2 (1920x1080@100) */
        u8 fidx = (g_ep0_buf[3] == 2) ? 2 : 1;
        g_uvc_ctrl[0] = g_ep0_buf[0];
        g_uvc_ctrl[1] = g_ep0_buf[1];
        g_uvc_ctrl[2] = 1;
        g_uvc_ctrl[3] = fidx;
        if (fidx == 2) {
            g_uvc_ctrl[4] = 0xA0; g_uvc_ctrl[5] = 0x86; g_uvc_ctrl[6] = 0x01; g_uvc_ctrl[7] = 0x00; /* 100fps */
            g_uvc_ctrl[18] = 0x00; g_uvc_ctrl[19] = 0x48; g_uvc_ctrl[20] = 0x3F; g_uvc_ctrl[21] = 0x00; /* 4147200 */
            g_sel_chunks = 9u;
        } else {
            g_uvc_ctrl[4] = 0xC2; g_uvc_ctrl[5] = 0xA2; g_uvc_ctrl[6] = 0x00; g_uvc_ctrl[7] = 0x00; /* 240fps */
            g_uvc_ctrl[18] = 0x00; g_uvc_ctrl[19] = 0x20; g_uvc_ctrl[20] = 0x1C; g_uvc_ctrl[21] = 0x00; /* 1843200 */
            g_sel_chunks = 4u;
        }
    } else if (act == 2) {
        if (req->actual >= 4) {
            g_sel_chunks = (g_ep0_buf[3] == 2) ? 9u : 4u;
        }
        start_streaming();
    }
}

static void queue_next_chunk(struct usb_ep *ep, u32 idx) {
    u32 seq = g_next_chunk++;
    u32 fid = (seq / g_chunks_per_frm) & 1u;
    u32 eof = ((seq % g_chunks_per_frm) == (g_chunks_per_frm - 1u)) ? 1u : 0u;
    u32 bank = seq & 1u;
    u32 slot = (fid << 2) | (eof << 1) | bank;
    struct usb_request *req = g_reqs[idx];

    req->buf = NULL;
    req->dma = 0;
    req->sg = &g_sg[slot][0];
    req->num_sgs = 1u + NUM_SEGS;
    req->num_mapped_sgs = 1u + NUM_SEGS;
    req->length = PAYLOAD_BYTES;
    req->complete = bulk_in_complete;
    req->context = (void *)(uintptr_t)idx;
    req->flags = 0;
    g_in_flight[idx] = 1;
    if (fast_ep_queue(ep, req) < 0) {
        g_in_flight[idx] = 0;
    }
}

static void bulk_in_complete(struct usb_ep *ep, struct usb_request *req) {
    u32 idx = (u32)(uintptr_t)req->context;
    g_in_flight[idx] = 0;
    if (req->status != 0 || !g_streaming) {
        return;
    }
    g_completed_urbs++;
    queue_next_chunk(ep, idx);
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
    const u8 *ep_desc = is_ss ? &ss_cfg_desc[SS_EP_OFF] : &hs_cfg_desc[HS_EP_OFF];

    if (!g_configured) {
        g_ep_in->maxpacket = is_ss ? 1024 : 512;
        g_ep_in->mult_maxburst = (16u << 2);
        g_ep_in->desc = ep_desc;
        g_ep_in->comp_desc = is_ss ? &ss_cfg_desc[SS_COMP_OFF] : NULL;

        rc = g_ep_in->ops->enable(g_ep_in, ep_desc);
        if (rc < 0) {
            printk("raw_uvc: ep enable failed %d\n", rc);
            return rc;
        }
        tune_dwc3_regs();
        g_configured = 1;
    }

    g_chunks_per_frm = g_sel_chunks;
    g_next_chunk = 0;
    g_completed_urbs = 0;
    g_streaming = 1;

    for (i = 0; i < N_INFLIGHT; i++) {
        if (!g_in_flight[i]) {
            queue_next_chunk(g_ep_in, i);
        }
    }
    printk("raw_uvc: streaming SG speed=%d chunks=%u payload=%u\n",
           g_gadget->speed, g_chunks_per_frm, PAYLOAD_BYTES);
    return 0;
}

static int raw_setup(struct usb_gadget *gadget, const struct usb_ctrlrequest *ctrl) {
    const void *src = NULL;
    u32 len = 0;
    u16 wValue = ctrl->wValue;
    u16 wIndex = ctrl->wIndex;
    u16 wLength = ctrl->wLength;

    if ((ctrl->bRequestType & 0x60) == 0x00) {
        switch (ctrl->bRequest) {
        case 0x06: { /* GET_DESCRIPTOR */
            u8 dtype = (u8)(wValue >> 8);
            u8 didx  = (u8)(wValue & 0xFF);
            if (dtype == 0x01) {
                if (gadget->speed >= USB_SPEED_SUPER) {
                    dev_desc[2] = 0x00; dev_desc[3] = 0x03; dev_desc[7] = 9;
                } else {
                    dev_desc[2] = 0x00; dev_desc[3] = 0x02; dev_desc[7] = 64;
                }
                src = dev_desc; len = sizeof(dev_desc);
            } else if (dtype == 0x02) {
                if (gadget->speed >= USB_SPEED_SUPER) {
                    src = ss_cfg_desc; len = sizeof(ss_cfg_desc);
                } else {
                    src = hs_cfg_desc; len = sizeof(hs_cfg_desc);
                }
            } else if (dtype == 0x0F) {
                src = bos_desc; len = sizeof(bos_desc);
            } else if (dtype == 0x03) {
                if (didx == 0)      { src = str_lang; len = sizeof(str_lang); }
                else if (didx == 1) { src = str_mfg;  len = sizeof(str_mfg); }
                else if (didx == 2) { src = str_prod; len = sizeof(str_prod); }
                else if (didx == 3) { src = str_ser;  len = sizeof(str_ser); }
            }
            break;
        }
        case 0x09: /* SET_CONFIGURATION */
            g_streaming = 0;
            g_ep0_pending_action = 0;
            g_ep0_req->buf = g_ep0_buf;
            g_ep0_req->dma = 0;
            g_ep0_req->length = 0;
            g_ep0_req->flags = 0;
            return gadget->ep0->ops->queue(gadget->ep0, g_ep0_req, GFP_ATOMIC);
        case 0x0B: /* SET_INTERFACE */
            if ((wIndex & 0xFF) == 1 && wValue == 0) {
                g_streaming = 0;
            }
            g_ep0_pending_action = 0;
            g_ep0_req->buf = g_ep0_buf;
            g_ep0_req->dma = 0;
            g_ep0_req->length = 0;
            g_ep0_req->flags = 0;
            return gadget->ep0->ops->queue(gadget->ep0, g_ep0_req, GFP_ATOMIC);
        default:
            break;
        }
    } else if ((ctrl->bRequestType & 0x60) == 0x20) {
        /* Class-specific UVC request */
        u8 cs = (u8)(wValue >> 8);
        u8 intf = (u8)(wIndex & 0xFF);
        if (intf == 1 && (cs == 1 || cs == 2)) { /* VS_PROBE or VS_COMMIT */
            if (ctrl->bRequestType == 0x21 && ctrl->bRequest == 0x01) { /* SET_CUR */
                if (wLength > 256) return -95;
                g_ep0_pending_action = cs; /* 1=probe, 2=commit */
                g_ep0_req->buf = g_ep0_buf;
                g_ep0_req->dma = 0;
                g_ep0_req->length = wLength;
                g_ep0_req->flags = 0;
                return gadget->ep0->ops->queue(gadget->ep0, g_ep0_req, GFP_ATOMIC);
            } else if (ctrl->bRequestType == 0xA1) {
                switch (ctrl->bRequest) {
                case 0x81: /* GET_CUR */
                case 0x82: /* GET_MIN */
                case 0x83: /* GET_MAX */
                case 0x87: /* GET_DEF */
                    src = g_uvc_ctrl; len = sizeof(g_uvc_ctrl);
                    break;
                case 0x84: /* GET_RES */
                    memset(g_ep0_buf, 0, sizeof(g_uvc_ctrl));
                    g_ep0_pending_action = 0;
                    len = (wLength < sizeof(g_uvc_ctrl)) ? wLength : sizeof(g_uvc_ctrl);
                    g_ep0_req->buf = g_ep0_buf;
                    g_ep0_req->dma = 0;
                    g_ep0_req->length = len;
                    g_ep0_req->flags = (len < wLength) ? 0x02 : 0x00;
                    return gadget->ep0->ops->queue(gadget->ep0, g_ep0_req, GFP_ATOMIC);
                case 0x85: /* GET_LEN */
                    g_ep0_buf[0] = 26; g_ep0_buf[1] = 0;
                    g_ep0_pending_action = 0;
                    len = (wLength < 2) ? wLength : 2;
                    g_ep0_req->buf = g_ep0_buf;
                    g_ep0_req->dma = 0;
                    g_ep0_req->length = len;
                    g_ep0_req->flags = (len < wLength) ? 0x02 : 0x00;
                    return gadget->ep0->ops->queue(gadget->ep0, g_ep0_req, GFP_ATOMIC);
                case 0x86: /* GET_INFO */
                    g_ep0_buf[0] = 0x03;
                    g_ep0_pending_action = 0;
                    len = (wLength < 1) ? wLength : 1;
                    g_ep0_req->buf = g_ep0_buf;
                    g_ep0_req->dma = 0;
                    g_ep0_req->length = len;
                    g_ep0_req->flags = (len < wLength) ? 0x02 : 0x00;
                    return gadget->ep0->ops->queue(gadget->ep0, g_ep0_req, GFP_ATOMIC);
                }
            }
        }
    }

    if (!src) {
        return -95;
    }
    if (len > wLength) len = wLength;
    memcpy(g_ep0_buf, src, len);
    g_ep0_pending_action = 0;
    g_ep0_req->buf = g_ep0_buf;
    g_ep0_req->dma = 0;
    g_ep0_req->length = len;
    g_ep0_req->flags = (len < wLength) ? 0x02 : 0x00;
    return gadget->ep0->ops->queue(gadget->ep0, g_ep0_req, GFP_ATOMIC);
}

static void raw_disconnect(struct usb_gadget *gadget) {
    (void)gadget;
    stop_streaming();
}

static int str_has_in(const char *s) {
    if (!s || (s[0] == 'e' && s[1] == 'p' && s[2] == '0')) return 0;
    while (*s) {
        if (s[0] == 'i' && s[1] == 'n' && s[2] == '\0') return 1;
        s++;
    }
    return 0;
}

static int alloc_pool_buffers(void) {
    u32 i;
    if (g_bufs[0]) return 0;
    g_ep0_buf = (u8 *)__kmalloc(4096, GFP_KERNEL);
    if (!g_ep0_buf) return -12;
    for (i = 0; i < 4u; i++) {
        g_hdrs[i] = (u8 *)__kmalloc(32, GFP_KERNEL);
        if (!g_hdrs[i]) return -12;
        memset(g_hdrs[i], 0, 32);
        g_hdrs[i][0] = UVC_HDR_LEN;
        g_hdrs[i][1] = (u8)(0x80u | ((i & 1u) ? 0x02u : 0x00u) | ((i >> 1) & 1u));
    }
    for (i = 0; i < NUM_BUFS; i++) {
        g_bufs[i] = (u8 *)__kmalloc(SEG_BYTES, GFP_KERNEL);
        if (!g_bufs[i]) return -12;
        memset(g_bufs[i], 0x80, SEG_BYTES);
        memset(g_bufs[i], (int)(0x40 + (i & 7u) * 0x10), 1280u * 16u);
    }
    return 0;
}

static void init_sg_tables(struct usb_gadget *gadget) {
    int (*map_req)(void *g, void *r, int is_in) = (int (*)(void *, void *, int))0x602b96c4ul;
    struct usb_request tmp;
    u32 i, fid, eof, bank, slot, k;

    for (i = 0; i < 4u; i++) {
        memset(&tmp, 0, sizeof(tmp));
        tmp.buf = g_hdrs[i];
        tmp.length = UVC_HDR_LEN;
        if (map_req(gadget, &tmp, 1) == 0) {
            g_hdr_dma[i] = tmp.dma;
        }
    }
    for (i = 0; i < NUM_BUFS; i++) {
        memset(&tmp, 0, sizeof(tmp));
        tmp.buf = g_bufs[i];
        tmp.length = SEG_BYTES;
        if (map_req(gadget, &tmp, 1) == 0) {
            g_buf_dma[i] = tmp.dma;
        }
    }
    for (fid = 0; fid < 2u; fid++) {
        for (eof = 0; eof < 2u; eof++) {
            for (bank = 0; bank < 2u; bank++) {
                slot = (fid << 2) | (eof << 1) | bank;
                g_sg[slot][0].page_link = 0;
                g_sg[slot][0].offset = 0;
                g_sg[slot][0].length = UVC_HDR_LEN;
                g_sg[slot][0].dma_address = g_hdr_dma[(fid << 1) | eof];
                for (k = 0; k < NUM_SEGS; k++) {
                    g_sg[slot][1u + k].page_link = (k == (NUM_SEGS - 1u)) ? 2u : 0u;
                    g_sg[slot][1u + k].offset = 0;
                    g_sg[slot][1u + k].length = SEG_BYTES;
                    g_sg[slot][1u + k].dma_address = g_buf_dma[(bank * NUM_SEGS) + k];
                }
            }
        }
    }
}

static int raw_bind(struct usb_gadget *gadget, struct usb_gadget_driver *driver) {
    struct list_head *pos;
    u32 i;
    (void)driver;

    g_gadget = gadget;
    if (!g_dwc3_regs) {
        g_dwc3_regs = (volatile u8 *)__arm_ioremap(0xf0200000ul, 0x10000, 0);
    }

    if (alloc_pool_buffers() < 0) return -12;
    init_sg_tables(gadget);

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
        printk("raw_uvc: no bulk IN ep found\n");
        return -19;
    }

    {
        u8 ep_num = g_ep_in->address & 0x0f;
        if (ep_num == 0 && g_ep_in->name && g_ep_in->name[2] >= '1' && g_ep_in->name[2] <= '9') {
            ep_num = (u8)(g_ep_in->name[2] - '0');
        }
        if (ep_num == 0) ep_num = 1;
        g_ep_in->address = ep_num | 0x80;
        g_ep_in->driver_data = g_ep_in;
        ss_cfg_desc[VS_HDR_EP_OFF] = ep_num | 0x80;
        hs_cfg_desc[VS_HDR_EP_OFF] = ep_num | 0x80;
        ss_cfg_desc[SS_EP_OFF + 2] = ep_num | 0x80;
        hs_cfg_desc[HS_EP_OFF + 2] = ep_num | 0x80;
    }

    for (i = 0; i < N_INFLIGHT; i++) {
        g_in_flight[i] = 0;
        g_reqs[i] = g_ep_in->ops->alloc_request(g_ep_in, GFP_KERNEL);
        if (!g_reqs[i]) return -12;
    }

    printk("raw_uvc: bound SG ep=%s addr=0x%02x inflight=%u segs=%u payload=%u\n",
           g_ep_in->name, g_ep_in->address | 0x80, N_INFLIGHT, NUM_SEGS, PAYLOAD_BYTES);
    return 0;
}

static void raw_unbind(struct usb_gadget *gadget) {
    u32 i;
    (void)gadget;
    stop_streaming();
    for (i = 0; i < N_INFLIGHT; i++) {
        if (g_reqs[i] && g_ep_in) g_ep_in->ops->free_request(g_ep_in, g_reqs[i]);
        g_reqs[i] = NULL;
        g_in_flight[i] = 0;
    }
    for (i = 0; i < NUM_BUFS; i++) {
        if (g_bufs[i]) kfree(g_bufs[i]);
        g_bufs[i] = NULL;
        g_buf_dma[i] = 0;
    }
    for (i = 0; i < 4u; i++) {
        if (g_hdrs[i]) kfree(g_hdrs[i]);
        g_hdrs[i] = NULL;
        g_hdr_dma[i] = 0;
    }
    if (g_ep0_req && g_gadget) g_gadget->ep0->ops->free_request(g_gadget->ep0, g_ep0_req);
    if (g_ep0_buf) kfree(g_ep0_buf);
    g_ep0_buf = NULL;
    if (g_dwc3_regs) __iounmap(g_dwc3_regs);
    g_dwc3_regs = NULL;
}

static struct usb_gadget_driver raw_driver = {
    .function   = "raw_uvc",
    .max_speed  = USB_SPEED_SUPER,
    .bind       = raw_bind,
    .unbind     = raw_unbind,
    .setup      = raw_setup,
    .disconnect = raw_disconnect,
    .driver     = {
        .name  = "raw_uvc",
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

    if (udc_list->next == udc_list) return -19;
    {
        u8 *udc = (u8 *)udc_list->next - 0x128;
        gadget = *(struct usb_gadget **)(udc + 0x04);
    }
    if (!gadget || !gadget->ops || !gadget->ep0) return -19;
    dwc = (u8 *)gadget - 0x150;

    rc = alloc_pool_buffers();
    if (rc < 0) {
        printk("raw_uvc: alloc_pool_buffers failed %d\n", rc);
        return rc;
    }

    dwc3_run_stop(dwc, 0);
    msleep(900);

    for (pos = gadget->ep_list.next; pos != &gadget->ep_list; pos = pos->next) {
        struct usb_ep *ep = (struct usb_ep *)((u8 *)pos - offsetof(struct usb_ep, ep_list));
        if (ep->desc && ep->ops && ep->ops->disable) {
            ep->ops->disable(ep);
            ep->desc = NULL;
            ep->comp_desc = NULL;
        }
    }

    rc = raw_bind(gadget, &raw_driver);
    if (rc < 0) {
        dwc3_run_stop(dwc, 1);
        return rc;
    }

    memcpy(&g_saved_gc_drv, gc, sizeof(g_saved_gc_drv));
    gc->bind = raw_bind;
    gc->unbind = raw_unbind;
    gc->setup = raw_setup;
    gc->disconnect = raw_disconnect;
    gc->suspend = NULL;
    gc->resume = NULL;
    g_hooked_gc = 1;

    if (g_dwc3_regs) {
        u32 dcfg = *(volatile u32 *)(g_dwc3_regs + 0xc700);
        dcfg &= ~0x3f8u;
        *(volatile u32 *)(g_dwc3_regs + 0xc700) = dcfg;
    }
    *(u32 *)(dwc + 0x178) = 5;
    *(u32 *)(dwc + 0x2e0) = 1;
    *(u8 *)(dwc + 0x2d8) &= ~((1u << 2) | (1u << 4) | (1u << 5));
    {
        u8 *ep0out = *(u8 **)(dwc + 0xd0);
        u32 e0f = ep0out ? *(u32 *)(ep0out + 0x4c) : 0;
        u32 dcfg_now = g_dwc3_regs ? *(volatile u32 *)(g_dwc3_regs + 0xc700) : 0;
        printk("raw_uvc: pre-run dcfg=0x%08x ep0out_flags=0x%08x st=%u ep0st=%u\n",
               dcfg_now, e0f, *(u32 *)(dwc + 0x178), *(u32 *)(dwc + 0x2e0));
        if (ep0out && !(e0f & 0x10u)) {
            void (*ep0_start)(void *dwc) = (void (*)(void *))0x602b6eb4ul;
            ep0_start(dwc);
        }
    }
    msleep(50);
    rc = dwc3_run_stop(dwc, 1);
    printk("raw_uvc: run_stop(1) rc=%d\n", rc);
    return 0;
}

int init_module(void) {
    void *t = kthread_create_on_node(raw_switch_thread, NULL, -1, "raw_uvc_sw");
    if ((unsigned long)t >= (unsigned long)-4095L) return (int)(long)t;
    wake_up_process(t);
    printk("raw_uvc: scheduled switch in 3s\n");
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
    printk("raw_uvc: exit urbs=%u\n", g_completed_urbs);
}
