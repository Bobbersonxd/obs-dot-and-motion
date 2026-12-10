// Beat Pop: on every beat of the sound, things pop up over the picture (a picture of your own, such as an emoji
// or a logo, or simple shapes), swell, drift and fade.
#include "common.h"
#include <math.h>
#include <string.h>

#define POPS_MAX 256

struct pop {
	float x, y, vx, vy, age, span, size, turn, spin, outline;
	struct vec4 colour;
};

struct pops {
	obs_source_t *ctx;
	gs_effect_t *effect;
	struct mt_ears ears;
	struct mt_beat beat;
	// the picture to pop: one of OBS's own image sources, kept out of sight (so any picture OBS can show
	// works, animated ones too), drawn into `image_tr` each frame
	obs_source_t *image_src;
	gs_texrender_t *image_tr;
	char *image_path;
	pthread_mutex_t lock; // the list of pops (made in the tick, drawn in the render)
	struct pop p[POPS_MAX];
	int count, waiting; // waiting: beats not yet turned into pops (their place needs the picture's size)
	uint32_t rng;
	uint64_t frame;
	int per_beat, shape, colours, where, style, mine, turn;
	float gain, size, life, rise, line;
	struct vec4 colour, my[4];
};

static const char *pops_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Pop");
}

static float rnd(struct pops *k)
{
	k->rng = k->rng * 1664525u + 1013904223u;
	return (float)(k->rng >> 8) / 16777216.0f;
}

static void drop_image(struct pops *k)
{
	if (k->image_src) {
		obs_source_dec_showing(k->image_src);
		obs_source_release(k->image_src);
		k->image_src = NULL;
	}
}

static void load_image(struct pops *k, const char *path)
{
	if (k->image_path && strcmp(k->image_path, path) == 0)
		return;
	drop_image(k);
	bfree(k->image_path);
	k->image_path = bstrdup(path);
	if (!*path)
		return;
	obs_data_t *d = obs_data_create();
	obs_data_set_string(d, "file", path);
	obs_data_set_bool(d, "unload", false);
	k->image_src = obs_source_create_private("image_source", "Beat Pop: picture", d);
	obs_data_release(d);
	if (k->image_src)
		obs_source_inc_showing(k->image_src);
}

// the picture as a texture (NULL: none, or not loaded)
static gs_texture_t *image_texture(struct pops *k, uint32_t *iw, uint32_t *ih)
{
	if (!k->image_src)
		return NULL;
	*iw = obs_source_get_width(k->image_src);
	*ih = obs_source_get_height(k->image_src);
	if (!*iw || !*ih)
		return NULL;
	float dt;
	if (mt_new_frame(&k->frame, &dt) || !gs_texrender_get_texture(k->image_tr)) {
		gs_texrender_reset(k->image_tr);
		if (!gs_texrender_begin(k->image_tr, *iw, *ih))
			return NULL;
		struct vec4 clear = {0};
		gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
		gs_ortho(0.0f, (float)*iw, 0.0f, (float)*ih, -100.0f, 100.0f);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		obs_source_video_render(k->image_src);
		gs_blend_state_pop();
		gs_texrender_end(k->image_tr);
	}
	return gs_texrender_get_texture(k->image_tr);
}

static void pops_update(void *data, obs_data_t *s)
{
	struct pops *k = data;
	k->per_beat = (int)obs_data_get_int(s, "pop_count");
	k->shape = (int)obs_data_get_int(s, "pop_shape");
	k->colours = (int)obs_data_get_int(s, "pop_colours");
	k->where = (int)obs_data_get_int(s, "pop_where");
	k->gain = (float)obs_data_get_double(s, "gain");
	k->size = (float)obs_data_get_double(s, "pop_size");
	k->life = (float)obs_data_get_double(s, "pop_life");
	k->rise = (float)obs_data_get_double(s, "pop_rise");
	vec4_from_rgba(&k->colour, (uint32_t)obs_data_get_int(s, "colour"));
	static const char *my[] = {"pop_colour1", "pop_colour2", "pop_colour3", "pop_colour4"};
	for (int i = 0; i < 4; i++)
		vec4_from_rgba(&k->my[i], (uint32_t)obs_data_get_int(s, my[i]) | 0xFF000000);
	k->mine = (int)obs_data_get_int(s, "pop_my_count");
	k->mine = k->mine < 1 ? 1 : k->mine > 4 ? 4 : k->mine;
	k->style = (int)obs_data_get_int(s, "pop_style");
	k->line = (float)obs_data_get_double(s, "pop_line") / 100.0f * 0.43f;
	if (!(k->life >= 0.1f))
		k->life = 0.1f;
	if (!(k->size >= 4.0f))
		k->size = 4.0f;
	if (k->per_beat < 1)
		k->per_beat = 1;
	mt_ears_update(&k->ears, s);
	load_image(k, obs_data_get_string(s, "pop_image"));
}

static void *pops_create(obs_data_t *settings, obs_source_t *source)
{
	struct pops *k = bzalloc(sizeof(*k));
	k->ctx = source;
	k->rng = 0x9E3779B9u ^ (uint32_t)(uintptr_t)k;
	pthread_mutex_init(&k->lock, NULL);
	mt_ears_init(&k->ears);
	k->effect = mt_load_effect("pop.effect");
	obs_enter_graphics();
	k->image_tr = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	pops_update(k, settings);
	return k;
}

static void pops_destroy(void *data)
{
	struct pops *k = data;
	mt_ears_free(&k->ears);
	obs_enter_graphics();
	gs_effect_destroy(k->effect);
	gs_texrender_destroy(k->image_tr);
	obs_leave_graphics();
	drop_image(k);
	bfree(k->image_path);
	pthread_mutex_destroy(&k->lock);
	bfree(k);
}

static void pops_tick(void *data, float seconds)
{
	struct pops *k = data;
	mt_ears_tick(&k->ears, seconds);
	float loud = fminf(1.0f, mt_ears_loudness(&k->ears) * k->gain);
	bool beat = mt_beat_step(&k->beat, loud, seconds);
	pthread_mutex_lock(&k->lock);
	if (beat && k->waiting < 4)
		k->waiting++;
	// move, turn and grow old
	int n = 0;
	for (int i = 0; i < k->count; i++) {
		struct pop p = k->p[i];
		p.age += seconds;
		if (p.age >= p.span)
			continue;
		p.x += p.vx * seconds;
		p.y += p.vy * seconds;
		p.turn += p.spin * seconds;
		k->p[n++] = p;
	}
	k->count = n;
	pthread_mutex_unlock(&k->lock);
}

// a bright colour from a hue (0..1)
static void bright(struct vec4 *c, float h)
{
	float r = fabsf(h * 6.0f - 3.0f) - 1.0f, g = 2.0f - fabsf(h * 6.0f - 2.0f), b = 2.0f - fabsf(h * 6.0f - 4.0f);
	vec4_set(c, fminf(fmaxf(r, 0.0f), 1.0f) * 0.85f + 0.15f, fminf(fmaxf(g, 0.0f), 1.0f) * 0.85f + 0.15f,
		 fminf(fmaxf(b, 0.0f), 1.0f) * 0.85f + 0.15f, 1.0f);
}

// ready-made mixes of colours (pop_colours 3..6): pastel, neon, warm, cool
static const uint32_t mixes[4][5] = {
	{0xFFB3BA, 0xFFDFBA, 0xFFFFBA, 0xBAFFC9, 0xBAE1FF},
	{0xFF00E6, 0x00F0FF, 0x39FF14, 0xFFF200, 0xFF5E00},
	{0xFF2D2D, 0xFF7A1A, 0xFFC21A, 0xFFE96B, 0xFF4F81},
	{0x2D6BFF, 0x1AC8FF, 0x7AF0E0, 0xFFFFFF, 0x8E6BFF},
};

static void pick_colour(struct pops *k, struct vec4 *c)
{
	if (k->colours == 1) {
		bright(c, rnd(k));
	} else if (k->colours == 2) { // one of the colours picked
		*c = k->my[(int)(rnd(k) * (float)k->mine) % k->mine];
	} else if (k->colours >= 3 && k->colours <= 6) {
		uint32_t rgb = mixes[k->colours - 3][(int)(rnd(k) * 5.0f) % 5];
		vec4_set(c, (float)(rgb >> 16 & 255) / 255.0f, (float)(rgb >> 8 & 255) / 255.0f, (float)(rgb & 255) / 255.0f, 1.0f);
	} else if (k->colours == 7) { // the rainbow, a step on with each one
		bright(c, (float)(k->turn++ % 12) / 12.0f);
	} else {
		*c = k->colour;
	}
}

static void spawn(struct pops *k, uint32_t w, uint32_t h)
{
	for (int j = 0; j < k->per_beat && k->count < POPS_MAX; j++) {
		struct pop *p = &k->p[k->count++];
		float x = rnd(k), y = rnd(k);
		if (k->where == 1) { // around the edges
			if (rnd(k) < 0.5f)
				x = x < 0.5f ? x * 0.3f : 1.0f - (1.0f - x) * 0.3f;
			else
				y = y < 0.5f ? y * 0.3f : 1.0f - (1.0f - y) * 0.3f;
		} else if (k->where == 2) { // near the middle
			x = 0.5f + (x - 0.5f) * 0.5f;
			y = 0.5f + (y - 0.5f) * 0.5f;
		}
		p->x = (0.06f + 0.88f * x) * (float)w;
		p->y = (0.08f + 0.84f * y) * (float)h;
		p->vx = (rnd(k) - 0.5f) * k->rise * 0.6f;
		p->vy = -k->rise * (0.6f + 0.8f * rnd(k));
		p->age = 0.0f;
		p->span = k->life * (0.7f + 0.6f * rnd(k));
		p->size = k->size * (0.6f + 0.7f * rnd(k));
		p->turn = (rnd(k) - 0.5f) * 0.6f;
		p->spin = (rnd(k) - 0.5f) * 1.2f;
		pick_colour(k, &p->colour);
		// filled in, outlined, or some of each
		p->outline = k->style == 1 || (k->style == 2 && rnd(k) < 0.5f) ? k->line : 0.0f;
	}
}

static void pops_render(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct pops *k = data;
	uint32_t w, h;
	// the picture as it is, and the pops over it
	obs_source_skip_video_filter(k->ctx);
	if (!mt_target_size(k->ctx, &w, &h) || !k->effect)
		return;
	pthread_mutex_lock(&k->lock);
	while (k->waiting > 0) {
		k->waiting--;
		spawn(k, w, h);
	}
	gs_effect_t *e = k->effect;
	uint32_t iw = 0, ih = 0;
	gs_texture_t *tex = image_texture(k, &iw, &ih);
	float ax = 1.0f, ay = 1.0f;
	if (tex) {
		if (iw > ih)
			ay = (float)ih / (float)iw;
		else
			ax = (float)iw / (float)ih;
	}
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	for (int i = 0; i < k->count; i++) {
		struct pop *p = &k->p[i];
		float t = p->age / p->span;
		// pops up (a little too far, then settles), keeps swelling slowly, and fades at the end
		float u = fminf(t / 0.12f, 1.0f) - 1.0f;
		float grow = (1.0f + 2.70158f * u * u * u + 1.70158f * u * u) * (1.0f + 0.25f * t);
		struct vec4 tint = p->colour;
		if (tex)
			vec4_set(&tint, 1.0f, 1.0f, 1.0f, 1.0f);
		tint.w = t < 0.65f ? 1.0f : fmaxf(0.0f, 1.0f - (t - 0.65f) / 0.35f);
		float s = p->size * grow;
		gs_matrix_push();
		gs_matrix_translate3f(p->x, p->y, 0.0f);
		gs_matrix_rotaa4f(0.0f, 0.0f, 1.0f, p->turn);
		gs_matrix_scale3f(s * ax, s * ay, 1.0f);
		gs_matrix_translate3f(-0.5f, -0.5f, 0.0f);
		// (OBS clears an effect's values after each technique: all of them, every time)
		mt_settex(e, "image", tex);
		mt_setf(e, "use_image", tex ? 1.0f : 0.0f);
		mt_setf(e, "shape", (float)k->shape);
		mt_setf(e, "outline", tex ? 0.0f : p->outline);
		mt_setv4(e, "tint", &tint);
		while (gs_effect_loop(e, "Draw"))
			gs_draw_sprite(tex, 0, 1, 1);
		gs_matrix_pop();
	}
	gs_blend_state_pop();
	pthread_mutex_unlock(&k->lock);
}

static bool colours_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	bool shapes = !*obs_data_get_string(s, "pop_image");
	obs_property_set_visible(obs_properties_get(props, "pop_shape"), shapes);
	obs_property_set_visible(obs_properties_get(props, "pop_colours"), shapes);
	long long colours = obs_data_get_int(s, "pop_colours"), mine = obs_data_get_int(s, "pop_my_count");
	obs_property_set_visible(obs_properties_get(props, "colour"), shapes && colours == 0);
	static const char *my[] = {"pop_colour1", "pop_colour2", "pop_colour3", "pop_colour4"};
	obs_property_set_visible(obs_properties_get(props, "pop_my_count"), shapes && colours == 2);
	for (int i = 0; i < 4; i++)
		obs_property_set_visible(obs_properties_get(props, my[i]), shapes && colours == 2 && i < mine);
	obs_property_set_visible(obs_properties_get(props, "pop_style"), shapes);
	obs_property_set_visible(obs_properties_get(props, "pop_line"), shapes && obs_data_get_int(s, "pop_style") != 0);
	return true;
}

static obs_properties_t *pops_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_path(props, "pop_image", obs_module_text("Pop.Image"), OBS_PATH_FILE,
						    "Pictures (*.png *.jpg *.jpeg *.gif *.webp *.bmp *.tga);;All files (*.*)", NULL);
	obs_property_set_modified_callback(p, colours_changed);
	static const char *shapes[] = {"Shape.Circle", "Shape.Square", "Shape.Diamond", "Shape.Hexagon",
				       "Shape.Triangle", "Shape.Plus",  "Shape.Ring",    "Shape.Star"};
	p = obs_properties_add_list(props, "pop_shape", obs_module_text("Pop.Shape"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	for (int i = 0; i < 8; i++)
		obs_property_list_add_int(p, obs_module_text(shapes[i]), i);
	obs_property_list_add_int(p, obs_module_text("Pop.Shape.Heart"), 8);
	p = obs_properties_add_list(props, "pop_colours", obs_module_text("Palette"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Pop.Colours.Random"), 1);
	obs_property_list_add_int(p, obs_module_text("Pop.Colours.Rainbow"), 7);
	obs_property_list_add_int(p, obs_module_text("Pop.Colours.Pastel"), 3);
	obs_property_list_add_int(p, obs_module_text("Pop.Colours.Neon"), 4);
	obs_property_list_add_int(p, obs_module_text("Pop.Colours.Warm"), 5);
	obs_property_list_add_int(p, obs_module_text("Pop.Colours.Cool"), 6);
	obs_property_list_add_int(p, obs_module_text("Pop.Colours.Mine"), 2);
	obs_property_list_add_int(p, obs_module_text("Palette.One"), 0);
	obs_property_set_modified_callback(p, colours_changed);
	obs_properties_add_color(props, "colour", obs_module_text("Colour"));
	p = obs_properties_add_int_slider(props, "pop_my_count", obs_module_text("Pop.Colours.Count"), 2, 4, 1);
	obs_property_set_modified_callback(p, colours_changed);
	static const char *my[] = {"pop_colour1", "pop_colour2", "pop_colour3", "pop_colour4"};
	static const char *my_text[] = {"Pop.Colour1", "Pop.Colour2", "Pop.Colour3", "Pop.Colour4"};
	for (int i = 0; i < 4; i++)
		obs_properties_add_color(props, my[i], obs_module_text(my_text[i]));
	p = obs_properties_add_list(props, "pop_style", obs_module_text("Pop.Style"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Pop.Style.Solid"), 0);
	obs_property_list_add_int(p, obs_module_text("Pop.Style.Outline"), 1);
	obs_property_list_add_int(p, obs_module_text("Pop.Style.Mix"), 2);
	obs_property_set_modified_callback(p, colours_changed);
	p = obs_properties_add_float_slider(props, "pop_line", obs_module_text("Pop.Line"), 5.0, 60.0, 1.0);
	obs_property_float_set_suffix(p, " %");
	obs_properties_add_int_slider(props, "pop_count", obs_module_text("Pop.Count"), 1, 20, 1);
	p = obs_properties_add_float_slider(props, "pop_size", obs_module_text("Pop.Size"), 10.0, 800.0, 1.0);
	obs_property_float_set_suffix(p, " px");
	p = obs_properties_add_float_slider(props, "pop_life", obs_module_text("Pop.Life"), 0.1, 10.0, 0.05);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "pop_rise", obs_module_text("Pop.Rise"), -600.0, 600.0, 1.0);
	obs_property_float_set_suffix(p, " px / s");
	p = obs_properties_add_list(props, "pop_where", obs_module_text("Pop.Where"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Pop.Where.Anywhere"), 0);
	obs_property_list_add_int(p, obs_module_text("Pop.Where.Edges"), 1);
	obs_property_list_add_int(p, obs_module_text("Pop.Where.Middle"), 2);
	mt_ears_properties(props);
	obs_properties_add_float_slider(props, "gain", obs_module_text("Sound.Gain"), 0.1, 4.0, 0.01);
	return props;
}

static void pops_defaults(obs_data_t *s)
{
	obs_data_set_default_string(s, "pop_image", "");
	obs_data_set_default_int(s, "pop_shape", 7); // stars
	obs_data_set_default_int(s, "pop_colours", 1);
	obs_data_set_default_int(s, "colour", 0xFFFFFF);
	// (OBS keeps colours as blue-green-red)
	obs_data_set_default_int(s, "pop_my_count", 3);
	obs_data_set_default_int(s, "pop_colour1", 0xFF4FD8); // purple
	obs_data_set_default_int(s, "pop_colour2", 0xFFE04F); // light blue
	obs_data_set_default_int(s, "pop_colour3", 0x4FE9FF); // yellow
	obs_data_set_default_int(s, "pop_colour4", 0xFFFFFF);
	obs_data_set_default_int(s, "pop_style", 0);
	obs_data_set_default_double(s, "pop_line", 22.0);
	obs_data_set_default_int(s, "pop_count", 3);
	obs_data_set_default_double(s, "pop_size", 120.0);
	obs_data_set_default_double(s, "pop_life", 1.0);
	obs_data_set_default_double(s, "pop_rise", 60.0);
	obs_data_set_default_int(s, "pop_where", 0);
	// (out of the box: the beat of whatever the computer is playing)
	obs_data_set_default_bool(s, "listen_desktop", true);
	obs_data_set_default_string(s, "audio_source", "");
	obs_data_set_default_bool(s, "bass", true);
	obs_data_set_default_double(s, "gain", 1.0);
}

struct obs_source_info mt_pop = {
	.id = "motion_trail_pop",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = pops_name,
	.create = pops_create,
	.destroy = pops_destroy,
	.update = pops_update,
	.video_tick = pops_tick,
	.video_render = pops_render,
	.get_properties = pops_properties,
	.get_defaults = pops_defaults,
};
