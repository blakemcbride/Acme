#ifndef HBSHAPE_H
#define HBSHAPE_H

#ifdef HAVE_HARFBUZZ
int   hb_font_supported(Font *f);
Point hb_drawrunes(Image *dst, Point pt, Image *src, Point sp,
                   Font *f, const Rune *r, int nr,
                   Image *bg, Point bgp, Drawop op);
int   hb_runeswidth(Font *f, const Rune *r, int nr);
int   hb_charoffset_at_x(Font *f, const Rune *r, int nr, int target_x);
int   hb_x_at_charoffset(Font *f, const Rune *r, int nr, int char_idx);
void  hb_flush_atlas(void);
extern int hb_fitrunes(Font *f, const Rune *r, int nr, int maxw);
extern int fontxofchar(Font *f, const char *s, int target_rune);
extern int fontcharofx(Font *f, const char *s, int xtarget);
extern int fontfitrunes(Font *f, const char *s, int maxw);
extern void fontdrawclip(Image *dst, Point pt, Image *src, Point sp,
                         Font *f, const char *s, int clip_x0, int clip_x1);
#endif

#endif
