// Echo: feeds the picture back into itself, so movement leaves copies that drift, zoom or spin as they fade.
// After Motion Trail, set it to "behind" and the trail becomes a tunnel or a streak.
#include "common.h"
#include <math.h>

struct echo {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect;
	gs_texrender_t *cur;
	gs_texrender_t *state[2];
	int now;
	bool fresh, have;
	uint32_t w, h;
	uint64_t frame;
	float fade, zoom, spin, drift_angle, drift_speed;
	bool behind;
};

static const char *echo_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Echo");
}

static void echo_update(void *data, obs_data_t *s)
{
	struct echo *e = data;
	mt_follow_update(&e->follow, s);
	e->fade = (float)obs_data_get_double(s, "echo_fade");
	e->zoom = (float)obs_data_get_double(s, "zoom");
	e->spin = (float)obs_data_get_double(s, "spin");
	e->drift_angle = (float)obs_data_get_double(s, "drift_angle");
	e->drift_speed = (float)obs_data_get_double(s, "drift_speed");
	e->behind = obs_data_get_int(s, "mode") == 1;
	if (!(e->fade >= 0.05f))
		e->fade = 0.05f;
}

static void *echo_create(obs_data_t *settings, obs_source_t *source)
{
	struct echo *e = bzalloc(sizeof(*e));
	e->ctx = source;
	e->fresh = true;
	e->effect = mt_load_effect("echo.effect");
	obs_enter_graphics();
	e->cur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	e->state[0] = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	e->state[1] = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
	obs_leave_graphics();
	echo_update(e, settings);
	return e;
}

static void echo_destroy(void *data)
{
	struct echo *e = data;
	obs_enter_graphics();
	gs_effect_destroy(e->effect);
	gs_texrender_destroy(e->cur);
	gs_texrender_destroy(e->state[0]);
	gs_texrender_destroy(e->state[1]);
	obs_leave_graphics();
	mt_follow_free(&e->follow);
	bfree(e);
}

static void echo_reset(void *data)
{
	struct echo *e = data;
	e->fresh = true;
}

static void echo_step(struct echo *e, float dt)
{
	gs_texture_t *pic = gs_texrender_get_texture(e->cur);
	gs_texture_t *was = gs_texrender_get_texture(e->state[e->now]);
	if (!pic)
		return;
	gs_effect_t *fx = e->effect;
	mt_settex(fx, "image", pic);
	mt_settex(fx, "state", e->fresh || !was ? pic : was);
	mt_setv2(fx, "size", (float)e->w, (float)e->h);
	// per second, turned into this frame's share
	mt_setf(fx, "zoom", powf(1.0f + e->zoom / 100.0f, dt));
	mt_setf(fx, "angle", e->spin * dt * 3.14159265f / 180.0f);
	float a = e->drift_angle * 3.14159265f / 180.0f;
	// (0 degrees is to the right, 90 up; the picture's y runs downwards)
	mt_setv2(fx, "shift", cosf(a) * e->drift_speed * dt, -sinf(a) * e->drift_speed * dt);
	mt_setf(fx, "keep", e->fresh ? 0.0f : expf(-3.0f * dt / e->fade));
	mt_setf(fx, "behind", e->behind ? 1.0f : 0.0f);
	int next = 1 - e->now;
	if (mt_draw_into(e->state[next], e->w, e->h, fx, "Update", pic)) {
		e->now = next;
		e->fresh = false;
		e->have = true;
	}
}

static void echo_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct echo *e = data;
	uint32_t w, h;
	if (!mt_target_size(e->ctx, &w, &h) || !e->effect) {
		obs_source_skip_video_filter(e->ctx);
		return;
	}
	if (w != e->w || h != e->h) {
		e->w = w;
		e->h = h;
		e->fresh = true;
		e->have = false;
	}
	float dt = 0.0f;
	if (mt_new_frame(&e->frame, &dt) || !e->have) {
		if (mt_take_picture(e->ctx, e->cur, w, h))
			echo_step(e, dt);
	}
	if (!e->have)
		return;
	gs_texture_t *t = gs_texrender_get_texture(e->state[e->now]);
	mt_settex(e->effect, "state", t);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	while (gs_effect_loop(e->effect, "Draw"))
		gs_draw_sprite(t, 0, w, h);
	gs_blend_state_pop();
}

static obs_properties_t *echo_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_float_slider(props, "echo_fade", obs_module_text("Echo.Fade"), 0.05, 20.0, 0.05);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "zoom", obs_module_text("Echo.Zoom"), -60.0, 150.0, 1.0);
	obs_property_float_set_suffix(p, " % / s");
	p = obs_properties_add_float_slider(props, "spin", obs_module_text("Echo.Spin"), -360.0, 360.0, 1.0);
	obs_property_float_set_suffix(p, " ° / s");
	p = obs_properties_add_float_slider(props, "drift_angle", obs_module_text("Echo.DriftAngle"), 0.0, 360.0, 1.0);
	obs_property_float_set_suffix(p, " °");
	p = obs_properties_add_float_slider(props, "drift_speed", obs_module_text("Echo.DriftSpeed"), 0.0, 1000.0, 1.0);
	obs_property_float_set_suffix(p, " px / s");
	p = obs_properties_add_list(props, "mode", obs_module_text("Echo.Mode"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Echo.Mode.Lighten"), 0);
	obs_property_list_add_int(p, obs_module_text("Echo.Mode.Behind"), 1);
	mt_follow_property(props);
	return props;
}

static void echo_defaults(obs_data_t *s)
{
	obs_data_set_default_double(s, "echo_fade", 1.5);
	obs_data_set_default_double(s, "zoom", 25.0);
	obs_data_set_default_double(s, "spin", 0.0);
	obs_data_set_default_double(s, "drift_angle", 90.0);
	obs_data_set_default_double(s, "drift_speed", 0.0);
	obs_data_set_default_int(s, "mode", 0);
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void echo_render(void *data, gs_effect_t *unused)
{
	struct echo *e = data;
	if (mt_follow_begin(&e->follow, e->ctx)) {
		echo_draw(data, unused);
		mt_follow_end(&e->follow, e->ctx, gs_texrender_get_texture(e->cur));
	} else {
		echo_draw(data, unused);
	}
}

struct obs_source_info mt_echo = {
	.id = "motion_trail_echo",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = echo_name,
	.create = echo_create,
	.destroy = echo_destroy,
	.update = echo_update,
	.show = echo_reset,
	.video_render = echo_render,
	.get_properties = echo_properties,
	.get_defaults = echo_defaults,
};
