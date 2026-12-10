// Flying Dots: dots light up where things move, and each new one flies in from a nearby dot that is no longer
// needed, so the dots seem to follow the movement (the Dot Image app's "flow"). In Gather the still picture is
// made of dots too, and movement pulls them away from it.
// The graphics card makes a small picture with one pixel per dot (colour, movement); it is read back a frame
// later and the CPU decides where every dot is; the dots are then drawn as squares with their shape cut out.
#include "common.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FLY_STYLE_FLOW 0
#define FLY_STYLE_GATHER 1
#define FLY_STYLE_TAKE 2 // the picture is dots; movement takes the ones furthest from it first
#define FLY_STYLE_LOOP 3 // as Take, and a dot flies back to its place in the picture when it fades

struct slot {
	float level;          // the moving dot here: 0 none .. 1 lit (fading shrinks it)
	float held;           // Gather: the still picture's dot here
	float fx, fy;         // where its dot is flying in from (pixels)
	float prog, fly_time; // how far along the flight (1: arrived), and how long it takes
	float empty;          // Gather: seconds with no dot at all
	int from;             // Loop: the picture's place this dot was taken from (-1: none)
	uint8_t r, g, b, mv;  // colour, movement (from the graphics card)
};

struct fly {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect; // fly.effect
	gs_effect_t *mfx;    // motion-trail.effect
	gs_texrender_t *cur, *slots_tr;
	gs_stagesurf_t *stage[2];
	int staged; // which stage holds last frame's slots (-1: none yet)
	struct mt_memory mem;
	gs_vertbuffer_t *vb;
	size_t vb_dots;
	struct slot *slot;
	int *order;
	float *far; // Take/Loop: each donor's distance from the movement
	bool fresh;
	uint32_t w, h, cols, rows;
	uint64_t frame;
	uint32_t rng;
	// settings
	int style;
	float pitch, dot_size, fade, reach, flight, refill, sensitivity, shape, backdrop;
	bool by_bright;
	float palette, one_colour;
	struct vec4 colour;
};

static const char *fly_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Fly");
}

static void fly_update(void *data, obs_data_t *s)
{
	struct fly *f = data;
	mt_follow_update(&f->follow, s);
	int style = (int)obs_data_get_int(s, "fly_style");
	float pitch = (float)obs_data_get_int(s, "fly_pitch");
	if (!(pitch >= 4.0f))
		pitch = 4.0f;
	if (style != f->style || pitch != f->pitch)
		f->fresh = true;
	f->style = style;
	f->pitch = pitch;
	f->dot_size = (float)obs_data_get_double(s, "fly_dot_size");
	f->by_bright = obs_data_get_bool(s, "by_bright");
	f->shape = (float)obs_data_get_int(s, "shape");
	f->fade = (float)obs_data_get_double(s, "fly_fade");
	f->reach = (float)obs_data_get_int(s, "fly_reach");
	f->flight = (float)obs_data_get_double(s, "fly_time");
	f->refill = (float)obs_data_get_double(s, "fly_refill");
	f->sensitivity = (float)obs_data_get_double(s, "sensitivity");
	f->mem.steady = obs_data_get_bool(s, "steady");
	f->backdrop = (float)obs_data_get_int(s, "fly_backdrop");
	long long pal = obs_data_get_int(s, "palette");
	f->one_colour = pal == 1 ? 1.0f : 0.0f;
	f->palette = pal >= 2 ? (float)(pal - 1) : 0.0f;
	vec4_from_rgba(&f->colour, (uint32_t)obs_data_get_int(s, "colour"));
	if (!(f->fade >= 0.1f))
		f->fade = 0.1f;
	if (!(f->reach >= 1.0f))
		f->reach = 1.0f;
	if (f->reach > 40.0f)
		f->reach = 40.0f;
	if (!(f->flight >= 0.1f))
		f->flight = 0.1f;
	if (!(f->sensitivity >= 0.0f))
		f->sensitivity = 0.0f;
	if (f->sensitivity > 1.0f)
		f->sensitivity = 1.0f;
}

static void *fly_create(obs_data_t *settings, obs_source_t *source)
{
	struct fly *f = bzalloc(sizeof(*f));
	f->ctx = source;
	f->fresh = true;
	f->staged = -1;
	f->style = -1;
	f->rng = 0x9e3779b9u;
	f->effect = mt_load_effect("fly.effect");
	f->mfx = mt_load_effect("motion-trail.effect");
	obs_enter_graphics();
	f->cur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	f->slots_tr = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	mt_memory_init(&f->mem);
	fly_update(f, settings);
	return f;
}

static void free_grid(struct fly *f)
{
	obs_enter_graphics();
	for (int i = 0; i < 2; i++) {
		gs_stagesurface_destroy(f->stage[i]);
		f->stage[i] = NULL;
	}
	gs_vertexbuffer_destroy(f->vb);
	f->vb = NULL;
	obs_leave_graphics();
	bfree(f->slot);
	bfree(f->order);
	bfree(f->far);
	f->slot = NULL;
	f->order = NULL;
	f->far = NULL;
	f->staged = -1;
}

static void fly_destroy(void *data)
{
	struct fly *f = data;
	free_grid(f);
	obs_enter_graphics();
	gs_effect_destroy(f->effect);
	gs_effect_destroy(f->mfx);
	gs_texrender_destroy(f->cur);
	gs_texrender_destroy(f->slots_tr);
	obs_leave_graphics();
	mt_memory_free(&f->mem);
	mt_follow_free(&f->follow);
	bfree(f);
}

static void fly_reset(void *data)
{
	struct fly *f = data;
	f->fresh = true;
	f->mem.fresh = true;
}

static uint32_t next_rand(struct fly *f)
{
	f->rng ^= f->rng << 13;
	f->rng ^= f->rng >> 17;
	f->rng ^= f->rng << 5;
	return f->rng;
}

// (called inside the graphics context)
static bool make_grid(struct fly *f)
{
	size_t n = (size_t)f->cols * f->rows;
	f->slot = bzalloc(n * sizeof(struct slot));
	f->order = bzalloc(n * sizeof(int));
	f->far = bzalloc(n * sizeof(float));
	f->stage[0] = gs_stagesurface_create(f->cols, f->rows, GS_RGBA);
	f->stage[1] = gs_stagesurface_create(f->cols, f->rows, GS_RGBA);
	struct gs_vb_data *vd = gs_vbdata_create();
	vd->num = n * 6;
	vd->points = bzalloc(vd->num * sizeof(struct vec3));
	vd->colors = bzalloc(vd->num * sizeof(uint32_t));
	vd->num_tex = 1;
	vd->tvarray = bzalloc(sizeof(struct gs_tvertarray));
	vd->tvarray[0].width = 2;
	vd->tvarray[0].array = bzalloc(vd->num * sizeof(struct vec2));
	f->vb = gs_vertexbuffer_create(vd, GS_DYNAMIC);
	f->vb_dots = n;
	f->fresh = true;
	return f->stage[0] && f->stage[1] && f->vb;
}

static inline bool moving(const struct slot *s)
{
	return s->mv > 64; // a quarter of the way up
}

// (qsort has no user pointer everywhere; OBS draws every source on its one graphics thread, so this is safe)
static const float *sort_far;

static int by_far(const void *a, const void *b)
{
	float x = sort_far[*(const int *)a], y = sort_far[*(const int *)b];
	return x < y ? 1 : (x > y ? -1 : 0);
}

// Take / Loop: the `born` places (in f->order) each take a dot of the still picture, furthest from the
// movement first, so dots stream in from the edges of the picture
static void take_furthest(struct fly *f, int born)
{
	int cols = (int)f->cols, n = cols * (int)f->rows;
	// the middle of this frame's movement
	double mx = 0.0, my = 0.0;
	for (int k = 0; k < born; k++) {
		mx += f->order[k] % cols;
		my += f->order[k] / cols;
	}
	mx /= born;
	my /= born;
	int *donors = bmalloc((size_t)n * sizeof(int));
	int nd = 0;
	for (int i = 0; i < n; i++) {
		struct slot *o = &f->slot[i];
		if (o->held > 0.5f && !moving(o) && o->prog >= 1.0f) {
			double dx = i % cols - mx, dy = i / cols - my;
			f->far[i] = (float)(dx * dx + dy * dy);
			donors[nd++] = i;
		}
	}
	sort_far = f->far;
	qsort(donors, (size_t)nd, sizeof(int), by_far);
	for (int k = 0; k < born; k++) {
		struct slot *s = &f->slot[f->order[k]];
		int i = f->order[k];
		s->level = 1.0f;
		s->from = -1;
		if (k >= nd) {
			s->prog = 1.0f;
			continue;
		}
		int d = donors[k];
		struct slot *o = &f->slot[d];
		o->held = 0.0f;
		o->empty = 0.0f;
		s->fx = ((float)(d % cols) + 0.5f) * f->pitch;
		s->fy = ((float)(d / cols) + 0.5f) * f->pitch;
		s->prog = 0.0f;
		s->from = d;
		float dist = sqrtf((float)((d % cols - i % cols) * (d % cols - i % cols) + (d / cols - i / cols) * (d / cols - i / cols)));
		s->fly_time = (0.6f + 1.0f * fminf(dist / 40.0f, 1.0f)) * f->flight;
	}
	bfree(donors);
}

// one step of the dots, with this frame's slots (colour + movement) in `px`
static void simulate(struct fly *f, const uint8_t *px, uint32_t line, float dt)
{
	int cols = (int)f->cols, rows = (int)f->rows, n = cols * rows;
	bool take = f->style == FLY_STYLE_TAKE || f->style == FLY_STYLE_LOOP;
	bool gather = f->style == FLY_STYLE_GATHER || take;
	for (int y = 0; y < rows; y++)
		for (int x = 0; x < cols; x++) {
			const uint8_t *p = px + (size_t)y * line + (size_t)x * 4;
			struct slot *s = &f->slot[y * cols + x];
			s->r = p[0];
			s->g = p[1];
			s->b = p[2];
			s->mv = p[3];
		}
	if (f->fresh) {
		for (int i = 0; i < n; i++) {
			struct slot *s = &f->slot[i];
			s->level = 0.0f;
			s->held = gather ? 1.0f : 0.0f;
			s->prog = 1.0f;
			s->fly_time = 1.0f;
			s->empty = 0.0f;
			s->from = -1;
		}
		f->fresh = false;
	}

	// births: moving where no dot is lit yet; in random order, so no side of the picture is favoured
	int born = 0;
	for (int i = 0; i < n; i++) {
		struct slot *s = &f->slot[i];
		if (!moving(s) || s->level > 0.05f)
			continue;
		if (s->held > 0.5f) {
			// (Gather: the picture's own dot here starts moving: it simply lights up)
			s->held = 0.0f;
			s->level = 1.0f;
			s->prog = 1.0f;
			s->from = i; // (Loop: it comes back here when it fades)
			continue;
		}
		f->order[born++] = i;
	}
	for (int i = born - 1; i > 0; i--) {
		int j = (int)(next_rand(f) % (uint32_t)(i + 1));
		int t = f->order[i];
		f->order[i] = f->order[j];
		f->order[j] = t;
	}
	if (take && born > 0)
		take_furthest(f, born);
	int reach = (int)f->reach;
	for (int k = 0; k < born && !take; k++) {
		int i = f->order[k];
		struct slot *s = &f->slot[i];
		int x = i % cols, y = i / cols;
		// the nearest dot that is no longer needed: fading (not moving, arrived) or a still-picture dot
		int best = -1;
		int best_d = 1 << 30;
		for (int dy = -reach; dy <= reach; dy++) {
			int yy = y + dy;
			if (yy < 0 || yy >= rows)
				continue;
			for (int dx = -reach; dx <= reach; dx++) {
				int xx = x + dx;
				int d = dx * dx + dy * dy;
				if (xx < 0 || xx >= cols || d >= best_d || d > reach * reach)
					continue;
				struct slot *o = &f->slot[yy * cols + xx];
				if (moving(o) || o->prog < 1.0f)
					continue;
				if (o->level > 0.15f || o->held > 0.5f) {
					best = yy * cols + xx;
					best_d = d;
				}
			}
		}
		s->level = 1.0f;
		if (best < 0) {
			s->prog = 1.0f; // nothing to borrow: it just appears
			continue;
		}
		struct slot *o = &f->slot[best];
		o->level = 0.0f;
		o->held = 0.0f;
		o->empty = 0.0f;
		s->fx = ((float)(best % cols) + 0.5f) * f->pitch;
		s->fy = ((float)(best / cols) + 0.5f) * f->pitch;
		s->prog = 0.0f;
		float dist = sqrtf((float)best_d);
		// near dots hop quickly, far ones take longer (0.45 .. 1.6 s, times the setting)
		s->fly_time = (0.45f + 1.15f * fminf(dist / f->reach, 1.0f)) * f->flight;
	}

	// Loop: a borrowed dot that has faded flies back to its place in the picture
	if (f->style == FLY_STYLE_LOOP) {
		for (int i = 0; i < n; i++) {
			struct slot *s = &f->slot[i];
			if (s->from < 0 || moving(s) || s->level > 0.35f || s->prog < 1.0f)
				continue;
			struct slot *o = &f->slot[s->from];
			if (o == s) {
				s->held = 1.0f; // its own place: it settles back into the picture
			} else if (o->level <= 0.0f && o->held < 0.5f && !moving(o)) {
				o->held = 1.0f;
				o->fx = ((float)(i % cols) + 0.5f) * f->pitch;
				o->fy = ((float)(i / cols) + 0.5f) * f->pitch;
				o->prog = 0.0f;
				o->fly_time = 1.2f * f->flight;
			}
			s->level = 0.0f;
			s->from = -1;
		}
	}

	// everything else: moving dots stay lit, the rest fade; flights move on; Gather's picture fills back in
	float keep = expf(-3.0f * dt / f->fade);
	for (int i = 0; i < n; i++) {
		struct slot *s = &f->slot[i];
		if (moving(s) && s->level > 0.05f)
			s->level = 1.0f;
		else if (!moving(s))
			s->level = s->level * keep < 0.02f ? 0.0f : s->level * keep;
		if (s->prog < 1.0f)
			s->prog = fminf(1.0f, s->prog + dt / s->fly_time);
		if (gather && f->refill > 0.0f && s->level <= 0.0f && s->held < 1.0f && !moving(s)) {
			s->empty += dt;
			if (s->empty > f->refill)
				s->held = fminf(1.0f, s->held + dt);
		} else if (s->level > 0.0f) {
			s->empty = 0.0f;
		}
	}
}

static inline uint32_t pack(uint8_t r, uint8_t g, uint8_t b, float a)
{
	uint32_t ai = (uint32_t)(fminf(fmaxf(a, 0.0f), 1.0f) * 255.0f + 0.5f);
	return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | (ai << 24);
}

// fills the vertex buffer with a square per dot; returns how many dots
static size_t build_dots(struct fly *f)
{
	struct gs_vb_data *vd = gs_vertexbuffer_get_data(f->vb);
	struct vec2 *uv = vd->tvarray[0].array;
	size_t k = 0;
	int cols = (int)f->cols, n = cols * (int)f->rows;
	float half = f->pitch * 0.5f;
	static const float cx[6] = {0, 1, 0, 0, 1, 1}, cy[6] = {0, 0, 1, 1, 0, 1};
	for (int i = 0; i < n && k < f->vb_dots; i++) {
		struct slot *s = &f->slot[i];
		float amount = fmaxf(s->level, s->held);
		if (amount < 0.01f)
			continue;
		float hx = ((float)(i % cols) + 0.5f) * f->pitch, hy = ((float)(i / cols) + 0.5f) * f->pitch;
		float x = hx, y = hy;
		if (s->prog < 1.0f) {
			// eased, along a slight curve (each dot curving its own way)
			float t = s->prog, e = t * t * (3.0f - 2.0f * t);
			float dx = hx - s->fx, dy = hy - s->fy;
			float bend = (i & 1 ? 0.25f : -0.25f) * sinf(e * 3.14159265f);
			x = s->fx + dx * e - dy * bend;
			y = s->fy + dy * e + dx * bend;
		}
		float bright = (float)(s->r > s->g ? (s->r > s->b ? s->r : s->b) : (s->g > s->b ? s->g : s->b)) / 255.0f;
		float size = f->dot_size * (f->by_bright ? sqrtf(bright) : 1.0f) * amount;
		uint32_t c = pack(s->r, s->g, s->b, size);
		for (int v = 0; v < 6; v++) {
			size_t at = k * 6 + (size_t)v;
			vec3_set(&vd->points[at], x - half + cx[v] * 2.0f * half, y - half + cy[v] * 2.0f * half, 0.0f);
			vd->colors[at] = c;
			vec2_set(&uv[at], cx[v], cy[v]);
		}
		k++;
	}
	return k;
}

static void set_common(struct fly *f)
{
	gs_effect_t *e = f->effect;
	mt_setv2(e, "size", (float)f->w, (float)f->h);
	mt_setv2(e, "grid", (float)f->cols, (float)f->rows);
	mt_setf(e, "pitch", f->pitch);
	mt_setf(e, "shape", f->shape);
	mt_setf(e, "palette_id", f->palette);
	mt_setf(e, "one_colour", f->one_colour);
	mt_setv4(e, "colour", &f->colour);
	mt_setf(e, "backdrop", f->backdrop);
}

static void fly_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct fly *f = data;
	uint32_t w, h;
	if (!mt_target_size(f->ctx, &w, &h) || !f->effect || !f->mfx) {
		obs_source_skip_video_filter(f->ctx);
		return;
	}
	uint32_t cols = (uint32_t)ceilf((float)w / f->pitch), rows = (uint32_t)ceilf((float)h / f->pitch);
	if (w != f->w || h != f->h || cols != f->cols || rows != f->rows || !f->slot) {
		free_grid(f);
		f->w = w;
		f->h = h;
		f->cols = cols;
		f->rows = rows;
		f->mem.fresh = true;
		f->mem.have = false;
		if (!make_grid(f)) {
			obs_source_skip_video_filter(f->ctx);
			return;
		}
	}
	float dt = 0.0f;
	if (mt_new_frame(&f->frame, &dt)) {
		if (mt_take_picture(f->ctx, f->cur, w, h)) {
			gs_texture_t *pic = gs_texrender_get_texture(f->cur);
			mt_memory_step(&f->mem, f->mfx, pic, w, h, dt, 0.3f, f->sensitivity);
			gs_texture_t *mem = mt_memory_texture(&f->mem);
			// last frame's slots, read back now (reading this frame's would make the graphics card wait)
			if (f->staged >= 0) {
				uint8_t *px;
				uint32_t line;
				if (gs_stagesurface_map(f->stage[f->staged], &px, &line)) {
					simulate(f, px, line, dt);
					gs_stagesurface_unmap(f->stage[f->staged]);
				}
			}
			if (mem) {
				set_common(f);
				mt_settex(f->effect, "image", pic);
				mt_settex(f->effect, "state", mem);
				if (mt_draw_into(f->slots_tr, cols, rows, f->effect, "Slots", pic)) {
					int next = f->staged == 0 ? 1 : 0;
					gs_stage_texture(f->stage[next], gs_texrender_get_texture(f->slots_tr));
					f->staged = next;
				}
			}
		}
	}
	gs_texture_t *pic = gs_texrender_get_texture(f->cur);
	if (!pic || !f->slot)
		return;
	size_t dots = build_dots(f);
	gs_vertexbuffer_flush(f->vb);

	gs_effect_t *e = f->effect;
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	set_common(f);
	mt_settex(e, "image", pic);
	while (gs_effect_loop(e, "Back"))
		gs_draw_sprite(pic, 0, w, h);
	if (dots) {
		set_common(f);
		gs_load_vertexbuffer(f->vb);
		gs_load_indexbuffer(NULL);
		while (gs_effect_loop(e, "Dots"))
			gs_draw(GS_TRIS, 0, (uint32_t)(dots * 6));
		gs_load_vertexbuffer(NULL);
	}
	gs_blend_state_pop();
}

static bool style_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	obs_property_set_visible(obs_properties_get(props, "fly_refill"),
				 obs_data_get_int(s, "fly_style") == FLY_STYLE_GATHER ||
					 obs_data_get_int(s, "fly_style") == FLY_STYLE_TAKE);
	return true;
}

static bool palette_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	obs_property_set_visible(obs_properties_get(props, "colour"), obs_data_get_int(s, "palette") == 1);
	return true;
}

static obs_properties_t *fly_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(props, "fly_style", obs_module_text("Fly.Style"), OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Fly.Style.Flow"), FLY_STYLE_FLOW);
	obs_property_list_add_int(p, obs_module_text("Fly.Style.Gather"), FLY_STYLE_GATHER);
	obs_property_list_add_int(p, obs_module_text("Fly.Style.Take"), FLY_STYLE_TAKE);
	obs_property_list_add_int(p, obs_module_text("Fly.Style.Loop"), FLY_STYLE_LOOP);
	obs_property_set_modified_callback(p, style_changed);
	p = obs_properties_add_float_slider(props, "fly_refill", obs_module_text("Fly.Refill"), 0.0, 120.0, 1.0);
	obs_property_float_set_suffix(p, " s");
	obs_properties_add_int_slider(props, "fly_pitch", obs_module_text("Spacing"), 4, 64, 1);
	obs_properties_add_float_slider(props, "fly_dot_size", obs_module_text("DotSize"), 0.2, 1.0, 0.01);
	obs_properties_add_bool(props, "by_bright", obs_module_text("ByBright"));
	mt_add_shapes(props);
	p = obs_properties_add_float_slider(props, "fly_fade", obs_module_text("Fade"), 0.1, 30.0, 0.1);
	obs_property_float_set_suffix(p, " s");
	obs_properties_add_int_slider(props, "fly_reach", obs_module_text("Fly.Reach"), 1, 40, 1);
	obs_properties_add_float_slider(props, "fly_time", obs_module_text("Fly.Time"), 0.1, 4.0, 0.05);
	obs_properties_add_float_slider(props, "sensitivity", obs_module_text("Sensitivity"), 0.0, 1.0, 0.01);
	obs_properties_add_bool(props, "steady", obs_module_text("Steady"));
	p = obs_properties_add_list(props, "palette", obs_module_text("Palette"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Palette.Source"), 0);
	obs_property_list_add_int(p, obs_module_text("Palette.One"), 1);
	mt_add_palettes(p, 2);
	obs_property_set_modified_callback(p, palette_changed);
	obs_properties_add_color(props, "colour", obs_module_text("Colour"));
	p = obs_properties_add_list(props, "fly_backdrop", obs_module_text("Backdrop"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Backdrop.None"), 0);
	obs_property_list_add_int(p, obs_module_text("Backdrop.Black"), 1);
	obs_property_list_add_int(p, obs_module_text("Outline.Background.Dark"), 2);
	mt_follow_property(props);
	return props;
}

static void fly_defaults(obs_data_t *s)
{
	obs_data_set_default_int(s, "fly_style", FLY_STYLE_FLOW);
	obs_data_set_default_double(s, "fly_refill", 30.0);
	obs_data_set_default_int(s, "fly_pitch", 12);
	obs_data_set_default_double(s, "fly_dot_size", 0.9);
	obs_data_set_default_bool(s, "by_bright", true);
	obs_data_set_default_int(s, "shape", 0);
	obs_data_set_default_double(s, "fly_fade", 2.0);
	obs_data_set_default_int(s, "fly_reach", 10);
	obs_data_set_default_double(s, "fly_time", 1.0);
	obs_data_set_default_double(s, "sensitivity", 0.5);
	obs_data_set_default_bool(s, "steady", true);
	obs_data_set_default_int(s, "palette", 0);
	obs_data_set_default_int(s, "colour", 0xFFFFFF);
	obs_data_set_default_int(s, "fly_backdrop", 1);
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void fly_render(void *data, gs_effect_t *unused)
{
	struct fly *f = data;
	if (mt_follow_begin(&f->follow, f->ctx)) {
		fly_draw(data, unused);
		mt_follow_end(&f->follow, f->ctx, gs_texrender_get_texture(f->cur));
	} else {
		fly_draw(data, unused);
	}
}

struct obs_source_info mt_fly = {
	.id = "motion_trail_fly",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = fly_name,
	.create = fly_create,
	.destroy = fly_destroy,
	.update = fly_update,
	.show = fly_reset,
	.video_render = fly_render,
	.get_properties = fly_properties,
	.get_defaults = fly_defaults,
};
