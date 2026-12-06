/*
 * Embedded fontsrv: replaces fork/exec of fontsrv with in-process
 * FreeType/fontconfig font rendering.
 *
 * Provides _fontpipe() that generates font data via a pipe,
 * using fontsrv's x11.c rendering engine linked directly.
 */

#include <u.h>

#include <fontconfig/fontconfig.h>

#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <memdraw.h>
#include "../fontsrv/a.h"

/* These are declared extern in a.h but defined in fontsrv/main.c
 * which we don't compile. Define them here. */
XFont *xfont;
int nxfont;

static int fontsrv_ready;
static QLock fontsrv_lk;

int fontcmp(const void*, const void*);

static void
fontsrv_init(void)
{
	qlock(&fontsrv_lk);
	if(!fontsrv_ready){
		loadfonts();
		qsort(xfont, nxfont, sizeof xfont[0], fontcmp);
		fontsrv_ready = 1;
	}
	qunlock(&fontsrv_lk);
}

int
fontcmp(const void *va, const void *vb)
{
	XFont *a, *b;

	a = (XFont*)va;
	b = (XFont*)vb;
	return strcmp(a->name, b->name);
}

static int
findxfont(char *name)
{
	int i;

	for(i=0; i<nxfont; i++)
		if(strcmp(xfont[i].name, name) == 0)
			return i;
	return -1;
}

/*
 * Ask fontconfig for the installed monospace font that best matches
 * the missing font name.  Returns the name of an installed font
 * (points into xfont, do not free), or nil.
 */
static char*
matchmono(char *missing)
{
	FcPattern *pat, *match;
	FcResult res;
	FcChar8 *ps;
	char *name;
	int i;

	name = nil;
	pat = FcPatternCreate();
	if(pat == nil)
		return nil;
	if(missing != nil && missing[0] != '\0')
		FcPatternAddString(pat, FC_FAMILY, (FcChar8*)missing);
	FcPatternAddString(pat, FC_FAMILY, (FcChar8*)"monospace");
	FcPatternAddInteger(pat, FC_SPACING, FC_MONO);
	FcConfigSubstitute(0, pat, FcMatchPattern);
	FcDefaultSubstitute(pat);
	match = FcFontMatch(0, pat, &res);
	FcPatternDestroy(pat);
	if(match != nil){
		if(FcPatternGetString(match, FC_POSTSCRIPT_NAME, 0, &ps) == FcResultMatch){
			i = findxfont((char*)ps);
			if(i >= 0)
				name = xfont[i].name;
		}
		FcPatternDestroy(match);
	}
	if(name == nil){
		for(i=0; i<nxfont; i++)
			if(cistrstr(xfont[i].name, "mono") != nil){
				name = xfont[i].name;
				break;
			}
	}
	return name;
}

void
fontsrv_listfonts(void)
{
	int i;

	fontsrv_init();
	for(i=0; i<nxfont; i++)
		print("%s\n", xfont[i].name);
}

/*
 * Resolve a font path before the display is opened.  A path naming
 * an existing file (a Plan 9 bitmap font) is returned unchanged.
 * Otherwise the Name/Size/font form is checked against the installed
 * fonts.  If Name is not installed: a font the user asked for
 * (command line or $font) is a fatal error with an explanation;
 * for the built-in default, the closest installed monospace font
 * is substituted with a warning.  Returns the path to use.
 */
char*
fontsrv_resolvefont(char *path, int userspecified)
{
	char *p, *q, *buf, *slash, *sub, *new;

	if(access(path, AEXIST) == 0)	/* a font file on disk */
		return path;

	p = path;
	if(strncmp(p, "/mnt/font/", 10) == 0)
		p += 10;
	q = p;	/* skip scale prefix NN* */
	while('0' <= *q && *q <= '9')
		q++;
	if(q > p && *q == '*')
		p = q+1;

	buf = strdup(p);
	if(buf == nil)
		sysfatal("out of memory");
	slash = strchr(buf, '/');
	if(slash == nil){
		if(!userspecified){
			free(buf);
			return path;
		}
		fprint(2, "acme: bad font '%s': not a font file, and not of the form Name/Size/font\n", path);
		fprint(2, "	example: -f 'DejaVuSansMono/13a/font' (Size in pixels; trailing 'a' = antialiased)\n");
		fprint(2, "	run 'acme --fonts' to list installed font names, 'acme --help' for details\n");
		threadexitsall("font");
	}
	*slash = '\0';

	fontsrv_init();
	if(findxfont(buf) >= 0){
		free(buf);
		return path;
	}

	sub = matchmono(buf);
	if(sub == nil){
		fprint(2, "acme: font '%s' is not installed and fontconfig found no monospace substitute\n", buf);
		threadexitsall("font");
	}

	if(userspecified){
		fprint(2, "acme: font '%s' is not installed (fontconfig has no font by that name)\n", buf);
		fprint(2, "	run 'acme --fonts' to list installed font names\n");
		fprint(2, "	closest installed monospace font: try -f '%s/%s'\n", sub, slash+1);
		if(strcmp(buf, "DejaVuSansMono") == 0)
			fprint(2, "	on Fedora, 'sudo dnf install dejavu-sans-mono-fonts' installs it\n");
		fprint(2, "	fonts are set with -f, -F or $font; run 'acme --help' for details\n");
		threadexitsall("font");
	}

	new = smprint("%.*s%s/%s", (int)(p-path), path, sub, slash+1);
	if(new == nil)
		sysfatal("out of memory");
	fprint(2, "acme: default font %s is not installed; using %s instead\n", buf, sub);
	if(strcmp(buf, "DejaVuSansMono") == 0)
		fprint(2, "	(on Fedora, 'sudo dnf install dejavu-sans-mono-fonts' restores it;\n"
			"	or choose a font with -f or $font — run 'acme --help' for details)\n");
	else
		fprint(2, "	(install it, or choose a font with -f or $font — run 'acme --help' for details)\n");
	free(buf);
	return new;
}

void*
emalloc9p(ulong n)
{
	void *p;

	p = malloc(n);
	if(p == nil)
		sysfatal("emalloc9p: out of memory");
	memset(p, 0, n);
	return p;
}

static void
packinfo(Fontchar *fc, uchar *p, int n)
{
	int j;

	for(j=0; j<=n; j++){
		p[0] = fc->x;
		p[1] = fc->x>>8;
		p[2] = fc->top;
		p[3] = fc->bottom;
		p[4] = fc->left;
		p[5] = fc->width;
		fc++;
		p += 6;
	}
}

typedef struct Fontarg Fontarg;
struct Fontarg
{
	int	fd;		/* write end of pipe */
	int	fontidx;
	int	size;
	int	antialias;
	int	issubfont;	/* 0 = font header, 1 = subfont bitmap */
	int	range;		/* subfont range index */
};

static int g_fbs[512];
static int g_nfbs = -1;

static int
hasrange(XFont *f, int r)
{
	int i;

	for(i = 0; i < f->nfile; i++)
		if(f->file[i] == r)
			return 1;
	return 0;
}

static int
findxfont_fuzzy(const char *fcname)
{
	int i, j, k;
	char clean[256];

	i = findxfont((char*)fcname);
	if(i >= 0)
		return i;

	j = 0;
	for(k = 0; fcname[k] && j < (int)sizeof(clean)-1; k++){
		if(fcname[k] != ' ' && fcname[k] != '-')
			clean[j++] = fcname[k];
	}
	clean[j] = '\0';

	i = findxfont(clean);
	if(i >= 0)
		return i;

	for(i = 0; i < nxfont; i++){
		if(cistrstr(xfont[i].name, clean) != nil)
			return i;
	}
	return -1;
}

static int
matchchar_idx(uint rune)
{
	FcPattern *pat, *match;
	FcCharSet *cs;
	FcResult res;
	FcChar8 *ps, *fam;
	int i;

	i = -1;
	pat = FcPatternCreate();
	if(pat == nil)
		return -1;
	cs = FcCharSetCreate();
	if(cs == nil){
		FcPatternDestroy(pat);
		return -1;
	}
	FcCharSetAddChar(cs, (FcChar32)rune);
	FcPatternAddCharSet(pat, FC_CHARSET, cs);
	FcPatternAddBool(pat, FC_SCALABLE, FcTrue);
	FcConfigSubstitute(0, pat, FcMatchPattern);
	FcDefaultSubstitute(pat);
	match = FcFontMatch(0, pat, &res);
	FcCharSetDestroy(cs);
	FcPatternDestroy(pat);
	if(match != nil){
		if(FcPatternGetString(match, FC_POSTSCRIPT_NAME, 0, &ps) == FcResultMatch)
			i = findxfont_fuzzy((char*)ps);
		if(i < 0 && FcPatternGetString(match, FC_FAMILY, 0, &fam) == FcResultMatch)
			i = findxfont_fuzzy((char*)fam);
		FcPatternDestroy(match);
	}
	return i;
}

static void
addfb(int idx)
{
	int i;
	char *n;

	if(idx < 0 || idx >= nxfont || g_nfbs >= (int)nelem(g_fbs))
		return;
	n = xfont[idx].name;
	if(strchr(n, ' ') != nil || strchr(n, '\t') != nil || strchr(n, '/') != nil)
		return;
	if(cistrstr(n, "ColorEmoji") != nil)
		return;
	for(i = 0; i < g_nfbs; i++)
		if(g_fbs[i] == idx)
			return;
	g_fbs[g_nfbs++] = idx;
}

static int
isfbname(char *name)
{
	return cistrstr(name, "DejaVuSans") != nil ||
		cistrstr(name, "NotoSans") != nil ||
		cistrstr(name, "Gentium") != nil ||
		cistrstr(name, "Doulos") != nil ||
		cistrstr(name, "Charis") != nil ||
		cistrstr(name, "LiberationSans") != nil ||
		cistrstr(name, "FreeSans") != nil ||
		cistrstr(name, "CJK") != nil ||
		cistrstr(name, "SourceHan") != nil ||
		cistrstr(name, "Symbol") != nil ||
		cistrstr(name, "Unifont") != nil ||
		cistrstr(name, "WenQuanYi") != nil ||
		cistrstr(name, "WQY") != nil ||
		cistrstr(name, "IPAG") != nil ||
		cistrstr(name, "DroidSansFallback") != nil ||
		cistrstr(name, "UMing") != nil ||
		cistrstr(name, "UKai") != nil;
}

static int
isstyled(char *name)
{
	return cistrstr(name, "Bold") != nil ||
		cistrstr(name, "Italic") != nil ||
		cistrstr(name, "Oblique") != nil ||
		cistrstr(name, "Light") != nil ||
		cistrstr(name, "Thin") != nil ||
		cistrstr(name, "Black") != nil;
}

static void
initfallbacks(void)
{
	int i, j;
	static const uint probes[] = {
		0x00C0, 0x0255, 0x0288, 0x0361, 0x0391, 0x0410, 0x05D0, 0x0627,
		0x0905, 0x0E01, 0x2014, 0x2190, 0x2200, 0x25A0, 0x2605, 0x2713,
		0x3042, 0x4E2D, 0xAC00, 0x1F600
	};

	qlock(&fontsrv_lk);
	if(g_nfbs < 0){
		g_nfbs = 0;
		for(i = 0; i < (int)(sizeof(probes)/sizeof(probes[0])); i++)
			addfb(matchchar_idx(probes[i]));
		for(j = 0; j < nxfont; j++)
			if(!isstyled(xfont[j].name) && (
			   strcmp(xfont[j].name, "NotoSans-Regular") == 0 ||
			   strcmp(xfont[j].name, "NotoSerif-Regular") == 0 ||
			   cistrstr(xfont[j].name, "DejaVuSans") != nil ||
			   cistrstr(xfont[j].name, "Gentium") != nil ||
			   cistrstr(xfont[j].name, "Doulos") != nil ||
			   cistrstr(xfont[j].name, "Charis") != nil ||
			   cistrstr(xfont[j].name, "LiberationSans") != nil ||
			   cistrstr(xfont[j].name, "FreeSans") != nil))
				addfb(j);
		for(j = 0; j < nxfont; j++)
			if(isfbname(xfont[j].name) && !isstyled(xfont[j].name))
				addfb(j);
		for(j = 0; j < nxfont; j++)
			if(isfbname(xfont[j].name))
				addfb(j);
	}
	qunlock(&fontsrv_lk);
}

static void
writefontfile(Fontarg *a)
{
	XFont *f, *fb;
	int height, ascent, i, j, r, maxr, added;
	uchar *covered;
	Fmt fmt;
	char *s, *dbg;
	int debug;

	dbg = getenv("ACME_FONT_DEBUG");
	debug = (dbg != nil && dbg[0] != '\0');
	free(dbg);

	initfallbacks();

	f = &xfont[a->fontidx];
	qlock(&fontsrv_lk);
	load(f);
	qunlock(&fontsrv_lk);

	if(f->unit == 0 && f->loadheight == nil){
		fprint(a->fd, "font missing\n");
		return;
	}

	height = 0;
	ascent = 0;
	if(f->unit > 0){
		height = f->height * a->size/f->unit + 0.99999999;
		ascent = height - (int)(-f->originy * a->size/f->unit + 0.99999999);
	}
	if(f->loadheight != nil)
		f->loadheight(f, a->size, &height, &ascent);

	maxr = (0x110000 / SubfontSize) + 1;
	covered = malloc(maxr);
	if(covered != nil)
		memset(covered, 0, maxr);

	fmtstrinit(&fmt);
	fmtprint(&fmt, "%11d %11d\n", height, ascent);
	for(i = 0; i < f->nfile; i++){
		r = f->file[i];
		if(covered != nil && r >= 0 && r < maxr)
			covered[r] = 1;
		fmtprint(&fmt, "0x%06x 0x%06x x%06x.bit\n",
			r*SubfontSize,
			((r+1)*SubfontSize) - 1,
			r*SubfontSize);
	}

	if(covered != nil){
		for(j = 0; j < g_nfbs; j++){
			if(g_fbs[j] == a->fontidx)
				continue;
			fb = &xfont[g_fbs[j]];
			qlock(&fontsrv_lk);
			load(fb);
			qunlock(&fontsrv_lk);
			added = 0;
			for(i = 0; i < fb->nfile; i++){
				r = fb->file[i];
				if(r < 0 || r >= maxr || covered[r])
					continue;
				covered[r] = 1;
				added++;
				fmtprint(&fmt, "0x%06x 0x%06x %s/%d%s/x%06x.bit\n",
					r*SubfontSize,
					((r+1)*SubfontSize) - 1,
					fb->name, a->size, a->antialias ? "a" : "",
					r*SubfontSize);
			}
			if(debug && added > 0)
				fprint(2, "fontpipe: fallback %s added %d subfont ranges\n", fb->name, added);
		}
		free(covered);
	}

	s = fmtstrflush(&fmt);
	write(a->fd, s, strlen(s));
	free(s);
}

static int
glyphmissing(Memsubfont *sf, int i)
{
	Fontchar *fc;

	fc = &sf->info[i];
	return fc->width == 0 && sf->info[i+1].x == fc->x;
}

static int
runefillable(uint r)
{
	if(r < 0x20)
		return 0;
	if(r >= 0x7F && r <= 0x9F)
		return 0;
	if(r >= 0xD800 && r <= 0xDFFF)
		return 0;
	return 1;
}

static void
mergefallbacks(Fontarg *a, Memsubfont *sf, int debug)
{
	Memsubfont **src, *loaded[16], *fb_sf, *s;
	Memimage *out;
	Fontchar *outinfo, *fc;
	XFont *fb;
	int i, j, lo, hi, nmissing, nloaded, used, filled;
	int totalw, height, curx, gw, dy, sr_y0, sr_y1, dt, db, bsize;

	lo = a->range * SubfontSize;
	hi = ((a->range + 1) * SubfontSize) - 1;

	nmissing = 0;
	for(i = 0; i < sf->n; i++){
		if(runefillable(lo + i) && glyphmissing(sf, i))
			nmissing++;
	}
	if(nmissing == 0)
		return;

	initfallbacks();

	src = malloc(sf->n * sizeof(Memsubfont*));
	if(src == nil)
		return;
	for(i = 0; i < sf->n; i++)
		src[i] = sf;

	nloaded = 0;
	filled = 0;
	for(j = 0; j < g_nfbs && nmissing > 0 && nloaded < (int)nelem(loaded); j++){
		if(g_fbs[j] == a->fontidx)
			continue;
		fb = &xfont[g_fbs[j]];
		qlock(&fontsrv_lk);
		load(fb);
		if(!hasrange(fb, a->range)){
			qunlock(&fontsrv_lk);
			continue;
		}
		fb_sf = mksubfont(fb, fb->name, lo, hi, a->size, a->antialias);
		qunlock(&fontsrv_lk);

		if(fb_sf == nil)
			continue;
		if(fb_sf->n != sf->n || fb_sf->bits->chan != sf->bits->chan){
			freememimage(fb_sf->bits);
			free(fb_sf->info);
			free(fb_sf);
			continue;
		}

		used = 0;
		for(i = 0; i < sf->n; i++){
			if(src[i] == sf && runefillable(lo + i) && glyphmissing(sf, i) && !glyphmissing(fb_sf, i)){
				src[i] = fb_sf;
				used = 1;
				filled++;
				nmissing--;
			}
		}
		if(used)
			loaded[nloaded++] = fb_sf;
		else{
			freememimage(fb_sf->bits);
			free(fb_sf->info);
			free(fb_sf);
		}
	}

	if(nloaded > 0){
		totalw = 0;
		for(i = 0; i < sf->n; i++)
			totalw += src[i]->info[i+1].x - src[i]->info[i].x;
		if(totalw < 1)
			totalw = 1;
		if(a->antialias)
			totalw += -totalw & 3;
		else
			totalw += -totalw & 31;
		height = sf->height;

		out = allocmemimage(Rect(0, 0, totalw, height), sf->bits->chan);
		outinfo = malloc((sf->n + 1) * sizeof(Fontchar));
		if(out != nil && outinfo != nil){
			bsize = bytesperline(out->r, chantodepth(out->chan)) * Dy(out->r);
			memset(byteaddr(out, out->r.min), 0, bsize);

			curx = 0;
			for(i = 0; i < sf->n; i++){
				s = src[i];
				fc = &s->info[i];
				gw = s->info[i+1].x - fc->x;
				outinfo[i].x = curx;
				outinfo[i].left = fc->left;
				outinfo[i].width = fc->width;
				if(gw > 0 && fc->bottom > fc->top){
					dy = (s == sf) ? 0 : (sf->ascent - s->ascent);
					sr_y0 = fc->top;
					sr_y1 = fc->bottom;
					dt = sr_y0 + dy;
					db = sr_y1 + dy;
					if(dt < 0){
						sr_y0 += -dt;
						dt = 0;
					}
					if(db > height){
						sr_y1 -= (db - height);
						db = height;
					}
					if(db > dt && sr_y1 > sr_y0){
						memimagedraw(out, Rect(curx, dt, curx + gw, db),
							s->bits, Pt(s->bits->r.min.x + fc->x, s->bits->r.min.y + sr_y0),
							nil, ZP, S);
						outinfo[i].top = dt;
						outinfo[i].bottom = db;
					}else{
						outinfo[i].top = 0;
						outinfo[i].bottom = 0;
					}
				}else{
					outinfo[i].top = 0;
					outinfo[i].bottom = 0;
				}
				curx += gw;
			}
			outinfo[sf->n].x = curx;
			outinfo[sf->n].top = 0;
			outinfo[sf->n].bottom = 0;
			outinfo[sf->n].left = 0;
			outinfo[sf->n].width = 0;

			freememimage(sf->bits);
			free(sf->info);
			sf->bits = out;
			sf->info = outinfo;

			if(debug)
				fprint(2, "fontpipe: range 0x%06x filled %d missing glyphs from %d fallback font(s)\n",
					lo, filled, nloaded);
		}else{
			if(out != nil)
				freememimage(out);
			free(outinfo);
		}
	}

	for(i = 0; i < nloaded; i++){
		freememimage(loaded[i]->bits);
		free(loaded[i]->info);
		free(loaded[i]);
	}
	free(src);
}

static void
writesubfontfile(Fontarg *a)
{
	XFont *f;
	Memsubfont *sf;
	Memimage *m;
	int size, debug;
	uchar *info;
	char hdr[5*12+1], shdr[3*12+1], *dbg;

	dbg = getenv("ACME_FONT_DEBUG");
	debug = (dbg != nil && dbg[0] != '\0');
	free(dbg);

	f = &xfont[a->fontidx];
	qlock(&fontsrv_lk);
	load(f);
	sf = mksubfont(f, f->name, a->range*SubfontSize,
		((a->range+1)*SubfontSize)-1, a->size, a->antialias);
	qunlock(&fontsrv_lk);

	if(sf == nil)
		return;

	mergefallbacks(a, sf, debug);

	m = sf->bits;

	/* write image header */
	snprint(hdr, sizeof hdr, "%11s %11d %11d %11d %11d ",
		a->antialias ? "k8" : "k1",
		m->r.min.x, m->r.min.y, m->r.max.x, m->r.max.y);
	write(a->fd, hdr, 5*12);

	/* write raw pixel data */
	size = bytesperline(m->r, chantodepth(m->chan)) * Dy(m->r);
	write(a->fd, byteaddr(m, m->r.min), size);

	/* write subfont info */
	snprint(shdr, sizeof shdr, "%11d %11d %11d ", sf->n, sf->height, sf->ascent);
	write(a->fd, shdr, 3*12);

	info = malloc(6*(sf->n+1));
	if(info != nil){
		packinfo(sf->info, info, sf->n);
		write(a->fd, info, 6*(sf->n+1));
		free(info);
	}
	freememimage(sf->bits);
	free(sf->info);
	free(sf);
}

static void
fontproc(void *v)
{
	Fontarg *a;

	a = v;
	if(a->issubfont)
		writesubfontfile(a);
	else
		writefontfile(a);
	close(a->fd);
	free(a);
}

#ifdef HAVE_HARFBUZZ
/*
 * Resolve a Font->name ("Brill-Roman/12a/font") to its xfont index,
 * pixel size, and antialias flag. Returns -1 for bitmap/non-FT fonts.
 */
int
fontpipe_lookup(const char *fontname, int *pxsize, int *antialias)
{
	char name[256], *p, *q;
	int i, sz;
	int scale = 1;

	if(fontname == nil)
		return -1;
	/* Strip optional /mnt/font/ prefix */
	if(strncmp(fontname, "/mnt/font/", 10) == 0)
		fontname += 10;
	q = (char*)fontname;
	while('0' <= *q && *q <= '9')
		q++;
	if(q > fontname && *q == '*'){
		scale = atoi(fontname);
		if(scale < 1)
			scale = 1;
		fontname = q + 1;
	}
	p = strchr(fontname, '/');
	if(p == nil || (size_t)(p - fontname) >= sizeof(name))
		return -1;
	memmove(name, fontname, p - fontname);
	name[p - fontname] = '\0';

	sz = strtol(p + 1, &q, 10);
	if(sz <= 0)
		return -1;
	*pxsize = sz;
	*antialias = (*q == 'a');

	for(i = 0; i < nxfont; i++)
		if(strcmp(xfont[i].name, name) == 0)
			return i;
	return -1;
}

const char*
fontpipe_filepath(int xidx, int *face_index)
{
	if(xidx < 0 || xidx >= nxfont)
		return nil;
	if(face_index)
		*face_index = xfont[xidx].index; /* 0 if single-face font */
	return xfont[xidx].fontfile;
}

int
fontpipe_fallbacks(int *out, int maxout)
{
	if(g_nfbs <= 0)
		return 0;
	int n = g_nfbs < maxout ? g_nfbs : maxout;
	memmove(out, g_fbs, n * sizeof(int));
	return n;
}
#endif

/*
 * Parse a font path like "DejaVuSans/13a/font" or "DejaVuSans/13a/x000000.bit"
 * Returns -1 on error, fills in Fontarg fields.
 */
static int
parsefontpath(char *name, Fontarg *a)
{
	char *buf, *fontname, *sizep, *filep, *p;
	int size, antialias;

	buf = strdup(name);
	if(buf == nil)
		return -1;

	/* split into fontname/size/file */
	fontname = buf;
	sizep = strchr(fontname, '/');
	if(sizep == nil){
		werrstr("bad font path '%s': expected Name/Size/font, e.g. DejaVuSansMono/13a/font", name);
		free(buf);
		return -1;
	}
	*sizep++ = '\0';

	filep = strchr(sizep, '/');
	if(filep == nil){
		werrstr("bad font path '%s': expected Name/Size/font, e.g. DejaVuSansMono/13a/font", name);
		free(buf);
		return -1;
	}
	*filep++ = '\0';

	/* parse size and antialias flag */
	size = strtol(sizep, &p, 10);
	if(size <= 0){
		werrstr("bad size '%s' in font path '%s': expected pixels, e.g. 13 or 13a (antialiased)", sizep, name);
		free(buf);
		return -1;
	}
	antialias = 0;
	if(*p == 'a'){
		antialias = 1;
		p++;
	}
	if(*p != '\0'){
		werrstr("bad size '%s' in font path '%s': expected pixels, e.g. 13 or 13a (antialiased)", sizep, name);
		free(buf);
		return -1;
	}

	/* find font by name */
	a->fontidx = findxfont(fontname);
	if(a->fontidx < 0){
		p = matchmono(fontname);
		if(p != nil)
			werrstr("font '%s' is not installed; closest monospace font is '%s' ('acme --fonts' lists all)", fontname, p);
		else
			werrstr("font '%s' is not installed ('acme --fonts' lists installed fonts)", fontname);
		free(buf);
		return -1;
	}

	a->size = size;
	a->antialias = antialias;

	if(strcmp(filep, "font") == 0){
		a->issubfont = 0;
		a->range = 0;
	}else if(filep[0] == 'x' && strlen(filep) > 7 && strcmp(filep+7, ".bit") == 0){
		a->range = strtoul(filep+1, &p, 16);
		if(p != filep+7 || a->range % SubfontSize != 0){
			werrstr("bad subfont file '%s' in font path '%s'", filep, name);
			free(buf);
			return -1;
		}
		a->range /= SubfontSize;
		a->issubfont = 1;
	}else{
		werrstr("bad font path '%s': last element must be 'font', e.g. DejaVuSansMono/13a/font", name);
		free(buf);
		return -1;
	}

	free(buf);
	return 0;
}

int
_fontpipe(char *name)
{
	int p[2];
	Fontarg *a;
	char *orig, *dbg;
	int debug;

	orig = name;
	dbg = getenv("ACME_FONT_DEBUG");
	debug = (dbg != nil && dbg[0] != '\0');
	free(dbg);

	/* strip /mnt/font/ prefix if present (backward compat) */
	if(strncmp(name, "/mnt/font/", 10) == 0)
		name += 10;

	/* If libdraw prepended PrimaryFont/Size/ to FallbackFont/Size/xXXXXXX.bit, strip PrimaryFont/Size/ */
	{
		char *s1 = strchr(name, '/');
		char *s2 = s1 ? strchr(s1 + 1, '/') : nil;
		char *s3 = s2 ? strchr(s2 + 1, '/') : nil;
		char *s4 = s3 ? strchr(s3 + 1, '/') : nil;
		if(s4 != nil)
			name = s2 + 1;
	}

	if(debug)
		fprint(2, "fontpipe: open '%s' -> '%s'\n", orig, name);

	if(!fontsrv_ready)
		fontsrv_init();

	a = malloc(sizeof(Fontarg));
	if(a == nil)
		return -1;

	if(parsefontpath(name, a) < 0){
		if(debug)
			fprint(2, "fontpipe: parsefontpath failed for '%s': %r\n", name);
		free(a);
		return -1;
	}

	if(pipe(p) < 0){
		free(a);
		return -1;
	}

	a->fd = p[1];
	proccreate(fontproc, a, 256*1024);
	return p[0];
}
