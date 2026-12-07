#include <u.h>
#include <libc.h>
#include <draw.h>
#include <hbshape.h>

#ifdef HAVE_HARFBUZZ
#include <stdlib.h>
#include <string.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb.h>
#include <hb-ft.h>

extern int fontpipe_lookup(const char *fontname, int *pxsize, int *antialias);
extern const char *fontpipe_filepath(int xidx, int *face_index);
extern int fontpipe_fallbacks(int *out, int maxout);

/* --- Per-(xidx, pxsize) FT_Face + hb_font_t cache --- */
typedef struct HbFace HbFace;
struct HbFace {
	int        xidx;
	int        pxsize;
	FT_Face    ft;
	hb_font_t *hb;
};

#define MAX_HBFACES 128
static FT_Library g_ftlib;
static HbFace     g_faces[MAX_HBFACES];
static int        g_nfaces;
static int        g_disabled = -1;

/* --- Shelf-packed GREY8 Image* atlas (zero devdraw protocol changes) --- */
#define ATLAS_W       1024
#define ATLAS_H       1024
#define GLYPH_BUCKETS 4096

typedef struct GlyphEnt GlyphEnt;
struct GlyphEnt {
	HbFace *face;
	uint    gid;
	int     aa;
	int     ax, ay;     /* position in atlas */
	int     bw, bh;     /* bitmap size */
	int     left, top;  /* FT bearings */
	int     valid;
};

static Image    *g_atlas;
static int       g_shelf_x, g_shelf_y, g_shelf_h;
static GlyphEnt  g_gcache[GLYPH_BUCKETS];

static int
hb_enabled(void)
{
	if(g_disabled < 0) {
		char *e = getenv("ACME_HARFBUZZ");
		g_disabled = (e != nil && strcmp(e, "0") == 0);
	}
	return !g_disabled;
}

static HbFace*
get_hbface(int xidx, int pxsize)
{
	int i, face_idx = 0;
	const char *path;
	FT_Face ft;
	HbFace *hf;

	if(g_ftlib == nil && FT_Init_FreeType(&g_ftlib) != 0)
		return nil;

	for(i = 0; i < g_nfaces; i++)
		if(g_faces[i].xidx == xidx && g_faces[i].pxsize == pxsize)
			return &g_faces[i];

	if(g_nfaces >= MAX_HBFACES)
		return nil;

	path = fontpipe_filepath(xidx, &face_idx);
	if(path == nil || FT_New_Face(g_ftlib, path, face_idx, &ft) != 0)
		return nil;

	FT_Set_Char_Size(ft, 0, (FT_F26Dot6)pxsize << 6, 96, 96);

	hf = &g_faces[g_nfaces++];
	hf->xidx = xidx;
	hf->pxsize = pxsize;
	hf->ft = ft;
	hf->hb = hb_ft_font_create_referenced(ft);
	hb_ft_font_set_load_flags(hf->hb, FT_LOAD_DEFAULT);
	return hf;
}

void
hb_flush_atlas(void)
{
	memset(g_gcache, 0, sizeof(g_gcache));
	g_shelf_x = g_shelf_y = g_shelf_h = 0;
	if(g_atlas != nil) {
		freeimage(g_atlas);
		g_atlas = nil;
	}
}

static uint
glyph_hash(HbFace *face, uint gid, int aa)
{
	uintptr k = (uintptr)face ^ ((uintptr)gid * 2654435761u) ^ (aa ? 0x9e3779b9u : 0);
	return (uint)(k & (GLYPH_BUCKETS - 1));
}

static GlyphEnt*
get_glyph(Display *d, HbFace *hf, uint gid, int aa)
{
	uint idx = glyph_hash(hf, gid, aa);
	int probe;
	GlyphEnt *e;
	FT_GlyphSlot slot;
	FT_Bitmap *bm;
	uchar *buf;
	int bw, bh, y;

	for(probe = 0; probe < GLYPH_BUCKETS; probe++) {
		e = &g_gcache[(idx + probe) & (GLYPH_BUCKETS - 1)];
		if(!e->valid)
			break;
		if(e->face == hf && e->gid == gid && e->aa == aa)
			return e;
	}

	if(FT_Load_Glyph(hf->ft, gid, aa ? FT_LOAD_DEFAULT : FT_LOAD_TARGET_MONO) != 0)
		return nil;
	if(FT_Render_Glyph(hf->ft->glyph, aa ? FT_RENDER_MODE_NORMAL : FT_RENDER_MODE_MONO) != 0)
		return nil;

	slot = hf->ft->glyph;
	bm = &slot->bitmap;
	bw = (int)bm->width;
	bh = (int)bm->rows;

	if(g_atlas == nil && d != nil) {
		g_atlas = allocimage(d, Rect(0, 0, ATLAS_W, ATLAS_H), GREY8, 0, DBlack);
		if(g_atlas == nil)
			return nil;
	}

	/* Allocate shelf slot in atlas */
	if(bw > 0 && bh > 0 && g_atlas != nil) {
		if(g_shelf_x + bw + 1 > ATLAS_W) {
			g_shelf_x = 0;
			g_shelf_y += g_shelf_h + 1;
			g_shelf_h = 0;
		}
		if(g_shelf_y + bh + 1 > ATLAS_H) {
			/* Atlas full: reset and re-insert */
			hb_flush_atlas();
			return get_glyph(d, hf, gid, aa);
		}

		/* Pack bitmap into tight GREY8 rows for loadimage() */
		buf = malloc(bw * bh);
		if(buf == nil)
			return nil;
		for(y = 0; y < bh; y++) {
			uchar *srcrow = bm->buffer + y * abs(bm->pitch);
			uchar *dstrow = buf + y * bw;
			if(bm->pixel_mode == FT_PIXEL_MODE_GRAY) {
				memmove(dstrow, srcrow, bw);
			} else if(bm->pixel_mode == FT_PIXEL_MODE_MONO) {
				int x;
				for(x = 0; x < bw; x++)
					dstrow[x] = (srcrow[x >> 3] & (0x80 >> (x & 7))) ? 0xFF : 0x00;
			} else {
				memset(dstrow, 0, bw);
			}
		}
		loadimage(g_atlas, Rect(g_shelf_x, g_shelf_y, g_shelf_x + bw, g_shelf_y + bh),
		          buf, bw * bh);
		free(buf);
	}

	/* Populate cache entry (evict direct slot if table saturated) */
	if(probe == GLYPH_BUCKETS)
		e = &g_gcache[idx];
	e->face  = hf;
	e->gid   = gid;
	e->aa    = aa;
	e->ax    = g_shelf_x;
	e->ay    = g_shelf_y;
	e->bw    = bw;
	e->bh    = bh;
	e->left  = slot->bitmap_left;
	e->top   = slot->bitmap_top;
	e->valid = 1;

	if(bw > 0 && bh > 0) {
		g_shelf_x += bw + 1;
		if(bh > g_shelf_h)
			g_shelf_h = bh;
	}
	return e;
}

/* --- Multi-font run itemizer --- */
static HbFace*
resolve_rune_face(HbFace *primary, int pxsize, Rune r)
{
	int fbs[512], nfbs, i;

	if(FT_Get_Char_Index(primary->ft, (FT_ULong)r) != 0)
		return primary;

	nfbs = fontpipe_fallbacks(fbs, 512);
	for(i = 0; i < nfbs; i++) {
		HbFace *fb = get_hbface(fbs[i], pxsize);
		if(fb != nil && FT_Get_Char_Index(fb->ft, (FT_ULong)r) != 0)
			return fb;
	}
	return primary;
}

static int
is_combining_rune(Rune r)
{
	return (r >= 0x0300 && r <= 0x036F) ||
	       (r >= 0x0591 && r <= 0x05BD) ||
	       r == 0x05BF || r == 0x05C1 || r == 0x05C2 ||
	       r == 0x05C4 || r == 0x05C5 || r == 0x05C7 ||
	       (r >= 0x0610 && r <= 0x061A) ||
	       (r >= 0x064B && r <= 0x065F) ||
	       r == 0x0670 ||
	       (r >= 0x06D6 && r <= 0x06ED) ||
	       (r >= 0x1AB0 && r <= 0x1AFF) ||
	       (r >= 0x1DC0 && r <= 0x1DFF) ||
	       (r >= 0x20D0 && r <= 0x20FF) ||
	       (r >= 0xFE20 && r <= 0xFE2F);
}

enum {
	BIDI_NEUTRAL = 0,
	BIDI_LTR     = 1,
	BIDI_RTL     = 2,
	BIDI_NUM     = 3
};

static int
classify_bidi(Rune r)
{
	if(r == 0x200F || r == 0x061C || r == 0x202B || r == 0x202E || r == 0x2067)
		return BIDI_RTL;
	if(r == 0x200E || r == 0x202A || r == 0x202D || r == 0x2066)
		return BIDI_LTR;
	if((r >= '0' && r <= '9') ||
	   (r >= 0x0660 && r <= 0x0669) ||
	   (r >= 0x06F0 && r <= 0x06F9))
		return BIDI_NUM;
	if((r >= 0x0590 && r <= 0x08FF) ||
	   (r >= 0xFB1D && r <= 0xFDFF) ||
	   (r >= 0xFE70 && r <= 0xFEFF) ||
	   (r >= 0x10800 && r <= 0x10FFF) ||
	   (r >= 0x1E800 && r <= 0x1E95F))
		return BIDI_RTL;
	if(r <= 0x0040 ||
	   (r >= 0x005B && r <= 0x0060) ||
	   (r >= 0x007B && r <= 0x00BF) ||
	   (r >= 0x2000 && r <= 0x2BFF) ||
	   (r >= 0x3000 && r <= 0x303F) ||
	   (r >= 0xFE00 && r <= 0xFE6F) ||
	   (r >= 0xFF01 && r <= 0xFF0F) ||
	   (r >= 0xFF1A && r <= 0xFF20) ||
	   is_combining_rune(r))
		return BIDI_NEUTRAL;
	return BIDI_LTR;
}

typedef struct BidiRun BidiRun;
struct BidiRun {
	int start;
	int end;
	hb_direction_t dir;
};

typedef struct FontSubRun FontSubRun;
struct FontSubRun {
	int start;
	int end;
	HbFace *hf;
};

/*
 * Shape a run [run_start, run_start + run_len) with a single HbFace
 * and invoke callback in visual left-to-right order.
 */
typedef void (*ShapeCb)(void *aux, HbFace *hf, int run_start, int run_len,
                        hb_direction_t dir,
                        hb_glyph_info_t *info, hb_glyph_position_t *pos,
                        uint nglyphs);

static void
shape_runs_dir(Font *f, const Rune *r, int nr, int base_rtl, ShapeCb cb, void *aux)
{
	int xidx, pxsize, aa;
	HbFace *primary;
	hb_buffer_t *buf;
	uchar cls_stack[256], *cls;
	BidiRun druns_stack[64], *druns;
	FontSubRun fruns_stack[64], *fruns;
	int ndruns, dcap, m, i;
	int base_cls = base_rtl ? BIDI_RTL : BIDI_LTR;

	if(r == nil || nr <= 0)
		return;
	xidx = fontpipe_lookup(f->name, &pxsize, &aa);
	if(xidx < 0)
		return;
	primary = get_hbface(xidx, pxsize);
	if(primary == nil)
		return;

	cls = (nr <= (int)nelem(cls_stack)) ? cls_stack : malloc(nr);
	if(cls == nil)
		return;

	for(i = 0; i < nr; i++)
		cls[i] = (uchar)classify_bidi(r[i]);

	/* Resolve neutrals per UAX #9 W7/N1/N2 */
	for(i = 0; i < nr; ) {
		if(cls[i] != BIDI_NEUTRAL) {
			i++;
			continue;
		}
		int j = i;
		int prev = (i > 0) ? cls[i - 1] : base_cls;
		int next, resolved;
		while(j < nr && cls[j] == BIDI_NEUTRAL)
			j++;
		next = (j < nr) ? cls[j] : base_cls;
		if(prev == BIDI_RTL && next == BIDI_RTL)
			resolved = BIDI_RTL;
		else if((prev == BIDI_LTR || prev == BIDI_NUM) &&
		        (next == BIDI_LTR || next == BIDI_NUM))
			resolved = BIDI_LTR;
		else
			resolved = base_cls;
		while(i < j)
			cls[i++] = (uchar)resolved;
	}
	for(i = 0; i < nr; i++) {
		if(cls[i] == BIDI_NUM)
			cls[i] = BIDI_LTR;
	}

	/* Collect contiguous directional runs in logical order */
	druns = druns_stack;
	dcap = (int)nelem(druns_stack);
	ndruns = 0;
	for(i = 0; i < nr; ) {
		int j = i + 1;
		while(j < nr && cls[j] == cls[i])
			j++;
		if(ndruns >= dcap) {
			int ncap = dcap * 2;
			BidiRun *nb = (druns == druns_stack)
			            ? malloc(ncap * sizeof(BidiRun))
			            : realloc(druns, ncap * sizeof(BidiRun));
			if(nb == nil)
				break;
			if(druns == druns_stack)
				memmove(nb, druns_stack, ndruns * sizeof(BidiRun));
			druns = nb;
			dcap = ncap;
		}
		druns[ndruns].start = i;
		druns[ndruns].end = j;
		druns[ndruns].dir = (cls[i] == BIDI_RTL) ? HB_DIRECTION_RTL : HB_DIRECTION_LTR;
		ndruns++;
		i = j;
	}

	buf = hb_buffer_create();
	hb_buffer_set_cluster_level(buf, HB_BUFFER_CLUSTER_LEVEL_MONOTONE_CHARACTERS);

	/* Visit directional runs in visual left-to-right order */
	for(m = 0; m < ndruns; m++) {
		int dm = base_rtl ? (ndruns - 1 - m) : m;
		int d_start = druns[dm].start;
		int d_end = druns[dm].end;
		hb_direction_t dir = druns[dm].dir;
		int nfruns = 0, fcap = (int)nelem(fruns_stack), k, start;
		HbFace *cur_face;

		fruns = fruns_stack;
		start = d_start;
		cur_face = resolve_rune_face(primary, pxsize, r[d_start]);

		for(i = d_start + 1; i <= d_end; i++) {
			HbFace *next_face = nil;
			if(i < d_end) {
				if(is_combining_rune(r[i]) && FT_Get_Char_Index(cur_face->ft, (FT_ULong)r[i]) != 0)
					next_face = cur_face;
				else
					next_face = resolve_rune_face(primary, pxsize, r[i]);
			}
			if(next_face != cur_face) {
				if(nfruns >= fcap) {
					int ncap = fcap * 2;
					FontSubRun *nb = (fruns == fruns_stack)
					               ? malloc(ncap * sizeof(FontSubRun))
					               : realloc(fruns, ncap * sizeof(FontSubRun));
					if(nb == nil)
						break;
					if(fruns == fruns_stack)
						memmove(nb, fruns_stack, nfruns * sizeof(FontSubRun));
					fruns = nb;
					fcap = ncap;
				}
				fruns[nfruns].start = start;
				fruns[nfruns].end = i;
				fruns[nfruns].hf = cur_face;
				nfruns++;
				start = i;
				cur_face = next_face;
			}
		}

		/* Visit font sub-runs in visual left-to-right order */
		for(k = 0; k < nfruns; k++) {
			int fk = (dir == HB_DIRECTION_RTL) ? (nfruns - 1 - k) : k;
			int rstart = fruns[fk].start;
			int rlen = fruns[fk].end - rstart;
			uint ng = 0;
			hb_glyph_info_t *info;
			hb_glyph_position_t *pos;

			hb_buffer_clear_contents(buf);
			hb_buffer_add_utf32(buf, (const uint32_t *)(r + rstart),
			                    rlen, 0, rlen);
			hb_buffer_guess_segment_properties(buf);
			hb_buffer_set_direction(buf, dir);
			hb_shape(fruns[fk].hf->hb, buf, nil, 0);

			info = hb_buffer_get_glyph_infos(buf, &ng);
			pos  = hb_buffer_get_glyph_positions(buf, &ng);
			cb(aux, fruns[fk].hf, rstart, rlen, dir, info, pos, ng);
		}

		if(fruns != fruns_stack)
			free(fruns);
	}

	hb_buffer_destroy(buf);
	if(druns != druns_stack)
		free(druns);
	if(cls != cls_stack)
		free(cls);
}

int
hb_font_supported(Font *f)
{
	int px, aa;
	if(!hb_enabled() || f == nil || f->name == nil)
		return 0;
	return fontpipe_lookup(f->name, &px, &aa) >= 0;
}

/* --- Drawing --- */
typedef struct DrawCtx DrawCtx;
struct DrawCtx {
	Image  *dst;
	Image  *src;
	Point   sp;
	Font   *f;
	Point   origin;
	int     aa;
	Drawop  op;
	int     pen_x; /* 26.6 fixed point */
	int     pen_y;
	int     clip_en;
	int     clip_x0;
	int     clip_x1;
};

static void
draw_cb(void *aux, HbFace *hf, int run_start, int run_len,
        hb_direction_t dir,
        hb_glyph_info_t *info, hb_glyph_position_t *pos, uint ng)
{
	DrawCtx *c = aux;
	uint i;
	USED(run_start); USED(run_len); USED(dir);

	for(i = 0; i < ng; i++) {
		GlyphEnt *g = get_glyph(c->dst->display, hf, info[i].codepoint, c->aa);
		if(g != nil && g->bw > 0 && g->bh > 0 && g_atlas != nil) {
			int gx = c->origin.x + ((c->pen_x + pos[i].x_offset + 32) >> 6) + g->left;
			int gy = c->origin.y + c->f->ascent
			       - ((c->pen_y + pos[i].y_offset + 32) >> 6) - g->top;
			Rectangle r = Rect(gx, gy, gx + g->bw, gy + g->bh);
			Point mp = Pt(g->ax, g->ay);
			Point sp = c->sp;

			if(c->clip_en) {
				if(r.max.x <= c->clip_x0 || r.min.x >= c->clip_x1)
					goto next;
				if(r.min.x < c->clip_x0) {
					int dx = c->clip_x0 - r.min.x;
					r.min.x = c->clip_x0;
					mp.x += dx;
					sp.x += dx;
				}
				if(r.max.x > c->clip_x1)
					r.max.x = c->clip_x1;
			}
			gendrawop(c->dst, r, c->src, sp, g_atlas, mp, c->op);
		}
	next:
		c->pen_x += pos[i].x_advance;
		c->pen_y += pos[i].y_advance;
	}
}

Point
hb_drawrunes_dir(Image *dst, Point pt, Image *src, Point sp,
                 Font *f, const Rune *r, int nr,
                 Image *bg, Point bgp, Drawop op, int base_rtl)
{
	DrawCtx ctx;
	int xidx, pxsize, aa, w;

	xidx = fontpipe_lookup(f->name, &pxsize, &aa);
	if(xidx < 0 || nr <= 0)
		return pt;

	if(bg != nil) {
		w = hb_runeswidth_dir(f, r, nr, base_rtl);
		drawop(dst, Rect(pt.x, pt.y, pt.x + w, pt.y + f->height), bg, nil, bgp, op);
	}

	memset(&ctx, 0, sizeof(ctx));
	ctx.dst    = dst;
	ctx.src    = src;
	ctx.sp     = sp;
	ctx.f      = f;
	ctx.origin = pt;
	ctx.aa     = aa;
	ctx.op     = op;

	shape_runs_dir(f, r, nr, base_rtl, draw_cb, &ctx);
	return Pt(pt.x + ((ctx.pen_x + 32) >> 6), pt.y);
}

Point
hb_drawrunes(Image *dst, Point pt, Image *src, Point sp,
             Font *f, const Rune *r, int nr,
             Image *bg, Point bgp, Drawop op)
{
	return hb_drawrunes_dir(dst, pt, src, sp, f, r, nr, bg, bgp, op, 0);
}

/* --- Measurement, Hit-Testing & Line-Fit --- */
typedef struct MeasCtx MeasCtx;
struct MeasCtx {
	int pen_x;       /* 26.6 */
	int target_x;    /* px, for charoffset_at_x / fitrunes */
	int target_char; /* rune idx, for x_at_charoffset */
	int out_char;
	int out_x;
	int found;
};

static void
width_cb(void *aux, HbFace *hf, int run_start, int run_len,
         hb_direction_t dir,
         hb_glyph_info_t *info, hb_glyph_position_t *pos, uint ng)
{
	MeasCtx *m = aux;
	uint i;
	USED(hf); USED(run_start); USED(run_len); USED(dir); USED(info);

	for(i = 0; i < ng; i++)
		m->pen_x += pos[i].x_advance;
}

int
hb_runeswidth_dir(Font *f, const Rune *r, int nr, int base_rtl)
{
	MeasCtx m;
	memset(&m, 0, sizeof(m));
	shape_runs_dir(f, r, nr, base_rtl, width_cb, &m);
	return (m.pen_x + 32) >> 6;
}

int
hb_runeswidth(Font *f, const Rune *r, int nr)
{
	return hb_runeswidth_dir(f, r, nr, 0);
}

static void
x_at_char_cb(void *aux, HbFace *hf, int run_start, int run_len,
             hb_direction_t dir,
             hb_glyph_info_t *info, hb_glyph_position_t *pos, uint ng)
{
	MeasCtx *m = aux;
	uint i, j;
	USED(hf);

	for(i = 0; i < ng; i = j) {
		int c_start = run_start + (int)info[i].cluster;
		int c_adv26 = 0;
		int c_end, x0, x1;

		for(j = i; j < ng && info[j].cluster == info[i].cluster; j++)
			c_adv26 += pos[j].x_advance;

		if(dir == HB_DIRECTION_RTL) {
			c_end = (i > 0) ? (run_start + (int)info[i - 1].cluster)
			                : (run_start + run_len);
		} else {
			c_end = (j < ng) ? (run_start + (int)info[j].cluster)
			                 : (run_start + run_len);
		}
		x0 = (m->pen_x + 32) >> 6;
		x1 = (m->pen_x + c_adv26 + 32) >> 6;

		if(!m->found && m->target_char >= c_start && m->target_char < c_end) {
			int cl_runes = c_end - c_start;
			int sub = m->target_char - c_start;
			if(dir == HB_DIRECTION_RTL)
				m->out_x = (sub == 0) ? x1 : (x1 - ((x1 - x0) * sub) / cl_runes);
			else
				m->out_x = (sub == 0) ? x0 : (x0 + ((x1 - x0) * sub) / cl_runes);
			m->found = 1;
		}
		m->pen_x += c_adv26;
	}
}

int
hb_x_at_charoffset_dir(Font *f, const Rune *r, int nr, int char_idx, int base_rtl)
{
	MeasCtx m;
	if(nr <= 0)
		return 0;
	if(char_idx <= 0)
		return base_rtl ? hb_runeswidth_dir(f, r, nr, base_rtl) : 0;
	if(char_idx >= nr)
		return base_rtl ? 0 : hb_runeswidth_dir(f, r, nr, base_rtl);
	memset(&m, 0, sizeof(m));
	m.target_char = char_idx;
	shape_runs_dir(f, r, nr, base_rtl, x_at_char_cb, &m);
	return m.found ? m.out_x : (base_rtl ? 0 : ((m.pen_x + 32) >> 6));
}

int
hb_x_at_charoffset(Font *f, const Rune *r, int nr, int char_idx)
{
	return hb_x_at_charoffset_dir(f, r, nr, char_idx, 0);
}

static void
char_at_x_cb(void *aux, HbFace *hf, int run_start, int run_len,
             hb_direction_t dir,
             hb_glyph_info_t *info, hb_glyph_position_t *pos, uint ng)
{
	MeasCtx *m = aux;
	uint i, j;
	USED(hf);

	for(i = 0; i < ng; i = j) {
		int c_start = run_start + (int)info[i].cluster;
		int c_adv26 = 0;
		int c_end, x0, x1;

		for(j = i; j < ng && info[j].cluster == info[i].cluster; j++)
			c_adv26 += pos[j].x_advance;

		if(dir == HB_DIRECTION_RTL) {
			c_end = (i > 0) ? (run_start + (int)info[i - 1].cluster)
			                : (run_start + run_len);
		} else {
			c_end = (j < ng) ? (run_start + (int)info[j].cluster)
			                 : (run_start + run_len);
		}
		x0 = (m->pen_x + 32) >> 6;
		x1 = (m->pen_x + c_adv26 + 32) >> 6;

		if(!m->found && x1 > m->target_x) {
			int cl_runes = c_end - c_start;
			int c_adv = x1 - x0;
			int dx = (dir == HB_DIRECTION_RTL) ? (x1 - 1 - m->target_x)
			                                   : (m->target_x - x0);
			if(dx < 0)
				dx = 0;
			if(cl_runes > 1 && c_adv > 0) {
				int sub = (dx * cl_runes) / c_adv;
				if(sub >= cl_runes)
					sub = cl_runes - 1;
				m->out_char = c_start + sub;
			} else {
				m->out_char = c_start;
			}
			m->found = 1;
		}
		m->pen_x += c_adv26;
	}
}

int
hb_charoffset_at_x_dir(Font *f, const Rune *r, int nr, int target_x, int base_rtl)
{
	MeasCtx m;
	if(nr <= 0)
		return 0;
	if(target_x <= 0)
		return base_rtl ? nr : 0;
	memset(&m, 0, sizeof(m));
	m.target_x = target_x;
	m.out_char = base_rtl ? 0 : nr;
	shape_runs_dir(f, r, nr, base_rtl, char_at_x_cb, &m);
	return m.out_char;
}

int
hb_charoffset_at_x(Font *f, const Rune *r, int nr, int target_x)
{
	return hb_charoffset_at_x_dir(f, r, nr, target_x, 0);
}

static void
fit_cb(void *aux, HbFace *hf, int run_start, int run_len,
       hb_direction_t dir,
       hb_glyph_info_t *info, hb_glyph_position_t *pos, uint ng)
{
	MeasCtx *m = aux;
	USED(hf);

	if(m->found || ng == 0)
		return;

	if(dir == HB_DIRECTION_RTL) {
		int i, j;
		for(i = (int)ng - 1; i >= 0; i = j) {
			int c_adv26 = 0;
			int c_end, x1;

			for(j = i; j >= 0 && info[j].cluster == info[i].cluster; j--)
				c_adv26 += pos[j].x_advance;

			c_end = (j >= 0) ? (run_start + (int)info[j].cluster)
			                 : (run_start + run_len);
			x1 = (m->pen_x + c_adv26 + 32) >> 6;
			if(x1 > m->target_x) {
				m->found = 1;
				return;
			}
			m->pen_x += c_adv26;
			m->out_char = c_end;
		}
	} else {
		uint i, j;
		for(i = 0; i < ng; i = j) {
			int c_adv26 = 0;
			int c_end, x1;

			for(j = i; j < ng && info[j].cluster == info[i].cluster; j++)
				c_adv26 += pos[j].x_advance;

			c_end = (j < ng) ? (run_start + (int)info[j].cluster)
			                 : (run_start + run_len);
			x1 = (m->pen_x + c_adv26 + 32) >> 6;
			if(x1 > m->target_x) {
				m->found = 1;
				return;
			}
			m->pen_x += c_adv26;
			m->out_char = c_end;
		}
	}
}

static int
hb_fitrunes_once(Font *f, const Rune *r, int nr, int maxw)
{
	MeasCtx m;
	if(maxw <= 0 || nr <= 0)
		return 0;
	memset(&m, 0, sizeof(m));
	m.target_x = maxw;
	m.out_char = 0;
	shape_runs_dir(f, r, nr, 0, fit_cb, &m);
	return m.out_char;
}

int
hb_fitrunes(Font *f, const Rune *r, int nr, int maxw)
{
	int n;

	n = hb_fitrunes_once(f, r, nr, maxw);
	while(n > 0 && hb_runeswidth(f, r, n) > maxw) {
		int next = hb_fitrunes_once(f, r, n, maxw);
		n = (next < n) ? next : (n - 1);
	}
	return n;
}

/* --- UTF-8 wrappers for libframe --- */
static Rune*
utf8_to_runes(const char *s, Rune *stackbuf, int stackcap, int *out_nr)
{
	int nr = utflen((char *)s);
	Rune *rbuf;
	const char *p;
	int i;

	*out_nr = nr;
	if(nr <= 0)
		return nil;

	rbuf = (nr <= stackcap) ? stackbuf : malloc(nr * sizeof(Rune));
	if(rbuf == nil) {
		*out_nr = 0;
		return nil;
	}
	for(p = s, i = 0; i < nr; i++)
		p += chartorune(&rbuf[i], (char *)p);
	return rbuf;
}

void
fontdrawclip_dir(Image *dst, Point pt, Image *src, Point sp,
                 Font *f, const char *s, int clip_x0, int clip_x1, int base_rtl)
{
	Rune stack[256], *rbuf;
	DrawCtx ctx;
	int xidx, pxsize, aa, nr;

	if(s == nil || s[0] == '\0' || clip_x0 >= clip_x1)
		return;
	xidx = fontpipe_lookup(f->name, &pxsize, &aa);
	if(xidx < 0)
		return;

	rbuf = utf8_to_runes(s, stack, nelem(stack), &nr);
	if(rbuf == nil)
		return;

	memset(&ctx, 0, sizeof(ctx));
	ctx.dst     = dst;
	ctx.src     = src;
	ctx.sp      = sp;
	ctx.f       = f;
	ctx.origin  = pt;
	ctx.aa      = aa;
	ctx.op      = SoverD;
	ctx.clip_en = 1;
	ctx.clip_x0 = clip_x0;
	ctx.clip_x1 = clip_x1;

	shape_runs_dir(f, rbuf, nr, base_rtl, draw_cb, &ctx);
	if(rbuf != stack)
		free(rbuf);
}

void
fontdrawclip(Image *dst, Point pt, Image *src, Point sp,
             Font *f, const char *s, int clip_x0, int clip_x1)
{
	fontdrawclip_dir(dst, pt, src, sp, f, s, clip_x0, clip_x1, 0);
}

int
fontxofchar_dir(Font *f, const char *s, int target_rune, int base_rtl)
{
	Rune stack[256], *rbuf;
	int nr, x;

	if(s == nil || s[0] == '\0')
		return 0;
	if(!hb_font_supported(f)) {
		int tot = stringwidth(f, (char *)s);
		int w = (target_rune <= 0) ? 0 : stringnwidth(f, (char *)s, target_rune);
		return base_rtl ? (tot - w) : w;
	}

	rbuf = utf8_to_runes(s, stack, nelem(stack), &nr);
	if(rbuf == nil)
		return 0;
	x = hb_x_at_charoffset_dir(f, rbuf, nr, target_rune, base_rtl);
	if(rbuf != stack)
		free(rbuf);
	return x;
}

int
fontxofchar(Font *f, const char *s, int target_rune)
{
	return fontxofchar_dir(f, s, target_rune, 0);
}

int
fontcharofx_dir(Font *f, const char *s, int xtarget, int base_rtl)
{
	Rune stack[256], *rbuf;
	int nr, idx;

	if(s == nil || s[0] == '\0')
		return 0;
	if(!hb_font_supported(f)) {
		const char *p = s;
		Rune r;
		int x = 0;
		int target = base_rtl ? (stringwidth(f, (char *)s) - xtarget) : xtarget;
		if(target <= 0)
			return 0;
		idx = 0;
		while(*p) {
			int l = chartorune(&r, p);
			x += stringnwidth(f, (char *)p, 1);
			if(x > target)
				break;
			p += l;
			idx++;
		}
		return idx;
	}

	rbuf = utf8_to_runes(s, stack, nelem(stack), &nr);
	if(rbuf == nil)
		return 0;
	idx = hb_charoffset_at_x_dir(f, rbuf, nr, xtarget, base_rtl);
	if(rbuf != stack)
		free(rbuf);
	return idx;
}

int
fontcharofx(Font *f, const char *s, int xtarget)
{
	return fontcharofx_dir(f, s, xtarget, 0);
}

int
fontfitrunes(Font *f, const char *s, int maxw)
{
	Rune stack[256], *rbuf;
	int nr, n;

	if(maxw <= 0 || s == nil || s[0] == '\0')
		return 0;
	if(!hb_font_supported(f)) {
		const char *p = s;
		Rune r;
		int x = 0;
		n = 0;
		while(*p) {
			int l = chartorune(&r, p);
			int w = stringnwidth(f, p, 1);
			if(x + w > maxw)
				break;
			x += w;
			p += l;
			n++;
		}
		return n;
	}

	rbuf = utf8_to_runes(s, stack, nelem(stack), &nr);
	if(rbuf == nil)
		return 0;
	n = hb_fitrunes(f, rbuf, nr, maxw);
	if(rbuf != stack)
		free(rbuf);
	return n;
}

#endif
