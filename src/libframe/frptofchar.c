#include <u.h>
#include <libc.h>
#include <draw.h>
#include <mouse.h>
#include <frame.h>
#ifdef HAVE_HARFBUZZ
#include <hbshape.h>
#endif

Point
_frptofcharptb(Frame *f, ulong p, Point pt, int bn)
{
	uchar *s;
	Frbox *b;
	int w, l;
	Rune r;

	for(b = &f->box[bn]; bn<f->nbox; bn++,b++){
		_frcklinewrap(f, &pt, b);
		if(p < (l=NRUNE(b))){
			if(b->nrune > 0){
#ifdef HAVE_HARFBUZZ
				if(hb_font_supported(f->font)){
					pt.x += fontxofchar(f->font, (char*)b->ptr, (int)p);
					if(pt.x > f->r.max.x)
						pt.x = f->r.max.x;
				}else
#endif
				for(s=b->ptr; p>0; s+=w, p--){
					if((r = *s) < Runeself)
						w = 1;
					else
						w = chartorune(&r, (char*)s);
					pt.x += stringnwidth(f->font, (char*)s, 1);
					if(r==0 || pt.x>f->r.max.x)
						drawerror(f->display, "frptofchar");
				}
			}
			break;
		}
		p -= l;
		_fradvance(f, &pt, b);
	}
	return pt;
}

static Point
_frptofchar_rtl(Frame *f, ulong p)
{
	Point pt;
	Frbox *b;
	int bn, l, rx, lx, x;

	pt = f->r.min;
	for(bn = 0, b = f->box; bn < f->nbox; bn++, b++){
		_frcklinewrap(f, &pt, b);
		l = NRUNE(b);
		if(p < (ulong)l){
			rx = f->r.max.x - (pt.x - f->r.min.x);
			if(b->nrune > 0){
				lx = rx - b->wid;
#ifdef HAVE_HARFBUZZ
				if(hb_font_supported(f->font))
					x = lx + fontxofchar_dir(f->font, (char*)b->ptr, (int)p, 1);
				else
#endif
					x = rx - stringnwidth(f->font, (char*)b->ptr, (int)p);
			}else{
				x = rx;
			}
			if(x < f->r.min.x)
				x = f->r.min.x;
			if(x >= f->r.max.x)
				x = f->r.max.x - 1;
			return Pt(x, pt.y);
		}
		p -= l;
		_fradvance(f, &pt, b);
	}
	x = f->r.max.x - (pt.x - f->r.min.x);
	if(x < f->r.min.x)
		x = f->r.min.x;
	if(x >= f->r.max.x)
		x = f->r.max.x - 1;
	return Pt(x, pt.y);
}

Point
frptofchar(Frame *f, ulong p)
{
	if(f->rtl)
		return _frptofchar_rtl(f, p);
	return _frptofcharptb(f, p, f->r.min, 0);
}

Point
_frptofcharnb(Frame *f, ulong p, int nb)	/* doesn't do final _fradvance to next line */
{
	Point pt;
	int nbox;

	nbox = f->nbox;
	f->nbox = nb;
	pt = _frptofcharptb(f, p, f->r.min, 0);
	f->nbox = nbox;
	return pt;
}

static
Point
_frgrid(Frame *f, Point p)
{
	p.y -= f->r.min.y;
	p.y -= p.y%f->font->height;
	p.y += f->r.min.y;
	if(p.x > f->r.max.x)
		p.x = f->r.max.x;
	if(p.x < f->r.min.x)
		p.x = f->r.min.x;
	return p;
}

static ulong
_frcharofpt_rtl(Frame *f, Point pt)
{
	Point qt;
	int w, bn, rx, lx, cx;
	uchar *s;
	Frbox *b;
	ulong p;
	Rune r;

	pt = _frgrid(f, pt);
	qt = f->r.min;
	for(b = f->box, bn = 0, p = 0; bn < f->nbox && qt.y < pt.y; bn++, b++){
		_frcklinewrap(f, &qt, b);
		if(qt.y >= pt.y)
			break;
		_fradvance(f, &qt, b);
		p += NRUNE(b);
	}
	for(; bn < f->nbox; bn++, b++){
		_frcklinewrap(f, &qt, b);
		if(qt.y > pt.y)
			break;
		if(b->nrune < 0 && b->bc == '\n')
			break;
		rx = f->r.max.x - (qt.x - f->r.min.x);
		lx = rx - b->wid;
		if(pt.x >= rx)
			break;
		if(pt.x >= lx){
			if(b->nrune < 0)
				break;
#ifdef HAVE_HARFBUZZ
			if(hb_font_supported(f->font)){
				int off = fontcharofx_dir(f->font, (char*)b->ptr, pt.x - lx, 1);
				if(off < 0)
					off = 0;
				if(off > b->nrune)
					off = b->nrune;
				p += off;
				break;
			}
#endif
			cx = rx;
			s = b->ptr;
			for(;;){
				if((r = *s) < Runeself)
					w = 1;
				else
					w = chartorune(&r, (char*)s);
				if(r == 0)
					break;
				cx -= stringnwidth(f->font, (char*)s, 1);
				s += w;
				if(cx < pt.x)
					break;
				p++;
			}
			break;
		}
		p += NRUNE(b);
		_fradvance(f, &qt, b);
	}
	return p;
}

ulong
frcharofpt(Frame *f, Point pt)
{
	Point qt;
	int w, bn;
	uchar *s;
	Frbox *b;
	ulong p;
	Rune r;

	if(f->rtl)
		return _frcharofpt_rtl(f, pt);

	pt = _frgrid(f, pt);
	qt = f->r.min;
	for(b=f->box,bn=0,p=0; bn<f->nbox && qt.y<pt.y; bn++,b++){
		_frcklinewrap(f, &qt, b);
		if(qt.y >= pt.y)
			break;
		_fradvance(f, &qt, b);
		p += NRUNE(b);
	}
	for(; bn<f->nbox && qt.x<=pt.x; bn++,b++){
		_frcklinewrap(f, &qt, b);
		if(qt.y > pt.y)
			break;
		if(qt.x+b->wid > pt.x){
			if(b->nrune < 0)
				_fradvance(f, &qt, b);
			else{
#ifdef HAVE_HARFBUZZ
				if(hb_font_supported(f->font)){
					int off = fontcharofx(f->font, (char*)b->ptr, pt.x - qt.x);
					if(off > b->nrune)
						off = b->nrune;
					p += off;
					break;
				}
#endif
				s = b->ptr;
				for(;;){
					if((r = *s) < Runeself)
						w = 1;
					else
						w = chartorune(&r, (char*)s);
					if(r == 0)
						drawerror(f->display, "end of string in frcharofpt");
					qt.x += stringnwidth(f->font, (char*)s, 1);
					s += w;
					if(qt.x > pt.x)
						break;
					p++;
				}
			}
		}else{
			p += NRUNE(b);
			_fradvance(f, &qt, b);
		}
	}
	return p;
}