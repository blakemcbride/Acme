#include <u.h>
#include <libc.h>
#include <draw.h>
#ifdef HAVE_HARFBUZZ
#include <hbshape.h>
#endif

static Rune empty[] = { 0 };
int
_stringnwidth(Font *f, char *s, Rune *r, int len)
{
#ifdef HAVE_HARFBUZZ
	if(hb_font_supported(f)){
		if(r != nil){
			int nr;

			for(nr = 0; nr < len && r[nr] != 0; nr++)
				;
			return nr > 0 ? hb_runeswidth(f, r, nr) : 0;
		}
		if(s != nil && *s != '\0' && len > 0){
			Rune stack[256];
			Rune *rbuf;
			int cap, nr, w;
			char *p;

			cap = nelem(stack);
			rbuf = stack;
			nr = 0;
			p = s;
			while(*p != '\0' && nr < len){
				if(nr >= cap){
					int ncap = cap * 2;
					Rune *nb = malloc(ncap * sizeof(Rune));
					if(nb == nil)
						break;
					memmove(nb, rbuf, nr * sizeof(Rune));
					if(rbuf != stack)
						free(rbuf);
					rbuf = nb;
					cap = ncap;
				}
				p += chartorune(&rbuf[nr++], p);
			}
			w = nr > 0 ? hb_runeswidth(f, rbuf, nr) : 0;
			if(rbuf != stack)
				free(rbuf);
			return w;
		}
		return 0;
	}
#endif

	int wid, twid, n, max, l;
	char *name;
	enum { Max = 64 };
	ushort cbuf[Max];
	Rune rune, **rptr;
	char *subfontname, **sptr;
	Font *def;
	Subfont *sf;

	if(s == nil){
		s = "";
		sptr = nil;
	}else
		sptr = &s;
	if(r == nil){
		r = empty;
		rptr = nil;
	}else
		rptr = &r;
	twid = 0;
	while(len>0 && (*s || *r)){
		max = Max;
		if(len < max)
			max = len;
		n = 0;
		sf = nil;
		while((l = cachechars(f, sptr, rptr, cbuf, max, &wid, &subfontname)) <= 0){
			if(++n > 10){
				if(*r)
					rune = *r;
				else
					chartorune(&rune, s);
				if(f->name != nil)
					name = f->name;
				else
					name = "unnamed font";
				freesubfont(sf);
				fprint(2, "stringwidth: bad character set for rune 0x%.4ux in %s\n", rune, name);
				return twid;
			}
			if(subfontname){
				freesubfont(sf);
				if((sf=_getsubfont(f->display, subfontname)) == 0){
					def = f->display ? f->display->defaultfont : nil;
					if(def && f!=def)
						f = def;
					else
						break;
				}
				/*
				 * must not free sf until cachechars has found it in the cache
				 * and picked up its own reference.
				 */
			}
		}
		freesubfont(sf);
		agefont(f);
		twid += wid;
		len -= l;
	}
	return twid;
}

int
stringnwidth(Font *f, char *s, int len)
{
	return _stringnwidth(f, s, nil, len);
}

int
stringwidth(Font *f, char *s)
{
	return _stringnwidth(f, s, nil, 1<<24);
}

Point
stringsize(Font *f, char *s)
{
	return Pt(_stringnwidth(f, s, nil, 1<<24), f->height);
}

int
runestringnwidth(Font *f, Rune *r, int len)
{
	return _stringnwidth(f, nil, r, len);
}

int
runestringwidth(Font *f, Rune *r)
{
	return _stringnwidth(f, nil, r, 1<<24);
}

Point
runestringsize(Font *f, Rune *r)
{
	return Pt(_stringnwidth(f, nil, r, 1<<24), f->height);
}
