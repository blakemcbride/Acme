#include <u.h>
#include <libc.h>
#include <draw.h>
#include <mouse.h>
#include <frame.h>
#ifdef HAVE_HARFBUZZ
#include <hbshape.h>
#endif

void
_frdrawtext(Frame *f, Point pt, Image *text, Image *back)
{
	Frbox *b;
	int nb;

	for(nb=0,b=f->box; nb<f->nbox; nb++, b++){
		_frcklinewrap(f, &pt, b);
		if(!f->noredraw && b->nrune >= 0)
			stringbg(f->b, pt, text, ZP, f->font, (char*)b->ptr, back, ZP);
		pt.x += b->wid;
	}
}

static int
nbytes(char *s0, int nr)
{
	char *s;
	Rune r;

	s = s0;
	while(--nr >= 0)
		s += chartorune(&r, s);
	return s-s0;
}

void
frdrawsel(Frame *f, Point pt, ulong p0, ulong p1, int issel)
{
	Image *back, *text;

	if(f->ticked)
		frtick(f, frptofchar(f, f->p0), 0);

	if(p0 == p1){
		frtick(f, pt, issel);
		return;
	}

	if(issel){
		back = f->cols[HIGH];
		text = f->cols[HTEXT];
	}else{
		back = f->cols[BACK];
		text = f->cols[TEXT];
	}

	frdrawsel0(f, pt, p0, p1, back, text);
}

Point
frdrawsel0(Frame *f, Point pt, ulong p0, ulong p1, Image *back, Image *text)
{
	Frbox *b;
	int nb, nr, w, x, trim, off0;
#ifdef HAVE_HARFBUZZ
	int x0;
#endif
	Point qt;
	uint p;
	char *ptr;

	if(p0 > p1)
		sysfatal("libframe: frdrawsel0 p0=%lud > p1=%lud", p0, p1);

	p = 0;
	b = f->box;
	trim = 0;
	for(nb=0; nb<f->nbox && p<p1; nb++){
		nr = b->nrune;
		if(nr < 0)
			nr = 1;
		if(p+nr <= p0)
			goto Continue;
		if(p >= p0){
			qt = pt;
			_frcklinewrap(f, &pt, b);
			/* fill in the end of a wrapped line */
			if(pt.y > qt.y)
				draw(f->b, Rect(qt.x, qt.y, f->r.max.x, pt.y), back, nil, qt);
		}
		ptr = (char*)b->ptr;
		off0 = 0;
		if(p < p0){	/* beginning of region: advance into box */
			off0 = p0 - p;
			ptr += nbytes(ptr, off0);
			nr -= off0;
			p = p0;
		}
		trim = 0;
		if(p+nr > p1){	/* end of region: trim box */
			nr -= (p+nr)-p1;
			trim = 1;
		}
#ifdef HAVE_HARFBUZZ
		x0 = 0;
#endif
		if(b->nrune<0 || nr==b->nrune)
			w = b->wid;
		else{
#ifdef HAVE_HARFBUZZ
			if(hb_font_supported(f->font)){
				int off1 = off0 + nr;
				int x1;
				x0 = off0 > 0 ? fontxofchar(f->font, (char*)b->ptr, off0) : 0;
				x1 = off1 < b->nrune ? fontxofchar(f->font, (char*)b->ptr, off1) : b->wid;
				w = x1 - x0;
				if(w < 0)
					w = 0;
			}else
#endif
				w = stringnwidth(f->font, ptr, nr);
		}
		x = pt.x+w;
		if(x > f->r.max.x)
			x = f->r.max.x;
		draw(f->b, Rect(pt.x, pt.y, x, pt.y+f->font->height), back, nil, pt);
		if(b->nrune >= 0){
#ifdef HAVE_HARFBUZZ
			if(hb_font_supported(f->font) && nr != b->nrune)
				fontdrawclip(f->b, Pt(pt.x - x0, pt.y), text, ZP, f->font, (char*)b->ptr, pt.x, x);
			else
#endif
				stringnbg(f->b, pt, text, ZP, f->font, ptr, nr, back, ZP);
		}
		pt.x += w;
	    Continue:
		b++;
		p += nr;
	}
	/* if this is end of last plain text box on wrapped line, fill to end of line */
	if(p1>p0 &&  b>f->box && b<f->box+f->nbox && b[-1].nrune>0 && !trim){
		qt = pt;
		_frcklinewrap(f, &pt, b);
		if(pt.y > qt.y)
			draw(f->b, Rect(qt.x, qt.y, f->r.max.x, pt.y), back, nil, qt);
	}
	return pt;
}

void
_frredrawlines(Frame *f, int y0, int y1)
{
	Frbox *b;
	Point pt, qpt;
	int nb, have0;
	ulong p, q0, q1;

	if(f->noredraw || f->b == nil)
		return;
	if(y0 < f->r.min.y)
		y0 = f->r.min.y;
	if(y1 >= f->r.max.y)
		y1 = f->r.max.y - f->font->height;
	if(y0 > y1)
		return;

	pt = f->r.min;
	qpt = pt;
	q0 = 0;
	q1 = 0;
	have0 = 0;
	for(nb=0, b=f->box, p=0; nb<f->nbox; nb++, b++){
		_frcklinewrap(f, &pt, b);
		if(pt.y > y1)
			break;
		if(pt.y >= y0){
			if(!have0){
				q0 = p;
				qpt = pt;
				have0 = 1;
			}
			q1 = p + NRUNE(b);
		}
		_fradvance(f, &pt, b);
		p += NRUNE(b);
	}

	draw(f->b, Rect(f->r.min.x, y0, f->r.max.x, y1 + f->font->height),
	     f->cols[BACK], nil, Pt(f->r.min.x, y0));
	if(!have0 || q0 >= q1)
		return;

	if(f->p0 == f->p1 || f->p1 <= q0 || f->p0 >= q1){
		frdrawsel0(f, qpt, q0, q1, f->cols[BACK], f->cols[TEXT]);
	}else{
		ulong s0 = f->p0 > q0 ? f->p0 : q0;
		ulong s1 = f->p1 < q1 ? f->p1 : q1;
		pt = qpt;
		if(q0 < s0)
			pt = frdrawsel0(f, pt, q0, s0, f->cols[BACK], f->cols[TEXT]);
		if(s0 < s1)
			pt = frdrawsel0(f, pt, s0, s1, f->cols[HIGH], f->cols[HTEXT]);
		if(s1 < q1)
			frdrawsel0(f, pt, s1, q1, f->cols[BACK], f->cols[TEXT]);
	}
}

void
frredraw(Frame *f)
{
	int ticked;
	Point pt;

	if(f->p0 == f->p1){
		ticked = f->ticked;
		if(ticked)
			frtick(f, frptofchar(f, f->p0), 0);
		frdrawsel0(f, frptofchar(f, 0), 0, f->nchars, f->cols[BACK], f->cols[TEXT]);
		if(ticked)
			frtick(f, frptofchar(f, f->p0), 1);
		return;
	}

	pt = frptofchar(f, 0);
	pt = frdrawsel0(f, pt, 0, f->p0, f->cols[BACK], f->cols[TEXT]);
	pt = frdrawsel0(f, pt, f->p0, f->p1, f->cols[HIGH], f->cols[HTEXT]);
	pt = frdrawsel0(f, pt, f->p1, f->nchars, f->cols[BACK], f->cols[TEXT]);
}

static void
_frtick(Frame *f, Point pt, int ticked)
{
	Rectangle r;

	if(f->ticked==ticked || f->tick==0 || !ptinrect(pt, f->r))
		return;
	pt.x -= f->tickscale;	/* looks best just left of where requested */
	r = Rect(pt.x, pt.y, pt.x+FRTICKW*f->tickscale, pt.y+f->font->height);
	/* can go into left border but not right */
	if(r.max.x > f->r.max.x)
		r.max.x = f->r.max.x;
	if(ticked){
		draw(f->tickback, f->tickback->r, f->b, nil, pt);
		draw(f->b, r, f->tick, nil, ZP);
	}else
		draw(f->b, r, f->tickback, nil, ZP);
	f->ticked = ticked;
}

void
frtick(Frame *f, Point pt, int ticked)
{
	if(f->tickscale != scalesize(f->display, 1)) {
		if(f->ticked)
			_frtick(f, pt, 0);
		frinittick(f);
	}
	_frtick(f, pt, ticked);
}

Point
_frdraw(Frame *f, Point pt)
{
	Frbox *b;
	int nb, n;

	for(b=f->box,nb=0; nb<f->nbox; nb++, b++){
		_frcklinewrap0(f, &pt, b);
		if(pt.y == f->r.max.y){
			f->nchars -= _frstrlen(f, nb);
			_frdelbox(f, nb, f->nbox-1);
			break;
		}
		if(b->nrune > 0){
			n = _frcanfit(f, pt, b);
			if(n == 0)
				break;
			if(n != b->nrune){
				_frsplitbox(f, nb, n);
				b = &f->box[nb];
			}
			pt.x += b->wid;
		}else{
			if(b->bc == '\n'){
				pt.x = f->r.min.x;
				pt.y+=f->font->height;
			}else
				pt.x += _frnewwid(f, pt, b);
		}
	}
	return pt;
}

int
_frstrlen(Frame *f, int nb)
{
	int n;

	for(n=0; nb<f->nbox; nb++)
		n += NRUNE(&f->box[nb]);
	return n;
}
