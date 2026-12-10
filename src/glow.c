// Glow: a soft neon bloom around the bright parts of the picture. Put it after Motion Trail and the trail glows;
// it works on anything else too.
#include "common.h"

struct glow {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect;
	gs_texrender_t *cur;    // the picture
	gs_texrender_t *ping;   // the bright parts, small, blurred in turns
	gs_texrender_t *pong;
	float strength, size, threshold;
	struct vec4 tint;
};

static const char *glow_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Glow");
}

static void glow_update(void *data, obs_data_t *s)
{
	struct glow *g = data;
	mt_follow_update(&g->follow, s);
	g->strength = (float)obs_data_get_double(s, "strength");
	g->size = (float)obs_data_get_double(s, "size");
	g->threshold = (float)obs_data_get_double(s, "threshold");
	vec4_from_rgba(&g->tint, (uint32_t)obs_data_get_int(s, "tint"));
	if (!(g->size >= 1.0f))
		g->size = 1.0f;
}

static void *glow_create(obs_data_t *settings, obs_source_t *source)
{
	struct glow *g = bzalloc(sizeof(*g));
	g->ctx = source;
	g->effect = mt_load_effect("glow.effect");
	obs_enter_graphics();
	g->cur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	g->ping = gs_texrender_create(GS_RGBA, GS_ZS_NONE); // (8 bits is plenty for a soft glow; half floats once drew nothing on macOS's software renderer)
	g->pong = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	glow_update(g, settings);
	return g;
}

static void glow_destroy(void *data)
{
	struct glow *g = data;
	obs_enter_graphics();
	gs_effect_destroy(g->effect);
	gs_texrender_destroy(g->cur);
	gs_texrender_destroy(g->ping);
	gs_texrender_destroy(g->pong);
	obs_leave_graphics();
	mt_follow_free(&g->follow);
	bfree(g);
}

static void glow_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct glow *g = data;
	uint32_t w, h;
	if (!mt_target_size(g->ctx, &w, &h) || !g->effect || g->strength <= 0.0f) {
		obs_source_skip_video_filter(g->ctx);
		return;
	}
	if (!mt_take_picture(g->ctx, g->cur, w, h))
		return;
	gs_effect_t *e = g->effect;
	gs_texture_t *pic = gs_texrender_get_texture(g->cur);

	// the bright parts at a quarter of the size: cheaper to blur, and softer
	uint32_t sw = (w + 3) / 4, sh = (h + 3) / 4;
	mt_settex(e, "image", pic);
	mt_setv2(e, "texel", 1.0f / (float)w, 1.0f / (float)h);
	mt_setf(e, "threshold", g->threshold);
	if (!mt_draw_into(g->ping, sw, sh, e, "Bright", pic))
		return;
	// four taps either side; spaced so the glow reaches about `size` pixels (of the full picture)
	float spread = g->size / 16.0f;
	for (int i = 0; i < 2; i++) {
		gs_texture_t *t = gs_texrender_get_texture(g->ping);
		mt_settex(e, "image", t);
		mt_setv2(e, "dir", spread / (float)sw, 0.0f);
		mt_draw_into(g->pong, sw, sh, e, "Blur", t);
		t = gs_texrender_get_texture(g->pong);
		mt_settex(e, "image", t);
		mt_setv2(e, "dir", 0.0f, spread / (float)sh);
		mt_draw_into(g->ping, sw, sh, e, "Blur", t);
	}

	mt_settex(e, "image", pic);
	mt_settex(e, "glow", gs_texrender_get_texture(g->ping));
	mt_setf(e, "strength", g->strength);
	mt_setv4(e, "tint", &g->tint);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	while (gs_effect_loop(e, "Combine"))
		gs_draw_sprite(pic, 0, w, h);
	gs_blend_state_pop();
}

static obs_properties_t *glow_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_properties_add_float_slider(props, "strength", obs_module_text("Glow.Strength"), 0.0, 4.0, 0.05);
	obs_property_t *p = obs_properties_add_float_slider(props, "size", obs_module_text("Glow.Size"), 1.0, 120.0, 1.0);
	obs_property_float_set_suffix(p, " px");
	obs_properties_add_float_slider(props, "threshold", obs_module_text("Glow.Threshold"), 0.0, 1.0, 0.01);
	obs_properties_add_color(props, "tint", obs_module_text("Glow.Tint"));
	mt_follow_property(props);
	return props;
}

static void glow_defaults(obs_data_t *s)
{
	obs_data_set_default_double(s, "strength", 1.0);
	obs_data_set_default_double(s, "size", 24.0);
	obs_data_set_default_double(s, "threshold", 0.5);
	obs_data_set_default_int(s, "tint", 0xFFFFFFFF);
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void glow_render(void *data, gs_effect_t *unused)
{
	struct glow *g = data;
	if (mt_follow_begin(&g->follow, g->ctx)) {
		glow_draw(data, unused);
		mt_follow_end(&g->follow, g->ctx, gs_texrender_get_texture(g->cur));
	} else {
		glow_draw(data, unused);
	}
}

struct obs_source_info mt_glow = {
	.id = "motion_trail_glow",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = glow_name,
	.create = glow_create,
	.destroy = glow_destroy,
	.update = glow_update,
	.video_render = glow_render,
	.get_properties = glow_properties,
	.get_defaults = glow_defaults,
};
