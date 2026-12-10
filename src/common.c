#include "common.h"
#include <stdio.h>
#include <math.h>
#include <string.h>

gs_effect_t *mt_load_effect(const char *file)
{
	char *path = obs_module_file(file);
	char *err = NULL;
	obs_enter_graphics();
	gs_effect_t *e = path ? gs_effect_create_from_file(path, &err) : NULL;
	obs_leave_graphics();
	if (!e)
		blog(LOG_ERROR, "[dot-and-motion] the shader %s did not load (%s): %s", file, path ? path : "file not found",
		     err ? err : "");
	bfree(err);
	bfree(path);
	return e;
}

void mt_setf(gs_effect_t *e, const char *name, float v)
{
	gs_eparam_t *p = gs_effect_get_param_by_name(e, name);
	if (p)
		gs_effect_set_float(p, v);
}

void mt_setv2(gs_effect_t *e, const char *name, float x, float y)
{
	gs_eparam_t *p = gs_effect_get_param_by_name(e, name);
	struct vec2 v;
	vec2_set(&v, x, y);
	if (p)
		gs_effect_set_vec2(p, &v);
}

void mt_setv4(gs_effect_t *e, const char *name, const struct vec4 *v)
{
	gs_eparam_t *p = gs_effect_get_param_by_name(e, name);
	if (p)
		gs_effect_set_vec4(p, v);
}

void mt_settex(gs_effect_t *e, const char *name, gs_texture_t *t)
{
	gs_eparam_t *p = gs_effect_get_param_by_name(e, name);
	if (p)
		gs_effect_set_texture(p, t);
}

bool mt_target_size(obs_source_t *ctx, uint32_t *w, uint32_t *h)
{
	obs_source_t *target = obs_filter_get_target(ctx);
	*w = target ? obs_source_get_base_width(target) : 0;
	*h = target ? obs_source_get_base_height(target) : 0;
	return *w && *h;
}

bool mt_take_picture(obs_source_t *ctx, gs_texrender_t *tr, uint32_t w, uint32_t h)
{
	gs_texrender_reset(tr);
	if (!obs_source_process_filter_begin(ctx, GS_RGBA, OBS_NO_DIRECT_RENDERING))
		return false;
	bool ok = gs_texrender_begin(tr, w, h);
	if (ok) {
		struct vec4 clear = {0};
		gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
		gs_ortho(0.0f, (float)w, 0.0f, (float)h, -100.0f, 100.0f);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		obs_source_process_filter_end(ctx, obs_get_base_effect(OBS_EFFECT_DEFAULT), w, h);
		gs_blend_state_pop();
		gs_texrender_end(tr);
	}
	return ok;
}

bool mt_draw_into(gs_texrender_t *tr, uint32_t w, uint32_t h, gs_effect_t *e, const char *technique, gs_texture_t *t)
{
	gs_texrender_reset(tr);
	if (!gs_texrender_begin(tr, w, h))
		return false;
	gs_ortho(0.0f, (float)w, 0.0f, (float)h, -100.0f, 100.0f);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
	while (gs_effect_loop(e, technique))
		gs_draw_sprite(t, 0, w, h);
	gs_blend_state_pop();
	gs_texrender_end(tr);
	return true;
}

bool mt_new_frame(uint64_t *last, float *dt)
{
	uint64_t frame = obs_get_video_frame_time();
	if (frame == *last)
		return false;
	float d = *last && frame > *last ? (float)((frame - *last) / 1e9) : 0.0f;
	*dt = d > 0.5f ? 0.5f : d;
	*last = frame;
	return true;
}

void mt_add_palettes(obs_property_t *list, int first_value)
{
	static const char *names[MT_PALETTES] = {"Palette.Thermal",  "Palette.Neon",   "Palette.Duotone",
						 "Palette.Terminal", "Palette.Matrix", "Palette.Amber"};
	for (int i = 0; i < MT_PALETTES; i++)
		obs_property_list_add_int(list, obs_module_text(names[i]), first_value + i);
}

void mt_memory_init(struct mt_memory *m)
{
	m->fresh = true;
	obs_enter_graphics();
	// (half floats: a slow fade takes off tiny amounts each frame, which 8 bits per colour would lose)
	m->state[0] = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	m->state[1] = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	for (int i = 0; i < MT_LEVELS; i++)
		m->small[i] = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	m->heart[0] = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	m->heart[1] = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	obs_leave_graphics();
}

void mt_memory_free(struct mt_memory *m)
{
	obs_enter_graphics();
	gs_texrender_destroy(m->state[0]);
	gs_texrender_destroy(m->state[1]);
	for (int i = 0; i < MT_LEVELS; i++)
		gs_texrender_destroy(m->small[i]);
	gs_texrender_destroy(m->heart[0]);
	gs_texrender_destroy(m->heart[1]);
	obs_leave_graphics();
}

gs_texture_t *mt_memory_texture(struct mt_memory *m)
{
	return m->have ? gs_texrender_get_texture(m->state[m->now]) : NULL;
}

void mt_memory_step(struct mt_memory *m, gs_effect_t *e, gs_texture_t *pic, uint32_t w, uint32_t h, float dt, float fade,
		    float sensitivity)
{
	gs_texture_t *was = gs_texrender_get_texture(m->state[m->now]);
	if (!pic)
		return;
	if (!was)
		m->fresh = true;
	if (m->fresh)
		m->age = 0.0f;
	m->age += dt;

	// (OBS forgets every value after each pass, and its OpenGL side wants them all set: these first)
	float fade_k = 3.0f * dt / (fade < 0.1f ? 0.1f : fade);
#define MT_BASE()                                                   \
	do {                                                        \
		mt_setf(e, "steady", 0.0f);                         \
		mt_setf(e, "far_first", 0.0f);                      \
		mt_setf(e, "aspect", (float)w / (float)h);          \
		mt_setf(e, "fade_k", fade_k);                       \
		mt_setf(e, "still", 0.2f * powf(0.0625f, sensitivity)); \
	} while (0)
	// how much of the picture changed, and where (only needed for the two settings)
	gs_texture_t *sums = NULL, *heart = NULL;
	if (!m->fresh && (m->steady || m->far_first)) {
		mt_setv2(e, "texel", 1.0f / MT_SMALL_W, 1.0f / MT_SMALL_H);
		MT_BASE();
		mt_settex(e, "image", pic);
		mt_settex(e, "state", was);
		uint32_t sw = MT_SMALL_W, sh = MT_SMALL_H;
		bool ok = mt_draw_into(m->small[0], sw, sh, e, "Change", pic);
		for (int i = 1; ok && i < MT_LEVELS; i++) {
			gs_texture_t *t = gs_texrender_get_texture(m->small[i - 1]);
			sw = sw > 1 ? sw / 2 : 1;
			sh = sh > 1 ? sh / 2 : 1;
			MT_BASE();
			mt_settex(e, "image", t);
			ok = mt_draw_into(m->small[i], sw, sh, e, "Half", t);
		}
		sums = ok ? gs_texrender_get_texture(m->small[MT_LEVELS - 1]) : NULL;
		if (sums && m->far_first) {
			gs_texture_t *hw = gs_texrender_get_texture(m->heart[m->hnow]);
			MT_BASE();
			mt_settex(e, "sums", sums);
			mt_settex(e, "state", hw && m->hhave ? hw : sums);
			mt_setf(e, "first", hw && m->hhave ? 0.0f : 1.0f);
			mt_setf(e, "heart_rate", 1.0f - expf(-dt / 0.5f));
			if (mt_draw_into(m->heart[1 - m->hnow], 1, 1, e, "Heart", sums)) {
				m->hnow = 1 - m->hnow;
				m->hhave = true;
				heart = gs_texrender_get_texture(m->heart[m->hnow]);
			}
		}
	}
	if (m->fresh)
		m->hhave = false;

	mt_setv2(e, "texel", 1.0f / (float)w, 1.0f / (float)h);
	mt_settex(e, "image", pic);
	mt_settex(e, "state", m->fresh ? pic : was);
	mt_settex(e, "sums", sums ? sums : pic);
	mt_settex(e, "heart", heart ? heart : pic);
	mt_setf(e, "steady", sums && m->steady ? 1.0f : 0.0f);
	mt_setf(e, "far_first", heart ? 1.0f : 0.0f);
	mt_setf(e, "aspect", (float)w / (float)h);
	// how much the brightness has to change to count: a fifth of the range at the least sensitive,
	// an eightieth at the most
	mt_setf(e, "still", 0.2f * powf(0.0625f, sensitivity));
	mt_setf(e, "follow", 0.6f);
	mt_setf(e, "fade_k", fade_k);
	mt_setf(e, "settled", m->age > 1.0f ? 1.0f : 0.0f); // (a camera's first moment is it settling, not movement)
	mt_setf(e, "first", m->fresh ? 1.0f : 0.0f);

	int next = 1 - m->now;
	if (mt_draw_into(m->state[next], w, h, e, "Update", pic)) {
		m->now = next;
		m->fresh = false;
		m->have = true;
	}
}

void mt_memory_draw_values(gs_effect_t *e)
{
	mt_setf(e, "steady", 0.0f);
	mt_setf(e, "far_first", 0.0f);
	mt_setf(e, "aspect", 1.0f);
	mt_setf(e, "fade_k", 0.0f);
}

void mt_keep_init(struct mt_keep *k)
{
	obs_enter_graphics();
	k->state[0] = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	k->state[1] = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	obs_leave_graphics();
}

void mt_keep_free(struct mt_keep *k)
{
	obs_enter_graphics();
	gs_texrender_destroy(k->state[0]);
	gs_texrender_destroy(k->state[1]);
	obs_leave_graphics();
}

gs_texture_t *mt_keep_texture(struct mt_keep *k)
{
	return k->have ? gs_texrender_get_texture(k->state[k->now]) : NULL;
}

bool mt_keep_step(struct mt_keep *k, gs_effect_t *e, const char *technique, uint32_t w, uint32_t h, gs_texture_t *start)
{
	gs_texture_t *was = mt_keep_texture(k);
	mt_settex(e, "state", was ? was : start);
	int next = 1 - k->now;
	if (!mt_draw_into(k->state[next], w, h, e, technique, start))
		return false;
	k->now = next;
	k->have = true;
	return true;
}

void mt_add_shapes(obs_properties_t *props)
{
	static const char *shapes[] = {"Shape.Circle", "Shape.Square", "Shape.Diamond", "Shape.Hexagon", "Shape.Triangle",
				       "Shape.Plus",   "Shape.Ring",   "Shape.Star",    "Shape.Print",   "Shape.Text"};
	obs_property_t *p = obs_properties_add_list(props, "shape", obs_module_text("Shape"), OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_INT);
	for (int i = 0; i < 10; i++)
		obs_property_list_add_int(p, obs_module_text(shapes[i]), i);
}

// ---- "Follow the Trigger"

void mt_follow_free(struct mt_follow *f)
{
	obs_enter_graphics();
	gs_effect_destroy(f->effect);
	gs_texrender_destroy(f->out);
	gs_texrender_destroy(f->plain);
	obs_leave_graphics();
	memset(f, 0, sizeof(*f));
}

void mt_follow_update(struct mt_follow *f, obs_data_t *settings)
{
	f->on = obs_data_get_bool(settings, "follow_trigger");
	snprintf(f->name, sizeof(f->name), "%s", obs_data_get_string(settings, "follow_name"));
}

void mt_follow_property(obs_properties_t *props)
{
	obs_property_t *p = obs_properties_add_bool(props, "follow_trigger", obs_module_text("Follow"));
	obs_property_set_long_description(p, obs_module_text("Follow.Tip"));
}

void mt_trigger_set_values(gs_effect_t *e, const struct mt_trigger_out *t, gs_texture_t *image, gs_texture_t *plain,
			   uint32_t w, uint32_t h)
{
	mt_settex(e, "image", image);
	mt_settex(e, "plain", plain ? plain : image);
	mt_settex(e, "motion", t->motion ? t->motion : image);
	mt_setf(e, "has_plain", plain ? 1.0f : 0.0f);
	mt_setf(e, "sound", t->sound);
	// (no movement memory yet: movement counts as none)
	mt_setf(e, "rule", t->motion ? (float)t->rule : 0.0f);
	if (!t->motion && t->rule != 0)
		mt_setf(e, "sound", t->rule == 2 ? t->sound : 0.0f);
	mt_setf(e, "reverse", t->reverse ? 1.0f : 0.0f);
	mt_setf(e, "style", (float)t->style);
	mt_setf(e, "pitch", t->pitch >= 2.0f ? t->pitch : 2.0f);
	mt_setv2(e, "size", (float)w, (float)h);
}

bool mt_follow_begin(struct mt_follow *f, obs_source_t *ctx)
{
	f->active = false;
	f->plain_tex = NULL;
	if (!f->on || !mt_trigger_find(obs_filter_get_parent(ctx), f->name, &f->trigger))
		return false;
	if (!mt_target_size(ctx, &f->w, &f->h))
		return false;
	if (!f->effect)
		f->effect = mt_load_effect("trigger.effect");
	if (!f->out)
		f->out = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	if (!f->plain)
		f->plain = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	if (!f->effect || !f->out || !f->plain)
		return false;
	// the filter now draws into `out`, just as it would draw onto the screen
	gs_texrender_reset(f->out);
	if (!gs_texrender_begin(f->out, f->w, f->h))
		return false;
	struct vec4 clear = {0};
	gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
	gs_ortho(0.0f, (float)f->w, 0.0f, (float)f->h, -100.0f, 100.0f);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	f->active = true;
	return true;
}

void mt_follow_end(struct mt_follow *f, obs_source_t *ctx, gs_texture_t *picture)
{
	if (!f->active)
		return;
	f->active = false;
	gs_blend_state_pop();
	gs_texrender_end(f->out);
	gs_texture_t *out = gs_texrender_get_texture(f->out);
	if (!out)
		return;
	if (!picture)
		picture = f->plain_tex;
	// (the Trigger may have drawn just now, as part of the filter taking its picture: ask again)
	struct mt_trigger_out t = f->trigger;
	mt_trigger_find(obs_filter_get_parent(ctx), f->name, &t);
	gs_effect_t *e = f->effect;
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	if (picture) {
		mt_trigger_set_values(e, &t, out, picture, f->w, f->h);
		while (gs_effect_loop(e, "Blend"))
			gs_draw_sprite(out, 0, f->w, f->h);
	} else {
		// no picture to fall back on (the filter drew nothing of its own): its result as it is
		gs_effect_t *d = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		gs_effect_set_texture(gs_effect_get_param_by_name(d, "image"), out);
		while (gs_effect_loop(d, "Draw"))
			gs_draw_sprite(out, 0, f->w, f->h);
	}
	gs_blend_state_pop();
}

bool mt_filter_begin(struct mt_follow *f, obs_source_t *ctx, enum obs_allow_direct_render direct)
{
	if (f && f->active) {
		if (!mt_take_picture(ctx, f->plain, f->w, f->h))
			return false;
		f->plain_tex = gs_texrender_get_texture(f->plain);
		return f->plain_tex != NULL;
	}
	return obs_source_process_filter_begin(ctx, GS_RGBA, direct);
}

void mt_filter_end(struct mt_follow *f, obs_source_t *ctx, gs_effect_t *e, uint32_t w, uint32_t h, const char *technique)
{
	if (f && f->active) {
		mt_settex(e, "image", f->plain_tex);
		while (gs_effect_loop(e, technique))
			gs_draw_sprite(f->plain_tex, 0, f->w, f->h);
		return;
	}
	obs_source_process_filter_tech_end(ctx, e, w, h, technique);
}
