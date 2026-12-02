// SPDX-License-Identifier: GPL-2.0-only
/*
 * Staged Intel T2 SEP mailbox/OOL transport bring-up.
 *
 * The default mode maps BAR4 and reports status only.  Setting register_ool=1
 * explicitly enables bus mastering, allocates the two 16 KiB AppleKeyStore
 * endpoint-7 buffers, and registers them through SEP endpoint 0.  It does not
 * issue an AppleKeyStore operation.  Research parameters are opt-in and
 * default off: aks_cap_zero_time, aks_cap_trace, aks_cap_accept_any_ep7,
 * aks_cap_timeout_sec (0 selects the stock timeout), aks_cap_variant,
 * aks_ool_dma32, aks_msi, aks_start_cpu, aks_ep0_nop, aks_discover,
 * aks_discover_ms (10000, unused while aks_discover is off),
 * aks_acm_canary, aks_device_state_canary, and aks_lab.
 */

#include <linux/atomic.h>
#include <linux/bitfield.h>
#include <linux/capability.h>
#include <crypto/hash.h>
#include <crypto/sha2.h>
#include <linux/compat.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/hex.h>
#include <linux/io.h>
#include <linux/ktime.h>
#include <linux/miscdevice.h>
#include <linux/mutex.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/pci.h>
#include <linux/unaligned.h>
#include <linux/uaccess.h>

#include "t2_acm_lifecycle.h"
#include "t2_aks_protocol.h"
#include "t2_sep_transport_uapi.h"

static_assert(sizeof(struct t2_acm_ioc_exchange) == 48);
static_assert(sizeof(struct t2_acm_ioc_info) == 16);
static_assert(sizeof(struct t2_aks_ioc_exchange) == 32);
static_assert(sizeof(struct t2_sep_lab_ioc_status) == 28);
static_assert(sizeof(struct t2_sep_lab_ioc_raw_mb) == 40);
static_assert(sizeof(struct t2_sep_lab_ioc_ool) == 24);
static_assert(sizeof(struct t2_sep_lab_ioc_ep0) == 16);
static_assert(sizeof(struct t2_sep_lab_ioc_aks) == 64);

#define T2_SEP_VENDOR_ID            0x106b
#define T2_SEP_DEVICE_ID            0x1802
#define T2_SEP_MAILBOX_BAR          4
#define T2_SEP_BAR_MIN_SIZE         0x10000

#define T2_SEP_INBOX_STATUS         0x0108
#define T2_SEP_OUTBOX_STATUS        0x010c
#define T2_SEP_INBOX_DATA           0x0810
#define T2_SEP_OUTBOX_DATA          0x0820
#define T2_SEP_INBOX_EMPTY          BIT(17)
#define T2_SEP_OUTBOX_FULL          BIT(16)
/* AppleSEPIntelIOP gated CPU / interrupt controls (bent / KDK). */
#define T2_SEP_CPU_CONTROL          0x8028
#define T2_SEP_CPU_STOP             0x8024
#define T2_SEP_CPU_RESET            0x8040
#define T2_SEP_CPU_START            0x8048

#define T2_SEP_ENDPOINT_MASK        GENMASK(4, 0)
#define T2_SEP_CONTROL_ENDPOINT     0
#define T2_SEP_AKS_ENDPOINT         7
#define T2_SEP_ACM_ENDPOINT         10
#define T2_SEP_CMSG_SET_OOL_IN      2
#define T2_SEP_CMSG_SET_OOL_OUT     3
#define T2_SEP_OOL_SIZE             0x4000
static_assert(T2_SEP_LAB_OOL_SIZE == T2_SEP_OOL_SIZE);
#define T2_SEP_DMA_BITS             44
#define T2_SEP_TIMEOUT_US           (5 * USEC_PER_SEC)
#define T2_SEP_AKS_GET_CAPABILITIES 0x4d
#define T2_SEP_AKS_HEADER_V1        1
#define T2_SEP_AKS_HEADER_V2        2
#define T2_SEP_AKS_HEADER_V1_SIZE   0x48
#define T2_SEP_AKS_HEADER_V2_SIZE   0x50
#define T2_SEP_AKS_V1_WIRE_SIZE     (sizeof(u32) + T2_SEP_AKS_HEADER_V1_SIZE)
#define T2_SEP_AKS_V2_WIRE_SIZE     (sizeof(u32) + T2_SEP_AKS_HEADER_V2_SIZE)
#define T2_SEP_AKS_CAP_REQ_SIZE     0x5c
#define T2_SEP_AKS_MAX_BODY_SIZE    (T2_SEP_OOL_SIZE - T2_SEP_AKS_V2_WIRE_SIZE)
#define T2_SEP_AKS_CDHASH_SIZE      20
#define T2_SEP_AKS_CDHASH_HEX_SIZE  (T2_SEP_AKS_CDHASH_SIZE * 2)

struct t2_sep_message {
	u32 word[4];
};

struct t2_sep_transport {
	struct pci_dev *pdev;
	void __iomem *bar;
	bool msi_enabled;
	atomic_t msi_inbox_count;
	atomic_t msi_outbox_count;
	void *ool_in;
	dma_addr_t ool_in_dma;
	void *ool_out;
	dma_addr_t ool_out_dma;
	bool ool_in_registered;
	bool ool_out_registered;
	void *acm_ool_in;
	dma_addr_t acm_ool_in_dma;
	void *acm_ool_out;
	dma_addr_t acm_ool_out_dma;
	bool acm_ool_in_registered;
	bool acm_ool_out_registered;
	struct miscdevice aks_miscdev;
	struct miscdevice acm_miscdev;
	struct miscdevice lab_miscdev;
	struct mutex exchange_lock;
	atomic_t acm_opened;
	u8 next_transaction;
	u64 acm_generation;
	bool acm_poisoned;
	bool acm_context_active;
	u8 acm_context[T2_ACM_CONTEXT_SIZE];
	u32 acm_context_user_id;
	bool acm_identity_secret_set;
	bool acm_identity_secret_live;
	bool acm_identity_secret_externalized;
	bool acm_identity_secret_consumed;
	bool acm_identity_target_created;
	u8 acm_identity_secret_context[T2_ACM_CONTEXT_SIZE];
	u32 acm_identity_secret_user_id;
	bool misc_registered;
	bool acm_misc_registered;
	bool lab_misc_registered;
};

static bool register_ool;
module_param(register_ool, bool, 0400);
MODULE_PARM_DESC(register_ool,
	"Register endpoint-7 coherent buffers with SEP (default: false)");

static bool probe_capabilities;
module_param(probe_capabilities, bool, 0400);
MODULE_PARM_DESC(probe_capabilities,
	"Issue one read-only AppleKeyStore capability query (default: false)");

/* research/mba91-aks-ep7: MacBookAir9,1 EP7 bring-up knobs (defaults off). */
static bool aks_cap_zero_time;
module_param(aks_cap_zero_time, bool, 0400);
MODULE_PARM_DESC(aks_cap_zero_time,
	"Stamp usec_time=0 on the capability request (research; default: false)");

static bool aks_cap_trace;
module_param(aks_cap_trace, bool, 0400);
MODULE_PARM_DESC(aks_cap_trace,
	"Log non-secret mailbox words/status around capability probe (research; default: false)");

static bool aks_cap_accept_any_ep7;
module_param(aks_cap_accept_any_ep7, bool, 0400);
MODULE_PARM_DESC(aks_cap_accept_any_ep7,
	"Accept any endpoint-7 mailbox reply during capability probe (research; default: false)");

static uint aks_cap_timeout_sec;
module_param(aks_cap_timeout_sec, uint, 0400);
MODULE_PARM_DESC(aks_cap_timeout_sec,
	"Mailbox wait seconds for capability probe only (research; default: 0, stock timeout)");

/* Research ABI matrix for Air EP7 silence (aks_cap_variant):
 * 0 = stock V1 selector=1 len=0x5c (baseline)
 * 1 = V1 selector=0
 * 2 = V2 envelope + selector=1 (wire like later AKS ops)
 * 3 = mailbox length in low 16 bits of word[1] (framing A/B)
 * 4 = mailbox declared length = full OOL (0x4000)
 * 5 = transaction tag 3 instead of 1
 * 6 = bent-compat: prefix=0x50 version=1 total=100 mb=0x640000
 *     digest header_tail=0x38 (bent t2sep_probe aks_protect v1)
 */
static uint aks_cap_variant;
module_param(aks_cap_variant, uint, 0400);
MODULE_PARM_DESC(aks_cap_variant,
	"Research capability ABI variant 0..6 (default: 0)");

static bool aks_ool_dma32;
module_param(aks_ool_dma32, bool, 0400);
MODULE_PARM_DESC(aks_ool_dma32,
	"Force 32-bit coherent OOL buffers (research; default: false; Air DMA hypothesis)");

static bool aks_msi;
module_param(aks_msi, bool, 0400);
MODULE_PARM_DESC(aks_msi,
	"Allocate Apple's two SEP MSI vectors before start/OOL (research; default: false)");

static bool aks_start_cpu;
module_param(aks_start_cpu, bool, 0400);
MODULE_PARM_DESC(aks_start_cpu,
	"Issue Apple _startCPUGated MMIO sequence before OOL (research; default: false)");

static bool aks_ep0_nop;
module_param(aks_ep0_nop, bool, 0400);
MODULE_PARM_DESC(aks_ep0_nop,
	"Send one EP0 control NOP and wait for reply after start (research; default: false)");

static bool aks_discover;
module_param(aks_discover, bool, 0400);
MODULE_PARM_DESC(aks_discover,
	"Passive inbox listen for 0xfd/other ads (research; default: false)");

static uint aks_discover_ms = 10000;
module_param(aks_discover_ms, uint, 0400);
MODULE_PARM_DESC(aks_discover_ms,
	"Passive discovery listen window in ms (research default: 10000)");

static bool aks_acm_canary;
module_param(aks_acm_canary, bool, 0400);
MODULE_PARM_DESC(aks_acm_canary,
	"Register EP10 OOL and send ACM SCRD init as non-AKS canary (research; default: false)");

static bool aks_device_state_canary;
module_param(aks_device_state_canary, bool, 0400);
MODULE_PARM_DESC(aks_device_state_canary,
	"Send AKS get_device_state (0x19) before capabilities as EP7 canary (research; default: false)");

static bool aks_lab;
module_param(aks_lab, bool, 0400);
MODULE_PARM_DESC(aks_lab,
	"Register research /dev/t2-sep-lab even if capability probe fails (research; default: false)");

static bool register_acm;
module_param(register_acm, bool, 0400);
MODULE_PARM_DESC(register_acm,
	"Register separate endpoint-10 ACM OOL buffers (default: false)");

static uint aks_platform_asid;
module_param(aks_platform_asid, uint, 0600);
MODULE_PARM_DESC(aks_platform_asid,
	"macOS audit-session ID stamped into verify-secret AKS headers (default: 0)");

static ulong aks_platform_proc_uniqueid;
module_param(aks_platform_proc_uniqueid, ulong, 0600);
MODULE_PARM_DESC(aks_platform_proc_uniqueid,
	"Synthetic process unique ID stamped into verify-secret AKS headers (default: 0)");

static char aks_platform_cdhash[T2_SEP_AKS_CDHASH_HEX_SIZE + 1];
module_param_string(aks_platform_cdhash, aks_platform_cdhash,
		    sizeof(aks_platform_cdhash), 0600);
MODULE_PARM_DESC(aks_platform_cdhash,
	"Optional 40-hex-character caller CDHash stamped into verify-secret AKS headers");

struct t2_aks_header_v1 {
	u8 digest[16];
	__le32 version;
	__le64 usec_time;
	__le32 flags;
	__le64 clock_id;
	u8 platform_data[0x20];
} __packed;

static_assert(sizeof(struct t2_aks_header_v1) == T2_SEP_AKS_HEADER_V1_SIZE);

struct t2_aks_header_v2 {
	struct t2_aks_header_v1 v1;
	__le64 calendar_seconds;
} __packed;

static_assert(sizeof(struct t2_aks_header_v2) == T2_SEP_AKS_HEADER_V2_SIZE);

static int t2_aks_stamp_verify_platform_data(struct t2_aks_header_v2 *header)
{
	u8 cdhash[T2_SEP_AKS_CDHASH_SIZE];
	size_t length;
	int ret;

	put_unaligned_le64(aks_platform_proc_uniqueid,
			     header->v1.platform_data);
	put_unaligned_le32(aks_platform_asid,
			     header->v1.platform_data + sizeof(__le64));

	length = strnlen(aks_platform_cdhash, sizeof(aks_platform_cdhash));
	if (!length)
		return 0;
	if (length != T2_SEP_AKS_CDHASH_HEX_SIZE)
		return -EINVAL;
	ret = hex2bin(cdhash, aks_platform_cdhash, sizeof(cdhash));
	if (ret)
		return ret;
	memcpy(header->v1.platform_data + sizeof(__le64) + sizeof(__le32),
	       cdhash, sizeof(cdhash));
	memzero_explicit(cdhash, sizeof(cdhash));
	return 0;
}


static int t2_sep_send(struct t2_sep_transport *sep,
		       const struct t2_sep_message *message);
static int t2_sep_receive(struct t2_sep_transport *sep,
			  struct t2_sep_message *message);
static int t2_aks_digest(void *message, size_t length);

static irqreturn_t t2_sep_msi_irq(int irq, void *data)
{
	atomic_inc(data);
	return IRQ_HANDLED;
}

static void t2_sep_teardown_msi(struct t2_sep_transport *sep)
{
	struct pci_dev *pdev = sep->pdev;

	if (!sep->msi_enabled)
		return;
	dev_info(&pdev->dev,
		 "research MSI observations: vector0=%d vector1=%d\n",
		 atomic_read(&sep->msi_inbox_count),
		 atomic_read(&sep->msi_outbox_count));
	free_irq(pci_irq_vector(pdev, 1), &sep->msi_outbox_count);
	free_irq(pci_irq_vector(pdev, 0), &sep->msi_inbox_count);
	pci_free_irq_vectors(pdev);
	sep->msi_enabled = false;
}

static int t2_sep_setup_msi(struct t2_sep_transport *sep)
{
	struct pci_dev *pdev = sep->pdev;
	int ret;

	atomic_set(&sep->msi_inbox_count, 0);
	atomic_set(&sep->msi_outbox_count, 0);
	ret = pci_alloc_irq_vectors(pdev, 2, 2, PCI_IRQ_MSI);
	if (ret < 0)
		return ret;
	if (ret != 2) {
		pci_free_irq_vectors(pdev);
		return -ENOSPC;
	}
	ret = request_irq(pci_irq_vector(pdev, 0), t2_sep_msi_irq, 0,
			  "t2sep-inbox", &sep->msi_inbox_count);
	if (ret)
		goto err_vectors;
	ret = request_irq(pci_irq_vector(pdev, 1), t2_sep_msi_irq, 0,
			  "t2sep-outbox", &sep->msi_outbox_count);
	if (ret)
		goto err_irq0;
	sep->msi_enabled = true;
	dev_info(&pdev->dev, "research MSI allocated vectors %d and %d\n",
		 pci_irq_vector(pdev, 0), pci_irq_vector(pdev, 1));
	return 0;

err_irq0:
	free_irq(pci_irq_vector(pdev, 0), &sep->msi_inbox_count);
err_vectors:
	pci_free_irq_vectors(pdev);
	return ret;
}

static void t2_sep_log_cpu_controls(struct t2_sep_transport *sep, const char *when)
{
	dev_info(&sep->pdev->dev,
		 "research CPU controls %s: +0x8028=%#x +0x8040=%#x +0x8048=%#x\n",
		 when,
		 readl(sep->bar + T2_SEP_CPU_CONTROL),
		 readl(sep->bar + T2_SEP_CPU_RESET),
		 readl(sep->bar + T2_SEP_CPU_START));
}

static int t2_sep_apple_start_cpu(struct t2_sep_transport *sep)
{
	u32 inbox_before, outbox_before, inbox, outbox;
	int i;

	inbox_before = readl(sep->bar + T2_SEP_INBOX_STATUS);
	outbox_before = readl(sep->bar + T2_SEP_OUTBOX_STATUS);
	t2_sep_log_cpu_controls(sep, "before-start");

	/* Exact ordering from AppleSEPIntelIOP::_startCPUGated(). */
	writel(0, sep->bar + T2_SEP_CPU_RESET);
	writel(1, sep->bar + T2_SEP_CPU_START);
	writel(5, sep->bar + T2_SEP_CPU_CONTROL);
	readl(sep->bar + T2_SEP_CPU_CONTROL);

	for (i = 0; i < 100; i++) {
		inbox = readl(sep->bar + T2_SEP_INBOX_STATUS);
		outbox = readl(sep->bar + T2_SEP_OUTBOX_STATUS);
		if (inbox != inbox_before || outbox != outbox_before)
			break;
		msleep(10);
	}
	dev_info(&sep->pdev->dev,
		 "research Apple CPU-start after %d ms: inbox %#x -> %#x, outbox %#x -> %#x\n",
		 i * 10, inbox_before, inbox, outbox_before, outbox);
	t2_sep_log_cpu_controls(sep, "after-start");
	return 0;
}

static int t2_sep_ep0_nop(struct t2_sep_transport *sep)
{
	struct t2_sep_message request = { };
	struct t2_sep_message reply;
	unsigned int waited;
	u32 inbox;
	int ret;

	/* tag 0xfe avoids colliding with OOL registration tags 1/2. */
	request.word[0] = T2_SEP_CONTROL_ENDPOINT | (0xfe << 8);
	ret = t2_sep_send(sep, &request);
	if (ret)
		return ret;
	dev_info(&sep->pdev->dev, "research EP0 NOP sent: req=%08x\n",
		 request.word[0]);

	for (waited = 0; waited < 5 * USEC_PER_SEC; waited += 1000) {
		inbox = readl(sep->bar + T2_SEP_INBOX_STATUS);
		if (!(inbox & T2_SEP_INBOX_EMPTY)) {
			reply.word[0] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x0);
			reply.word[1] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x4);
			reply.word[2] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x8);
			reply.word[3] = readl(sep->bar + T2_SEP_INBOX_DATA + 0xc);
			dev_info(&sep->pdev->dev,
				 "research EP0 NOP rx: %08x %08x %08x %08x waited_us=%u msi0=%d msi1=%d\n",
				 reply.word[0], reply.word[1], reply.word[2],
				 reply.word[3], waited,
				 atomic_read(&sep->msi_inbox_count),
				 atomic_read(&sep->msi_outbox_count));
			if ((reply.word[0] & 0xff) != T2_SEP_CONTROL_ENDPOINT ||
			    ((reply.word[0] >> 8) & 0xff) != 0xfe)
				return -EPROTO;
			return 0;
		}
		usleep_range(1000, 2000);
	}
	dev_warn(&sep->pdev->dev,
		 "research EP0 NOP timeout; msi0=%d msi1=%d\n",
		 atomic_read(&sep->msi_inbox_count),
		 atomic_read(&sep->msi_outbox_count));
	return -ETIMEDOUT;
}


static int t2_sep_passive_discover(struct t2_sep_transport *sep,
				  const char *phase)
{
	unsigned int elapsed_ms;
	unsigned int idle_ms = 0;
	unsigned int records = 0;
	unsigned int window_ms = aks_discover_ms ? aks_discover_ms : 1000;
	bool saw = false;

	if (window_ms > 120000)
		window_ms = 120000;

	dev_info(&sep->pdev->dev,
		 "research discovery (%s): passive listen up to %u ms\n",
		 phase ? phase : "?", window_ms);
	for (elapsed_ms = 0; elapsed_ms < window_ms; elapsed_ms += 10) {
		u32 inbox = readl(sep->bar + T2_SEP_INBOX_STATUS);
		struct t2_sep_message msg;

		if (inbox & T2_SEP_INBOX_EMPTY) {
			if (saw && (idle_ms += 10) >= 100)
				break;
			msleep(10);
			continue;
		}
		msg.word[0] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x0);
		msg.word[1] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x4);
		msg.word[2] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x8);
		msg.word[3] = readl(sep->bar + T2_SEP_INBOX_DATA + 0xc);
		saw = true;
		idle_ms = 0;
		records++;
		dev_info(&sep->pdev->dev,
			 "research discovery rx %u: %08x %08x %08x %08x ep=%#x tag=%#x op=%#x id=%#x\n",
			 records, msg.word[0], msg.word[1], msg.word[2],
			 msg.word[3], msg.word[0] & 0xff,
			 (msg.word[0] >> 8) & 0xff,
			 (msg.word[0] >> 16) & 0xff,
			 (msg.word[0] >> 24) & 0xff);
		if (records >= 64)
			break;
	}
	dev_info(&sep->pdev->dev,
		 "research discovery done (%s): records=%u saw=%u msi0=%d msi1=%d\n",
		 phase ? phase : "?", records, saw,
		 atomic_read(&sep->msi_inbox_count),
		 atomic_read(&sep->msi_outbox_count));
	return 0;
}

static int t2_sep_acm_scrd_canary(struct t2_sep_transport *sep)
{
	struct t2_sep_message request = { };
	struct t2_sep_message reply;
	unsigned int waited;
	u32 inbox;
	int ret;

	if (!sep->acm_ool_in_registered || !sep->acm_ool_out_registered)
		return -ENODEV;

	memset(sep->acm_ool_in, 0, T2_SEP_OOL_SIZE);
	memset(sep->acm_ool_out, 0, T2_SEP_OOL_SIZE);
	memcpy(sep->acm_ool_in, "DRCS\n", 5);
	((u8 *)sep->acm_ool_in)[5] = 0x28;
	dma_wmb();

	/* ACM envelope: ep | (msgtype<<8) | (len<<16). */
	request.word[0] = T2_SEP_ACM_ENDPOINT | (1 << 8) | (8 << 16);
	ret = t2_sep_send(sep, &request);
	if (ret)
		return ret;
	dev_info(&sep->pdev->dev,
		 "research ACM SCRD sent: req=%08x\n", request.word[0]);

	for (waited = 0; waited < 5 * USEC_PER_SEC; waited += 1000) {
		inbox = readl(sep->bar + T2_SEP_INBOX_STATUS);
		if (!(inbox & T2_SEP_INBOX_EMPTY)) {
			reply.word[0] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x0);
			reply.word[1] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x4);
			reply.word[2] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x8);
			reply.word[3] = readl(sep->bar + T2_SEP_INBOX_DATA + 0xc);
			dev_info(&sep->pdev->dev,
				 "research ACM SCRD rx: %08x %08x %08x %08x waited_us=%u msi0=%d msi1=%d\n",
				 reply.word[0], reply.word[1], reply.word[2],
				 reply.word[3], waited,
				 atomic_read(&sep->msi_inbox_count),
				 atomic_read(&sep->msi_outbox_count));
			return 0;
		}
		usleep_range(1000, 2000);
	}
	dev_warn(&sep->pdev->dev,
		 "research ACM SCRD timeout; msi0=%d msi1=%d\n",
		 atomic_read(&sep->msi_inbox_count),
		 atomic_read(&sep->msi_outbox_count));
	return -ETIMEDOUT;
}


static int t2_sep_aks_device_state_canary(struct t2_sep_transport *sep)
{
	struct t2_aks_header_v1 *header;
	struct t2_sep_message request = { };
	struct t2_sep_message reply;
	u8 transaction = 5;
	unsigned int waited;
	u32 inbox;
	u64 usec_time = 0;
	int ret;

	if (!sep->ool_in_registered || !sep->ool_out_registered)
		return -ENODEV;

	memset(sep->ool_in, 0, T2_SEP_OOL_SIZE);
	memset(sep->ool_out, 0, T2_SEP_OOL_SIZE);
	put_unaligned_le32(T2_SEP_AKS_HEADER_V1_SIZE, sep->ool_in);
	header = sep->ool_in + sizeof(__le32);
	header->version = cpu_to_le32(T2_SEP_AKS_HEADER_V1);
	if (!aks_cap_zero_time)
		usec_time = ktime_get_boottime_ns() / NSEC_PER_USEC;
	header->usec_time = cpu_to_le64(usec_time);
	/* Empty body beyond header for read-only device-state probe. */
	ret = t2_aks_digest(sep->ool_in, T2_SEP_AKS_V1_WIRE_SIZE);
	if (ret)
		return ret;
	dma_wmb();

	request.word[0] = T2_SEP_AKS_ENDPOINT | (0x19 << 8) | (transaction << 16);
	request.word[1] = T2_SEP_AKS_V1_WIRE_SIZE << 16;
	ret = t2_sep_send(sep, &request);
	if (ret)
		return ret;
	dev_info(&sep->pdev->dev,
		 "research AKS 0x19 sent: req=%08x %08x usec=%llu\n",
		 request.word[0], request.word[1],
		 (unsigned long long)usec_time);

	for (waited = 0; waited < 5 * USEC_PER_SEC; waited += 1000) {
		inbox = readl(sep->bar + T2_SEP_INBOX_STATUS);
		if (!(inbox & T2_SEP_INBOX_EMPTY)) {
			reply.word[0] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x0);
			reply.word[1] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x4);
			reply.word[2] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x8);
			reply.word[3] = readl(sep->bar + T2_SEP_INBOX_DATA + 0xc);
			dev_info(&sep->pdev->dev,
				 "research AKS 0x19 rx: %08x %08x %08x %08x waited_us=%u msi0=%d msi1=%d ool_out_len=%#x\n",
				 reply.word[0], reply.word[1], reply.word[2],
				 reply.word[3], waited,
				 atomic_read(&sep->msi_inbox_count),
				 atomic_read(&sep->msi_outbox_count),
				 get_unaligned_le32(sep->ool_out));
			return 0;
		}
		usleep_range(1000, 2000);
	}
	dev_warn(&sep->pdev->dev,
		 "research AKS 0x19 timeout; msi0=%d msi1=%d ool_out_nonzero=%u\n",
		 atomic_read(&sep->msi_inbox_count),
		 atomic_read(&sep->msi_outbox_count),
		 get_unaligned_le32(sep->ool_out) ? 1 : 0);
	return -ETIMEDOUT;
}

static int t2_sep_wait_outbox(struct t2_sep_transport *sep)
{
	unsigned int waited;
	u32 inbox, outbox;

	for (waited = 0; waited < T2_SEP_TIMEOUT_US; waited += 100) {
		if (!(readl(sep->bar + T2_SEP_OUTBOX_STATUS) &
		      T2_SEP_OUTBOX_FULL))
			return 0;
		usleep_range(100, 200);
	}
	inbox = readl(sep->bar + T2_SEP_INBOX_STATUS);
	outbox = readl(sep->bar + T2_SEP_OUTBOX_STATUS);
	dev_warn(&sep->pdev->dev,
		 "mailbox send timeout: inbox=%#x outbox=%#x\n",
		 inbox, outbox);
	return -ETIMEDOUT;
}

static int t2_sep_send(struct t2_sep_transport *sep,
		       const struct t2_sep_message *message)
{
	int ret;

	ret = t2_sep_wait_outbox(sep);
	if (ret)
		return ret;

	/* AppleSEPIntelIOP posts the final word last; it is always zero. */
	writel(message->word[0], sep->bar + T2_SEP_OUTBOX_DATA + 0x0);
	writel(message->word[1], sep->bar + T2_SEP_OUTBOX_DATA + 0x4);
	writel(message->word[2], sep->bar + T2_SEP_OUTBOX_DATA + 0x8);
	writel(0, sep->bar + T2_SEP_OUTBOX_DATA + 0xc);
	/* Flush posted PCI writes (bent intel-fifo / t2sep_probe). */
	readl(sep->bar + T2_SEP_OUTBOX_STATUS);
	return 0;
}

static int t2_sep_receive(struct t2_sep_transport *sep,
			  struct t2_sep_message *message)
{
	unsigned int waited;
	u32 inbox, outbox;

	for (waited = 0; waited < T2_SEP_TIMEOUT_US; waited += 100) {
		if (!(readl(sep->bar + T2_SEP_INBOX_STATUS) &
		      T2_SEP_INBOX_EMPTY)) {
			message->word[0] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x0);
			message->word[1] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x4);
			message->word[2] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x8);
			/* Reading the final word advances the hardware FIFO. */
			message->word[3] = readl(sep->bar + T2_SEP_INBOX_DATA + 0xc);
			return 0;
		}
		usleep_range(100, 200);
	}
	inbox = readl(sep->bar + T2_SEP_INBOX_STATUS);
	outbox = readl(sep->bar + T2_SEP_OUTBOX_STATUS);
	dev_warn(&sep->pdev->dev,
		 "mailbox receive timeout: inbox=%#x outbox=%#x\n",
		 inbox, outbox);
	return -ETIMEDOUT;
}

/*
 * Research lab / capability-style wait. @timeout_us is the remaining budget;
 * on success *@waited_us accumulates the spin time so callers can keep a single
 * overall deadline across skipped unrelated messages.
 */
static int t2_sep_receive_timeout(struct t2_sep_transport *sep,
				  struct t2_sep_message *message,
				  unsigned long timeout_us,
				  unsigned int *waited_us)
{
	unsigned int waited = 0;
	u32 inbox, outbox;

	if (!timeout_us)
		timeout_us = T2_SEP_TIMEOUT_US;

	for (waited = 0; waited < timeout_us; waited += 100) {
		if (!(readl(sep->bar + T2_SEP_INBOX_STATUS) &
		      T2_SEP_INBOX_EMPTY)) {
			message->word[0] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x0);
			message->word[1] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x4);
			message->word[2] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x8);
			message->word[3] = readl(sep->bar + T2_SEP_INBOX_DATA + 0xc);
			if (waited_us)
				*waited_us += waited;
			return 0;
		}
		usleep_range(100, 200);
	}
	if (waited_us)
		*waited_us += waited;
	inbox = readl(sep->bar + T2_SEP_INBOX_STATUS);
	outbox = readl(sep->bar + T2_SEP_OUTBOX_STATUS);
	dev_warn(&sep->pdev->dev,
		 "mailbox receive timeout (%lu us): inbox=%#x outbox=%#x\n",
		 timeout_us, inbox, outbox);
	return -ETIMEDOUT;
}

static unsigned int t2_sep_lab_clamp_timeout_ms(u32 timeout_ms)
{
	if (!timeout_ms)
		return 5000;
	if (timeout_ms < 1)
		return 1;
	if (timeout_ms > 60000)
		return 60000;
	return timeout_ms;
}

static int t2_sep_control(struct t2_sep_transport *sep, u8 target_endpoint,
			  u8 opcode, u8 tag, dma_addr_t dma, size_t size)
{
	struct t2_sep_message request = { };
	struct t2_sep_message reply;
	unsigned int skipped = 0;
	u8 endpoint;
	int ret;

	if (!IS_ALIGNED(dma, SZ_4K) || dma >> T2_SEP_DMA_BITS || size > U32_MAX)
		return -ERANGE;

	/* EP0 wire layout: endpoint, tag, opcode, target endpoint. */
	request.word[0] = T2_SEP_CONTROL_ENDPOINT | (tag << 8) |
		(opcode << 16) | (target_endpoint << 24);
	request.word[1] = lower_32_bits(dma >> PAGE_SHIFT);
	request.word[2] = size;

	ret = t2_sep_send(sep, &request);
	if (ret)
		return ret;

	for (;;) {
		ret = t2_sep_receive(sep, &reply);
		if (ret)
			return ret;

		endpoint = FIELD_GET(T2_SEP_ENDPOINT_MASK, reply.word[0]);
		if (endpoint == T2_SEP_CONTROL_ENDPOINT &&
		    ((reply.word[0] >> 8) & 0xff) == tag)
			break;

		/* Do not expose asynchronous SEP payloads in the kernel log. */
		dev_dbg(&sep->pdev->dev,
			"queued unrelated mailbox message from endpoint %u\n",
			endpoint);
		if (++skipped == 32)
			return -EOVERFLOW;
	}

	if (reply.word[1]) {
		dev_err(&sep->pdev->dev,
			"control opcode %u returned SEP result %#x\n",
			opcode, reply.word[1]);
		return -EREMOTEIO;
	}
	return 0;
}

static int t2_aks_digest(void *message, size_t length)
{
	struct t2_aks_header_v1 *header = message + sizeof(__le32);
	struct crypto_shash *tfm;
	struct shash_desc *desc;
	u8 digest[SHA256_DIGEST_SIZE];
	u32 header_size;
	u32 version;
	int ret;

	if (length < sizeof(__le32) + sizeof(header->digest) + sizeof(header->version))
		return -EINVAL;
	header_size = get_unaligned_le32(message);
	version = le32_to_cpu(header->version);
	if ((version == T2_SEP_AKS_HEADER_V1 &&
	     header_size != T2_SEP_AKS_HEADER_V1_SIZE) ||
	    (version == T2_SEP_AKS_HEADER_V2 &&
	     header_size != T2_SEP_AKS_HEADER_V2_SIZE) ||
	    (version != T2_SEP_AKS_HEADER_V1 &&
	     version != T2_SEP_AKS_HEADER_V2) ||
	    length < sizeof(__le32) + header_size)
		return -EPROTO;

	tfm = crypto_alloc_shash("sha256", 0, 0);
	if (IS_ERR(tfm))
		return PTR_ERR(tfm);
	desc = kmalloc(sizeof(*desc) + crypto_shash_descsize(tfm), GFP_KERNEL);
	if (!desc) {
		crypto_free_shash(tfm);
		return -ENOMEM;
	}
	desc->tfm = tfm;

	ret = crypto_shash_init(desc);
	if (!ret)
		ret = crypto_shash_update(desc, (u8 *)header + sizeof(header->digest),
					 header_size - sizeof(header->digest));
	if (!ret)
		ret = crypto_shash_update(desc,
					 message + sizeof(__le32) + header_size,
					 length - sizeof(__le32) - header_size);
	if (!ret)
		ret = crypto_shash_final(desc, digest);
	if (!ret)
		memcpy(header->digest, digest, sizeof(header->digest));

	memzero_explicit(digest, sizeof(digest));
	kfree(desc);
	crypto_free_shash(tfm);
	return ret;
}


/*
 * Bent's capability protect (t2sep_probe): version-1 digest over a 0x50-prefixed
 * 100-byte frame hashes only 0x38 bytes of header tail (not the trailing
 * calendar_seconds), then the body starting at offset 0x54.
 */
static int t2_aks_digest_bent_cap_v1(void *message, size_t length)
{
	struct crypto_shash *tfm;
	struct shash_desc *desc;
	u8 digest[SHA256_DIGEST_SIZE];
	u8 *wire = message;
	int ret;

	if (length < 0x54 + 16)
		return -EINVAL;

	tfm = crypto_alloc_shash("sha256", 0, 0);
	if (IS_ERR(tfm))
		return PTR_ERR(tfm);
	desc = kmalloc(sizeof(*desc) + crypto_shash_descsize(tfm), GFP_KERNEL);
	if (!desc) {
		crypto_free_shash(tfm);
		return -ENOMEM;
	}
	desc->tfm = tfm;

	ret = crypto_shash_init(desc);
	if (!ret)
		ret = crypto_shash_update(desc, wire + 4 + 0x10, 0x38);
	if (!ret)
		ret = crypto_shash_update(desc, wire + 0x54, length - 0x54);
	if (!ret)
		ret = crypto_shash_final(desc, digest);
	if (!ret)
		memcpy(wire + 4, digest, 16);

	memzero_explicit(digest, sizeof(digest));
	kfree(desc);
	crypto_free_shash(tfm);
	return ret;
}

static bool t2_aks_operation_allowed(u8 operation)
{
	switch (operation) {
	case 0x03: /* load_keybag */
	case 0x04: /* change_lock_state */
	case 0x06: /* read-only copy_keybag_uuid */
	case 0x0d: /* make_system_keybag */
	case 0x19: /* get_device_state */
	case 0x21: /* bounded verify_secret_v1, with optional ACM context */
	case T2_SEP_AKS_GET_CAPABILITIES:
		return true;
	default:
		return false;
	}
}

static int t2_aks_exchange_locked(struct t2_sep_transport *sep, u8 operation,
				  const void *request_body,
				  size_t request_body_length,
				  u8 **response_body,
				  size_t *response_body_length,
				  s8 *sep_status_out)
{
	struct t2_aks_header_v2 *header;
	struct t2_sep_message request = { };
	struct t2_sep_message reply;
	size_t request_length;
	u16 reply_length;
	s8 reply_status;
	u8 transaction;
	unsigned int skipped = 0;
	int ret;

	*sep_status_out = 0;
	if (!t2_aks_operation_allowed(operation))
		return -EACCES;
	if (operation == 0x06 &&
	    !t2_aks_copy_keybag_uuid_request_allowed(request_body,
						request_body_length))
		return -EACCES;
	if (operation == 0x21 &&
	    !t2_aks_verify_secret_v1_request_allowed(request_body,
						      request_body_length))
		return -EACCES;
	if (request_body_length > T2_SEP_AKS_MAX_BODY_SIZE)
		return -EMSGSIZE;

	request_length = T2_SEP_AKS_V2_WIRE_SIZE + request_body_length;
	memset(sep->ool_in, 0, T2_SEP_OOL_SIZE);
	memset(sep->ool_out, 0, T2_SEP_OOL_SIZE);
	put_unaligned_le32(T2_SEP_AKS_HEADER_V2_SIZE, sep->ool_in);
	header = sep->ool_in + sizeof(__le32);
	header->v1.version = cpu_to_le32(T2_SEP_AKS_HEADER_V2);
	header->v1.usec_time = cpu_to_le64(ktime_get_boottime_ns() /
					      NSEC_PER_USEC);
	header->calendar_seconds = cpu_to_le64(ktime_get_real_seconds());
	if (operation == 0x21) {
		ret = t2_aks_stamp_verify_platform_data(header);
		if (ret)
			return ret;
	}
	if (request_body_length)
		memcpy(sep->ool_in + T2_SEP_AKS_V2_WIRE_SIZE,
		       request_body, request_body_length);

	ret = t2_aks_digest(sep->ool_in, request_length);
	if (ret)
		return ret;

	transaction = ++sep->next_transaction;
	if (!transaction)
		transaction = ++sep->next_transaction;
	request.word[0] = T2_SEP_AKS_ENDPOINT | (operation << 8) |
		(transaction << 16);
	request.word[1] = request_length << 16;
	ret = t2_sep_send(sep, &request);
	if (ret)
		return ret;

	for (;;) {
		ret = t2_sep_receive(sep, &reply);
		if (ret)
			return ret;
		if ((reply.word[0] & 0xff) == T2_SEP_AKS_ENDPOINT &&
		    (((reply.word[0] >> 8) & 0xff) == (operation | 0x80)) &&
		    ((reply.word[0] >> 16) & 0xff) == transaction)
			break;
		if (++skipped == 32)
			return -EOVERFLOW;
	}

	/* EP7 reply: endpoint, operation|response, transaction, signed status. */
	reply_status = (s8)(reply.word[0] >> 24);
	if (reply_status) {
		*sep_status_out = reply_status;
		dev_err(&sep->pdev->dev,
			"AKS operation %#x returned SEP status %d (flags %#x)\n",
			operation, reply_status, reply.word[1] & 0xffff);
		return -EREMOTEIO;
	}
	reply_length = reply.word[1] >> 16;
	if (reply_length < T2_SEP_AKS_V2_WIRE_SIZE ||
	    reply_length > T2_SEP_OOL_SIZE) {
		dev_err(&sep->pdev->dev,
			"AKS operation %#x returned invalid envelope length %u (mailbox info %#x)\n",
			operation, reply_length, reply.word[1] & 0xffff);
		return -EPROTO;
	}
	if (get_unaligned_le32(sep->ool_out) != T2_SEP_AKS_HEADER_V2_SIZE ||
	    get_unaligned_le32(sep->ool_out + sizeof(__le32) + 0x10) !=
	    T2_SEP_AKS_HEADER_V2) {
		dev_err(&sep->pdev->dev,
			"AKS operation %#x returned invalid envelope metadata (size %#x version %#x)\n",
			operation, get_unaligned_le32(sep->ool_out),
			get_unaligned_le32(sep->ool_out + sizeof(__le32) + 0x10));
		return -EPROTO;
	}

	{
		u8 expected[16];

		memcpy(expected, sep->ool_out + sizeof(__le32), sizeof(expected));
		memset(sep->ool_out + sizeof(__le32), 0, sizeof(expected));
		ret = t2_aks_digest(sep->ool_out, reply_length);
		if (!ret && memcmp(expected,
				sep->ool_out + sizeof(__le32), sizeof(expected)))
			ret = -EBADMSG;
		memzero_explicit(expected, sizeof(expected));
	}
	if (ret)
		return ret;

	*response_body = sep->ool_out + T2_SEP_AKS_V2_WIRE_SIZE;
	*response_body_length = reply_length - T2_SEP_AKS_V2_WIRE_SIZE;
	return 0;
}

static long t2_aks_ioctl(struct file *file, unsigned int command,
			 unsigned long argument)
{
	struct miscdevice *misc = file->private_data;
	struct t2_sep_transport *sep = container_of(misc,
		struct t2_sep_transport, aks_miscdev);
	struct t2_aks_ioc_exchange exchange;
	void __user *user_argument = (void __user *)argument;
	void *request = NULL;
	u8 *response;
	size_t response_length;
	int ret;

	if (command != T2_AKS_IOC_EXCHANGE)
		return -ENOTTY;
	if (copy_from_user(&exchange, user_argument, sizeof(exchange)))
		return -EFAULT;
	if (exchange.sep_status ||
	    memchr_inv(exchange.reserved0, 0, sizeof(exchange.reserved0)))
		return -EINVAL;
	if (exchange.request_length > T2_SEP_AKS_MAX_BODY_SIZE ||
	    exchange.response_capacity > T2_SEP_AKS_MAX_BODY_SIZE)
		return -EMSGSIZE;
	if (exchange.operation == 0x21 &&
	    (exchange.response_capacity != 12 || !exchange.response))
		return -EACCES;
	if (exchange.request_length) {
		request = memdup_user(u64_to_user_ptr(exchange.request),
				      exchange.request_length);
		if (IS_ERR(request))
			return PTR_ERR(request);
	}

	ret = mutex_lock_interruptible(&sep->exchange_lock);
	if (ret)
		goto out_free;
	ret = t2_aks_exchange_locked(sep, exchange.operation, request,
				     exchange.request_length, &response,
				     &response_length, &exchange.sep_status);
	if (ret) {
		if (exchange.sep_status &&
		    copy_to_user(user_argument, &exchange, sizeof(exchange)))
			ret = -EFAULT;
		goto out_unlock;
	}
	if (response_length > exchange.response_capacity) {
		ret = -ENOSPC;
		goto out_set_length;
	}
	if (response_length && copy_to_user(u64_to_user_ptr(exchange.response),
					 response, response_length)) {
		ret = -EFAULT;
		goto out_unlock;
	}

out_set_length:
	exchange.response_length = response_length;
	if (copy_to_user(user_argument, &exchange, sizeof(exchange)))
		ret = -EFAULT;
out_unlock:
	/* The reply may contain a private keybag UUID or state dictionary. */
	memzero_explicit(sep->ool_in, T2_SEP_OOL_SIZE);
	memzero_explicit(sep->ool_out, T2_SEP_OOL_SIZE);
	mutex_unlock(&sep->exchange_lock);
out_free:
	if (request) {
		memzero_explicit(request, exchange.request_length);
		kfree(request);
	}
	return ret;
}

static const struct file_operations t2_aks_fops = {
	.owner = THIS_MODULE,
	.unlocked_ioctl = t2_aks_ioctl,
	.compat_ioctl = compat_ptr_ioctl,
};

static void t2_sep_lab_fill_status(struct t2_sep_transport *sep,
				   struct t2_sep_lab_ioc_status *status)
{
	memset(status, 0, sizeof(*status));
	status->inbox_status = readl(sep->bar + T2_SEP_INBOX_STATUS);
	status->outbox_status = readl(sep->bar + T2_SEP_OUTBOX_STATUS);
	status->msi_inbox_count = atomic_read(&sep->msi_inbox_count);
	status->msi_outbox_count = atomic_read(&sep->msi_outbox_count);
	if (sep->ool_out)
		status->ool_out_first_le32 = get_unaligned_le32(sep->ool_out);
	status->next_transaction = sep->next_transaction;
	if (sep->ool_in_registered)
		status->flags |= T2_SEP_LAB_F_OOL_IN_REG;
	if (sep->ool_out_registered)
		status->flags |= T2_SEP_LAB_F_OOL_OUT_REG;
	if (sep->misc_registered)
		status->flags |= T2_SEP_LAB_F_MISC_AKS;
	if (sep->acm_misc_registered)
		status->flags |= T2_SEP_LAB_F_MISC_ACM;
	if (sep->lab_misc_registered)
		status->flags |= T2_SEP_LAB_F_LAB;
}

static int t2_sep_lab_raw_mb_locked(struct t2_sep_transport *sep,
				    struct t2_sep_lab_ioc_raw_mb *raw)
{
	struct t2_sep_message request = { };
	struct t2_sep_message reply;
	unsigned long timeout_us;
	unsigned int skipped = 0;
	u8 expect_ep;
	int ret;

	request.word[0] = raw->word[0];
	request.word[1] = raw->word[1];
	request.word[2] = raw->word[2];
	/* word[3] is always zero on the wire inside t2_sep_send. */

	ret = t2_sep_send(sep, &request);
	if (ret) {
		raw->result = ret;
		return ret;
	}

	if (!(raw->flags & T2_SEP_LAB_RAW_F_WAIT_REPLY)) {
		raw->result = 0;
		return 0;
	}

	timeout_us = (unsigned long)t2_sep_lab_clamp_timeout_ms(raw->timeout_ms) *
		USEC_PER_MSEC;
	expect_ep = FIELD_GET(T2_SEP_ENDPOINT_MASK, request.word[0]);

	{
		unsigned int waited = 0;

		for (;;) {
			unsigned long remain = timeout_us - waited;

			ret = t2_sep_receive_timeout(sep, &reply, remain, &waited);
			if (ret) {
				raw->result = ret;
				return ret;
			}
			if ((raw->flags & T2_SEP_LAB_RAW_F_ACCEPT_ANY_ENDPOINT) ||
			    FIELD_GET(T2_SEP_ENDPOINT_MASK, reply.word[0]) ==
			    expect_ep) {
				memcpy(raw->reply_word, reply.word,
				       sizeof(raw->reply_word));
				raw->result = 0;
				return 0;
			}
			if (++skipped == 32) {
				raw->result = -EOVERFLOW;
				return -EOVERFLOW;
			}
			if (waited >= timeout_us) {
				raw->result = -ETIMEDOUT;
				return -ETIMEDOUT;
			}
		}
	}
}

static int t2_sep_lab_ool_locked(struct t2_sep_transport *sep,
				 struct t2_sep_lab_ioc_ool *ool)
{
	size_t max_len;

	if (ool->reserved0)
		return -EINVAL;
	if (ool->offset >= T2_SEP_OOL_SIZE)
		return -EINVAL;
	max_len = T2_SEP_OOL_SIZE - ool->offset;
	if (ool->length > max_len)
		return -EMSGSIZE;

	switch (ool->direction) {
	case T2_SEP_LAB_OOL_DIR_WRITE:
		if (!sep->ool_in)
			return -ENODEV;
		if (!ool->length)
			return 0;
		if (!ool->user_buf)
			return -EINVAL;
		if (copy_from_user(sep->ool_in + ool->offset,
				   u64_to_user_ptr(ool->user_buf), ool->length))
			return -EFAULT;
		return 0;
	case T2_SEP_LAB_OOL_DIR_READ:
		if (!sep->ool_out)
			return -ENODEV;
		if (!ool->length)
			return 0;
		if (!ool->user_buf)
			return -EINVAL;
		if (copy_to_user(u64_to_user_ptr(ool->user_buf),
				 sep->ool_out + ool->offset, ool->length))
			return -EFAULT;
		return 0;
	case T2_SEP_LAB_OOL_DIR_ZERO:
		if (!sep->ool_in || !sep->ool_out)
			return -ENODEV;
		memset(sep->ool_in, 0, T2_SEP_OOL_SIZE);
		memset(sep->ool_out, 0, T2_SEP_OOL_SIZE);
		return 0;
	default:
		return -EINVAL;
	}
}

static int t2_sep_lab_ep0_locked(struct t2_sep_transport *sep,
				 struct t2_sep_lab_ioc_ep0 *ep0)
{
	dma_addr_t dma;
	bool registered;
	int ret;

	if (ep0->reserved0)
		return -EINVAL;

	switch (ep0->dma_sel) {
	case T2_SEP_LAB_DMA_OOL_IN:
		dma = sep->ool_in_dma;
		registered = sep->ool_in_registered;
		break;
	case T2_SEP_LAB_DMA_OOL_OUT:
		dma = sep->ool_out_dma;
		registered = sep->ool_out_registered;
		break;
	case T2_SEP_LAB_DMA_ACM_OOL_IN:
		if (!sep->acm_ool_in_registered) {
			ep0->result = -ENODEV;
			return -ENODEV;
		}
		dma = sep->acm_ool_in_dma;
		registered = true;
		break;
	case T2_SEP_LAB_DMA_ACM_OOL_OUT:
		if (!sep->acm_ool_out_registered) {
			ep0->result = -ENODEV;
			return -ENODEV;
		}
		dma = sep->acm_ool_out_dma;
		registered = true;
		break;
	default:
		return -EINVAL;
	}

	if (!registered) {
		ep0->result = -ENODEV;
		return -ENODEV;
	}

	ret = t2_sep_control(sep, ep0->target_endpoint, ep0->opcode, ep0->tag,
			     dma, ep0->size);
	ep0->result = ret;
	return ret;
}

static int t2_sep_lab_aks_locked(struct t2_sep_transport *sep,
				 struct t2_sep_lab_ioc_aks *aks,
				 const void *request_body)
{
	struct t2_aks_header_v1 *header_v1;
	struct t2_aks_header_v2 *header_v2;
	struct t2_sep_message request = { };
	struct t2_sep_message reply;
	size_t header_size;
	size_t wire_size;
	size_t request_length;
	unsigned long timeout_us;
	unsigned int skipped = 0;
	u8 transaction;
	u16 reply_length;
	s8 reply_status;
	u64 usec_time = 0;
	u8 *response_body;
	size_t response_body_length;
	int ret;

	aks->sep_status = 0;
	aks->response_length = 0;
	memset(aks->reply_word, 0, sizeof(aks->reply_word));

	if (aks->reserved0[0] || aks->reserved0[1] || aks->reserved0[2] ||
	    aks->reserved1[0] || aks->reserved1[1] || aks->reserved1[2])
		return -EINVAL;
	if (!sep->ool_in_registered || !sep->ool_out_registered)
		return -ENODEV;
	if (aks->header_ver != T2_SEP_AKS_HEADER_V1 &&
	    aks->header_ver != T2_SEP_AKS_HEADER_V2)
		return -EINVAL;
	if (aks->request_body_len > T2_SEP_AKS_MAX_BODY_SIZE ||
	    aks->response_capacity > T2_SEP_AKS_MAX_BODY_SIZE)
		return -EMSGSIZE;

	if (aks->header_ver == T2_SEP_AKS_HEADER_V1) {
		header_size = T2_SEP_AKS_HEADER_V1_SIZE;
		wire_size = T2_SEP_AKS_V1_WIRE_SIZE;
	} else {
		header_size = T2_SEP_AKS_HEADER_V2_SIZE;
		wire_size = T2_SEP_AKS_V2_WIRE_SIZE;
	}
	request_length = wire_size + aks->request_body_len;
	if (request_length > T2_SEP_OOL_SIZE)
		return -EMSGSIZE;

	memset(sep->ool_in, 0, T2_SEP_OOL_SIZE);
	memset(sep->ool_out, 0, T2_SEP_OOL_SIZE);
	put_unaligned_le32(header_size, sep->ool_in);
	header_v1 = sep->ool_in + sizeof(__le32);
	header_v1->version = cpu_to_le32(aks->header_ver);
	if (!aks->zero_usec_time)
		usec_time = ktime_get_boottime_ns() / NSEC_PER_USEC;
	header_v1->usec_time = cpu_to_le64(usec_time);
	if (aks->header_ver == T2_SEP_AKS_HEADER_V2) {
		header_v2 = sep->ool_in + sizeof(__le32);
		header_v2->calendar_seconds =
			cpu_to_le64(ktime_get_real_seconds());
	}
	if (aks->request_body_len)
		memcpy(sep->ool_in + wire_size, request_body,
		       aks->request_body_len);

	if (!aks->skip_digest) {
		ret = t2_aks_digest(sep->ool_in, request_length);
		if (ret) {
			aks->result = ret;
			return ret;
		}
	}

	transaction = ++sep->next_transaction;
	if (!transaction)
		transaction = ++sep->next_transaction;
	request.word[0] = T2_SEP_AKS_ENDPOINT | (aks->operation << 8) |
		(transaction << 16);
	request.word[1] = request_length << 16;
	ret = t2_sep_send(sep, &request);
	if (ret) {
		aks->result = ret;
		return ret;
	}

	timeout_us = (unsigned long)t2_sep_lab_clamp_timeout_ms(aks->timeout_ms) *
		USEC_PER_MSEC;

	/*
	 * Single budget like research capability wait (not short T2_SEP_TIMEOUT_US
	 * per attempt). Drain unrelated messages until match/timeout/overflow.
	 */
	{
		unsigned int waited = 0;

		for (;;) {
			unsigned long remain = timeout_us - waited;

			ret = t2_sep_receive_timeout(sep, &reply, remain, &waited);
			if (ret) {
				dev_warn(&sep->pdev->dev,
					 "lab AKS op %#x timeout after %lu us; ool_out_nonzero=%u\n",
					 aks->operation, timeout_us,
					 get_unaligned_le32(sep->ool_out) ? 1 : 0);
				aks->result = ret;
				return ret;
			}

			if ((reply.word[0] & 0xff) == T2_SEP_AKS_ENDPOINT &&
			    (((reply.word[0] >> 8) & 0xff) ==
			     (aks->operation | 0x80)) &&
			    ((reply.word[0] >> 16) & 0xff) == transaction)
				break;

			if (aks->accept_any_ep7 &&
			    (reply.word[0] & 0xff) == T2_SEP_AKS_ENDPOINT)
				break;

			if (++skipped == 32) {
				aks->result = -EOVERFLOW;
				return -EOVERFLOW;
			}
			if (waited >= timeout_us) {
				dev_warn(&sep->pdev->dev,
					 "lab AKS op %#x timeout after %lu us; ool_out_nonzero=%u\n",
					 aks->operation, timeout_us,
					 get_unaligned_le32(sep->ool_out) ? 1 : 0);
				aks->result = -ETIMEDOUT;
				return -ETIMEDOUT;
			}
		}
	}

	memcpy(aks->reply_word, reply.word, sizeof(aks->reply_word));
	reply_status = (s8)(reply.word[0] >> 24);
	aks->sep_status = reply_status;
	if (reply_status) {
		aks->result = -EREMOTEIO;
		return -EREMOTEIO;
	}

	reply_length = reply.word[1] >> 16;
	if (reply_length < wire_size || reply_length > T2_SEP_OOL_SIZE) {
		aks->result = -EPROTO;
		return -EPROTO;
	}

	response_body = sep->ool_out + wire_size;
	response_body_length = reply_length - wire_size;
	if (response_body_length > aks->response_capacity) {
		aks->response_length = response_body_length;
		aks->result = -ENOSPC;
		return -ENOSPC;
	}
	if (response_body_length && aks->response) {
		if (copy_to_user(u64_to_user_ptr(aks->response), response_body,
				 response_body_length)) {
			aks->result = -EFAULT;
			return -EFAULT;
		}
	}
	aks->response_length = response_body_length;
	aks->result = 0;
	return 0;
}

static long t2_sep_lab_ioctl(struct file *file, unsigned int command,
			     unsigned long argument)
{
	struct miscdevice *misc = file->private_data;
	struct t2_sep_transport *sep = container_of(misc,
		struct t2_sep_transport, lab_miscdev);
	void __user *user_argument = (void __user *)argument;
	int ret;

	switch (command) {
	case T2_SEP_LAB_IOC_STATUS: {
		struct t2_sep_lab_ioc_status status;

		ret = mutex_lock_interruptible(&sep->exchange_lock);
		if (ret)
			return ret;
		t2_sep_lab_fill_status(sep, &status);
		mutex_unlock(&sep->exchange_lock);
		if (copy_to_user(user_argument, &status, sizeof(status)))
			return -EFAULT;
		return 0;
	}
	case T2_SEP_LAB_IOC_RAW_MB: {
		struct t2_sep_lab_ioc_raw_mb raw;

		if (copy_from_user(&raw, user_argument, sizeof(raw)))
			return -EFAULT;
		memset(raw.reply_word, 0, sizeof(raw.reply_word));
		raw.result = 0;
		ret = mutex_lock_interruptible(&sep->exchange_lock);
		if (ret)
			return ret;
		ret = t2_sep_lab_raw_mb_locked(sep, &raw);
		mutex_unlock(&sep->exchange_lock);
		if (copy_to_user(user_argument, &raw, sizeof(raw)))
			return -EFAULT;
		return ret;
	}
	case T2_SEP_LAB_IOC_OOL: {
		struct t2_sep_lab_ioc_ool ool;

		if (copy_from_user(&ool, user_argument, sizeof(ool)))
			return -EFAULT;
		ret = mutex_lock_interruptible(&sep->exchange_lock);
		if (ret)
			return ret;
		ret = t2_sep_lab_ool_locked(sep, &ool);
		mutex_unlock(&sep->exchange_lock);
		return ret;
	}
	case T2_SEP_LAB_IOC_EP0: {
		struct t2_sep_lab_ioc_ep0 ep0;

		if (copy_from_user(&ep0, user_argument, sizeof(ep0)))
			return -EFAULT;
		ep0.result = 0;
		ret = mutex_lock_interruptible(&sep->exchange_lock);
		if (ret)
			return ret;
		ret = t2_sep_lab_ep0_locked(sep, &ep0);
		mutex_unlock(&sep->exchange_lock);
		if (copy_to_user(user_argument, &ep0, sizeof(ep0)))
			return -EFAULT;
		return ret;
	}
	case T2_SEP_LAB_IOC_AKS: {
		struct t2_sep_lab_ioc_aks aks;
		void *request = NULL;

		if (copy_from_user(&aks, user_argument, sizeof(aks)))
			return -EFAULT;
		aks.sep_status = 0;
		aks.response_length = 0;
		aks.result = 0;
		memset(aks.reply_word, 0, sizeof(aks.reply_word));
		if (aks.request_body_len) {
			if (!aks.request_body)
				return -EINVAL;
			request = memdup_user(u64_to_user_ptr(aks.request_body),
					      aks.request_body_len);
			if (IS_ERR(request))
				return PTR_ERR(request);
		}
		ret = mutex_lock_interruptible(&sep->exchange_lock);
		if (ret)
			goto out_free_aks;
		ret = t2_sep_lab_aks_locked(sep, &aks, request);
		memzero_explicit(sep->ool_in, T2_SEP_OOL_SIZE);
		memzero_explicit(sep->ool_out, T2_SEP_OOL_SIZE);
		mutex_unlock(&sep->exchange_lock);
		if (copy_to_user(user_argument, &aks, sizeof(aks)))
			ret = -EFAULT;
out_free_aks:
		if (request) {
			memzero_explicit(request, aks.request_body_len);
			kfree(request);
		}
		return ret;
	}
	default:
		return -ENOTTY;
	}
}

static const struct file_operations t2_sep_lab_fops = {
	.owner = THIS_MODULE,
	.unlocked_ioctl = t2_sep_lab_ioctl,
	.compat_ioctl = compat_ptr_ioctl,
};

static bool t2_acm_command_allowed(const u8 *request, size_t length)
{
	static const u8 prefix[] = { 'D', 'R', 'C', 'S' };

	if (length < 8 || memcmp(request, prefix, sizeof(prefix)) ||
	    request[5] != 0 || request[6] != 0 || request[7] != 1)
		return false;
	switch (request[4]) {
	case 0x01: /* legacy context create */
	case 0x24: /* context create with tracking */
		return length == 12; /* command header + appended effective UID */
	case 0x02: /* context destroy */
	case 0x13: /* externalize the active context */
		return length == 24; /* command header + 16-byte context */
	case 0x03: /* TouchIdEnrollment policy, empty parameter array */
		return length == 51 &&
			!memcmp(request + 24, "TouchIdEnrollment\0", 18) &&
			request[42] <= 1 &&
			!memchr_inv(request + 43, 0, 8);
	case 0x28: /* request-10 type-5 identity secret, no parameters */
		return length >= 37 && length <= 36 + 0x80 &&
			get_unaligned_le32(request + 24) == 5 &&
			get_unaligned_le32(request + 28) == length - 36 &&
			!memchr_inv(request + length - 4, 0, 4);
	default:
		return false;
	}
}

static bool t2_acm_response_buffer_valid(const u8 *request,
					 u32 capacity, u64 response)
{
	return t2_acm_response_capacity_allowed(request[4], capacity,
						response != 0);
}

static void t2_acm_forget_identity_locked(struct t2_sep_transport *sep)
{
	sep->acm_identity_secret_set = false;
	sep->acm_identity_secret_live = false;
	sep->acm_identity_secret_externalized = false;
	sep->acm_identity_secret_consumed = false;
	sep->acm_identity_target_created = false;
	sep->acm_identity_secret_user_id = 0;
	memzero_explicit(sep->acm_identity_secret_context,
			 sizeof(sep->acm_identity_secret_context));
}

static void t2_acm_clear_context_locked(struct t2_sep_transport *sep)
{
	memzero_explicit(sep->acm_context, sizeof(sep->acm_context));
	sep->acm_context_active = false;
	sep->acm_context_user_id = 0;
}

static bool t2_acm_identity_is_current_locked(const struct t2_sep_transport *sep)
{
	return sep->acm_context_active &&
		!memcmp(sep->acm_context, sep->acm_identity_secret_context,
			sizeof(sep->acm_context));
}

static bool t2_acm_split_target_create_allowed_locked(
	const struct t2_sep_transport *sep, const u8 *request)
{
	return t2_acm_split_target_create_allowed(
		request[4], sep->acm_context_active,
		sep->acm_identity_secret_live,
		sep->acm_identity_secret_externalized,
		sep->acm_identity_secret_consumed,
		sep->acm_identity_target_created,
		t2_acm_identity_is_current_locked(sep),
		get_unaligned_le32(request + 8) ==
			sep->acm_identity_secret_user_id);
}

static void t2_acm_restore_identity_locked(struct t2_sep_transport *sep)
{
	memcpy(sep->acm_context, sep->acm_identity_secret_context,
	       sizeof(sep->acm_context));
	sep->acm_context_user_id = sep->acm_identity_secret_user_id;
	sep->acm_context_active = true;
}

static void t2_acm_poison_locked(struct t2_sep_transport *sep)
{
	sep->acm_poisoned = true;
	if (!++sep->acm_generation)
		++sep->acm_generation;
	t2_acm_clear_context_locked(sep);
	t2_acm_forget_identity_locked(sep);
}

static int t2_acm_validate_context_locked(struct t2_sep_transport *sep,
					  const u8 *request)
{
	if (t2_acm_split_target_create_allowed_locked(sep, request))
		return 0;
	switch (t2_acm_context_preflight(request[4],
					 sep->acm_context_active)) {
	case T2_ACM_CONTEXT_ALLOW:
		return 0;
	case T2_ACM_CONTEXT_BUSY:
		return -EBUSY;
	case T2_ACM_CONTEXT_STALE:
		return -ESTALE;
	case T2_ACM_CONTEXT_MATCH_REQUIRED:
		return memcmp(request + 8, sep->acm_context,
			      sizeof(sep->acm_context)) ? -EACCES : 0;
	case T2_ACM_CONTEXT_DENY:
		return -EACCES;
	}
	return -EACCES;
}

static int t2_acm_record_reply_locked(struct t2_sep_transport *sep,
				      const u8 *request, const u8 *response,
				      size_t response_length, u32 response_info)
{
	bool split_target_create =
		t2_acm_split_target_create_allowed_locked(sep, request);

	switch (t2_acm_reply_action(request[4], response_length,
				   response_info)) {
	case T2_ACM_REPLY_ACCEPT:
		if (request[4] == 0x28 && sep->acm_context_active &&
		    !sep->acm_identity_target_created) {
			memcpy(sep->acm_identity_secret_context, sep->acm_context,
			       sizeof(sep->acm_identity_secret_context));
			sep->acm_identity_secret_user_id = sep->acm_context_user_id;
			sep->acm_identity_secret_set = true;
			sep->acm_identity_secret_live = true;
			sep->acm_identity_secret_externalized = false;
			sep->acm_identity_secret_consumed = false;
		} else if (request[4] == 0x13 &&
			   sep->acm_identity_secret_set &&
			   !memcmp(sep->acm_context,
				   sep->acm_identity_secret_context,
				   sizeof(sep->acm_context))) {
			sep->acm_identity_secret_externalized = true;
		}
		return 0;
	case T2_ACM_REPLY_REJECT:
		return -EPROTO;
	case T2_ACM_REPLY_POISON:
		/* SEP may have created a context whose handle is unavailable. */
		t2_acm_poison_locked(sep);
		return -EPROTO;
	case T2_ACM_REPLY_SET_CONTEXT:
		if (split_target_create &&
		    !memcmp(response, sep->acm_identity_secret_context,
			    sizeof(sep->acm_identity_secret_context))) {
			t2_acm_poison_locked(sep);
			return -EPROTO;
		}
		if (!split_target_create)
			t2_acm_forget_identity_locked(sep);
		else
			sep->acm_identity_target_created = true;
		memcpy(sep->acm_context, response, sizeof(sep->acm_context));
		sep->acm_context_user_id = get_unaligned_le32(request + 8);
		sep->acm_context_active = true;
		return 0;
	case T2_ACM_REPLY_SET_CONTEXT_AND_REJECT:
		if (split_target_create &&
		    !memcmp(response, sep->acm_identity_secret_context,
			    sizeof(sep->acm_identity_secret_context))) {
			t2_acm_poison_locked(sep);
			return -EPROTO;
		}
		if (!split_target_create)
			t2_acm_forget_identity_locked(sep);
		else
			sep->acm_identity_target_created = true;
		memcpy(sep->acm_context, response, sizeof(sep->acm_context));
		sep->acm_context_user_id = get_unaligned_le32(request + 8);
		sep->acm_context_active = true;
		return -EPROTO;
	case T2_ACM_REPLY_CLEAR_CONTEXT:
		if (sep->acm_identity_secret_live &&
		    sep->acm_identity_target_created &&
		    memcmp(request + 8, sep->acm_identity_secret_context,
			   sizeof(sep->acm_identity_secret_context)))
			t2_acm_restore_identity_locked(sep);
		else {
			t2_acm_clear_context_locked(sep);
			t2_acm_forget_identity_locked(sep);
		}
		return 0;
	case T2_ACM_REPLY_CLEAR_CONTEXT_AND_REJECT:
		t2_acm_clear_context_locked(sep);
		t2_acm_forget_identity_locked(sep);
		return -EPROTO;
	}
	return -EPROTO;
}

static int t2_acm_exchange_locked(struct t2_sep_transport *sep,
				  u8 request_code, u32 request_info,
				  const void *request_body,
				  size_t request_body_length,
				  u8 **response_body,
				  size_t *response_body_length,
				  u32 *response_info)
{
	struct t2_sep_message request = { };
	struct t2_sep_message reply;
	unsigned int skipped = 0;
	u16 reply_length;
	int ret;

	if (request_code != 1 || request_info != 0 ||
	    request_body_length > T2_SEP_OOL_SIZE ||
	    !t2_acm_command_allowed(request_body, request_body_length))
		return -EACCES;

	memset(sep->acm_ool_in, 0, T2_SEP_OOL_SIZE);
	memset(sep->acm_ool_out, 0, T2_SEP_OOL_SIZE);
	memcpy(sep->acm_ool_in, request_body, request_body_length);
	request.word[0] = T2_SEP_ACM_ENDPOINT | (request_code << 8) |
		(request_body_length << 16);
	request.word[1] = request_info;
	ret = t2_sep_send(sep, &request);
	if (ret)
		return ret;

	for (;;) {
		ret = t2_sep_receive(sep, &reply);
		if (ret) {
			t2_acm_poison_locked(sep);
			return ret;
		}
		if ((reply.word[0] & 0xff) == T2_SEP_ACM_ENDPOINT &&
		    ((reply.word[0] >> 8) & 0xff) == request_code)
			break;
		if (++skipped == 32) {
			t2_acm_poison_locked(sep);
			return -EOVERFLOW;
		}
	}

	reply_length = reply.word[0] >> 16;
	if (reply_length > T2_SEP_OOL_SIZE) {
		t2_acm_poison_locked(sep);
		return -EPROTO;
	}
	*response_body = sep->acm_ool_out;
	*response_body_length = reply_length;
	*response_info = reply.word[1];
	return 0;
}

static long t2_acm_ioctl(struct file *file, unsigned int command,
			 unsigned long argument)
{
	struct miscdevice *misc = file->private_data;
	struct t2_sep_transport *sep = container_of(misc,
		struct t2_sep_transport, acm_miscdev);
	void __user *user_argument = (void __user *)argument;
	struct t2_acm_ioc_exchange exchange;
	struct t2_acm_ioc_info info = { };
	void *request = NULL;
	u8 *response = NULL;
	size_t response_length = 0;
	u32 response_info = 0;
	int ret;

	if (!capable(CAP_SYS_ADMIN))
		return -EPERM;
	if (command == T2_ACM_IOC_GET_INFO) {
		ret = mutex_lock_interruptible(&sep->exchange_lock);
		if (ret)
			return ret;
		info.generation = sep->acm_generation;
		info.capacity = T2_SEP_OOL_SIZE;
		if (sep->acm_poisoned)
			info.flags |= T2_ACM_INFO_F_POISONED;
		mutex_unlock(&sep->exchange_lock);
		return copy_to_user(user_argument, &info, sizeof(info)) ?
			-EFAULT : 0;
	}
	if (command != T2_ACM_IOC_EXCHANGE)
		return -ENOTTY;
	if (copy_from_user(&exchange, user_argument, sizeof(exchange)))
		return -EFAULT;
	if (memchr_inv(exchange.reserved0, 0, sizeof(exchange.reserved0)) ||
	    !exchange.request_length ||
	    exchange.request_length > T2_SEP_OOL_SIZE ||
	    exchange.response_capacity > T2_SEP_OOL_SIZE || !exchange.request)
		return -EINVAL;
	request = memdup_user(u64_to_user_ptr(exchange.request),
			      exchange.request_length);
	if (IS_ERR(request))
		return PTR_ERR(request);
	if (!t2_acm_command_allowed(request, exchange.request_length) ||
	    !t2_acm_response_buffer_valid(request, exchange.response_capacity,
					  exchange.response)) {
		ret = -EACCES;
		goto out;
	}

	ret = mutex_lock_interruptible(&sep->exchange_lock);
	if (ret)
		goto out;
	if (exchange.generation != sep->acm_generation) {
		exchange.generation = sep->acm_generation;
		ret = -ESTALE;
		goto out_copy_exchange;
	}
	if (sep->acm_poisoned) {
		ret = -ESHUTDOWN;
		goto out_unlock;
	}
	ret = t2_acm_validate_context_locked(sep, request);
	if (ret)
		goto out_unlock;
	ret = t2_acm_exchange_locked(sep, exchange.request_code,
			exchange.request_info, request, exchange.request_length,
			&response, &response_length, &response_info);
	if (ret)
		goto out_unlock;
	exchange.response_length = response_length;
	exchange.response_info = response_info;
	ret = t2_acm_record_reply_locked(sep, request, response,
					 response_length, response_info);
	if (ret)
		goto out_copy_exchange;
	if (response_length > exchange.response_capacity) {
		ret = -ENOSPC;
		goto out_copy_exchange;
	}
	if (response_length && copy_to_user(u64_to_user_ptr(exchange.response),
					 response, response_length)) {
		ret = -EFAULT;
		goto out_unlock;
	}
out_copy_exchange:
	if (copy_to_user(user_argument, &exchange, sizeof(exchange)))
		ret = -EFAULT;
out_unlock:
	memzero_explicit(sep->acm_ool_in, T2_SEP_OOL_SIZE);
	memzero_explicit(sep->acm_ool_out, T2_SEP_OOL_SIZE);
	mutex_unlock(&sep->exchange_lock);
out:
	memzero_explicit(request, exchange.request_length);
	kfree(request);
	return ret;
}

static int t2_acm_open(struct inode *inode, struct file *file)
{
	struct miscdevice *misc = file->private_data;
	struct t2_sep_transport *sep = container_of(misc,
		struct t2_sep_transport, acm_miscdev);
	int ret;

	if (!capable(CAP_SYS_ADMIN))
		return -EPERM;
	if (atomic_cmpxchg(&sep->acm_opened, 0, 1))
		return -EBUSY;
	ret = nonseekable_open(inode, file);
	if (ret)
		atomic_set(&sep->acm_opened, 0);
	return ret;
}

static int t2_acm_release(struct inode *inode, struct file *file)
{
	struct miscdevice *misc = file->private_data;
	struct t2_sep_transport *sep = container_of(misc,
		struct t2_sep_transport, acm_miscdev);
	u8 request[8 + T2_ACM_CONTEXT_SIZE] = {
		'D', 'R', 'C', 'S', 0x02, 0, 0, 1,
	};
	u8 *response = NULL;
	size_t response_length = 0;
	u32 response_info = 0;
	int ret = 0;

	(void)inode;

	mutex_lock(&sep->exchange_lock);
	for (int pass = 0; pass < 2 && sep->acm_context_active &&
	     !sep->acm_poisoned; pass++) {
		memcpy(request + 8, sep->acm_context,
		       sizeof(sep->acm_context));
		response = NULL;
		response_length = 0;
		response_info = 0;
		ret = t2_acm_exchange_locked(sep, 1, 0, request,
					     sizeof(request), &response,
					     &response_length, &response_info);
		if (ret || response_info || response_length) {
			dev_warn(&sep->pdev->dev,
				 "automatic ACM context cleanup failed; endpoint disabled until reboot\n");
			if (!sep->acm_poisoned)
				t2_acm_poison_locked(sep);
			break;
		}
	}
	memzero_explicit(sep->acm_ool_in, T2_SEP_OOL_SIZE);
	memzero_explicit(sep->acm_ool_out, T2_SEP_OOL_SIZE);
	mutex_unlock(&sep->exchange_lock);
	memzero_explicit(request, sizeof(request));
	atomic_set(&sep->acm_opened, 0);
	return 0;
}

static const struct file_operations t2_acm_fops = {
	.owner = THIS_MODULE,
	.open = t2_acm_open,
	.release = t2_acm_release,
	.unlocked_ioctl = t2_acm_ioctl,
	.compat_ioctl = compat_ptr_ioctl,
};

/*
 * Upstream capability probe.  Used when no research capability parameter
 * is set (aks_cap_variant == 0 and aks_cap_trace, aks_cap_accept_any_ep7,
 * aks_cap_timeout_sec, and aks_cap_zero_time are all off).  The body matches
 * upstream main.  Research frames and the traced wait stay in
 * t2_aks_probe_capabilities_research.
 */
static int t2_aks_probe_capabilities_stock(struct t2_sep_transport *sep)
{
	struct t2_aks_header_v1 *header;
	struct t2_sep_message request = { };
	struct t2_sep_message reply;
	u8 *payload;
	u16 reply_length;
	u8 transaction = 1;
	unsigned int skipped = 0;
	int ret;

	memset(sep->ool_in, 0, T2_SEP_OOL_SIZE);
	memset(sep->ool_out, 0, T2_SEP_OOL_SIZE);
	put_unaligned_le32(T2_SEP_AKS_HEADER_V1_SIZE, sep->ool_in);
	header = sep->ool_in + sizeof(__le32);
	header->version = cpu_to_le32(T2_SEP_AKS_HEADER_V1);
	header->usec_time = cpu_to_le64(ktime_get_boottime_ns() /
					   NSEC_PER_USEC);

	/* Request payload: result=0, selector=1, empty input blob. */
	payload = sep->ool_in + T2_SEP_AKS_V1_WIRE_SIZE;
	put_unaligned_le32(0, payload);
	put_unaligned_le64(1, payload + sizeof(__le32));
	put_unaligned_le32(0, payload + sizeof(__le32) + sizeof(__le64));
	ret = t2_aks_digest(sep->ool_in, T2_SEP_AKS_CAP_REQ_SIZE);
	if (ret)
		return ret;

	/* EP7 descriptor: endpoint, operation, transaction, OOL length at +6. */
	request.word[0] = T2_SEP_AKS_ENDPOINT |
		(T2_SEP_AKS_GET_CAPABILITIES << 8) | (transaction << 16);
	request.word[1] = T2_SEP_AKS_CAP_REQ_SIZE << 16;
	ret = t2_sep_send(sep, &request);
	if (ret)
		return ret;

	for (;;) {
		ret = t2_sep_receive(sep, &reply);
		if (ret)
			return ret;
		if ((reply.word[0] & 0xff) == T2_SEP_AKS_ENDPOINT &&
		    (((reply.word[0] >> 8) & 0x7f) ==
		     T2_SEP_AKS_GET_CAPABILITIES) &&
		    ((reply.word[0] >> 16) & 0xff) == transaction)
			break;
		if (++skipped == 32)
			return -EOVERFLOW;
	}

	reply_length = reply.word[1] >> 16;
	if (reply_length < T2_SEP_AKS_V1_WIRE_SIZE ||
	    reply_length > T2_SEP_OOL_SIZE)
		return -EPROTO;
	if (get_unaligned_le32(sep->ool_out) != T2_SEP_AKS_HEADER_V1_SIZE ||
	    get_unaligned_le32(sep->ool_out + sizeof(__le32) + 0x10) !=
	    T2_SEP_AKS_HEADER_V1)
		return -EPROTO;

	/* Recompute in a scratch copy so malformed replies never look valid. */
	{
		u8 expected[16];

		memcpy(expected, sep->ool_out + sizeof(__le32), sizeof(expected));
		memset(sep->ool_out + sizeof(__le32), 0, sizeof(expected));
		ret = t2_aks_digest(sep->ool_out, reply_length);
		if (!ret && memcmp(expected,
				sep->ool_out + sizeof(__le32), sizeof(expected)))
			ret = -EBADMSG;
		memzero_explicit(expected, sizeof(expected));
	}
	if (ret)
		return ret;
	if (reply_length < T2_SEP_AKS_CAP_REQ_SIZE)
		return -EPROTO;
	payload = sep->ool_out + T2_SEP_AKS_V1_WIRE_SIZE;
	if (get_unaligned_le32(payload)) {
		dev_warn(&sep->pdev->dev,
			 "AppleKeyStore capability query returned status %#x\n",
			 get_unaligned_le32(payload));
		return -EREMOTEIO;
	}

	dev_info(&sep->pdev->dev,
		 "AppleKeyStore capability reply passed integrity check: value=%#llx length=%u\n",
		 (unsigned long long)get_unaligned_le64(payload + sizeof(__le32)),
		 reply_length);
	return 0;
}


static int t2_aks_probe_capabilities_research(struct t2_sep_transport *sep)
{
	struct t2_aks_header_v1 *header;
	struct t2_sep_message request = { };
	struct t2_sep_message reply;
	u8 *payload;
	u16 reply_length;
	u8 transaction = 1;
	unsigned int skipped = 0;
	unsigned int waited;
	u32 inbox, outbox;
	u64 usec_time = 0;
	unsigned long timeout_us;
	int ret;

	timeout_us = (unsigned long)aks_cap_timeout_sec * USEC_PER_SEC;
	if (!timeout_us)
		timeout_us = T2_SEP_TIMEOUT_US;

	memset(sep->ool_in, 0, T2_SEP_OOL_SIZE);
	memset(sep->ool_out, 0, T2_SEP_OOL_SIZE);

	{
		u32 header_size = T2_SEP_AKS_HEADER_V1_SIZE;
		u32 header_version = T2_SEP_AKS_HEADER_V1;
		u32 wire_size = T2_SEP_AKS_V1_WIRE_SIZE;
		u32 req_size = T2_SEP_AKS_CAP_REQ_SIZE;
		u64 selector = 1;
		u32 mb_len;

		if (aks_cap_variant == 6) {
			/*
			 * Exact bent t2sep_probe capabilities frame:
			 * prefix 0x50, version 1, total 100, mb 0x00640000,
			 * digest via header_tail 0x38 + body at 0x54.
			 */
			u8 *send = sep->ool_in;

			memset(send, 0, 100);
			put_unaligned_le32(T2_SEP_AKS_HEADER_V2_SIZE, send);
			put_unaligned_le32(T2_SEP_AKS_HEADER_V1, send + 4 + 0x10);
			if (!aks_cap_zero_time)
				usec_time = ktime_get_boottime_ns() / NSEC_PER_USEC;
			put_unaligned_le64(usec_time, send + 4 + 0x14);
			put_unaligned_le64(1, send + 0x54 + 4);
			ret = t2_aks_digest_bent_cap_v1(send, 100);
			if (ret)
				return ret;
			dma_wmb();
			request.word[0] = T2_SEP_AKS_ENDPOINT |
				(T2_SEP_AKS_GET_CAPABILITIES << 8) |
				(transaction << 16);
			request.word[1] = 0x00640000;
			header_size = T2_SEP_AKS_HEADER_V2_SIZE;
			header_version = T2_SEP_AKS_HEADER_V1;
			req_size = 100;
			selector = 1;
			if (aks_cap_trace)
				dev_info(&sep->pdev->dev,
					 "research capability probe: variant=%u zero_time=%u usec=%llu selector=%llu hdr_ver=%u req_size=%#x mb_word1=%#x ool_in_dma=0x%llx ool_out_dma=0x%llx timeout_us=%lu (bent-compat)\n",
					 aks_cap_variant, aks_cap_zero_time,
					 (unsigned long long)usec_time,
					 (unsigned long long)selector,
					 header_version, req_size,
					 request.word[1],
					 (unsigned long long)sep->ool_in_dma,
					 (unsigned long long)sep->ool_out_dma,
					 timeout_us);
			goto bent_send;
		}

		if (aks_cap_variant == 1)
			selector = 0;
		else if (aks_cap_variant == 2) {
			header_size = T2_SEP_AKS_HEADER_V2_SIZE;
			header_version = T2_SEP_AKS_HEADER_V2;
			wire_size = T2_SEP_AKS_V2_WIRE_SIZE;
			/* length prefix + v2 header + result/selector/bloblen */
			req_size = wire_size + sizeof(__le32) + sizeof(__le64) +
				sizeof(__le32);
		} else if (aks_cap_variant == 5)
			transaction = 3;

		put_unaligned_le32(header_size, sep->ool_in);
		header = sep->ool_in + sizeof(__le32);
		header->version = cpu_to_le32(header_version);
		if (!aks_cap_zero_time)
			usec_time = ktime_get_boottime_ns() / NSEC_PER_USEC;
		header->usec_time = cpu_to_le64(usec_time);

		/* Request payload: result=0, selector, empty input blob. */
		payload = sep->ool_in + wire_size;
		put_unaligned_le32(0, payload);
		put_unaligned_le64(selector, payload + sizeof(__le32));
		put_unaligned_le32(0, payload + sizeof(__le32) + sizeof(__le64));
		ret = t2_aks_digest(sep->ool_in, req_size);
		if (ret)
			return ret;

		mb_len = req_size;
		if (aks_cap_variant == 4)
			mb_len = T2_SEP_OOL_SIZE;

		request.word[0] = T2_SEP_AKS_ENDPOINT |
			(T2_SEP_AKS_GET_CAPABILITIES << 8) | (transaction << 16);
		if (aks_cap_variant == 3)
			request.word[1] = mb_len; /* length in low 16 (A/B) */
		else
			request.word[1] = mb_len << 16;

		if (aks_cap_trace)
			dev_info(&sep->pdev->dev,
				 "research capability probe: variant=%u zero_time=%u usec=%llu selector=%llu hdr_ver=%u req_size=%#x mb_word1=%#x ool_in_dma=0x%llx ool_out_dma=0x%llx timeout_us=%lu\n",
				 aks_cap_variant, aks_cap_zero_time,
				 (unsigned long long)usec_time,
				 (unsigned long long)selector, header_version,
				 req_size, request.word[1],
				 (unsigned long long)sep->ool_in_dma,
				 (unsigned long long)sep->ool_out_dma,
				 timeout_us);
	}

bent_send:
	; /* variant 6 jumps here after building request words */

	ret = t2_sep_send(sep, &request);
	if (ret)
		return ret;

	if (aks_cap_trace) {
		inbox = readl(sep->bar + T2_SEP_INBOX_STATUS);
		outbox = readl(sep->bar + T2_SEP_OUTBOX_STATUS);
		dev_info(&sep->pdev->dev,
			 "research capability sent: req=%08x %08x %08x %08x inbox=%#x outbox=%#x\n",
			 request.word[0], request.word[1], request.word[2],
			 request.word[3], inbox, outbox);
	}

	/*
	 * Capability-only wait loop. Stock t2_sep_receive uses T2_SEP_TIMEOUT_US;
	 * Air bring-up needs a longer, traced wait and optional EP7 accept-any.
	 */
	for (waited = 0; waited < timeout_us; waited += 100) {
		inbox = readl(sep->bar + T2_SEP_INBOX_STATUS);
		if (!(inbox & T2_SEP_INBOX_EMPTY)) {
			reply.word[0] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x0);
			reply.word[1] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x4);
			reply.word[2] = readl(sep->bar + T2_SEP_INBOX_DATA + 0x8);
			reply.word[3] = readl(sep->bar + T2_SEP_INBOX_DATA + 0xc);

			if (aks_cap_trace)
				dev_info(&sep->pdev->dev,
					 "research capability rx: %08x %08x %08x %08x skipped=%u waited_us=%u\n",
					 reply.word[0], reply.word[1], reply.word[2],
					 reply.word[3], skipped, waited);

			if ((reply.word[0] & 0xff) == T2_SEP_AKS_ENDPOINT &&
			    (((reply.word[0] >> 8) & 0x7f) ==
			     T2_SEP_AKS_GET_CAPABILITIES) &&
			    ((reply.word[0] >> 16) & 0xff) == transaction)
				goto got_reply;

			if (aks_cap_accept_any_ep7 &&
			    (reply.word[0] & 0xff) == T2_SEP_AKS_ENDPOINT) {
				dev_warn(&sep->pdev->dev,
					 "research: accepting mismatched EP7 reply for diagnostics\n");
				goto got_reply;
			}

			if (++skipped == 32)
				return -EOVERFLOW;
			continue;
		}
		usleep_range(100, 200);
	}

	inbox = readl(sep->bar + T2_SEP_INBOX_STATUS);
	outbox = readl(sep->bar + T2_SEP_OUTBOX_STATUS);
	dev_warn(&sep->pdev->dev,
		 "mailbox receive timeout: inbox=%#x outbox=%#x\n",
		 inbox, outbox);
	if (aks_cap_trace) {
		u32 decl = get_unaligned_le32(sep->ool_out);
		u32 nonzero = 0;
		u32 i;

		for (i = 0; i < T2_SEP_AKS_CAP_REQ_SIZE; i++) {
			if (((u8 *)sep->ool_out)[i]) {
				nonzero = 1;
				break;
			}
		}
		dev_warn(&sep->pdev->dev,
			 "research capability timeout after %lu us (skipped=%u ool_out_len=%#x ool_out_nonzero=%u)\n",
			 timeout_us, skipped, decl, nonzero);
	}
	return -ETIMEDOUT;

got_reply:
	reply_length = reply.word[1] >> 16;
	if (reply_length < T2_SEP_AKS_V1_WIRE_SIZE ||
	    reply_length > T2_SEP_OOL_SIZE)
		return -EPROTO;
	if (aks_cap_variant == 6) {
		u32 hdr = get_unaligned_le32(sep->ool_out);
		u32 ver = get_unaligned_le32(sep->ool_out + sizeof(__le32) + 0x10);

		/* Bent accepts compact 0x48 or 0x50 prefix with version 1. */
		if ((hdr != T2_SEP_AKS_HEADER_V1_SIZE &&
		     hdr != T2_SEP_AKS_HEADER_V2_SIZE) ||
		    ver != T2_SEP_AKS_HEADER_V1)
			return -EPROTO;
	} else {
		u32 expect_hdr = (aks_cap_variant == 2) ?
			T2_SEP_AKS_HEADER_V2_SIZE : T2_SEP_AKS_HEADER_V1_SIZE;
		u32 expect_ver = (aks_cap_variant == 2) ?
			T2_SEP_AKS_HEADER_V2 : T2_SEP_AKS_HEADER_V1;

		if (get_unaligned_le32(sep->ool_out) != expect_hdr ||
		    get_unaligned_le32(sep->ool_out + sizeof(__le32) + 0x10) !=
		    expect_ver)
			return -EPROTO;
	}

	/* Recompute in a scratch copy so malformed replies never look valid. */
	{
		u8 expected[16];

		memcpy(expected, sep->ool_out + sizeof(__le32), sizeof(expected));
		memset(sep->ool_out + sizeof(__le32), 0, sizeof(expected));
		ret = t2_aks_digest(sep->ool_out, reply_length);
		if (!ret && memcmp(expected,
				sep->ool_out + sizeof(__le32), sizeof(expected)))
			ret = -EBADMSG;
		memzero_explicit(expected, sizeof(expected));
	}
	if (ret)
		return ret;
	{
		u32 min_len;
		u32 wire;

		if (aks_cap_variant == 6) {
			wire = sizeof(__le32) + get_unaligned_le32(sep->ool_out);
			min_len = wire + 16;
		} else if (aks_cap_variant == 2) {
			wire = T2_SEP_AKS_V2_WIRE_SIZE;
			min_len = wire + sizeof(__le32) + sizeof(__le64) +
				sizeof(__le32);
		} else {
			wire = T2_SEP_AKS_V1_WIRE_SIZE;
			min_len = T2_SEP_AKS_CAP_REQ_SIZE;
		}

		if (reply_length < min_len)
			return -EPROTO;
		payload = sep->ool_out + wire;
	}
	if (get_unaligned_le32(payload)) {
		dev_warn(&sep->pdev->dev,
			 "AppleKeyStore capability query returned status %#x\n",
			 get_unaligned_le32(payload));
		return -EREMOTEIO;
	}

	dev_info(&sep->pdev->dev,
		 "AppleKeyStore capability reply passed integrity check: value=%#llx length=%u\n",
		 (unsigned long long)get_unaligned_le64(payload + sizeof(__le32)),
		 reply_length);
	return 0;
}


static bool t2_aks_cap_use_stock(void)
{
	return aks_cap_variant == 0 && !aks_cap_trace &&
	       !aks_cap_accept_any_ep7 && !aks_cap_timeout_sec &&
	       !aks_cap_zero_time;
}

static int t2_aks_probe_capabilities(struct t2_sep_transport *sep)
{
	if (t2_aks_cap_use_stock())
		return t2_aks_probe_capabilities_stock(sep);
	return t2_aks_probe_capabilities_research(sep);
}

static void t2_sep_free_ool(struct t2_sep_transport *sep)
{
	if (sep->acm_ool_out)
		dma_free_coherent(&sep->pdev->dev, T2_SEP_OOL_SIZE,
				  sep->acm_ool_out, sep->acm_ool_out_dma);
	if (sep->acm_ool_in)
		dma_free_coherent(&sep->pdev->dev, T2_SEP_OOL_SIZE,
				  sep->acm_ool_in, sep->acm_ool_in_dma);
	if (sep->ool_out)
		dma_free_coherent(&sep->pdev->dev, T2_SEP_OOL_SIZE,
				  sep->ool_out, sep->ool_out_dma);
	if (sep->ool_in)
		dma_free_coherent(&sep->pdev->dev, T2_SEP_OOL_SIZE,
				  sep->ool_in, sep->ool_in_dma);
}

static int t2_sep_probe(struct pci_dev *pdev,
			const struct pci_device_id *id)
{
	struct t2_sep_transport *sep;
	u32 inbox, outbox;
	int ret;

	if (pci_resource_len(pdev, T2_SEP_MAILBOX_BAR) < T2_SEP_BAR_MIN_SIZE)
		return -ENODEV;

	ret = pcim_enable_device(pdev);
	if (ret)
		return dev_err_probe(&pdev->dev, ret, "cannot enable PCI function\n");

	ret = pcim_iomap_regions(pdev, BIT(T2_SEP_MAILBOX_BAR),
				 "t2_sep_transport");
	if (ret)
		return dev_err_probe(&pdev->dev, ret, "cannot map BAR4\n");

	sep = devm_kzalloc(&pdev->dev, sizeof(*sep), GFP_KERNEL);
	if (!sep)
		return -ENOMEM;
	sep->pdev = pdev;
	sep->bar = pcim_iomap_table(pdev)[T2_SEP_MAILBOX_BAR];
	if (!sep->bar)
		return -ENODEV;
	mutex_init(&sep->exchange_lock);
	atomic_set(&sep->acm_opened, 0);
	pci_set_drvdata(pdev, sep);

	inbox = readl(sep->bar + T2_SEP_INBOX_STATUS);
	outbox = readl(sep->bar + T2_SEP_OUTBOX_STATUS);
	dev_info(&pdev->dev, "mailbox inbox=%#x empty=%u outbox=%#x full=%u\n",
		 inbox, !!(inbox & T2_SEP_INBOX_EMPTY),
		 outbox, !!(outbox & T2_SEP_OUTBOX_FULL));
	if (aks_cap_trace)
		t2_sep_log_cpu_controls(sep, "probe-entry");

	if (aks_msi) {
		ret = t2_sep_setup_msi(sep);
		if (ret)
			return dev_err_probe(&pdev->dev, ret,
					     "research MSI setup failed\n");
	}
	if (aks_start_cpu) {
		ret = t2_sep_apple_start_cpu(sep);
		if (ret)
			goto err_msi;
	}
	if (aks_ep0_nop) {
		ret = t2_sep_ep0_nop(sep);
		if (ret)
			dev_warn(&pdev->dev,
				 "research EP0 NOP failed (%d); continuing\n",
				 ret);
	}
	if (aks_discover) {
		ret = t2_sep_passive_discover(sep, "pre-ool");
		if (ret)
			dev_warn(&pdev->dev,
				 "research discovery failed (%d); continuing\n",
				 ret);
	}

	if (!register_ool) {
		dev_info(&pdev->dev,
			 "observation-only mode; no DMA allocation or MMIO writes\n");
		t2_sep_teardown_msi(sep);
		return 0;
	}

	{
		u64 dma_bits = aks_ool_dma32 ? 32 : T2_SEP_DMA_BITS;
		gfp_t ool_gfp = GFP_KERNEL | (aks_ool_dma32 ? GFP_DMA32 : 0);

		ret = dma_set_mask_and_coherent(&pdev->dev,
						DMA_BIT_MASK(dma_bits));
		if (ret)
			return dev_err_probe(&pdev->dev, ret,
					     "no usable %llu-bit DMA mask\n",
					     (unsigned long long)dma_bits);
		pci_set_master(pdev);

		sep->ool_in = dma_alloc_coherent(&pdev->dev, T2_SEP_OOL_SIZE,
						 &sep->ool_in_dma, ool_gfp);
		if (!sep->ool_in)
			return -ENOMEM;
		sep->ool_out = dma_alloc_coherent(&pdev->dev, T2_SEP_OOL_SIZE,
						  &sep->ool_out_dma, ool_gfp);
		if (!sep->ool_out) {
			ret = -ENOMEM;
			goto err_free_ool;
		}
		if (aks_cap_trace)
			dev_info(&pdev->dev,
				 "research OOL alloc: dma32=%u ool_in_dma=0x%llx ool_out_dma=0x%llx\n",
				 aks_ool_dma32,
				 (unsigned long long)sep->ool_in_dma,
				 (unsigned long long)sep->ool_out_dma);
		if (aks_ool_dma32 &&
		    ((sep->ool_in_dma >> 32) || (sep->ool_out_dma >> 32))) {
			dev_err(&pdev->dev,
				"research OOL alloc not in 32-bit range; failing closed\n");
			ret = -EFAULT;
			goto err_free_ool;
		}
	}
	if (register_acm || aks_acm_canary) {
		gfp_t acm_gfp = GFP_KERNEL | (aks_ool_dma32 ? GFP_DMA32 : 0);

		sep->acm_ool_in = dma_alloc_coherent(&pdev->dev,
			T2_SEP_OOL_SIZE, &sep->acm_ool_in_dma, acm_gfp);
		if (!sep->acm_ool_in) {
			ret = -ENOMEM;
			goto err_free_ool;
		}
		sep->acm_ool_out = dma_alloc_coherent(&pdev->dev,
			T2_SEP_OOL_SIZE, &sep->acm_ool_out_dma, acm_gfp);
		if (!sep->acm_ool_out) {
			ret = -ENOMEM;
			goto err_free_ool;
		}
	}

	ret = t2_sep_control(sep, T2_SEP_AKS_ENDPOINT,
			 T2_SEP_CMSG_SET_OOL_IN, 1,
				 sep->ool_in_dma, T2_SEP_OOL_SIZE);
	if (ret)
		goto err_free_ool;
	sep->ool_in_registered = true;
	ret = t2_sep_control(sep, T2_SEP_AKS_ENDPOINT,
			 T2_SEP_CMSG_SET_OOL_OUT, 2,
				 sep->ool_out_dma, T2_SEP_OOL_SIZE);
	if (ret) {
		/*
		 * SEP now retains ool_in_dma.  Never free or unload backing memory
		 * after a successful registration, even when the second control call
		 * fails.  A reboot clears the volatile SEP registration.
		 */
		dev_err(&pdev->dev,
			"OOL input registered but output registration failed; reboot before retry\n");
		__module_get(THIS_MODULE);
		return 0;
	}
	sep->ool_out_registered = true;
	if (register_acm || aks_acm_canary) {
		ret = t2_sep_control(sep, T2_SEP_ACM_ENDPOINT,
				 T2_SEP_CMSG_SET_OOL_IN, 3,
				 sep->acm_ool_in_dma, T2_SEP_OOL_SIZE);
		if (ret) {
			dev_err(&pdev->dev,
				"endpoint-7 registered but ACM input registration failed; reboot before retry\n");
			__module_get(THIS_MODULE);
			return 0;
		}
		sep->acm_ool_in_registered = true;
		ret = t2_sep_control(sep, T2_SEP_ACM_ENDPOINT,
				 T2_SEP_CMSG_SET_OOL_OUT, 4,
				 sep->acm_ool_out_dma, T2_SEP_OOL_SIZE);
		if (ret) {
			dev_err(&pdev->dev,
				"ACM input registered but output registration failed; reboot before retry\n");
			__module_get(THIS_MODULE);
			return 0;
		}
		sep->acm_ool_out_registered = true;
		sep->acm_generation = 1;
	}
	/* SEP retains both DMA addresses, so prevent unsafe module removal. */
	__module_get(THIS_MODULE);

	dev_info(&pdev->dev,
		 "registered 16 KiB endpoint-7 OOL input/output buffers\n");
	if (aks_acm_canary) {
		ret = t2_sep_acm_scrd_canary(sep);
		if (ret)
			dev_warn(&pdev->dev,
				 "research ACM SCRD canary failed (%d); continuing\n",
				 ret);
	}
	if (aks_discover) {
		ret = t2_sep_passive_discover(sep, "post-acm");
		if (ret)
			dev_warn(&pdev->dev,
				 "research discovery (post-acm) failed (%d); continuing\n",
				 ret);
	}
	if (aks_device_state_canary) {
		ret = t2_sep_aks_device_state_canary(sep);
		if (ret)
			dev_warn(&pdev->dev,
				 "research AKS 0x19 canary failed (%d); continuing\n",
				 ret);
	}

	{
		bool caps_ok = true;

		if (probe_capabilities) {
			ret = t2_aks_probe_capabilities(sep);
			if (ret) {
				/*
				 * DMA registrations stay pinned.  Do not expose
				 * /dev/t2-aks after a failed negotiation.  With
				 * aks_lab off, return here the way the stock probe
				 * does.  With aks_lab on, continue so the research
				 * lab device can still iterate mailbox probes.
				 */
				dev_err(&pdev->dev,
					"AppleKeyStore capability negotiation failed: %d; /dev/t2-aks disabled until reboot\n",
					ret);
				if (!aks_lab)
					return 0;
				caps_ok = false;
			} else {
				sep->next_transaction = 1;
			}
		}

		if (aks_lab) {
			sep->lab_miscdev.minor = MISC_DYNAMIC_MINOR;
			sep->lab_miscdev.name = "t2-sep-lab";
			sep->lab_miscdev.fops = &t2_sep_lab_fops;
			sep->lab_miscdev.parent = &pdev->dev;
			sep->lab_miscdev.mode = 0600;
			ret = misc_register(&sep->lab_miscdev);
			if (ret)
				dev_warn(&pdev->dev,
					 "cannot register research /dev/t2-sep-lab: %d\n",
					 ret);
			else {
				sep->lab_misc_registered = true;
				dev_info(&pdev->dev,
					 "research /dev/t2-sep-lab enabled (capability_ok=%u)\n",
					 caps_ok);
			}
		}

		if (caps_ok) {
			sep->aks_miscdev.minor = MISC_DYNAMIC_MINOR;
			sep->aks_miscdev.name = "t2-aks";
			sep->aks_miscdev.fops = &t2_aks_fops;
			sep->aks_miscdev.parent = &pdev->dev;
			sep->aks_miscdev.mode = 0600;
			ret = misc_register(&sep->aks_miscdev);
			if (ret)
				dev_warn(&pdev->dev,
					 "cannot register root-only AppleKeyStore exchange device: %d\n",
					 ret);
			else {
				sep->misc_registered = true;
				dev_info(&pdev->dev,
					 "root-only /dev/t2-aks exchange enabled for whitelisted operations\n");
			}
		}
	}
	if (register_acm) {
		sep->acm_miscdev.minor = MISC_DYNAMIC_MINOR;
		sep->acm_miscdev.name = "t2-acm";
		sep->acm_miscdev.fops = &t2_acm_fops;
		sep->acm_miscdev.parent = &pdev->dev;
		sep->acm_miscdev.mode = 0600;
		ret = misc_register(&sep->acm_miscdev);
		if (ret)
			dev_warn(&pdev->dev,
				 "cannot register root-only ACM exchange device: %d\n",
				 ret);
		else {
			sep->acm_misc_registered = true;
			dev_info(&pdev->dev,
				 "root-only generation-pinned /dev/t2-acm enabled\n");
		}
	}
	return 0;

err_free_ool:
	t2_sep_free_ool(sep);
	sep->ool_in = NULL;
	sep->ool_out = NULL;
	pci_clear_master(pdev);
	t2_sep_teardown_msi(sep);
	return ret;

err_msi:
	t2_sep_teardown_msi(sep);
	return ret;
}

static void t2_sep_remove(struct pci_dev *pdev)
{
	struct t2_sep_transport *sep = pci_get_drvdata(pdev);

	if (!sep)
		return;
	t2_sep_teardown_msi(sep);
	if (!register_ool)
		return;
	if (sep->lab_misc_registered)
		misc_deregister(&sep->lab_miscdev);
	if (sep->misc_registered)
		misc_deregister(&sep->aks_miscdev);
	if (sep->acm_misc_registered)
		misc_deregister(&sep->acm_miscdev);
	if (sep->ool_in_registered || sep->ool_out_registered ||
	    sep->acm_ool_in_registered || sep->acm_ool_out_registered) {
		dev_warn(&pdev->dev,
			 "retaining SEP-registered DMA memory until reboot\n");
		return;
	}
	t2_sep_free_ool(sep);
	pci_clear_master(pdev);
}

static const struct pci_device_id t2_sep_ids[] = {
	{ PCI_DEVICE(T2_SEP_VENDOR_ID, T2_SEP_DEVICE_ID) },
	{ }
};
MODULE_DEVICE_TABLE(pci, t2_sep_ids);

static struct pci_driver t2_sep_driver = {
	.name = "t2_sep_transport",
	.id_table = t2_sep_ids,
	.probe = t2_sep_probe,
	.remove = t2_sep_remove,
};
module_pci_driver(t2_sep_driver);

MODULE_AUTHOR("T2 Touch ID Linux research project");
MODULE_DESCRIPTION("Staged Apple T2 SEP mailbox and OOL transport");
MODULE_LICENSE("GPL");
