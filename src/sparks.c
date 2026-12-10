// Sparks: movement throws off glowing sparks that fly out, fall (or rise) and burn out.
// As in Flying Dots, the graphics card makes a small picture of where things move, read back a frame later;
// the CPU throws and moves the sparks, and they are drawn as streaks added on as light.
#include "common.h"
#include <math.h>

#define SPARKS_MAX 6000
#define SPARK_CELL 8.0f // pixels per cell of the movement picture

struct spark {
	float x, y, vx, vy, life, span;
	uint8_t r, g, b;
};

struct sparks {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect; // sparks.effect
	gs_effect_t *mfx;    // motion-trail.effect
	gs_texrender_t *cur, *cells;
	gs_stagesurf_t *stage[2];
	int staged;
	struct mt_memory mem;
	gs_vertbuffer_t *vb;
	struct spark *p;
	int count;
	uint32_t w, h, cols, rows;
	uint64_t frame;
	uint32_t rng;
	float amount, speed, gravity, life, spark_size, sensitivity, backdrop;
	float burst;     // how strongly a Trigger on this source adds to the sparks (0: not at all)
	int trig_beats;  // the Trigger's beats so far, as of last frame
	bool trig_known;
	float palette, one_colour;
	struct vec4 colour;
};

static const char *sparks_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Sparks");
}

static void sparks_update(void *data, obs_data_t *s)
{
	struct sparks *k = data;
	mt_follow_update(&k->follow, s);
	k->amount = (float)obs_data_get_double(s, "spark_amount");
	k->burst = (float)obs_data_get_double(s, "spark_burst");
	k->speed = (float)obs_data_get_double(s, "spark_speed");
	k->gravity = (float)obs_data_get_double(s, "gravity");
	k->life = (float)obs_data_get_double(s, "spark_life");
	k->spark_size = (float)obs_data_get_double(s, "spark_size");
	k->sensitivity = (float)obs_data_get_double(s, "sensitivity");
	k->mem.steady = obs_data_get_bool(s, "steady");
	k->backdrop = (float)obs_data_get_int(s, "spark_backdrop");
	long long pal = obs_data_get_int(s, "palette");
	k->one_colour = pal == 1 ? 1.0f : 0.0f;
	k->palette = pal >= 2 ? (float)(pal - 1) : 0.0f;
	vec4_from_rgba(&k->colour, (uint32_t)obs_data_get_int(s, "colour"));
	if (!(k->life >= 0.1f))
		k->life = 0.1f;
	if (!(k->spark_size >= 1.0f))
		k->spark_size = 1.0f;
	if (!(k->sensitivity >= 0.0f))
		k->sensitivity = 0.0f;
	if (k->sensitivity > 1.0f)
		k->sensitivity = 1.0f;
}

static void *sparks_create(obs_data_t *settings, obs_source_t *source)
{
	struct sparks *k = bzalloc(sizeof(*k));
	k->ctx = source;
	k->staged = -1;
	k->rng = 0x2545f491u;
	k->p = bzalloc(SPARKS_MAX * sizeof(struct spark));
	k->effect = mt_load_effect("sparks.effect");
	k->mfx = mt_load_effect("motion-trail.effect");
	obs_enter_graphics();
	k->cur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	k->cells = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	struct gs_vb_data *vd = gs_vbdata_create();
	vd->num = SPARKS_MAX * 6;
	vd->points = bzalloc(vd->num * sizeof(struct vec3));
	vd->colors = bzalloc(vd->num * sizeof(uint32_t));
	vd->num_tex = 1;
	vd->tvarray = bzalloc(sizeof(struct gs_tvertarray));
	vd->tvarray[0].width = 2;
	vd->tvarray[0].array = bzalloc(vd->num * sizeof(struct vec2));
	k->vb = gs_vertexbuffer_create(vd, GS_DYNAMIC);
	obs_leave_graphics();
	mt_memory_init(&k->mem);
	sparks_update(k, settings);
	return k;
}

static void free_stages(struct sparks *k)
{
	for (int i = 0; i < 2; i++) {
		gs_stagesurface_destroy(k->stage[i]);
		k->stage[i] = NULL;
	}
	k->staged = -1;
}

static void sparks_destroy(void *data)
{
	struct sparks *k = data;
	obs_enter_graphics();
	free_stages(k);
	gs_vertexbuffer_destroy(k->vb);
	gs_effect_destroy(k->effect);
	gs_effect_destroy(k->mfx);
	gs_texrender_destroy(k->cur);
	gs_texrender_destroy(k->cells);
	obs_leave_graphics();
	mt_memory_free(&k->mem);
	bfree(k->p);
	mt_follow_free(&k->follow);
	bfree(k);
}

static void sparks_reset(void *data)
{
	struct sparks *k = data;
	k->count = 0;
	k->mem.fresh = true;
}

static float rnd(struct sparks *k)
{
	k->rng ^= k->rng << 13;
	k->rng ^= k->rng >> 17;
	k->rng ^= k->rng << 5;
	return (float)(k->rng & 0xffffff) / (float)0x1000000;
}

static void simulate(struct sparks *k, const uint8_t *px, uint32_t line, float dt)
{
	// move and burn
	int n = 0;
	float drag = expf(-0.8f * dt);
	for (int i = 0; i < k->count; i++) {
		struct spark s = k->p[i];
		s.life -= dt / s.span;
		if (s.life <= 0.0f)
			continue;
		s.vx *= drag;
		s.vy = s.vy * drag + k->gravity * dt;
		s.x += s.vx * dt;
		s.y += s.vy * dt;
		if (s.x < -50.0f || s.y < -50.0f || s.x > (float)k->w + 50.0f || s.y > (float)k->h + 50.0f)
			continue;
		k->p[n++] = s;
	}
	k->count = n;
	// with a Trigger on this source (and "Bursts with the Trigger" up): more sparks while it is set off, and a
	// burst from all over the picture at the moment it goes off
	float boost = 1.0f;
	struct mt_trigger_out trig;
	if (k->burst > 0.0f && mt_trigger_find(obs_filter_get_parent(k->ctx), k->follow.name, &trig)) {
		boost += k->burst * 2.0f * trig.sound;
		// (a beat: the sound jumping up, however loud it is overall)
		bool bang = k->trig_known && trig.beats != k->trig_beats;
		k->trig_beats = trig.beats;
		k->trig_known = true;
		for (int i = bang ? (int)(k->burst * 150.0f) : 0; i > 0 && k->count < SPARKS_MAX; i--) {
			uint32_t x = (uint32_t)(rnd(k) * (float)k->cols), y = (uint32_t)(rnd(k) * (float)k->rows);
			x = x < k->cols ? x : k->cols - 1;
			y = y < k->rows ? y : k->rows - 1;
			const uint8_t *c = px + (size_t)y * line + (size_t)x * 4;
			struct spark *s = &k->p[k->count++];
			float a = rnd(k) * 6.2831853f, v = k->speed * 1.6f * (0.3f + 0.7f * rnd(k));
			s->x = ((float)x + rnd(k)) * SPARK_CELL;
			s->y = ((float)y + rnd(k)) * SPARK_CELL;
			s->vx = cosf(a) * v;
			s->vy = sinf(a) * v - k->speed * 0.5f;
			s->life = 1.0f;
			s->span = k->life * (0.5f + rnd(k));
			s->r = (uint8_t)fminf(255.0f, c[0] * 0.6f + 110.0f);
			s->g = (uint8_t)fminf(255.0f, c[1] * 0.6f + 110.0f);
			s->b = (uint8_t)fminf(255.0f, c[2] * 0.6f + 110.0f);
		}
	}
	// throw new ones where things move (each moving cell has a chance, more for more movement)
	for (uint32_t y = 0; y < k->rows; y++)
		for (uint32_t x = 0; x < k->cols; x++) {
			const uint8_t *c = px + (size_t)y * line + (size_t)x * 4;
			float m = (float)c[3] / 255.0f;
			if (m < 0.25f)
				continue;
			float want = k->amount * 6.0f * m * dt * boost;
			while (want > 0.0f && k->count < SPARKS_MAX) {
				if (want < 1.0f && rnd(k) > want)
					break;
				want -= 1.0f;
				struct spark *s = &k->p[k->count++];
				float a = rnd(k) * 6.2831853f, v = k->speed * (0.3f + 0.7f * rnd(k));
				s->x = ((float)x + rnd(k)) * SPARK_CELL;
				s->y = ((float)y + rnd(k)) * SPARK_CELL;
				s->vx = cosf(a) * v;
				s->vy = sinf(a) * v - k->speed * 0.3f;
				s->life = 1.0f;
				s->span = k->life * (0.5f + rnd(k));
				// sparks are hot: the cell's colour, brightened
				s->r = (uint8_t)fminf(255.0f, c[0] * 0.6f + 110.0f);
				s->g = (uint8_t)fminf(255.0f, c[1] * 0.6f + 110.0f);
				s->b = (uint8_t)fminf(255.0f, c[2] * 0.6f + 110.0f);
			}
		}
}

static size_t build(struct sparks *k)
{
	struct gs_vb_data *vd = gs_vertexbuffer_get_data(k->vb);
	struct vec2 *uv = vd->tvarray[0].array;
	static const float u[6] = {0, 1, 0, 0, 1, 1}, v[6] = {0, 0, 1, 1, 0, 1};
	for (int i = 0; i < k->count; i++) {
		struct spark *s = &k->p[i];
		float sp = sqrtf(s->vx * s->vx + s->vy * s->vy);
		float dx = sp > 1.0f ? s->vx / sp : 1.0f, dy = sp > 1.0f ? s->vy / sp : 0.0f;
		// a streak: as long as the last 1/30 s of flight, never shorter than it is wide
		float half_w = k->spark_size * (0.4f + 0.6f * s->life);
		float half_l = fmaxf(half_w, sp * 0.02f);
		uint32_t a = (uint32_t)(fminf(fmaxf(s->life, 0.0f), 1.0f) * 255.0f);
		uint32_t col = (uint32_t)s->r | ((uint32_t)s->g << 8) | ((uint32_t)s->b << 16) | (a << 24);
		for (int j = 0; j < 6; j++) {
			float along = (u[j] * 2.0f - 1.0f) * half_l, across = (v[j] * 2.0f - 1.0f) * half_w;
			size_t at = (size_t)i * 6 + (size_t)j;
			vec3_set(&vd->points[at], s->x + dx * along - dy * across, s->y + dy * along + dx * across, 0.0f);
			vd->colors[at] = col;
			vec2_set(&uv[at], u[j], v[j]);
		}
	}
	return (size_t)k->count;
}

static void set_common(struct sparks *k)
{
	gs_effect_t *e = k->effect;
	mt_setv2(e, "size", (float)k->w, (float)k->h);
	mt_setv2(e, "grid", (float)k->cols, (float)k->rows);
	mt_setf(e, "pitch", SPARK_CELL);
	mt_setf(e, "backdrop", k->backdrop);
	mt_setf(e, "palette_id", k->palette);
	mt_setf(e, "one_colour", k->one_colour);
	mt_setv4(e, "colour", &k->colour);
}

static void sparks_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct sparks *k = data;
	uint32_t w, h;
	if (!mt_target_size(k->ctx, &w, &h) || !k->effect || !k->mfx || !k->vb) {
		obs_source_skip_video_filter(k->ctx);
		return;
	}
	uint32_t cols = (uint32_t)ceilf((float)w / SPARK_CELL), rows = (uint32_t)ceilf((float)h / SPARK_CELL);
	if (w != k->w || h != k->h || !k->stage[0]) {
		free_stages(k);
		k->w = w;
		k->h = h;
		k->cols = cols;
		k->rows = rows;
		k->count = 0;
		k->mem.fresh = true;
		k->mem.have = false;
		k->stage[0] = gs_stagesurface_create(cols, rows, GS_RGBA);
		k->stage[1] = gs_stagesurface_create(cols, rows, GS_RGBA);
	}
	float dt = 0.0f;
	if (mt_new_frame(&k->frame, &dt) && mt_take_picture(k->ctx, k->cur, w, h)) {
		gs_texture_t *pic = gs_texrender_get_texture(k->cur);
		mt_memory_step(&k->mem, k->mfx, pic, w, h, dt, 0.3f, k->sensitivity);
		gs_texture_t *mem = mt_memory_texture(&k->mem);
		if (k->staged >= 0) {
			uint8_t *px;
			uint32_t line;
			if (gs_stagesurface_map(k->stage[k->staged], &px, &line)) {
				simulate(k, px, line, dt);
				gs_stagesurface_unmap(k->stage[k->staged]);
			}
		}
		if (mem) {
			set_common(k);
			mt_settex(k->effect, "image", pic);
			mt_settex(k->effect, "state", mem);
			if (mt_draw_into(k->cells, cols, rows, k->effect, "Slots", pic)) {
				int next = k->staged == 0 ? 1 : 0;
				gs_stage_texture(k->stage[next], gs_texrender_get_texture(k->cells));
				k->staged = next;
			}
		}
	}
	gs_texture_t *pic = gs_texrender_get_texture(k->cur);
	if (!pic)
		return;
	size_t n = build(k);
	gs_vertexbuffer_flush(k->vb);
	gs_effect_t *e = k->effect;
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	set_common(k);
	mt_settex(e, "image", pic);
	while (gs_effect_loop(e, "Back"))
		gs_draw_sprite(pic, 0, w, h);
	if (n) {
		// sparks are light: added on
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ONE);
		set_common(k);
		gs_load_vertexbuffer(k->vb);
		gs_load_indexbuffer(NULL);
		while (gs_effect_loop(e, "Sparks"))
			gs_draw(GS_TRIS, 0, (uint32_t)(n * 6));
		gs_load_vertexbuffer(NULL);
	}
	gs_blend_state_pop();
}

static bool palette_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	obs_property_set_visible(obs_properties_get(props, "colour"), obs_data_get_int(s, "palette") == 1);
	return true;
}

static obs_properties_t *sparks_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_properties_add_float_slider(props, "spark_amount", obs_module_text("Sparks.Amount"), 0.0, 5.0, 0.01);
	obs_property_t *p = obs_properties_add_float_slider(props, "spark_speed", obs_module_text("Sparks.Speed"), 0.0, 1500.0, 1.0);
	obs_property_float_set_suffix(p, " px / s");
	p = obs_properties_add_float_slider(props, "gravity", obs_module_text("Sparks.Gravity"), -1500.0, 1500.0, 1.0);
	obs_property_float_set_suffix(p, " px / s²");
	p = obs_properties_add_float_slider(props, "spark_life", obs_module_text("Sparks.Life"), 0.1, 5.0, 0.05);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "spark_size", obs_module_text("Sparks.Size"), 1.0, 20.0, 0.5);
	obs_property_float_set_suffix(p, " px");
	obs_properties_add_float_slider(props, "sensitivity", obs_module_text("Sensitivity"), 0.0, 1.0, 0.01);
	obs_properties_add_bool(props, "steady", obs_module_text("Steady"));
	p = obs_properties_add_float_slider(props, "spark_burst", obs_module_text("Sparks.Burst"), 0.0, 5.0, 0.01);
	obs_property_set_long_description(p, obs_module_text("Sparks.Burst.Tip"));
	p = obs_properties_add_list(props, "palette", obs_module_text("Palette"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Palette.Source"), 0);
	obs_property_list_add_int(p, obs_module_text("Palette.One"), 1);
	mt_add_palettes(p, 2);
	obs_property_set_modified_callback(p, palette_changed);
	obs_properties_add_color(props, "colour", obs_module_text("Colour"));
	p = obs_properties_add_list(props, "spark_backdrop", obs_module_text("Sparks.Behind"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Outline.Background.Picture"), 0);
	obs_property_list_add_int(p, obs_module_text("Outline.Background.Dark"), 1);
	obs_property_list_add_int(p, obs_module_text("Outline.Background.None"), 2);
	mt_follow_property(props);
	return props;
}

static void sparks_defaults(obs_data_t *s)
{
	obs_data_set_default_double(s, "spark_amount", 1.0);
	obs_data_set_default_double(s, "spark_burst", 0.0);
	obs_data_set_default_double(s, "spark_speed", 300.0);
	obs_data_set_default_double(s, "gravity", 500.0);
	obs_data_set_default_double(s, "spark_life", 1.0);
	obs_data_set_default_double(s, "spark_size", 3.0);
	obs_data_set_default_double(s, "sensitivity", 0.5);
	obs_data_set_default_bool(s, "steady", true);
	obs_data_set_default_int(s, "palette", 2); // Thermal: sparks cool from white through orange to red
	obs_data_set_default_int(s, "colour", 0xFFFFFF);
	obs_data_set_default_int(s, "spark_backdrop", 0);
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void sparks_render(void *data, gs_effect_t *unused)
{
	struct sparks *k = data;
	if (mt_follow_begin(&k->follow, k->ctx)) {
		sparks_draw(data, unused);
		mt_follow_end(&k->follow, k->ctx, gs_texrender_get_texture(k->cur));
	} else {
		sparks_draw(data, unused);
	}
}

struct obs_source_info mt_sparks = {
	.id = "motion_trail_sparks",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = sparks_name,
	.create = sparks_create,
	.destroy = sparks_destroy,
	.update = sparks_update,
	.show = sparks_reset,
	.video_render = sparks_render,
	.get_properties = sparks_properties,
	.get_defaults = sparks_defaults,
};
