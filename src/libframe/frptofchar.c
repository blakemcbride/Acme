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

Point
frptofchar(Frame *f, ulong p)
{
	Frbox *b;
	Point pt;
	int bn, l, boxw, rx, lx;

	if(!f->rtl)
		return _frptofcharptb(f, p, f->r.min, 0);

	pt = f->r.min;
	for(bn = 0, b = f->box; bn < f->nbox; bn++, b++){
		_frcklinewrap(f, &pt, b);
		boxw = (b->nrune < 0 && b->bc == '\n') ? 0 : b->wid;
		rx = f->r.max.x - (pt.x - f->r.min.x);
		lx = rx - boxw;
		if(p < (l = NRUNE(b))){
			if(b->nrune > 0){
#ifdef HAVE_HARFBUZZ
				if(hb_font_supported(f->font))
					pt.x = lx + fontxofchar_dir(f->font, (char*)b->ptr, (int)p, 1);
				else
#endif
					pt.x = lx + (b->wid - stringnwidth(f->font, (char*)b->ptr, (int)p));
				if(pt.x < f->r.min.x)
					pt.x = f->r.min.x;
				if(pt.x > f->r.max.x)
					pt.x = f->r.max.x;
			}else{
				pt.x = rx;
			}
			return pt;
		}
		p -= l;
		_fradvance(f, &pt, b);
	}
	return Pt(f->r.max.x - (pt.x - f->r.min.x), pt.y);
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

	pt = _frgrid(f, pt);
	if(pt.x < f->r.min.x)
		pt.x = f->r.min.x;
	qt = f->r.min;
	for(b=f->box,bn=0,p=0; bn<f->nbox && qt.y<pt.y; bn++,b++){
		_frcklinewrap(f, &qt, b);
		if(qt.y >= pt.y)
			break;
		_fradvance(f, &qt, b);
		p += NRUNE(b);
	}
	if(f->rtl){
		for(; bn<f->nbox; bn++,b++){
			int boxw, rx, lx;
			_frcklinewrap(f, &qt, b);
			if(qt.y > pt.y)
				break;
			boxw = (b->nrune < 0 && b->bc == '\n') ? 0 : b->wid;
			rx = f->r.max.x - (qt.x - f->r.min.x);
			lx = rx - boxw;
			if(pt.x >= rx)
				break;
			if(pt.x >= lx){
				if(b->nrune > 0){
					int off = 0;
#ifdef HAVE_HARFBUZZ
					if(hb_font_supported(f->font))
						off = fontcharofx_dir(f->font, (char*)b->ptr, pt.x - lx, 1);
					else
#endif
					{
						int target = rx - pt.x;
						int x = 0;
						s = b->ptr;
						while(*s){
							w = (*s < Runeself) ? 1 : chartorune(&r, (char*)s);
							x += stringnwidth(f->font, (char*)s, 1);
							if(x > target)
								break;
							s += w;
							off++;
						}
					}
					if(off > b->nrune)
						off = b->nrune;
					p += off;
				}
				break;
			}
			if(b->nrune < 0 && b->bc == '\n')
				break;
			p += NRUNE(b);
			_fradvance(f, &qt, b);
		}
		return p;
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
