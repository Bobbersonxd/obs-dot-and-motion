// Spiro Patterns: a source that draws spirograph-style patterns with glowing lines on a see-through background,
// so it layers over anything and any filter can go on it (Glow, Echo, Dot Image...). Six designs: gear inside
// a ring, gear outside a ring, harmonograph, Lissajous, rose, epicycles; or a random one each time.
// Each pattern is drawn in exactly the time set, held, faded out, and the next one starts.
//
// The maths: every design is a sum of rotating phasors (complex numbers of length 1). One step is one complex
// multiply per phasor (u *= w, w worked out once per pattern), so the drawing loop has no sin/cos. A sqrt-free
// renormalise, u *= (3 - |u|^2) / 2, every 64 steps keeps the round-off away. The same maths as the Spiro Toy app.
//
// Drawing: the new stretch of line is drawn each frame into a canvas kept on the graphics card (half floats, two
// textures in turns), as capsules with a soft halo, blended with MAX so lines do not pile up into white blobs.
#include "common.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <util/platform.h>

#define SP_MODES 6
#define SP_OSC 8
#define SP_SEGS 8192      // line pieces per frame at most
#define SP_GEAR_SEGS 4096 // pieces of the gear drawing
#define SP_MAX_ANGLE 0.035

enum { SP_SPIRO, SP_OUTER, SP_HARMONO, SP_LISSA, SP_ROSE, SP_EPI };

struct sp_param {
	const char *key, *label;
	double lo, hi, step, def;
};

// per design: three settings (as in the app)
static const struct sp_param sp_params[SP_MODES][3] = {
	{{"a", "Spiro.GearTeeth", 8, 99, 1, 63}, {"b", "Spiro.RingTeeth", 40, 150, 1, 96}, {"c", "Spiro.PenHole", 0.1, 1.3, 0.01, 0.8}},
	{{"a", "Spiro.GearTeeth", 6, 80, 1, 28}, {"b", "Spiro.RingTeeth", 20, 120, 1, 72}, {"c", "Spiro.PenHole", 0.1, 1.6, 0.01, 1.0}},
	{{"a", "Spiro.XSwing", 1, 6, 1, 2}, {"b", "Spiro.YSwing", 1, 6, 1, 3}, {"c", "Spiro.Detune", 0.0, 0.06, 0.001, 0.012}},
	{{"a", "Spiro.XWave", 1, 9, 1, 3}, {"b", "Spiro.YWave", 1, 9, 1, 4}, {"c", "Spiro.Drift", 0.0, 1.0, 0.01, 0.35}},
	{{"a", "Spiro.PetalsN", 1, 13, 1, 7}, {"b", "Spiro.DividerD", 1, 9, 1, 3}, {"c", "Spiro.Bloom", 0.0, 1.0, 0.01, 0.0}},
	{{"a", "Spiro.Symmetry", 2, 9, 1, 5}, {"b", "Spiro.Circles", 2, 7, 1, 4}, {"c", "Spiro.Falloff", 0.2, 0.9, 0.01, 0.55}},
};
static const char *sp_mode_names[SP_MODES] = {"Spiro.Mode.Spiro", "Spiro.Mode.Outer",   "Spiro.Mode.Harmono",
					      "Spiro.Mode.Lissa", "Spiro.Mode.Rose", "Spiro.Mode.Epi"};
static const char *sp_mode_keys[SP_MODES] = {"spiro", "outer", "harmono", "lissa", "rose", "epi"};

#define SP_PALETTES 6
static const float sp_pal[SP_PALETTES][6][3] = {
	{{0.2f, 1.0f, 0.75f}, {0.25f, 0.55f, 1.0f}, {0.75f, 0.3f, 1.0f}, {1.0f, 0.35f, 0.6f}, {0.2f, 1.0f, 0.75f}, {0.2f, 1.0f, 0.75f}},
	{{1.0f, 0.25f, 0.1f}, {1.0f, 0.55f, 0.1f}, {1.0f, 0.85f, 0.35f}, {1.0f, 0.4f, 0.2f}, {1.0f, 0.25f, 0.1f}, {1.0f, 0.25f, 0.1f}},
	{{0.55f, 0.95f, 1.0f}, {0.3f, 0.6f, 1.0f}, {0.6f, 0.45f, 1.0f}, {0.85f, 0.95f, 1.0f}, {0.55f, 0.95f, 1.0f}, {0.55f, 0.95f, 1.0f}},
	{{1.0f, 0.2f, 0.85f}, {0.2f, 0.9f, 1.0f}, {0.6f, 1.0f, 0.2f}, {1.0f, 0.9f, 0.2f}, {1.0f, 0.2f, 0.85f}, {1.0f, 0.2f, 0.85f}},
	{{1.0f, 0.25f, 0.25f}, {1.0f, 0.8f, 0.2f}, {0.3f, 1.0f, 0.35f}, {0.25f, 0.7f, 1.0f}, {0.8f, 0.3f, 1.0f}, {1.0f, 0.25f, 0.25f}},
	{{1.0f, 0.8f, 0.4f}, {1.0f, 0.95f, 0.75f}, {0.95f, 0.65f, 0.25f}, {1.0f, 0.8f, 0.4f}, {1.0f, 0.8f, 0.4f}, {1.0f, 0.8f, 0.4f}},
};
static const char *sp_pal_names[SP_PALETTES] = {"Spiro.Pal.Aurora", "Spiro.Pal.Ember", "Spiro.Pal.Ice",
						"Spiro.Pal.Neon",   "Spiro.Pal.Rainbow", "Spiro.Pal.Gold"};
#define SP_PAL_RANDOM 0
#define SP_PAL_ONE (SP_PALETTES + 1)

// ------------------------------------------------------------------------------------------------ the maths

struct sp_engine {
	int mode, n;
	bool planar;
	double ux[SP_OSC], uy[SP_OSC], wx[SP_OSC], wy[SP_OSC], amp[SP_OSC], dec[SP_OSC], axx[SP_OSC], axy[SP_OSC];
	double freq[SP_OSC];
	double damp, dt, extent;
	long steps, total;
	int ring_teeth, gear_teeth;
	double gear_r;
	double p[3];
};

static int sp_gcd(int a, int b)
{
	a = abs(a);
	b = abs(b);
	while (b) {
		int t = a % b;
		a = b;
		b = t;
	}
	return a ? a : 1;
}

static void sp_add(struct sp_engine *e, double a, double f, double ph, double ax, double ay)
{
	int k = e->n++;
	e->ux[k] = cos(ph);
	e->uy[k] = sin(ph);
	e->amp[k] = a;
	e->freq[k] = f;
	e->axx[k] = ax;
	e->axy[k] = ay;
}

static uint32_t sp_rand(uint32_t *s)
{
	uint32_t x = *s ? *s : 0x9e3779b9u;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return *s = x;
}

static double sp_randf(uint32_t *s)
{
	return (sp_rand(s) >> 8) / 16777216.0;
}

static void sp_build(struct sp_engine *e, int mode, const double *p, uint32_t seed)
{
	memset(e, 0, sizeof(*e));
	e->mode = mode;
	memcpy(e->p, p, sizeof(e->p));
	double period = 0.0;
	e->planar = true;
	switch (mode) {
	case SP_SPIRO:
	case SP_OUTER: {
		int rt = (int)p[1], gt = (int)p[0];
		if (mode == SP_SPIRO && gt > rt - 1)
			gt = rt - 1;
		e->ring_teeth = rt;
		e->gear_teeth = gt;
		double r = (double)gt / rt, d = p[2];
		e->gear_r = r;
		if (mode == SP_SPIRO) {
			sp_add(e, 1.0 - r, 1.0, 0.0, 0, 0);
			sp_add(e, d * r, -(1.0 - r) / r, 0.0, 0, 0);
			e->extent = fmax(1.0, 1.0 - r + d * r);
		} else {
			sp_add(e, 1.0 + r, 1.0, 0.0, 0, 0);
			sp_add(e, d * r, (1.0 + r) / r, M_PI, 0, 0);
			e->extent = fmax(1.0 + 2.0 * r, 1.0 + r + d * r);
		}
		period = 2.0 * M_PI * gt / sp_gcd(rt, gt);
		break;
	}
	case SP_HARMONO: {
		e->planar = false;
		e->damp = 0.0045;
		uint32_t s = seed;
		double fx = p[0], fy = p[1], det = p[2];
		sp_add(e, 0.62, fx, sp_randf(&s) * 2 * M_PI, 1, 0);
		sp_add(e, 0.62, fy * (1.0 + det), sp_randf(&s) * 2 * M_PI, 0, 1);
		sp_add(e, 0.38, fy, sp_randf(&s) * 2 * M_PI, 1, 0);
		sp_add(e, 0.38, fx * (1.0 - det), sp_randf(&s) * 2 * M_PI, 0, 1);
		e->extent = 1.0;
		break;
	}
	case SP_LISSA: {
		e->planar = false;
		// phase pi/(2b) (b reduced): never the flat back-and-forth curve that b*phase = 0 (mod pi) gives
		int bb = (int)p[1] / sp_gcd((int)p[0], (int)p[1]);
		sp_add(e, 1.0, p[0] + p[2] * 0.004, M_PI / (2.0 * bb), 1, 0);
		sp_add(e, 1.0, p[1], 0.0, 0, 1);
		e->extent = 1.0;
		period = p[2] == 0.0 ? 2.0 * M_PI : 0.0;
		break;
	}
	case SP_ROSE: {
		int nn = (int)p[0], dd = (int)p[1], g = sp_gcd(nn, dd);
		nn /= g;
		dd /= g;
		double k = (double)nn / dd, c = p[2];
		sp_add(e, c, 1.0, 0.0, 0, 0);
		sp_add(e, 0.5, 1.0 + k, 0.0, 0, 0);
		sp_add(e, 0.5, 1.0 - k, 0.0, 0, 0);
		e->extent = 1.0 + c;
		period = ((nn * dd) % 2 == 1 && c == 0.0 ? M_PI : 2.0 * M_PI) * dd;
		break;
	}
	case SP_EPI: {
		int sym = (int)p[0], count = (int)p[1];
		double a = 1.0;
		if (count > SP_OSC)
			count = SP_OSC;
		for (int j = 0; j < count; j++) {
			sp_add(e, a, 1.0 + j * sym * (j % 2 == 0 ? 1 : -1), 0.0, 0, 0);
			e->extent += a;
			a *= p[2];
		}
		period = 2.0 * M_PI;
		break;
	}
	}
	double maxf = 0.001;
	for (int k = 0; k < e->n; k++)
		maxf = fmax(maxf, fabs(e->freq[k]));
	e->dt = SP_MAX_ANGLE / maxf;
	double step_decay = exp(-e->damp * e->dt);
	for (int k = 0; k < e->n; k++) {
		e->wx[k] = cos(e->freq[k] * e->dt); // the only trig: once per pattern
		e->wy[k] = sin(e->freq[k] * e->dt);
		e->dec[k] = step_decay;
	}
	if (period > 0.0)
		e->total = lround(period / e->dt);
	else if (e->damp > 0.0)
		e->total = (long)ceil(log(40.0) / (e->damp * e->dt)); // pendulums down to 1/40
	else
		e->total = (long)ceil(2.0 * M_PI * 4.0 / e->dt);
	if (e->total < 1)
		e->total = 1;
}

static inline void sp_pen(const struct sp_engine *e, double *x, double *y)
{
	double px = 0.0, py = 0.0;
	if (e->planar) {
		for (int k = 0; k < e->n; k++) {
			px += e->amp[k] * e->ux[k];
			py += e->amp[k] * e->uy[k];
		}
	} else {
		for (int k = 0; k < e->n; k++) {
			double s = e->amp[k] * e->ux[k];
			px += s * e->axx[k];
			py += s * e->axy[k];
		}
	}
	*x = px;
	*y = py;
}

static inline void sp_advance(struct sp_engine *e)
{
	for (int k = 0; k < e->n; k++) {
		double x = e->ux[k], y = e->uy[k];
		e->ux[k] = x * e->wx[k] - y * e->wy[k];
		e->uy[k] = x * e->wy[k] + y * e->wx[k];
		e->amp[k] *= e->dec[k];
	}
	if ((++e->steps & 63) == 0) {
		for (int k = 0; k < e->n; k++) {
			double g = (3.0 - (e->ux[k] * e->ux[k] + e->uy[k] * e->uy[k])) * 0.5;
			e->ux[k] *= g;
			e->uy[k] *= g;
		}
	}
}

// how many times the pen goes over the same ground (dense patterns are drawn a little dimmer)
static double sp_density(const struct sp_engine *e)
{
	if (e->mode == SP_SPIRO || e->mode == SP_OUTER)
		return (double)(e->gear_teeth / sp_gcd(e->ring_teeth, e->gear_teeth));
	if (e->mode == SP_ROSE)
		return (double)((int)e->p[1] / sp_gcd((int)e->p[0], (int)e->p[1]));
	return 1.0;
}

// random settings that make a readable pattern (gears: 3-40 loops, at most 14 turns)
static void sp_random_params(int m, uint32_t *rng, double *out)
{
	for (int attempt = 0; attempt < 60; attempt++) {
		for (int k = 0; k < 3; k++) {
			const struct sp_param *s = &sp_params[m][k];
			double v = s->lo + sp_randf(rng) * (s->hi - s->lo);
			out[k] = round(v / s->step) * s->step;
		}
		if (m == SP_SPIRO || m == SP_OUTER) {
			int rt = (int)out[1], gt = (int)out[0];
			if (m == SP_SPIRO && gt > rt - 1)
				gt = rt - 1;
			int g = sp_gcd(rt, gt);
			if (rt / g < 3 || rt / g > 40 || gt / g > 14 || out[2] < 0.35)
				continue;
		} else if (m == SP_ROSE && (int)out[1] / sp_gcd((int)out[0], (int)out[1]) > 6) {
			continue;
		}
		break;
	}
}

// ------------------------------------------------------------------------------------------------ the source

struct spiro {
	obs_source_t *ctx;
	gs_effect_t *effect;
	gs_texrender_t *canvas[2];
	gs_texrender_t *overlay; // the gears, redrawn every frame
	bool have_overlay;
	int now;
	bool have;
	gs_vertbuffer_t *vb, *gvb;
	pthread_mutex_t lock;

	// settings
	uint32_t width, height;
	int pattern; // 0: random, 1..6: one design
	double params[SP_MODES][3];
	bool reroll;
	float draw_time, hold, fade_out, trail;
	int palette;
	struct vec4 colour;
	float thickness, glow;
	bool gears;
	int background;
	bool restart; // settings changed: start a new pattern

	// the pattern being drawn
	struct sp_engine eng;
	int phase; // 0 drawing, 1 holding, 2 fading out
	float timer;
	double acc;
	uint32_t rng;
	int cur_palette;
	float hue;
	float dim;
	float lx, ly; // last point drawn
	bool have_last;
	bool clear;
	float keep; // canvas fade this frame
	uint64_t frame;
	uint64_t wall; // when it last stepped (os clock)
	struct vec2 *pts;
	float *prog;
	size_t npts;
};

static const char *spiro_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Spiro");
}

static void sp_colour(const struct spiro *s, float t, float *rgb)
{
	if (s->cur_palette < 0) {
		rgb[0] = s->colour.x;
		rgb[1] = s->colour.y;
		rgb[2] = s->colour.z;
		return;
	}
	const float(*c)[3] = sp_pal[s->cur_palette];
	int n = s->cur_palette == 4 ? 6 : (s->cur_palette == 5 ? 4 : 5);
	float x = (t + s->hue);
	x = (x - floorf(x)) * (float)(n - 1);
	int i = (int)x;
	if (i >= n - 1)
		i = n - 2;
	float f = x - (float)i;
	for (int k = 0; k < 3; k++)
		rgb[k] = c[i][k] + (c[i + 1][k] - c[i][k]) * f;
}

static float sp_scale(const struct spiro *s)
{
	float m = (float)(s->width < s->height ? s->width : s->height);
	return m * 0.46f / (float)fmax(s->eng.extent, 0.001);
}

// a new pattern: random design and settings in random mode (or when asked), the set ones otherwise
static void sp_start(struct spiro *s)
{
	int m = s->pattern > 0 ? s->pattern - 1 : (int)(sp_rand(&s->rng) % SP_MODES);
	double p[3];
	if (s->pattern == 0 || s->reroll)
		sp_random_params(m, &s->rng, p);
	else
		memcpy(p, s->params[m], sizeof(p));
	sp_build(&s->eng, m, p, sp_rand(&s->rng));
	s->cur_palette = s->palette == SP_PAL_ONE ? -1
			 : s->palette == SP_PAL_RANDOM ? (int)(sp_rand(&s->rng) % SP_PALETTES)
						       : s->palette - 1;
	// a set design in set colours looks the same every time; anything random starts the colours anywhere
	bool fixed = s->pattern > 0 && !s->reroll && s->palette != SP_PAL_RANDOM;
	s->hue = fixed ? 0.0f : (float)sp_randf(&s->rng);
	s->dim = (float)fmin(1.0, fmax(0.6, sqrt(12.0 / sp_density(&s->eng))));
	s->phase = 0;
	s->timer = 0.0f;
	s->acc = 0.0;
	s->have_last = false;
	s->clear = true;
}

static void spiro_update(void *data, obs_data_t *st)
{
	struct spiro *s = data;
	pthread_mutex_lock(&s->lock);
	s->width = (uint32_t)obs_data_get_int(st, "spiro_width");
	s->height = (uint32_t)obs_data_get_int(st, "spiro_height");
	if (s->width < 16)
		s->width = 16;
	if (s->height < 16)
		s->height = 16;
	s->pattern = (int)obs_data_get_int(st, "spiro_pattern");
	if (s->pattern < 0 || s->pattern > SP_MODES)
		s->pattern = 0;
	for (int m = 0; m < SP_MODES; m++)
		for (int k = 0; k < 3; k++) {
			char key[64];
			snprintf(key, sizeof(key), "spiro_%s_%s", sp_mode_keys[m], sp_params[m][k].key);
			s->params[m][k] = obs_data_get_double(st, key);
		}
	s->reroll = obs_data_get_bool(st, "spiro_reroll");
	s->draw_time = (float)fmax(0.5, obs_data_get_double(st, "spiro_time"));
	s->hold = (float)obs_data_get_double(st, "spiro_hold");
	s->fade_out = (float)obs_data_get_double(st, "spiro_fade_out");
	s->trail = (float)obs_data_get_double(st, "spiro_trail");
	s->palette = (int)obs_data_get_int(st, "spiro_palette");
	vec4_from_rgba(&s->colour, (uint32_t)obs_data_get_int(st, "spiro_colour"));
	s->thickness = (float)fmax(0.3, obs_data_get_double(st, "spiro_thickness"));
	s->glow = (float)obs_data_get_double(st, "spiro_glow");
	s->gears = obs_data_get_bool(st, "spiro_gears");
	s->background = (int)obs_data_get_int(st, "spiro_background");
	s->restart = true;
	pthread_mutex_unlock(&s->lock);
}

static void spiro_defaults(obs_data_t *st)
{
	obs_data_set_default_int(st, "spiro_width", 1080);
	obs_data_set_default_int(st, "spiro_height", 1080);
	obs_data_set_default_int(st, "spiro_pattern", 0);
	for (int m = 0; m < SP_MODES; m++)
		for (int k = 0; k < 3; k++) {
			char key[64];
			snprintf(key, sizeof(key), "spiro_%s_%s", sp_mode_keys[m], sp_params[m][k].key);
			obs_data_set_default_double(st, key, sp_params[m][k].def);
		}
	obs_data_set_default_bool(st, "spiro_reroll", false);
	obs_data_set_default_double(st, "spiro_time", 20.0);
	obs_data_set_default_double(st, "spiro_hold", 3.0);
	obs_data_set_default_double(st, "spiro_fade_out", 1.5);
	obs_data_set_default_double(st, "spiro_trail", 0.0);
	obs_data_set_default_int(st, "spiro_palette", SP_PAL_RANDOM);
	obs_data_set_default_int(st, "spiro_colour", 0xFFFFC040);
	obs_data_set_default_double(st, "spiro_thickness", 2.5);
	obs_data_set_default_double(st, "spiro_glow", 0.5);
	obs_data_set_default_bool(st, "spiro_gears", false);
	obs_data_set_default_int(st, "spiro_background", 0);
}

static gs_vertbuffer_t *sp_make_vb(size_t segs)
{
	struct gs_vb_data *vd = gs_vbdata_create();
	vd->num = segs * 6;
	vd->points = bzalloc(vd->num * sizeof(struct vec3));
	vd->colors = bzalloc(vd->num * sizeof(uint32_t));
	vd->num_tex = 1;
	vd->tvarray = bzalloc(sizeof(struct gs_tvertarray));
	vd->tvarray[0].width = 4;
	vd->tvarray[0].array = bzalloc(vd->num * sizeof(struct vec4));
	return gs_vertexbuffer_create(vd, GS_DYNAMIC);
}

static void *spiro_create(obs_data_t *settings, obs_source_t *source)
{
	struct spiro *s = bzalloc(sizeof(struct spiro));
	s->ctx = source;
	pthread_mutex_init(&s->lock, NULL);
	s->rng = (uint32_t)(os_gettime_ns() ^ (uintptr_t)s) | 1u;
	s->pts = bzalloc((SP_SEGS + 1) * sizeof(struct vec2));
	s->prog = bzalloc((SP_SEGS + 1) * sizeof(float));
	s->effect = mt_load_effect("spiro.effect");
	obs_enter_graphics();
	s->canvas[0] = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	s->canvas[1] = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	s->overlay = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	s->vb = sp_make_vb(SP_SEGS);
	s->gvb = sp_make_vb(SP_GEAR_SEGS);
	obs_leave_graphics();
	spiro_update(s, settings);
	return s;
}

static void spiro_destroy(void *data)
{
	struct spiro *s = data;
	obs_enter_graphics();
	gs_vertexbuffer_destroy(s->vb);
	gs_vertexbuffer_destroy(s->gvb);
	gs_texrender_destroy(s->canvas[0]);
	gs_texrender_destroy(s->canvas[1]);
	gs_texrender_destroy(s->overlay);
	gs_effect_destroy(s->effect);
	obs_leave_graphics();
	pthread_mutex_destroy(&s->lock);
	bfree(s->pts);
	bfree(s->prog);
	bfree(s);
}

static uint32_t spiro_width(void *data)
{
	return ((struct spiro *)data)->width;
}

static uint32_t spiro_height(void *data)
{
	return ((struct spiro *)data)->height;
}

// one frame of time: advance the maths and collect the new stretch of line (in canvas pixels)
static void sp_step(struct spiro *s, float dt)
{
	s->npts = 0;
	s->keep = s->trail > 0.0f ? powf(0.01f, dt / s->trail) : 1.0f;
	float sc = sp_scale(s), cx = (float)s->width * 0.5f, cy = (float)s->height * 0.5f;
	switch (s->phase) {
	case 0: {
		long total = s->eng.total;
		s->acc += (double)total / s->draw_time * dt;
		long n = (long)s->acc;
		if (n > total - s->eng.steps)
			n = total - s->eng.steps;
		if (n > SP_SEGS)
			n = SP_SEGS; // (only at absurd speeds: the pattern then takes a little longer)
		s->acc -= (double)n;
		double x, y;
		if (!s->have_last) {
			sp_pen(&s->eng, &x, &y);
			s->lx = cx + (float)x * sc;
			s->ly = cy + (float)y * sc;
			s->have_last = true;
		}
		s->pts[0].x = s->lx;
		s->pts[0].y = s->ly;
		s->prog[0] = (float)s->eng.steps / (float)total;
		for (long i = 0; i < n; i++) {
			sp_advance(&s->eng);
			sp_pen(&s->eng, &x, &y);
			s->pts[i + 1].x = cx + (float)x * sc;
			s->pts[i + 1].y = cy + (float)y * sc;
			s->prog[i + 1] = (float)s->eng.steps / (float)total;
		}
		s->npts = n > 0 ? (size_t)n + 1 : 0;
		if (n > 0) {
			s->lx = s->pts[n].x;
			s->ly = s->pts[n].y;
		}
		if (s->eng.steps >= total) {
			s->phase = 1;
			s->timer = s->hold;
		}
		break;
	}
	case 1:
		s->timer -= dt;
		if (s->timer <= 0.0f) {
			s->phase = 2;
			s->timer = s->fade_out;
		}
		break;
	case 2:
		s->timer -= dt;
		if (s->fade_out > 0.0f)
			s->keep = fminf(s->keep, powf(0.005f, dt / s->fade_out));
		if (s->timer <= 0.0f)
			sp_start(s);
		break;
	}
}

// a capsule from a to b: 6 vertices; uv = (across, along, length, half width) in pixels
static void sp_capsule(struct gs_vb_data *vd, size_t at, float ax, float ay, float bx, float by, float hw, uint32_t col)
{
	struct vec4 *uv = vd->tvarray[0].array;
	float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
	float ux = len > 1e-4f ? dx / len : 1.0f, uy = len > 1e-4f ? dy / len : 0.0f;
	static const float along_k[6] = {0, 1, 0, 0, 1, 1}, across_k[6] = {-1, -1, 1, 1, -1, 1};
	for (int j = 0; j < 6; j++) {
		float along = along_k[j] > 0.5f ? len + hw : -hw;
		float across = across_k[j] * hw;
		vec3_set(&vd->points[at + j], ax + ux * along - uy * across, ay + uy * along + ux * across, 0.0f);
		vd->colors[at + j] = col;
		vec4_set(&uv[at + j], across, along, len, hw);
	}
}

static uint32_t sp_pack(const float *rgb, float a)
{
	uint32_t r = (uint32_t)(fminf(fmaxf(rgb[0], 0.0f), 1.0f) * 255.0f + 0.5f);
	uint32_t g = (uint32_t)(fminf(fmaxf(rgb[1], 0.0f), 1.0f) * 255.0f + 0.5f);
	uint32_t b = (uint32_t)(fminf(fmaxf(rgb[2], 0.0f), 1.0f) * 255.0f + 0.5f);
	uint32_t al = (uint32_t)(fminf(fmaxf(a, 0.0f), 1.0f) * 255.0f + 0.5f);
	return r | (g << 8) | (b << 16) | (al << 24);
}

static float sp_halo(const struct spiro *s)
{
	return s->thickness * 0.5f + s->glow * (5.0f + s->thickness * 2.0f);
}

static void sp_line_values(struct spiro *s, float core, float glow)
{
	mt_setf(s->effect, "core", core);
	mt_setf(s->effect, "glow", glow);
}

// the new stretch of line into the canvas (faded first, by trail or fade-out)
static void sp_paint(struct spiro *s)
{
	size_t segs = s->npts > 1 ? s->npts - 1 : 0;
	if (!segs && s->keep >= 1.0f && s->have && !s->clear)
		return; // nothing new and nothing fading: the canvas stays exactly as it is
	if (segs) {
		struct gs_vb_data *vd = gs_vertexbuffer_get_data(s->vb);
		float hw = sp_halo(s);
		for (size_t i = 0; i < segs; i++) {
			float rgb[3];
			sp_colour(s, s->prog[i + 1], rgb);
			sp_capsule(vd, i * 6, s->pts[i].x, s->pts[i].y, s->pts[i + 1].x, s->pts[i + 1].y, hw,
				   sp_pack(rgb, s->dim));
		}
		gs_vertexbuffer_flush(s->vb);
	}
	gs_texture_t *was = s->have && !s->clear ? gs_texrender_get_texture(s->canvas[s->now]) : NULL;
	int next = 1 - s->now;
	gs_texrender_reset(s->canvas[next]);
	if (!gs_texrender_begin(s->canvas[next], s->width, s->height))
		return;
	gs_ortho(0.0f, (float)s->width, 0.0f, (float)s->height, -100.0f, 100.0f);
	struct vec4 zero;
	vec4_zero(&zero);
	gs_clear(GS_CLEAR_COLOR, &zero, 0.0f, 0);
	gs_blend_state_push();
	if (was) {
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		mt_settex(s->effect, "image", was);
		mt_setf(s->effect, "keep", s->keep);
		while (gs_effect_loop(s->effect, "Fade"))
			gs_draw_sprite(was, 0, s->width, s->height);
	}
	if (segs) {
		// MAX: where the line crosses itself it stays its own colour instead of piling up into white
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ONE);
		gs_blend_op(GS_BLEND_OP_MAX);
		sp_line_values(s, s->thickness * 0.5f, s->glow);
		gs_load_vertexbuffer(s->vb);
		gs_load_indexbuffer(NULL);
		while (gs_effect_loop(s->effect, "Line"))
			gs_draw(GS_TRIS, 0, (uint32_t)(segs * 6));
		gs_load_vertexbuffer(NULL);
		gs_blend_op(GS_BLEND_OP_ADD);
	}
	gs_blend_state_pop();
	gs_texrender_end(s->canvas[next]);
	s->now = next;
	s->have = true;
	s->clear = false;
}

static size_t sp_gear_outline(struct gs_vb_data *vd, size_t at, float cx, float cy, float r, int teeth, float rot,
			      bool inner, uint32_t col)
{
	if (teeth < 3)
		teeth = 3;
	int seg = teeth * 4;
	if (at + (size_t)seg + 1 >= SP_GEAR_SEGS)
		return at;
	float depth = fminf(fmaxf(r * 0.06f, 2.0f), 7.0f) * (inner ? -1.0f : 1.0f);
	float px = 0, py = 0;
	for (int i = 0; i <= seg; i++) {
		float a = rot + 2.0f * (float)M_PI * (float)i / (float)seg;
		int q = i % 4;
		float rr = r + (q == 1 || q == 2 ? depth : 0.0f);
		float x = cx + cosf(a) * rr, y = cy + sinf(a) * rr;
		if (i > 0)
			sp_capsule(vd, (at++) * 6, px, py, x, y, 1.6f, col);
		px = x;
		py = y;
	}
	return at;
}

// the mechanism on top (not kept): ring and gear, or circles on circles, or the pendulum bobs; and the pen
static size_t sp_build_gears(struct spiro *s, float ox, float oy)
{
	struct gs_vb_data *vd = gs_vertexbuffer_get_data(s->gvb);
	const struct sp_engine *e = &s->eng;
	float sc = sp_scale(s), cx = ox + (float)s->width * 0.5f, cy = oy + (float)s->height * 0.5f;
	double px, py;
	sp_pen(e, &px, &py);
	float pen_x = cx + (float)px * sc, pen_y = cy + (float)py * sc;
	float rgb[3];
	sp_colour(s, (float)e->steps / (float)e->total, rgb);
	float soft[3] = {0.7f, 0.78f, 1.0f};
	uint32_t ring = sp_pack(soft, 0.4f), pen = sp_pack(rgb, 1.0f), arm = sp_pack(soft, 0.55f);
	size_t at = 0;
	switch (e->mode) {
	case SP_SPIRO:
	case SP_OUTER: {
		at = sp_gear_outline(vd, at, cx, cy, sc, e->ring_teeth, 0.0f, e->mode == SP_SPIRO, ring);
		float gx = cx + (float)(e->ux[0] * e->amp[0]) * sc, gy = cy + (float)(e->uy[0] * e->amp[0]) * sc;
		float rot = (float)atan2(e->uy[1], e->ux[1]);
		at = sp_gear_outline(vd, at, gx, gy, (float)e->gear_r * sc, e->gear_teeth, rot, false, sp_pack(rgb, 0.6f));
		sp_capsule(vd, (at++) * 6, gx, gy, pen_x, pen_y, 1.4f, arm);
		break;
	}
	case SP_ROSE:
	case SP_EPI: {
		float jx = cx, jy = cy;
		for (int k = 0; k < e->n && at + 80 < SP_GEAR_SEGS; k++) {
			float r = (float)e->amp[k] * sc;
			float nx = jx + (float)(e->ux[k] * e->amp[k]) * sc, ny = jy + (float)(e->uy[k] * e->amp[k]) * sc;
			if (r > 0.5f) {
				float qx = jx + r, qy = jy;
				for (int i = 1; i <= 72; i++) {
					float a = 2.0f * (float)M_PI * (float)i / 72.0f;
					float x = jx + cosf(a) * r, y = jy + sinf(a) * r;
					sp_capsule(vd, (at++) * 6, qx, qy, x, y, 1.1f, ring);
					qx = x;
					qy = y;
				}
				sp_capsule(vd, (at++) * 6, jx, jy, nx, ny, 1.3f, arm);
			}
			jx = nx;
			jy = ny;
		}
		break;
	}
	default: {
		float r = (float)e->extent * sc;
		sp_capsule(vd, (at++) * 6, pen_x, pen_y, pen_x, cy + r + 18.0f, 1.0f, arm);
		sp_capsule(vd, (at++) * 6, pen_x, pen_y, cx - r - 18.0f, pen_y, 1.0f, arm);
		sp_capsule(vd, (at++) * 6, pen_x, cy + r + 18.0f, pen_x, cy + r + 18.0f, 8.0f, pen);
		sp_capsule(vd, (at++) * 6, cx - r - 18.0f, pen_y, cx - r - 18.0f, pen_y, 8.0f, pen);
		break;
	}
	}
	sp_capsule(vd, (at++) * 6, pen_x, pen_y, pen_x, pen_y, 6.0f, pen);
	return at;
}

// the gears into their own layer (MAX, so the pieces of each outline do not show as dots where they meet)
static void sp_paint_gears(struct spiro *s)
{
	s->have_overlay = false;
	if (!s->gears)
		return;
	size_t n = sp_build_gears(s, 0.0f, 0.0f);
	gs_vertexbuffer_flush(s->gvb);
	gs_texrender_reset(s->overlay);
	if (!gs_texrender_begin(s->overlay, s->width, s->height))
		return;
	gs_ortho(0.0f, (float)s->width, 0.0f, (float)s->height, -100.0f, 100.0f);
	struct vec4 zero;
	vec4_zero(&zero);
	gs_clear(GS_CLEAR_COLOR, &zero, 0.0f, 0);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_ONE);
	gs_blend_op(GS_BLEND_OP_MAX);
	sp_line_values(s, 0.0f, 0.0f);
	gs_load_vertexbuffer(s->gvb);
	gs_load_indexbuffer(NULL);
	while (gs_effect_loop(s->effect, "Line"))
		gs_draw(GS_TRIS, 0, (uint32_t)(n * 6));
	gs_load_vertexbuffer(NULL);
	gs_blend_op(GS_BLEND_OP_ADD);
	gs_blend_state_pop();
	gs_texrender_end(s->overlay);
	s->have_overlay = true;
}

static void spiro_render(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct spiro *s = data;
	if (!s->effect || !s->vb)
		return;
	float dt = 0.0f;
	pthread_mutex_lock(&s->lock);
	bool step = mt_new_frame(&s->frame, &dt);
	uint64_t now = os_gettime_ns();
	// OBS's video clock moves every frame; should it stall (a starved machine), go by the real time instead
	if (!step && s->wall && now - s->wall > 100000000ULL) {
		step = true;
		dt = fminf((float)((now - s->wall) / 1e9), 0.5f);
	}
	if (step) {
		s->wall = now;
		if (s->restart) {
			s->restart = false;
			sp_start(s);
		}
		sp_step(s, dt);
		sp_paint(s);
		sp_paint_gears(s);
	}
	gs_texture_t *tex = s->have ? gs_texrender_get_texture(s->canvas[s->now]) : NULL;
	if (tex) {
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		struct vec4 bg;
		vec4_set(&bg, 0.0f, 0.0f, 0.0f, s->background == 1 ? 1.0f : 0.0f);
		mt_setv4(s->effect, "background", &bg);
		mt_settex(s->effect, "image", tex);
		while (gs_effect_loop(s->effect, "Draw"))
			gs_draw_sprite(tex, 0, s->width, s->height);
		gs_texture_t *ov = s->gears && s->have_overlay ? gs_texrender_get_texture(s->overlay) : NULL;
		if (ov) {
			vec4_zero(&bg);
			mt_setv4(s->effect, "background", &bg);
			mt_settex(s->effect, "image", ov);
			while (gs_effect_loop(s->effect, "Draw"))
				gs_draw_sprite(ov, 0, s->width, s->height);
		}
		gs_blend_state_pop();
	}
	pthread_mutex_unlock(&s->lock);
}

// ------------------------------------------------------------------------------------------------ settings

static bool sp_pattern_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *st)
{
	UNUSED_PARAMETER(p);
	int pat = (int)obs_data_get_int(st, "spiro_pattern");
	for (int m = 0; m < SP_MODES; m++)
		for (int k = 0; k < 3; k++) {
			char key[64];
			snprintf(key, sizeof(key), "spiro_%s_%s", sp_mode_keys[m], sp_params[m][k].key);
			obs_property_set_visible(obs_properties_get(props, key), pat == m + 1);
		}
	obs_property_set_visible(obs_properties_get(props, "spiro_reroll"), pat > 0);
	obs_property_set_visible(obs_properties_get(props, "spiro_colour"),
				 obs_data_get_int(st, "spiro_palette") == SP_PAL_ONE);
	return true;
}

static bool sp_next_clicked(obs_properties_t *props, obs_property_t *p, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(p);
	struct spiro *s = data;
	pthread_mutex_lock(&s->lock);
	s->restart = true;
	pthread_mutex_unlock(&s->lock);
	return false;
}

static obs_properties_t *spiro_properties(void *data)
{
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(props, "spiro_pattern", obs_module_text("Spiro.Pattern"),
						    OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Spiro.Random"), 0);
	for (int m = 0; m < SP_MODES; m++)
		obs_property_list_add_int(p, obs_module_text(sp_mode_names[m]), m + 1);
	obs_property_set_modified_callback(p, sp_pattern_changed);
	for (int m = 0; m < SP_MODES; m++)
		for (int k = 0; k < 3; k++) {
			const struct sp_param *sp = &sp_params[m][k];
			char key[64];
			snprintf(key, sizeof(key), "spiro_%s_%s", sp_mode_keys[m], sp->key);
			obs_properties_add_float_slider(props, key, obs_module_text(sp->label), sp->lo, sp->hi, sp->step);
		}
	obs_properties_add_bool(props, "spiro_reroll", obs_module_text("Spiro.Reroll"));
	p = obs_properties_add_float_slider(props, "spiro_time", obs_module_text("Spiro.Time"), 2.0, 600.0, 0.5);
	obs_property_float_set_suffix(p, " s");
	obs_property_set_long_description(p, obs_module_text("Spiro.Time.Tip"));
	p = obs_properties_add_float_slider(props, "spiro_hold", obs_module_text("Spiro.Hold"), 0.0, 60.0, 0.1);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "spiro_fade_out", obs_module_text("Spiro.FadeOut"), 0.0, 20.0, 0.1);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "spiro_trail", obs_module_text("Spiro.Trail"), 0.0, 30.0, 0.1);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "spiro_thickness", obs_module_text("Spiro.Thickness"), 0.5, 24.0, 0.1);
	obs_property_float_set_suffix(p, " px");
	obs_properties_add_float_slider(props, "spiro_glow", obs_module_text("Spiro.Glow"), 0.0, 1.0, 0.01);
	p = obs_properties_add_list(props, "spiro_palette", obs_module_text("Spiro.Colours"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Spiro.Pal.Random"), SP_PAL_RANDOM);
	for (int i = 0; i < SP_PALETTES; i++)
		obs_property_list_add_int(p, obs_module_text(sp_pal_names[i]), i + 1);
	obs_property_list_add_int(p, obs_module_text("Spiro.Pal.One"), SP_PAL_ONE);
	obs_property_set_modified_callback(p, sp_pattern_changed);
	obs_properties_add_color(props, "spiro_colour", obs_module_text("Spiro.Colour"));
	obs_properties_add_bool(props, "spiro_gears", obs_module_text("Spiro.Gears"));
	p = obs_properties_add_list(props, "spiro_background", obs_module_text("Spiro.Background"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Spiro.Background.Clear"), 0);
	obs_property_list_add_int(p, obs_module_text("Spiro.Background.Black"), 1);
	p = obs_properties_add_int(props, "spiro_width", obs_module_text("Spiro.Width"), 16, 4096, 1);
	obs_property_int_set_suffix(p, " px");
	p = obs_properties_add_int(props, "spiro_height", obs_module_text("Spiro.Height"), 16, 4096, 1);
	obs_property_int_set_suffix(p, " px");
	obs_properties_add_button2(props, "spiro_next", obs_module_text("Spiro.Next"), sp_next_clicked, data);
	return props;
}

struct obs_source_info mt_spiro = {
	.id = "dot_and_motion_spiro",
	.type = OBS_SOURCE_TYPE_INPUT,
	.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW,
	.icon_type = OBS_ICON_TYPE_CUSTOM,
	.get_name = spiro_name,
	.create = spiro_create,
	.destroy = spiro_destroy,
	.update = spiro_update,
	.get_width = spiro_width,
	.get_height = spiro_height,
	.video_render = spiro_render,
	.get_properties = spiro_properties,
	.get_defaults = spiro_defaults,
};
