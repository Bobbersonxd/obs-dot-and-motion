#include "common.h"
#include <math.h>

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
	obs_leave_graphics();
}

void mt_memory_free(struct mt_memory *m)
{
	obs_enter_graphics();
	gs_texrender_destroy(m->state[0]);
	gs_texrender_destroy(m->state[1]);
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

	mt_setv2(e, "texel", 1.0f / (float)w, 1.0f / (float)h);
	mt_settex(e, "image", pic);
	mt_settex(e, "state", m->fresh ? pic : was);
	// how much the brightness has to change to count: a fifth of the range at the least sensitive,
	// an eightieth at the most
	mt_setf(e, "still", 0.2f * powf(0.0625f, sensitivity));
	mt_setf(e, "follow", 0.6f);
	mt_setf(e, "keep", expf(-3.0f * dt / (fade < 0.1f ? 0.1f : fade)));
	mt_setf(e, "settled", m->age > 1.0f ? 1.0f : 0.0f); // (a camera's first moment is it settling, not movement)
	mt_setf(e, "first", m->fresh ? 1.0f : 0.0f);

	int next = 1 - m->now;
	if (mt_draw_into(m->state[next], w, h, e, "Update", pic)) {
		m->now = next;
		m->fresh = false;
		m->have = true;
	}
}
