// SPDX-License-Identifier: MIT
//
// espresso-clock-test: a minimal full-screen clock for the Galaxy Tab 2 7.0.
//
// It draws the time and the battery level straight to the display through
// DRM/KMS dumb buffers, so it needs no GPU, compositor or toolkit. It redraws
// once a minute and sleeps in between, which gives a baseline for power
// measurements. This is a test client, not the final app: the app's stack is
// still to be decided.
//
// Environment:
//   ESPRESSO_FONT    path to a TTF/OTF font (default: first Inter font found)
//   ESPRESSO_ROTATE  "180" to draw upside down (the tablet is the other way up)

#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#define STB_TRUETYPE_IMPLEMENTATION
#if __has_include(<stb/stb_truetype.h>)
#include <stb/stb_truetype.h>
#else
#include <stb_truetype.h>
#endif

#define COLOR_BG 0x0E1117u
#define COLOR_TIME 0xF4F6FAu
#define COLOR_ACCENT 0x9CC3FFu
#define COLOR_LOW 0xFF9C8Fu
#define COLOR_DIM 0xA9B0BCu

struct fb {
	uint32_t handle, id, pitch;
	uint64_t size;
	uint8_t *map;
};

struct display {
	int fd;
	uint32_t conn_id, crtc_id;
	drmModeModeInfo mode;
	drmModeCrtc *saved;
	struct fb fb[2];
	int front;
};

struct battery {
	int capacity;    // percent, -1 if unknown
	long current_ua; // positive while charging
	int valid;
};

static volatile sig_atomic_t stop;

static void on_signal(int sig)
{
	(void)sig;
	stop = 1;
}

static void die(const char *msg)
{
	perror(msg);
	exit(1);
}

// ---------------------------------------------------------------- DRM -----

static int create_fb(int fd, uint32_t w, uint32_t h, struct fb *fb)
{
	struct drm_mode_create_dumb create = { .width = w, .height = h, .bpp = 32 };
	if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) < 0)
		return -1;
	fb->handle = create.handle;
	fb->pitch = create.pitch;
	fb->size = create.size;
	if (drmModeAddFB(fd, w, h, 24, 32, fb->pitch, fb->handle, &fb->id) < 0)
		return -1;
	struct drm_mode_map_dumb map = { .handle = fb->handle };
	if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map) < 0)
		return -1;
	fb->map = mmap(NULL, fb->size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, map.offset);
	return fb->map == MAP_FAILED ? -1 : 0;
}

// Picks the first DRM card that has a connected output.
static int open_display(struct display *d)
{
	for (int i = 0; i < 4; i++) {
		char path[32];
		snprintf(path, sizeof(path), "/dev/dri/card%d", i);
		int fd = open(path, O_RDWR | O_CLOEXEC);
		if (fd < 0)
			continue;
		drmModeRes *res = drmModeGetResources(fd);
		if (!res) {
			close(fd);
			continue;
		}
		for (int c = 0; c < res->count_connectors; c++) {
			drmModeConnector *conn = drmModeGetConnector(fd, res->connectors[c]);
			if (!conn)
				continue;
			if (conn->connection == DRM_MODE_CONNECTED && conn->count_modes > 0) {
				drmModeEncoder *enc = conn->encoder_id ? drmModeGetEncoder(fd, conn->encoder_id) : NULL;
				uint32_t crtc = enc ? enc->crtc_id : 0;
				if (!crtc && res->count_crtcs > 0)
					crtc = res->crtcs[0];
				drmModeFreeEncoder(enc);
				d->fd = fd;
				d->conn_id = conn->connector_id;
				d->crtc_id = crtc;
				d->mode = conn->modes[0]; // the preferred mode comes first
				d->saved = drmModeGetCrtc(fd, crtc);
				drmModeFreeConnector(conn);
				drmModeFreeResources(res);
				fprintf(stderr, "using %s, %ux%u@%u\n", path,
					d->mode.hdisplay, d->mode.vdisplay, d->mode.vrefresh);
				return 0;
			}
			drmModeFreeConnector(conn);
		}
		drmModeFreeResources(res);
		close(fd);
	}
	return -1;
}

static void restore_display(struct display *d)
{
	drmModeCrtc *c = d->saved;
	if (c)
		drmModeSetCrtc(d->fd, c->crtc_id, c->buffer_id, c->x, c->y,
			       &d->conn_id, 1, &c->mode);
}

// ------------------------------------------------------------ battery -----

static int read_long(const char *dir, const char *name, long *out)
{
	char path[512], buf[64];
	snprintf(path, sizeof(path), "%s/%s", dir, name);
	FILE *f = fopen(path, "r");
	if (!f)
		return -1;
	int ok = fgets(buf, sizeof(buf), f) != NULL;
	fclose(f);
	if (!ok)
		return -1;
	*out = strtol(buf, NULL, 10);
	return 0;
}

static struct battery read_battery(void)
{
	struct battery b = { .capacity = -1 };
	DIR *dir = opendir("/sys/class/power_supply");
	if (!dir)
		return b;
	struct dirent *e;
	while ((e = readdir(dir))) {
		char path[512], type[32] = "";
		snprintf(path, sizeof(path), "/sys/class/power_supply/%s/type", e->d_name);
		FILE *f = fopen(path, "r");
		if (!f)
			continue;
		if (!fgets(type, sizeof(type), f))
			type[0] = 0;
		fclose(f);
		if (strncmp(type, "Battery", 7))
			continue;
		snprintf(path, sizeof(path), "/sys/class/power_supply/%s", e->d_name);
		long v;
		if (read_long(path, "capacity", &v) == 0)
			b.capacity = (int)v;
		// The mainline charger reports status "Unknown", so we use the current.
		if (read_long(path, "current_avg", &v) == 0 || read_long(path, "current_now", &v) == 0) {
			b.current_ua = v;
			b.valid = 1;
		}
		break;
	}
	closedir(dir);
	return b;
}

// ----------------------------------------------------------- drawing -----

struct canvas {
	uint32_t *px;
	int w, h;
};

static stbtt_fontinfo font;

static const char *next_codepoint(const char *s, int *cp)
{
	const unsigned char *u = (const unsigned char *)s;
	if (u[0] < 0x80) {
		*cp = u[0];
		return s + 1;
	}
	if ((u[0] & 0xE0) == 0xC0) {
		*cp = ((u[0] & 0x1F) << 6) | (u[1] & 0x3F);
		return s + 2;
	}
	if ((u[0] & 0xF0) == 0xE0) {
		*cp = ((u[0] & 0x0F) << 12) | ((u[1] & 0x3F) << 6) | (u[2] & 0x3F);
		return s + 3;
	}
	*cp = '?';
	return s + 1;
}

static float text_width(const char *s, float scale)
{
	float x = 0;
	int cp, prev = 0;
	while (*s) {
		s = next_codepoint(s, &cp);
		int adv, lsb;
		stbtt_GetCodepointHMetrics(&font, cp, &adv, &lsb);
		if (prev)
			x += scale * stbtt_GetCodepointKernAdvance(&font, prev, cp);
		x += scale * adv;
		prev = cp;
	}
	return x;
}

static void blend(struct canvas *c, int x, int y, uint32_t color, int alpha)
{
	if (x < 0 || y < 0 || x >= c->w || y >= c->h || alpha == 0)
		return;
	uint32_t *p = &c->px[y * c->w + x];
	uint32_t d = *p;
	uint32_t out = 0;
	for (int shift = 0; shift <= 16; shift += 8) {
		int dc = (d >> shift) & 0xFF, sc = (color >> shift) & 0xFF;
		out |= (uint32_t)(dc + (sc - dc) * alpha / 255) << shift;
	}
	*p = out;
}

// Draws UTF-8 text centred on cx, with its baseline at y and a given pixel size.
static void draw_text(struct canvas *c, const char *s, float cx, int y, float px, uint32_t color)
{
	float scale = stbtt_ScaleForPixelHeight(&font, px);
	float x = cx - text_width(s, scale) / 2;
	int cp, prev = 0;
	while (*s) {
		s = next_codepoint(s, &cp);
		if (prev)
			x += scale * stbtt_GetCodepointKernAdvance(&font, prev, cp);
		int adv, lsb, x0, y0, x1, y1;
		stbtt_GetCodepointHMetrics(&font, cp, &adv, &lsb);
		float shift = x - floorf(x);
		stbtt_GetCodepointBitmapBoxSubpixel(&font, cp, scale, scale, shift, 0, &x0, &y0, &x1, &y1);
		int gw = x1 - x0, gh = y1 - y0;
		if (gw > 0 && gh > 0) {
			unsigned char *bmp = malloc((size_t)gw * gh);
			stbtt_MakeCodepointBitmapSubpixel(&font, bmp, gw, gh, gw, scale, scale, shift, 0, cp);
			for (int j = 0; j < gh; j++)
				for (int i = 0; i < gw; i++)
					blend(c, (int)floorf(x) + x0 + i, y + y0 + j, color, bmp[j * gw + i]);
			free(bmp);
		}
		x += scale * adv;
		prev = cp;
	}
}

static void fill_rect(struct canvas *c, int x, int y, int w, int h, uint32_t color)
{
	for (int j = y; j < y + h && j < c->h; j++)
		for (int i = x; i < x + w && i < c->w; i++)
			if (i >= 0 && j >= 0)
				c->px[j * c->w + i] = color;
}

static void render(struct canvas *c)
{
	for (int i = 0; i < c->w * c->h; i++)
		c->px[i] = COLOR_BG;

	time_t now = time(NULL);
	struct tm tm;
	localtime_r(&now, &tm);
	char clock[8];
	strftime(clock, sizeof(clock), "%H:%M", &tm);
	draw_text(c, clock, c->w / 2.0f, 330, 300, COLOR_TIME);

	struct battery b = read_battery();
	char line[64], status[64];
	uint32_t color = (b.capacity >= 0 && b.capacity <= 20) ? COLOR_LOW : COLOR_ACCENT;
	if (b.capacity >= 0)
		snprintf(line, sizeof(line), "%d %%", b.capacity);
	else
		snprintf(line, sizeof(line), "Batería ?");
	draw_text(c, line, c->w / 2.0f, 460, 96, color);

	// Battery bar under the percentage.
	int bw = 360, bx = (c->w - bw) / 2, by = 490;
	fill_rect(c, bx, by, bw, 10, 0x262C37u);
	if (b.capacity > 0)
		fill_rect(c, bx, by, bw * (b.capacity > 100 ? 100 : b.capacity) / 100, 10, color);

	if (b.valid) {
		long ma = b.current_ua / 1000;
		if (ma > 20)
			snprintf(status, sizeof(status), "Cargando · +%ld mA", ma);
		else if (ma < -20)
			snprintf(status, sizeof(status), "Descargando · −%ld mA", -ma);
		else
			snprintf(status, sizeof(status), "Conectada · %ld mA", ma);
		draw_text(c, status, c->w / 2.0f, 550, 30, COLOR_DIM);
	}
}

// Copies the canvas to a (write-combined) dumb buffer, optionally rotated 180°.
static void present(struct display *d, struct canvas *c, int rotate)
{
	struct fb *fb = &d->fb[d->front ^ 1];
	for (int y = 0; y < c->h; y++) {
		uint32_t *dst = (uint32_t *)(fb->map + (size_t)y * fb->pitch);
		if (!rotate) {
			memcpy(dst, &c->px[y * c->w], (size_t)c->w * 4);
		} else {
			const uint32_t *src = &c->px[(c->h - 1 - y) * c->w];
			for (int x = 0; x < c->w; x++)
				dst[x] = src[c->w - 1 - x];
		}
	}
	if (drmModeSetCrtc(d->fd, d->crtc_id, fb->id, 0, 0, &d->conn_id, 1, &d->mode) < 0)
		perror("drmModeSetCrtc");
	d->front ^= 1;
}

// ------------------------------------------------------------- main -------

static unsigned char *load_font(void)
{
	const char *path = getenv("ESPRESSO_FONT");
	glob_t g = { 0 };
	if (!path) {
		const char *patterns[] = {
			"/usr/share/fonts/inter/Inter*Regular*.[ot]tf",
			"/usr/share/fonts/inter/*.[ot]tf",
			"/usr/share/fonts/*/*.[ot]tf",
		};
		// Take the first upright (non-italic) match.
		for (size_t i = 0; i < sizeof(patterns) / sizeof(*patterns) && !path; i++) {
			if (glob(patterns[i], 0, NULL, &g) != 0)
				continue;
			for (size_t j = 0; j < g.gl_pathc && !path; j++)
				if (!strstr(g.gl_pathv[j], "Italic"))
					path = g.gl_pathv[j];
			if (!path)
				globfree(&g);
		}
	}
	if (!path) {
		fprintf(stderr, "no font found; set ESPRESSO_FONT\n");
		exit(1);
	}
	FILE *f = fopen(path, "rb");
	if (!f)
		die(path);
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	unsigned char *data = malloc(n);
	if (fread(data, 1, n, f) != (size_t)n)
		die("read font");
	fclose(f);
	if (!stbtt_InitFont(&font, data, stbtt_GetFontOffsetForIndex(data, 0))) {
		fprintf(stderr, "cannot parse font %s\n", path);
		exit(1);
	}
	fprintf(stderr, "font: %s\n", path);
	globfree(&g);
	return data;
}

int main(void)
{
	struct sigaction sa = { .sa_handler = on_signal }; // no SA_RESTART on purpose
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);

	const char *rot = getenv("ESPRESSO_ROTATE");
	int rotate = rot && strcmp(rot, "180") == 0;
	load_font();

	struct display d = { 0 };
	if (open_display(&d) < 0)
		die("no connected display");
	uint32_t w = d.mode.hdisplay, h = d.mode.vdisplay;
	for (int i = 0; i < 2; i++)
		if (create_fb(d.fd, w, h, &d.fb[i]) < 0)
			die("create framebuffer");

	struct canvas c = { .w = (int)w, .h = (int)h };
	c.px = malloc((size_t)w * h * 4);
	if (!c.px)
		die("malloc");

	while (!stop) {
		render(&c);
		present(&d, &c, rotate);

		// Sleep until the next whole minute, then redraw.
		struct timespec now, next = { 0 };
		clock_gettime(CLOCK_REALTIME, &now);
		next.tv_sec = now.tv_sec - now.tv_sec % 60 + 60;
		while (!stop && clock_nanosleep(CLOCK_REALTIME, TIMER_ABSTIME, &next, NULL) == EINTR)
			;
	}

	restore_display(&d);
	return 0;
}
