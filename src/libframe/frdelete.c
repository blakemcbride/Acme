#include <u.h>
#include <libc.h>
#include <draw.h>
#include <mouse.h>
#include <frame.h>
#ifdef HAVE_HARFBUZZ
#include <hbshape.h>
#endif

static Point
trimframe(Frame *f)
{
	Point pt;
	Frbox *b;
	ulong p;
	int nb, n;

	pt = f->r.min;
	p = 0;
	for(nb = 0; nb < f->nbox; nb++){
		b = &f->box[nb];
		_frcklinewrap(f, &pt, b);
		if(pt.y >= f->r.max.y){
			_frdelbox(f, nb, f->nbox-1);
			f->nchars = p;
			break;
		}
		if(b->nrune > 0 && pt.x + b->wid > f->r.max.x){
			n = _frcanfit(f, pt, b);
			if(n == 0){
				_frdelbox(f, nb, f->nbox-1);
				f->nchars = p;
				break;
			}
			if(n != b->nrune){
				_frsplitbox(f, nb, n);
				b = &f->box[nb];
			}
		}
		p += NRUNE(b);
		_fradvance(f, &pt, b);
	}
	return pt;
}

int
frdelete(Frame *f, ulong p0, ulong p1)
{
	Point pt0, pt1, ppt0, endpt, pre_end, check0, check1;
	Frbox *b;
	int n0, n1, n, w0;
	ulong cn1, new_nchars, p_after, p_check;
	Rectangle r;
	int nn0, old_nlines, expected_nlines, needredraw;
	int ry0, ry1;
	Image *col;

	if(p0>=f->nchars || p0>=p1 || f->b==nil)
		return 0;
	if(p1 > f->nchars)
		p1 = f->nchars;
	n0 = _frfindbox(f, 0, 0, p0);
	if(n0 == f->nbox)
		drawerror(f->display, "off end in frdelete");
	n1 = _frfindbox(f, n0, p0, p1);
	pt0 = _frptofcharnb(f, p0, n0);
	pt1 = _frptofcharptb(f, p1, f->r.min, 0);
	if(f->p0 == f->p1)
		frtick(f, frptofchar(f, f->p0), 0);
	nn0 = n0;
	ppt0 = pt0;
	_frfreebox(f, n0, n1-1);
	f->modified = 1;

	b = &f->box[n1];
	cn1 = p1;
	while(pt1.x!=pt0.x && n1<f->nbox){
		_frcklinewrap0(f, &pt0, b);
		_frcklinewrap(f, &pt1, b);
		n = _frcanfit(f, pt0, b);
		if(n==0)
			drawerror(f->display, "_frcanfit==0");
		r.min = pt0;
		r.max = pt0;
		r.max.y += f->font->height;
		if(b->nrune > 0){
			w0 = b->wid;
			if(n != b->nrune){
				_frsplitbox(f, n1, n);
				b = &f->box[n1];
			}
			if(!f->rtl){
				r.max.x += b->wid;
				draw(f->b, r, f->b, nil, pt1);
			}
			cn1 += b->nrune;

			if(!f->rtl){
				/* blank remainder of line */
				r.min.x = r.max.x;
				r.max.x += w0 - b->wid;
				if(r.max.x > f->r.max.x)
					r.max.x = f->r.max.x;
				draw(f->b, r, f->cols[BACK], nil, r.min);
			}
		}else{
			if(!f->rtl){
				r.max.x += _frnewwid0(f, pt0, b);
				if(r.max.x > f->r.max.x)
					r.max.x = f->r.max.x;
				col = f->cols[BACK];
				if(f->p0<=cn1 && cn1<f->p1)
					col = f->cols[HIGH];
				draw(f->b, r, col, nil, pt0);
			}
			cn1++;
		}
		_fradvance(f, &pt1, b);
		pt0.x += _frnewwid(f, pt0, b);
		f->box[n0++] = f->box[n1++];
		b++;
	}
	if(!f->rtl && n1==f->nbox && pt0.x!=pt1.x)	/* deleting last thing in window; must clean up */
		frselectpaint(f, pt0, pt1, f->cols[BACK]);
	if(pt1.y != pt0.y){
		Point pt2;

		pt2 = _frptofcharptb(f, 32767, pt1, n1);
		if(pt2.y > f->r.max.y)
			drawerror(f->display, "frptofchar in frdelete");
		if(!f->rtl){
			if(n1 < f->nbox){
				int q0, q1, q2;

				q0 = pt0.y+f->font->height;
				q1 = pt1.y+f->font->height;
				q2 = pt2.y+f->font->height;
				if(q2 > f->r.max.y)
					q2 = f->r.max.y;
				draw(f->b, Rect(pt0.x, pt0.y, pt0.x+(f->r.max.x-pt1.x), q0),
					f->b, nil, pt1);
				draw(f->b, Rect(f->r.min.x, q0, f->r.max.x, q0+(q2-q1)),
					f->b, nil, Pt(f->r.min.x, q1));
				frselectpaint(f, Pt(pt2.x, pt2.y-(pt1.y-pt0.y)), pt2, f->cols[BACK]);
			}else
				frselectpaint(f, pt0, pt2, f->cols[BACK]);
		}
	}
	_frclosebox(f, n0, n1-1);
	old_nlines = f->nlines;
	new_nchars = f->nchars - (p1 - p0);
	endpt = pt0;
	needredraw = f->rtl
#ifdef HAVE_HARFBUZZ
		|| hb_font_supported(f->font)
#endif
		;
	expected_nlines = old_nlines;
	p_check = new_nchars;
	check0 = f->r.min;
	if(needredraw){
		pre_end = _frptofcharptb(f, new_nchars, f->r.min, 0);
		expected_nlines = (pre_end.y - f->r.min.y)/f->font->height + (pre_end.x > f->r.min.x);
		p_after = cn1 - (p1 - p0);
		p_check = p_after;
		if(n0 < f->nbox)
			p_check += NRUNE(&f->box[n0]);
		check0 = (p_check < new_nchars)
			? _frptofcharptb(f, p_check, f->r.min, 0)
			: pre_end;
	}
	if(nn0>0 && f->box[nn0-1].nrune>=0 && ppt0.x-f->box[nn0-1].wid>=(int)f->r.min.x){
		--nn0;
		ppt0.x -= f->box[nn0].wid;
	}
	_frclean(f, ppt0, nn0, n0<f->nbox-1? n0+1 : n0);
	if(f->p1 > p1)
		f->p1 -= p1-p0;
	else if(f->p1 > p0)
		f->p1 = p0;
	if(f->p0 > p1)
		f->p0 -= p1-p0;
	else if(f->p0 > p0)
		f->p0 = p0;
	f->nchars = new_nchars;
	pt0 = trimframe(f);
	if(f->p0 > f->nchars)
		f->p0 = f->nchars;
	if(f->p1 > f->nchars)
		f->p1 = f->nchars;
	f->nlines = (pt0.y-f->r.min.y)/f->font->height+(pt0.x>f->r.min.x);
	f->lastlinefull = (pt0.y >= f->r.max.y);
	if(needredraw){
		ry0 = ppt0.y;
		ry1 = endpt.y;
		if((f->rtl && f->nlines != old_nlines)
		   || f->nlines != expected_nlines
		   || f->nchars != new_nchars){
			ry1 = f->r.max.y - f->font->height;
		}else{
			check1 = (p_check < f->nchars)
				? _frptofcharptb(f, p_check, f->r.min, 0)
				: pt0;
			if(check1.x != check0.x || check1.y != check0.y){
				Point tpt;
				int nb, stop_y;

				stop_y = check1.y > check0.y ? check1.y : check0.y;
				if(stop_y > ry1)
					ry1 = stop_y;
				tpt = ppt0;
				for(nb = nn0; nb < f->nbox; nb++){
					Frbox *tb;

					tb = &f->box[nb];
					_frcklinewrap(f, &tpt, tb);
					if(tpt.y > ry1)
						ry1 = tpt.y;
					if(tpt.y >= stop_y && tb->nrune < 0 && tb->bc == '\n')
						break;
					_fradvance(f, &tpt, tb);
				}
			}
		}
		if(ry1 > f->r.max.y - f->font->height)
			ry1 = f->r.max.y - f->font->height;
		if(ry0 <= ry1)
			_frredrawlines(f, ry0, ry1);
	}
	if(f->p0 == f->p1)
		frtick(f, frptofchar(f, f->p0), 1);
	return old_nlines - f->nlines;
}