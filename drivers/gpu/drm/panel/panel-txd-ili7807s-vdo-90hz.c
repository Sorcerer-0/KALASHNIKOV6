// SPDX-License-Identifier: GPL-2.0
/*
* DRM/KMS panel driver for Infinix Hot 30(x6831 / MT6768)
* Panel: txd,ili7807s,vdo,90hz(1080x2460 FHD+, 4-lane DSI Video, DSC 1.1)
* Ported from stock 4.19 ili7807s_fhdp_dsi_vdo_txd.c(x6831 4.19 reference)
* Target: Kalashnikov Linux 6.6(common-android15-6.6 + MTK device_modules 6.6)
*/

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/fb.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of_device.h>
#include <linux/regulator/consumer.h>

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

#define CONFIG_MTK_PANEL_EXT
#if defined(CONFIG_MTK_PANEL_EXT)
#include "../mediatek/mediatek_v2/mtk_panel_ext.h"
#include "../mediatek/mediatek_v2/mtk_drm_graphics_base.h"
#endif

#define FRAME_WIDTH (1080)
#define FRAME_HEIGHT (2460)
#define LCM_PHYSICAL_WIDTH (69500) /* um */
#define LCM_PHYSICAL_HEIGHT (157560) /* um */

#define HSA (10)
#define HBP (26)
#define HFP (172)
#define VSA (4)
#define VBP (28)
#define VFP_90 (40)
#define VFP_60 (1290)

#define PLL_CLK_MHZ (385)
#define DATA_RATE (770)

struct txd_ili7807s {
struct device *dev;
struct drm_panel panel;
struct backlight_device *backlight;
struct gpio_desc *reset_gpio;
struct gpio_desc *bias_pos;
struct gpio_desc *bias_neg;
bool prepared;
bool enabled;
int error;
};

#define lcm_dcs_write_seq(ctx, seq...) \
({ \
const u8 d[] = { seq }; \
BUILD_BUG_ON_MSG(ARRAY_SIZE(d) > 256, \
"DCS sequence too big for stack"); \
lcm_dcs_write(ctx, d, ARRAY_SIZE(d)); \
})

#define lcm_dcs_write_seq_static(ctx, seq...) \
({ \
static const u8 d[] = { seq }; \
lcm_dcs_write(ctx, d, ARRAY_SIZE(d)); \
})

static inline struct txd_ili7807s *panel_to_lcm(struct drm_panel *panel)
{
return container_of(panel, struct txd_ili7807s, panel);
}

static void lcm_dcs_write(struct txd_ili7807s *ctx, const void *data, size_t len)
{
struct mipi_dsi_device *dsi = to_mipi_dsi_device(ctx->dev);
ssize_t ret;

if (ctx->error < 0)
return;

ret = mipi_dsi_dcs_write_buffer(dsi, data, len);
if (ret < 0) {
dev_err(ctx->dev, "mipi_dsi_dcs_write_buffer failed: %zd(len=%zu)\n",
ret, len);
ctx->error = ret;
}
}

static void txd_ili7807s_panel_init(struct txd_ili7807s *ctx)
{
/* Stock 4.19 LCM_RST sequence(GPIO45): LOW 5ms -> HIGH 5ms -> LOW 20ms -> HIGH 20ms */
if (ctx->reset_gpio) {
gpiod_set_value(ctx->reset_gpio, 0);
usleep_range(5000, 6000);
gpiod_set_value(ctx->reset_gpio, 1);
usleep_range(5000, 6000);
gpiod_set_value(ctx->reset_gpio, 0);
msleep(20);
gpiod_set_value(ctx->reset_gpio, 1);
msleep(20);
}

pr_info("[ili7807s_66] panel_init START\n");
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x06);
lcm_dcs_write_seq_static(ctx, 0x3E, 0xE2);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x01);
lcm_dcs_write_seq_static(ctx, 0x00, 0x62);
lcm_dcs_write_seq_static(ctx, 0x01, 0x11);
lcm_dcs_write_seq_static(ctx, 0x02, 0x00);
lcm_dcs_write_seq_static(ctx, 0x03, 0x00);
lcm_dcs_write_seq_static(ctx, 0x04, 0x00);
lcm_dcs_write_seq_static(ctx, 0x05, 0x00);
lcm_dcs_write_seq_static(ctx, 0x06, 0x00);
lcm_dcs_write_seq_static(ctx, 0x07, 0x00);
lcm_dcs_write_seq_static(ctx, 0x08, 0xA9);
lcm_dcs_write_seq_static(ctx, 0x09, 0x0A);
lcm_dcs_write_seq_static(ctx, 0x0A, 0x30);
lcm_dcs_write_seq_static(ctx, 0x0B, 0x00);
lcm_dcs_write_seq_static(ctx, 0x0C, 0x01);
lcm_dcs_write_seq_static(ctx, 0x0E, 0x03);
lcm_dcs_write_seq_static(ctx, 0x31, 0x30);
lcm_dcs_write_seq_static(ctx, 0x32, 0x2F);
lcm_dcs_write_seq_static(ctx, 0x33, 0x2E);
lcm_dcs_write_seq_static(ctx, 0x34, 0x07);
lcm_dcs_write_seq_static(ctx, 0x35, 0x11);
lcm_dcs_write_seq_static(ctx, 0x36, 0x10);
lcm_dcs_write_seq_static(ctx, 0x36, 0x10);
lcm_dcs_write_seq_static(ctx, 0x37, 0x13);
lcm_dcs_write_seq_static(ctx, 0x38, 0x12);
lcm_dcs_write_seq_static(ctx, 0x39, 0x07);
lcm_dcs_write_seq_static(ctx, 0x3A, 0x40);
lcm_dcs_write_seq_static(ctx, 0x3B, 0x40);
lcm_dcs_write_seq_static(ctx, 0x3C, 0x01);
lcm_dcs_write_seq_static(ctx, 0x3D, 0x01);
lcm_dcs_write_seq_static(ctx, 0x3E, 0x07);
lcm_dcs_write_seq_static(ctx, 0x3F, 0x25);
lcm_dcs_write_seq_static(ctx, 0x40, 0x07);
lcm_dcs_write_seq_static(ctx, 0x41, 0x00);
lcm_dcs_write_seq_static(ctx, 0x42, 0x28);
lcm_dcs_write_seq_static(ctx, 0x43, 0x28);
lcm_dcs_write_seq_static(ctx, 0x44, 0x2C);
lcm_dcs_write_seq_static(ctx, 0x45, 0x09);
lcm_dcs_write_seq_static(ctx, 0x46, 0x08);
lcm_dcs_write_seq_static(ctx, 0x47, 0x41);
lcm_dcs_write_seq_static(ctx, 0x48, 0x41);
lcm_dcs_write_seq_static(ctx, 0x49, 0x30);
lcm_dcs_write_seq_static(ctx, 0x4A, 0x2F);
lcm_dcs_write_seq_static(ctx, 0x4B, 0x2E);
lcm_dcs_write_seq_static(ctx, 0x4C, 0x07);
lcm_dcs_write_seq_static(ctx, 0x4D, 0x11);
lcm_dcs_write_seq_static(ctx, 0x4E, 0x10);
lcm_dcs_write_seq_static(ctx, 0x4F, 0x13);
lcm_dcs_write_seq_static(ctx, 0x50, 0x12);
lcm_dcs_write_seq_static(ctx, 0x51, 0x07);
lcm_dcs_write_seq_static(ctx, 0x52, 0x40);
lcm_dcs_write_seq_static(ctx, 0x53, 0x40);
lcm_dcs_write_seq_static(ctx, 0x54, 0x01);
lcm_dcs_write_seq_static(ctx, 0x55, 0x01);
lcm_dcs_write_seq_static(ctx, 0x56, 0x07);
lcm_dcs_write_seq_static(ctx, 0x57, 0x25);
lcm_dcs_write_seq_static(ctx, 0x58, 0x07);
lcm_dcs_write_seq_static(ctx, 0x59, 0x00);
lcm_dcs_write_seq_static(ctx, 0x5A, 0x28);
lcm_dcs_write_seq_static(ctx, 0x5B, 0x28);
lcm_dcs_write_seq_static(ctx, 0x5C, 0x2C);
lcm_dcs_write_seq_static(ctx, 0x5D, 0x09);
lcm_dcs_write_seq_static(ctx, 0x5E, 0x08);
lcm_dcs_write_seq_static(ctx, 0x5F, 0x41);
lcm_dcs_write_seq_static(ctx, 0x60, 0x41);
lcm_dcs_write_seq_static(ctx, 0x61, 0x30);
lcm_dcs_write_seq_static(ctx, 0x62, 0x2F);
lcm_dcs_write_seq_static(ctx, 0x63, 0x2E);
lcm_dcs_write_seq_static(ctx, 0x64, 0x07);
lcm_dcs_write_seq_static(ctx, 0x65, 0x11);
lcm_dcs_write_seq_static(ctx, 0x66, 0x10);
lcm_dcs_write_seq_static(ctx, 0x67, 0x13);
lcm_dcs_write_seq_static(ctx, 0x68, 0x12);
lcm_dcs_write_seq_static(ctx, 0x69, 0x07);
lcm_dcs_write_seq_static(ctx, 0x6A, 0x40);
lcm_dcs_write_seq_static(ctx, 0x6B, 0x40);
lcm_dcs_write_seq_static(ctx, 0x6C, 0x00);
lcm_dcs_write_seq_static(ctx, 0x6D, 0x00);
lcm_dcs_write_seq_static(ctx, 0x6E, 0x07);
lcm_dcs_write_seq_static(ctx, 0x6F, 0x25);
lcm_dcs_write_seq_static(ctx, 0x70, 0x07);
lcm_dcs_write_seq_static(ctx, 0x71, 0x01);
lcm_dcs_write_seq_static(ctx, 0x72, 0x28);
lcm_dcs_write_seq_static(ctx, 0x73, 0x28);
lcm_dcs_write_seq_static(ctx, 0x74, 0x2C);
lcm_dcs_write_seq_static(ctx, 0x75, 0x09);
lcm_dcs_write_seq_static(ctx, 0x76, 0x08);
lcm_dcs_write_seq_static(ctx, 0x77, 0x41);
lcm_dcs_write_seq_static(ctx, 0x78, 0x41);
lcm_dcs_write_seq_static(ctx, 0x79, 0x30);
lcm_dcs_write_seq_static(ctx, 0x7A, 0x2F);
lcm_dcs_write_seq_static(ctx, 0x7B, 0x2E);
lcm_dcs_write_seq_static(ctx, 0x7C, 0x07);
lcm_dcs_write_seq_static(ctx, 0x7D, 0x11);
lcm_dcs_write_seq_static(ctx, 0x7E, 0x10);
lcm_dcs_write_seq_static(ctx, 0x7F, 0x13);
lcm_dcs_write_seq_static(ctx, 0x80, 0x12);
lcm_dcs_write_seq_static(ctx, 0x81, 0x07);
lcm_dcs_write_seq_static(ctx, 0x82, 0x40);
lcm_dcs_write_seq_static(ctx, 0x83, 0x40);
lcm_dcs_write_seq_static(ctx, 0x84, 0x00);
lcm_dcs_write_seq_static(ctx, 0x85, 0x00);
lcm_dcs_write_seq_static(ctx, 0x86, 0x07);
lcm_dcs_write_seq_static(ctx, 0x87, 0x25);
lcm_dcs_write_seq_static(ctx, 0x88, 0x07);
lcm_dcs_write_seq_static(ctx, 0x89, 0x01);
lcm_dcs_write_seq_static(ctx, 0x8A, 0x28);
lcm_dcs_write_seq_static(ctx, 0x8B, 0x28);
lcm_dcs_write_seq_static(ctx, 0x8C, 0x2C);
lcm_dcs_write_seq_static(ctx, 0x8D, 0x09);
lcm_dcs_write_seq_static(ctx, 0x8E, 0x08);
lcm_dcs_write_seq_static(ctx, 0x8F, 0x41);
lcm_dcs_write_seq_static(ctx, 0x90, 0x41);
lcm_dcs_write_seq_static(ctx, 0xA0, 0x4C);
lcm_dcs_write_seq_static(ctx, 0xA1, 0x4A);
lcm_dcs_write_seq_static(ctx, 0xA2, 0x00);
lcm_dcs_write_seq_static(ctx, 0xA3, 0x00);
lcm_dcs_write_seq_static(ctx, 0xA7, 0x10);
lcm_dcs_write_seq_static(ctx, 0xAA, 0x00);
lcm_dcs_write_seq_static(ctx, 0xAB, 0x00);
lcm_dcs_write_seq_static(ctx, 0xAC, 0x00);
lcm_dcs_write_seq_static(ctx, 0xAE, 0x00);
lcm_dcs_write_seq_static(ctx, 0xB0, 0x20);
lcm_dcs_write_seq_static(ctx, 0xB1, 0x00);
lcm_dcs_write_seq_static(ctx, 0xB2, 0x01);
lcm_dcs_write_seq_static(ctx, 0xB3, 0x04);
lcm_dcs_write_seq_static(ctx, 0xB4, 0x05);
lcm_dcs_write_seq_static(ctx, 0xB5, 0x00);
lcm_dcs_write_seq_static(ctx, 0xB6, 0x00);
lcm_dcs_write_seq_static(ctx, 0xB7, 0x00);
lcm_dcs_write_seq_static(ctx, 0xB8, 0x00);
lcm_dcs_write_seq_static(ctx, 0xC0, 0x0C);
lcm_dcs_write_seq_static(ctx, 0xC1, 0x5D);
lcm_dcs_write_seq_static(ctx, 0xC2, 0x00);
lcm_dcs_write_seq_static(ctx, 0xC5, 0x2B);
lcm_dcs_write_seq_static(ctx, 0xCA, 0x01);
lcm_dcs_write_seq_static(ctx, 0xD1, 0x00);
lcm_dcs_write_seq_static(ctx, 0xD2, 0x10);
lcm_dcs_write_seq_static(ctx, 0xD3, 0x41);
lcm_dcs_write_seq_static(ctx, 0xD4, 0x89);
lcm_dcs_write_seq_static(ctx, 0xD5, 0x06);
lcm_dcs_write_seq_static(ctx, 0xD6, 0x49);
lcm_dcs_write_seq_static(ctx, 0xD7, 0x40);
lcm_dcs_write_seq_static(ctx, 0xD8, 0x09);
lcm_dcs_write_seq_static(ctx, 0xD9, 0x96);
lcm_dcs_write_seq_static(ctx, 0xDA, 0xAA);
lcm_dcs_write_seq_static(ctx, 0xDB, 0xAA);
lcm_dcs_write_seq_static(ctx, 0xDC, 0x8A);
lcm_dcs_write_seq_static(ctx, 0xDD, 0xA8);
lcm_dcs_write_seq_static(ctx, 0xDE, 0x05);
lcm_dcs_write_seq_static(ctx, 0xDF, 0x42);
lcm_dcs_write_seq_static(ctx, 0xE0, 0x1E);
lcm_dcs_write_seq_static(ctx, 0xE1, 0x68);
lcm_dcs_write_seq_static(ctx, 0xE2, 0x07);
lcm_dcs_write_seq_static(ctx, 0xE3, 0x11);
lcm_dcs_write_seq_static(ctx, 0xE4, 0x42);
lcm_dcs_write_seq_static(ctx, 0xE5, 0x4F);
lcm_dcs_write_seq_static(ctx, 0xE6, 0x22);
lcm_dcs_write_seq_static(ctx, 0xE7, 0x0C);
lcm_dcs_write_seq_static(ctx, 0xE8, 0x00);
lcm_dcs_write_seq_static(ctx, 0xE9, 0x00);
lcm_dcs_write_seq_static(ctx, 0xEA, 0x00);
lcm_dcs_write_seq_static(ctx, 0xEB, 0x00);
lcm_dcs_write_seq_static(ctx, 0xEC, 0x80);
lcm_dcs_write_seq_static(ctx, 0xED, 0x55);
lcm_dcs_write_seq_static(ctx, 0xEE, 0x00);
lcm_dcs_write_seq_static(ctx, 0xEF, 0x32);
lcm_dcs_write_seq_static(ctx, 0xF0, 0x00);
lcm_dcs_write_seq_static(ctx, 0xF1, 0xC0);
lcm_dcs_write_seq_static(ctx, 0xF4, 0x54);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x11);
lcm_dcs_write_seq_static(ctx, 0x38, 0x01);
lcm_dcs_write_seq_static(ctx, 0x39, 0x03);
lcm_dcs_write_seq_static(ctx, 0x50, 0x35);
lcm_dcs_write_seq_static(ctx, 0x51, 0x00);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x02);
lcm_dcs_write_seq_static(ctx, 0x01, 0x55);
lcm_dcs_write_seq_static(ctx, 0x02, 0x09);
lcm_dcs_write_seq_static(ctx, 0x1B, 0x01);
lcm_dcs_write_seq_static(ctx, 0x19, 0x44);
lcm_dcs_write_seq_static(ctx, 0x24, 0x16);
lcm_dcs_write_seq_static(ctx, 0x40, 0x0C);
lcm_dcs_write_seq_static(ctx, 0x41, 0x00);
lcm_dcs_write_seq_static(ctx, 0x42, 0x09);
lcm_dcs_write_seq_static(ctx, 0x43, 0x2E);
lcm_dcs_write_seq_static(ctx, 0x53, 0x09);
lcm_dcs_write_seq_static(ctx, 0x46, 0x21);
lcm_dcs_write_seq_static(ctx, 0x47, 0x03);
lcm_dcs_write_seq_static(ctx, 0x4F, 0x01);
lcm_dcs_write_seq_static(ctx, 0x76, 0x1F);
lcm_dcs_write_seq_static(ctx, 0x80, 0x25);
lcm_dcs_write_seq_static(ctx, 0x06, 0x69);
lcm_dcs_write_seq_static(ctx, 0x08, 0x00);
lcm_dcs_write_seq_static(ctx, 0x0E, 0x28);
lcm_dcs_write_seq_static(ctx, 0x0F, 0x28);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x12);
lcm_dcs_write_seq_static(ctx, 0x01, 0x44);
lcm_dcs_write_seq_static(ctx, 0x03, 0x44);
lcm_dcs_write_seq_static(ctx, 0x05, 0x44);
lcm_dcs_write_seq_static(ctx, 0x1A, 0x1F);
lcm_dcs_write_seq_static(ctx, 0x1B, 0x25);
lcm_dcs_write_seq_static(ctx, 0x48, 0x05);
lcm_dcs_write_seq_static(ctx, 0x49, 0x00);
lcm_dcs_write_seq_static(ctx, 0x4A, 0x06);
lcm_dcs_write_seq_static(ctx, 0x4B, 0x1C);
lcm_dcs_write_seq_static(ctx, 0x4E, 0x06);
lcm_dcs_write_seq_static(ctx, 0x52, 0x1F);
lcm_dcs_write_seq_static(ctx, 0x53, 0x25);
lcm_dcs_write_seq_static(ctx, 0xC8, 0x46);
lcm_dcs_write_seq_static(ctx, 0xC9, 0x00);
lcm_dcs_write_seq_static(ctx, 0xCA, 0x28);
lcm_dcs_write_seq_static(ctx, 0xCB, 0x28);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x04);
lcm_dcs_write_seq_static(ctx, 0xBD, 0x01);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x05);
lcm_dcs_write_seq_static(ctx, 0x7E, 0x07);
lcm_dcs_write_seq_static(ctx, 0x69, 0x00);
lcm_dcs_write_seq_static(ctx, 0x72, 0x6A);
lcm_dcs_write_seq_static(ctx, 0x74, 0x42);
lcm_dcs_write_seq_static(ctx, 0x76, 0x79);
lcm_dcs_write_seq_static(ctx, 0x7A, 0x51);
lcm_dcs_write_seq_static(ctx, 0x7B, 0x88);
lcm_dcs_write_seq_static(ctx, 0x7C, 0x88);
lcm_dcs_write_seq_static(ctx, 0x46, 0x5E);
lcm_dcs_write_seq_static(ctx, 0x47, 0x7E);
lcm_dcs_write_seq_static(ctx, 0xB5, 0x58);
lcm_dcs_write_seq_static(ctx, 0xB7, 0x78);
lcm_dcs_write_seq_static(ctx, 0xAE, 0x28);
lcm_dcs_write_seq_static(ctx, 0xB1, 0x38);
lcm_dcs_write_seq_static(ctx, 0x56, 0xFF);
lcm_dcs_write_seq_static(ctx, 0x3E, 0x50);
lcm_dcs_write_seq_static(ctx, 0xC6, 0x1B);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x06);
lcm_dcs_write_seq_static(ctx, 0xC7, 0x05);
lcm_dcs_write_seq_static(ctx, 0x48, 0x09);
lcm_dcs_write_seq_static(ctx, 0x10, 0x70);
lcm_dcs_write_seq_static(ctx, 0x11, 0x0D);
lcm_dcs_write_seq_static(ctx, 0xC0, 0x9C);
lcm_dcs_write_seq_static(ctx, 0xC1, 0x19);
lcm_dcs_write_seq_static(ctx, 0xC2, 0xF0);
lcm_dcs_write_seq_static(ctx, 0xC3, 0x06);
lcm_dcs_write_seq_static(ctx, 0x13, 0x13);
lcm_dcs_write_seq_static(ctx, 0x12, 0xBD);
lcm_dcs_write_seq_static(ctx, 0x80, 0x00);
lcm_dcs_write_seq_static(ctx, 0xC6, 0x40);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x07);
lcm_dcs_write_seq_static(ctx, 0x07, 0x4C);
lcm_dcs_write_seq_static(ctx, 0x29, 0xCF);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x17);
	lcm_dcs_write_seq_static(ctx, 0x20,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x11, 0x00, 0x00, 0x89, 0x30, 0x80, 0x09,
		0x9C, 0x04, 0x38, 0x00, 0x0A, 0x02, 0x1C, 0x02, 0x1C, 0x02, 0x00, 0x02,
		0x0E, 0x00, 0x20, 0x00, 0xED, 0x00, 0x07, 0x00, 0x0C, 0x0A, 0xAB, 0x0A,
		0x2C, 0x18, 0x00, 0x10, 0xF0, 0x03, 0x0C, 0x20, 0x00, 0x06, 0x0B, 0x0B,
		0x33, 0x0E, 0x1C, 0x2A, 0x38, 0x46, 0x54, 0x62, 0x69, 0x70, 0x77, 0x79,
		0x7B, 0x7D, 0x7E, 0x01, 0x02, 0x01, 0x00, 0x09, 0x40, 0x09, 0xBE, 0x19,
		0xFC, 0x19, 0xFA, 0x19, 0xF8, 0x1A, 0x38, 0x1A, 0x78, 0x1A, 0xB6, 0x2A,
		0xF6, 0x2B, 0x34, 0x2B, 0x74, 0x3B, 0x74, 0x6B, 0xF4, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x0B);
lcm_dcs_write_seq_static(ctx, 0xC6, 0x85);
lcm_dcs_write_seq_static(ctx, 0xC7, 0x6B);
lcm_dcs_write_seq_static(ctx, 0xC8, 0x04);
lcm_dcs_write_seq_static(ctx, 0xC9, 0x04);
lcm_dcs_write_seq_static(ctx, 0xCA, 0x87);
lcm_dcs_write_seq_static(ctx, 0xCB, 0x87);
lcm_dcs_write_seq_static(ctx, 0xD8, 0x44);
lcm_dcs_write_seq_static(ctx, 0xD9, 0x5E);
lcm_dcs_write_seq_static(ctx, 0xDA, 0x03);
lcm_dcs_write_seq_static(ctx, 0xDB, 0x03);
lcm_dcs_write_seq_static(ctx, 0xDC, 0x6D);
lcm_dcs_write_seq_static(ctx, 0xDD, 0x6D);
lcm_dcs_write_seq_static(ctx, 0x94, 0x88);
lcm_dcs_write_seq_static(ctx, 0x95, 0x1F);
lcm_dcs_write_seq_static(ctx, 0x96, 0x06);
lcm_dcs_write_seq_static(ctx, 0x97, 0x06);
lcm_dcs_write_seq_static(ctx, 0x98, 0xCB);
lcm_dcs_write_seq_static(ctx, 0x99, 0xCB);
lcm_dcs_write_seq_static(ctx, 0x9A, 0x46);
lcm_dcs_write_seq_static(ctx, 0x9B, 0x8C);
lcm_dcs_write_seq_static(ctx, 0x9C, 0x05);
lcm_dcs_write_seq_static(ctx, 0x9D, 0x05);
lcm_dcs_write_seq_static(ctx, 0x9E, 0xA3);
lcm_dcs_write_seq_static(ctx, 0x9F, 0xA3);
lcm_dcs_write_seq_static(ctx, 0xCC, 0x46);
lcm_dcs_write_seq_static(ctx, 0xAA, 0x12);
lcm_dcs_write_seq_static(ctx, 0xAB, 0xE0);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x0C);
lcm_dcs_write_seq_static(ctx, 0x40, 0x3F);
lcm_dcs_write_seq_static(ctx, 0x41, 0x6B);
lcm_dcs_write_seq_static(ctx, 0x42, 0x3F);
lcm_dcs_write_seq_static(ctx, 0x43, 0x6C);
lcm_dcs_write_seq_static(ctx, 0x44, 0x3F);
lcm_dcs_write_seq_static(ctx, 0x45, 0x69);
lcm_dcs_write_seq_static(ctx, 0x46, 0x3F);
lcm_dcs_write_seq_static(ctx, 0x47, 0x68);
lcm_dcs_write_seq_static(ctx, 0x48, 0x3F);
lcm_dcs_write_seq_static(ctx, 0x49, 0x6A);
lcm_dcs_write_seq_static(ctx, 0x4A, 0x3F);
lcm_dcs_write_seq_static(ctx, 0x4B, 0x67);
lcm_dcs_write_seq_static(ctx, 0x80, 0x23);
lcm_dcs_write_seq_static(ctx, 0x81, 0x6B);
lcm_dcs_write_seq_static(ctx, 0x82, 0x23);
lcm_dcs_write_seq_static(ctx, 0x83, 0x6A);
lcm_dcs_write_seq_static(ctx, 0x84, 0x23);
lcm_dcs_write_seq_static(ctx, 0x85, 0x69);
lcm_dcs_write_seq_static(ctx, 0x86, 0x23);
lcm_dcs_write_seq_static(ctx, 0x87, 0x67);
lcm_dcs_write_seq_static(ctx, 0x88, 0x23);
lcm_dcs_write_seq_static(ctx, 0x89, 0x68);
lcm_dcs_write_seq_static(ctx, 0x8A, 0x24);
lcm_dcs_write_seq_static(ctx, 0x8B, 0x6C);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x0E);
lcm_dcs_write_seq_static(ctx, 0x00, 0xA3);
lcm_dcs_write_seq_static(ctx, 0x02, 0x0F);
lcm_dcs_write_seq_static(ctx, 0x04, 0x06);
lcm_dcs_write_seq_static(ctx, 0x05, 0x20);
lcm_dcs_write_seq_static(ctx, 0x13, 0x04);
lcm_dcs_write_seq_static(ctx, 0xB0, 0x21);
lcm_dcs_write_seq_static(ctx, 0xC0, 0x12);
lcm_dcs_write_seq_static(ctx, 0x40, 0x07);
lcm_dcs_write_seq_static(ctx, 0x41, 0x14);
lcm_dcs_write_seq_static(ctx, 0x42, 0x02);
lcm_dcs_write_seq_static(ctx, 0x43, 0x14);
lcm_dcs_write_seq_static(ctx, 0x44, 0x82);
lcm_dcs_write_seq_static(ctx, 0x45, 0x0A);
lcm_dcs_write_seq_static(ctx, 0x46, 0xAA);
lcm_dcs_write_seq_static(ctx, 0x47, 0x10);
lcm_dcs_write_seq_static(ctx, 0x49, 0x34);
lcm_dcs_write_seq_static(ctx, 0xB1, 0x5F);
lcm_dcs_write_seq_static(ctx, 0xC8, 0x5F);
lcm_dcs_write_seq_static(ctx, 0xC9, 0x5F);
lcm_dcs_write_seq_static(ctx, 0x4D, 0xBD);
lcm_dcs_write_seq_static(ctx, 0x50, 0x00);
lcm_dcs_write_seq_static(ctx, 0x4B, 0x05);
lcm_dcs_write_seq_static(ctx, 0xE0, 0x0C);
lcm_dcs_write_seq_static(ctx, 0xE1, 0x00);
lcm_dcs_write_seq_static(ctx, 0xE2, 0x0B);
lcm_dcs_write_seq_static(ctx, 0xE3, 0x2E);
lcm_dcs_write_seq_static(ctx, 0xE5, 0x0B);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x1E);
lcm_dcs_write_seq_static(ctx, 0xBD, 0x01);
lcm_dcs_write_seq_static(ctx, 0xB1, 0x1F);
lcm_dcs_write_seq_static(ctx, 0xC9, 0x02);
lcm_dcs_write_seq_static(ctx, 0xC0, 0x1F);
lcm_dcs_write_seq_static(ctx, 0x20, 0x05);
lcm_dcs_write_seq_static(ctx, 0x21, 0x00);
lcm_dcs_write_seq_static(ctx, 0x22, 0x06);
lcm_dcs_write_seq_static(ctx, 0x23, 0x1C);
lcm_dcs_write_seq_static(ctx, 0x24, 0x06);
lcm_dcs_write_seq_static(ctx, 0x60, 0x0B);
lcm_dcs_write_seq_static(ctx, 0x61, 0x1E);
lcm_dcs_write_seq_static(ctx, 0x62, 0x03);
lcm_dcs_write_seq_static(ctx, 0x63, 0x1E);
lcm_dcs_write_seq_static(ctx, 0x64, 0x83);
lcm_dcs_write_seq_static(ctx, 0x65, 0x0B);
lcm_dcs_write_seq_static(ctx, 0x66, 0x4B);
lcm_dcs_write_seq_static(ctx, 0x67, 0x00);
lcm_dcs_write_seq_static(ctx, 0x69, 0xCD);
lcm_dcs_write_seq_static(ctx, 0x16, 0x37);
lcm_dcs_write_seq_static(ctx, 0x1E, 0x37);
lcm_dcs_write_seq_static(ctx, 0x1F, 0x37);
lcm_dcs_write_seq_static(ctx, 0x6D, 0x6D);
lcm_dcs_write_seq_static(ctx, 0x70, 0x00);
lcm_dcs_write_seq_static(ctx, 0x6B, 0x05);
lcm_dcs_write_seq_static(ctx, 0xB4, 0x00);
lcm_dcs_write_seq_static(ctx, 0xB5, 0x28);
lcm_dcs_write_seq_static(ctx, 0xB6, 0x28);
lcm_dcs_write_seq_static(ctx, 0xB7, 0x29);
lcm_dcs_write_seq_static(ctx, 0xBA, 0x00);
lcm_dcs_write_seq_static(ctx, 0xC1, 0x00);
lcm_dcs_write_seq_static(ctx, 0xC2, 0x33);
lcm_dcs_write_seq_static(ctx, 0xC3, 0x33);
lcm_dcs_write_seq_static(ctx, 0xC4, 0x1A);
lcm_dcs_write_seq_static(ctx, 0xC7, 0x00);
lcm_dcs_write_seq_static(ctx, 0xFF, 0x78, 0x07, 0x00);
lcm_dcs_write_seq_static(ctx, 0x11);
msleep(100);
lcm_dcs_write_seq_static(ctx, 0x29);
msleep(20);
lcm_dcs_write_seq_static(ctx, 0x35, 0x00);
msleep(5);
pr_info("[ili7807s_66] panel_init END(err=%d)\n", ctx->error);
}

static int txd_ili7807s_disable(struct drm_panel *panel)
{
struct txd_ili7807s *ctx = panel_to_lcm(panel);

if (!ctx->enabled)
return 0;

if (ctx->backlight) {
ctx->backlight->props.power = FB_BLANK_POWERDOWN;
backlight_update_status(ctx->backlight);
}

ctx->enabled = false;
return 0;
}

static int txd_ili7807s_unprepare(struct drm_panel *panel)
{
struct txd_ili7807s *ctx = panel_to_lcm(panel);

if (!ctx->prepared)
return 0;

lcm_dcs_write_seq_static(ctx, 0x28);
msleep(20);
lcm_dcs_write_seq_static(ctx, 0x10);
msleep(120);

if (ctx->reset_gpio) {
gpiod_set_value(ctx->reset_gpio, 0);
msleep(10);
}

if (ctx->bias_neg) {
gpiod_set_value(ctx->bias_neg, 0);
usleep_range(2000, 3000);
}
if (ctx->bias_pos) {
gpiod_set_value(ctx->bias_pos, 0);
usleep_range(2000, 3000);
}

ctx->error = 0;
ctx->prepared = false;
return 0;
}

static int txd_ili7807s_prepare(struct drm_panel *panel)
{
struct txd_ili7807s *ctx = panel_to_lcm(panel);
int ret;

if (ctx->prepared)
return 0;

/* Enable panel bias(+5.5V AVDD GPIO169, -5.5V AVEE GPIO165) */
if (ctx->bias_pos) {
gpiod_set_value(ctx->bias_pos, 1);
usleep_range(2000, 3000);
}
if (ctx->bias_neg) {
gpiod_set_value(ctx->bias_neg, 1);
usleep_range(5000, 6000);
}

txd_ili7807s_panel_init(ctx);
ret = ctx->error;
if (ret < 0) {
txd_ili7807s_unprepare(panel);
return ret;
}

ctx->prepared = true;
return 0;
}

static int txd_ili7807s_enable(struct drm_panel *panel)
{
struct txd_ili7807s *ctx = panel_to_lcm(panel);

if (ctx->enabled)
return 0;

if (ctx->backlight) {
ctx->backlight->props.power = FB_BLANK_UNBLANK;
backlight_update_status(ctx->backlight);
}

ctx->enabled = true;
return 0;
}

static const struct drm_display_mode mode_90hz = {
.clock = (FRAME_WIDTH + HFP + HSA + HBP) *
(FRAME_HEIGHT + VFP_90 + VSA + VBP) * 90 / 1000,
.hdisplay = FRAME_WIDTH,
.hsync_start = FRAME_WIDTH + HFP,
.hsync_end = FRAME_WIDTH + HFP + HSA,
.htotal = FRAME_WIDTH + HFP + HSA + HBP,
.vdisplay = FRAME_HEIGHT,
.vsync_start = FRAME_HEIGHT + VFP_90,
.vsync_end = FRAME_HEIGHT + VFP_90 + VSA,
.vtotal = FRAME_HEIGHT + VFP_90 + VSA + VBP,
};

static const struct drm_display_mode mode_60hz = {
.clock = (FRAME_WIDTH + HFP + HSA + HBP) *
(FRAME_HEIGHT + VFP_60 + VSA + VBP) * 60 / 1000,
.hdisplay = FRAME_WIDTH,
.hsync_start = FRAME_WIDTH + HFP,
.hsync_end = FRAME_WIDTH + HFP + HSA,
.htotal = FRAME_WIDTH + HFP + HSA + HBP,
.vdisplay = FRAME_HEIGHT,
.vsync_start = FRAME_HEIGHT + VFP_60,
.vsync_end = FRAME_HEIGHT + VFP_60 + VSA,
.vtotal = FRAME_HEIGHT + VFP_60 + VSA + VBP,
};

#if defined(CONFIG_MTK_PANEL_EXT)
static struct mtk_panel_params ext_params_90hz = {
.pll_clk = PLL_CLK_MHZ,
.data_rate = DATA_RATE,
.cust_esd_check = 0,
.esd_check_enable = 0,
.lcm_esd_check_table[0] = {
.cmd = 0x0A,
.count = 1,
.para_list[0] = 0x9C,
},
.ssc_enable = 0,
.output_mode = MTK_PANEL_DSC_SINGLE_PORT,
.dsc_params = {
.enable = 1,
.ver = 17,
.slice_mode = 1,
.rgb_swap = 0,
.dsc_cfg = 34,
.rct_on = 1,
.bit_per_channel = 8,
.dsc_line_buf_depth = 9,
.bp_enable = 1,
.bit_per_pixel = 128,
.pic_height = FRAME_HEIGHT,
.pic_width = FRAME_WIDTH,
.slice_height = 10,
.slice_width = 540,
.chunk_size = 540,
.xmit_delay = 512,
.dec_delay = 526,
.scale_value = 32,
.increment_interval = 237,
.decrement_interval = 7,
.line_bpg_offset = 12,
.nfl_bpg_offset = 2731,
.slice_bpg_offset = 2604,
.initial_offset = 6144,
.final_offset = 4336,
.flatness_minqp = 3,
.flatness_maxqp = 12,
.rc_model_size = 8192,
.rc_edge_factor = 6,
.rc_quant_incr_limit0 = 11,
.rc_quant_incr_limit1 = 11,
.rc_tgt_offset_hi = 3,
.rc_tgt_offset_lo = 3,
},
};

static struct mtk_panel_params ext_params_60hz __maybe_unused = {
.pll_clk = PLL_CLK_MHZ,
.data_rate = DATA_RATE,
.cust_esd_check = 0,
.esd_check_enable = 0,
.ssc_enable = 0,
.output_mode = MTK_PANEL_DSC_SINGLE_PORT,
.dsc_params = {
.enable = 1,
.ver = 17,
.slice_mode = 1,
.rgb_swap = 0,
.dsc_cfg = 34,
.rct_on = 1,
.bit_per_channel = 8,
.dsc_line_buf_depth = 9,
.bp_enable = 1,
.bit_per_pixel = 128,
.pic_height = FRAME_HEIGHT,
.pic_width = FRAME_WIDTH,
.slice_height = 10,
.slice_width = 540,
.chunk_size = 540,
.xmit_delay = 512,
.dec_delay = 526,
.scale_value = 32,
.increment_interval = 237,
.decrement_interval = 7,
.line_bpg_offset = 12,
.nfl_bpg_offset = 2731,
.slice_bpg_offset = 2604,
.initial_offset = 6144,
.final_offset = 4336,
.flatness_minqp = 3,
.flatness_maxqp = 12,
.rc_model_size = 8192,
.rc_edge_factor = 6,
.rc_quant_incr_limit0 = 11,
.rc_quant_incr_limit1 = 11,
.rc_tgt_offset_hi = 3,
.rc_tgt_offset_lo = 3,
},
};

static int panel_ata_check(struct drm_panel *panel)
{
return 1;
}

static int panel_ext_reset(struct drm_panel *panel, int on)
{
struct txd_ili7807s *ctx = panel_to_lcm(panel);

if (ctx->reset_gpio)
gpiod_set_value(ctx->reset_gpio, on);
return 0;
}

static struct mtk_panel_funcs ext_funcs = {
.reset = panel_ext_reset,
.ata_check = panel_ata_check,
};
#endif

static int txd_ili7807s_get_modes(struct drm_panel *panel,
struct drm_connector *connector)
{
struct drm_display_mode *mode;
struct drm_display_mode *mode2;

mode = drm_mode_duplicate(connector->dev, &mode_90hz);
if (!mode)
return -ENOMEM;

drm_mode_set_name(mode);
mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
drm_mode_probed_add(connector, mode);

mode2 = drm_mode_duplicate(connector->dev, &mode_60hz);
if (!mode2)
return -ENOMEM;

drm_mode_set_name(mode2);
mode2->type = DRM_MODE_TYPE_DRIVER;
drm_mode_probed_add(connector, mode2);

connector->display_info.width_mm = LCM_PHYSICAL_WIDTH / 1000;
connector->display_info.height_mm = LCM_PHYSICAL_HEIGHT / 1000;

return 2;
}

static const struct drm_panel_funcs txd_ili7807s_drm_funcs = {
.disable = txd_ili7807s_disable,
.unprepare = txd_ili7807s_unprepare,
.prepare = txd_ili7807s_prepare,
.enable = txd_ili7807s_enable,
.get_modes = txd_ili7807s_get_modes,
};

static int txd_ili7807s_probe(struct mipi_dsi_device *dsi)
{
struct device *dev = &dsi->dev;
struct txd_ili7807s *ctx;
struct device_node *backlight;
int ret;

ctx = devm_kzalloc(dev, sizeof(*ctx), GFP_KERNEL);
if (!ctx)
return -ENOMEM;

mipi_dsi_set_drvdata(dsi, ctx);
ctx->dev = dev;

dsi->lanes = 4;
dsi->format = MIPI_DSI_FMT_RGB888;
dsi->mode_flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_SYNC_PULSE |
MIPI_DSI_MODE_LPM | MIPI_DSI_MODE_NO_EOT_PACKET |
MIPI_DSI_CLOCK_NON_CONTINUOUS;

backlight = of_parse_phandle(dev->of_node, "backlight", 0);
if (backlight) {
ctx->backlight = of_find_backlight_by_node(backlight);
of_node_put(backlight);
if (!ctx->backlight)
return -EPROBE_DEFER;
}

ctx->reset_gpio = devm_gpiod_get_optional(dev, "reset", GPIOD_OUT_HIGH);
if (IS_ERR(ctx->reset_gpio)) {
ret = PTR_ERR(ctx->reset_gpio);
dev_err(dev, "failed to get reset gpio: %d\n", ret);
return ret;
}

ctx->bias_pos = devm_gpiod_get_optional(dev, "bias-pos", GPIOD_OUT_HIGH);
if (IS_ERR(ctx->bias_pos))
ctx->bias_pos = NULL;

ctx->bias_neg = devm_gpiod_get_optional(dev, "bias-neg", GPIOD_OUT_HIGH);
if (IS_ERR(ctx->bias_neg))
ctx->bias_neg = NULL;

ctx->prepared = true;
ctx->enabled = true;

drm_panel_init(&ctx->panel, dev, &txd_ili7807s_drm_funcs,
DRM_MODE_CONNECTOR_DSI);
drm_panel_add(&ctx->panel);

ret = mipi_dsi_attach(dsi);
if (ret < 0) {
drm_panel_remove(&ctx->panel);
return ret;
}

#if defined(CONFIG_MTK_PANEL_EXT)
mtk_panel_tch_handle_reg(&ctx->panel);
ret = mtk_panel_ext_create(dev, &ext_params_90hz, &ext_funcs, &ctx->panel);
if (ret < 0)
return ret;
#endif

pr_info("[ili7807s_66] probe OK (1080x2460@90Hz, DSC 1.1, 4-lane VDO)\n");
return 0;
}

static void txd_ili7807s_remove(struct mipi_dsi_device *dsi)
{
struct txd_ili7807s *ctx = mipi_dsi_get_drvdata(dsi);

#if defined(CONFIG_MTK_PANEL_EXT)
struct mtk_panel_ctx *ext_ctx = find_panel_ctx(&ctx->panel);
#endif
mipi_dsi_detach(dsi);
drm_panel_remove(&ctx->panel);
#if defined(CONFIG_MTK_PANEL_EXT)
mtk_panel_detach(ext_ctx);
mtk_panel_remove(ext_ctx);
#endif
}

static const struct of_device_id txd_ili7807s_of_match [] = {
{ .compatible = "txd,ili7807s,vdo,90hz" },
{ .compatible = "mediatek,ili7807s" },
{ }
};
MODULE_DEVICE_TABLE(of, txd_ili7807s_of_match);

static struct mipi_dsi_driver txd_ili7807s_driver = {
.probe = txd_ili7807s_probe,
.remove = txd_ili7807s_remove,
.driver = {
.name = "panel-txd-ili7807s-vdo-90hz",
.owner = THIS_MODULE,
.of_match_table = txd_ili7807s_of_match,
},
};

module_mipi_dsi_driver(txd_ili7807s_driver);

MODULE_AUTHOR("Kalashnikov x6831 port");
MODULE_DESCRIPTION("TXD ILI7807S FHD+ 90Hz DSI Video Mode Panel Driver");
MODULE_LICENSE("GPL v2");
