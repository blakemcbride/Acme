#ifndef HBSHAPE_H
#define HBSHAPE_H

#ifdef HAVE_HARFBUZZ
int   hb_font_supported(Font *f);
Point hb_drawrunes(Image *dst, Point pt, Image *src, Point sp,
                   Font *f, const Rune *r, int nr,
                   Image *bg, Point bgp, Drawop op);
Point hb_drawrunes_dir(Image *dst, Point pt, Image *src, Point sp,
                       Font *f, const Rune *r, int nr,
                       Image *bg, Point bgp, Drawop op, int base_rtl);
int   hb_runeswidth(Font *f, const Rune *r, int nr);
int   hb_runeswidth_dir(Font *f, const Rune *r, int nr, int base_rtl);
int   hb_charoffset_at_x(Font *f, const Rune *r, int nr, int target_x);
int   hb_charoffset_at_x_dir(Font *f, const Rune *r, int nr, int target_x, int base_rtl);
int   hb_x_at_charoffset(Font *f, const Rune *r, int nr, int char_idx);
int   hb_x_at_charoffset_dir(Font *f, const Rune *r, int nr, int char_idx, int base_rtl);
void  hb_flush_atlas(void);
extern int hb_fitrunes(Font *f, const Rune *r, int nr, int maxw);
extern int fontxofchar(Font *f, const char *s, int target_rune);
extern int fontxofchar_dir(Font *f, const char *s, int target_rune, int base_rtl);
extern int fontcharofx(Font *f, const char *s, int xtarget);
extern int fontcharofx_dir(Font *f, const char *s, int xtarget, int base_rtl);
extern int fontfitrunes(Font *f, const char *s, int maxw);
extern void fontdrawclip(Image *dst, Point pt, Image *src, Point sp,
                         Font *f, const char *s, int clip_x0, int clip_x1);
extern void fontdrawclip_dir(Image *dst, Point pt, Image *src, Point sp,
                             Font *f, const char *s, int clip_x0, int clip_x1, int base_rtl);
#endif

#endif
