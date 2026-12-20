#include "picture-swap.h"

static PictureRect none(void) {
	PictureRect r = {0, 0, 0, 0};
	return r;
}

int picture_rect_empty(const PictureRect *r) {
	return r->right <= r->left || r->bottom <= r->top;
}

static long area(const PictureRect *r) {
	return picture_rect_empty(r) ? 0 : (long) (r->right - r->left) * (r->bottom - r->top);
}

static PictureRect join(PictureRect a, PictureRect b) {
	if (picture_rect_empty(&a)) return b;
	if (picture_rect_empty(&b)) return a;
	if (b.left < a.left) a.left = b.left;
	if (b.top < a.top) a.top = b.top;
	if (b.right > a.right) a.right = b.right;
	if (b.bottom > a.bottom) a.bottom = b.bottom;
	return a;
}

void picture_init(PictureSwap *p, int width, int height) {
	pthread_mutex_lock(&p->lock);
	p->width = width;
	p->height = height;
	p->back = 0;
	p->latest = p->viewing = p->prior = -1;
	for (int b = 0; b < PICTURE_COUNT; b++) {
		p->stale[b].left = p->stale[b].top = 0;
		p->stale[b].right = width;
		p->stale[b].bottom = height;
	}
	p->stale[0] = none();
	p->dirty = none();
	pthread_mutex_unlock(&p->lock);
}

void picture_damage(PictureSwap *p, int left, int top, int right, int bottom) {
	PictureRect r = {left, top, right, bottom};
	pthread_mutex_lock(&p->lock);
	if (r.left < 0) r.left = 0;
	if (r.top < 0) r.top = 0;
	if (r.right > p->width) r.right = p->width;
	if (r.bottom > p->height) r.bottom = p->height;
	if (!picture_rect_empty(&r)) p->dirty = join(p->dirty, r);
	pthread_mutex_unlock(&p->lock);
}

int picture_publish(PictureSwap *p, PictureCatchUp *catchUp) {
	pthread_mutex_lock(&p->lock);
	if (picture_rect_empty(&p->dirty)) {
		pthread_mutex_unlock(&p->lock);
		return 0;
	}
	int done = p->back;
	p->latest = done;
	for (int b = 0; b < PICTURE_COUNT; b++)
		p->stale[b] = b == done ? none() : join(p->stale[b], p->dirty);
	p->dirty = none();

	// the new back buffer: free of every role, and the one that misses the least
	int next = -1;
	for (int b = 0; b < PICTURE_COUNT; b++) {
		if (b == p->latest || b == p->viewing || b == p->prior) continue;
		if (next < 0 || area(&p->stale[b]) < area(&p->stale[next])) next = b;
	}
	catchUp->from = done;
	catchUp->to = next;
	catchUp->rect = p->stale[next];
	p->stale[next] = none();
	p->back = next;
	pthread_mutex_unlock(&p->lock);
	return 1;
}

int picture_acquire(PictureSwap *p) {
	pthread_mutex_lock(&p->lock);
	int picture = p->latest;
	if (picture >= 0 && picture != p->viewing) {
		p->prior = p->viewing;
		p->viewing = picture;
	}
	pthread_mutex_unlock(&p->lock);
	return picture;
}

int picture_back(PictureSwap *p) {
	pthread_mutex_lock(&p->lock);
	int b = p->back;
	pthread_mutex_unlock(&p->lock);
	return b;
}
