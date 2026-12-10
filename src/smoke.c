// Smoke: movement gives off smoke in its own colours (or a palette), which rises, swirls and fades.
#include "common.h"
#include <math.h>

struct smoke {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect; // smoke.effect
	gs_effect_t *mfx;    // motion-trail.effect
	gs_texrender_t *cur;
	struct mt_memory mem;
	struct mt_keep smoke; // at half size: softer and cheaper
	bool fresh;
	uint32_t w, h;
	uint64_t frame;
	float clock;
	float rise, swirl, swirl_size, fade, amount, sensitivity;
	float palette, one_colour, show;
	struct vec4 colour;
};

static const char *smoke_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Smoke");
}

static void smoke_update(void *data, obs_data_t *s)
{
	struct smoke *k = data;
	mt_follow_update(&k->follow, s);
	k->rise = (float)obs_data_get_double(s, "rise");
	k->swirl = (float)obs_data_get_double(s, "swirl");
	k->swirl_size = (float)obs_data_get_double(s, "swirl_size");
	k->fade = (float)obs_data_get_double(s, "smoke_fade");
	k->amount = (float)obs_data_get_double(s, "smoke_amount");
	k->sensitivity = (float)obs_data_get_double(s, "sensitivity");
	k->mem.steady = obs_data_get_bool(s, "steady");
	k->show = (float)obs_data_get_int(s, "smoke_show");
	long long pal = obs_data_get_int(s, "palette");
	k->one_colour = pal == 1 ? 1.0f : 0.0f;
	k->palette = pal >= 2 ? (float)(pal - 1) : 0.0f;
	vec4_from_rgba(&k->colour, (uint32_t)obs_data_get_int(s, "colour"));
	if (!(k->fade >= 0.2f))
		k->fade = 0.2f;
	if (!(k->swirl_size >= 8.0f))
		k->swirl_size = 8.0f;
	if (!(k->sensitivity >= 0.0f))
		k->sensitivity = 0.0f;
	if (k->sensitivity > 1.0f)
		k->sensitivity = 1.0f;
}

static void *smoke_create(obs_data_t *settings, obs_source_t *source)
{
	struct smoke *k = bzalloc(sizeof(*k));
	k->ctx = source;
	k->fresh = true;
	k->effect = mt_load_effect("smoke.effect");
	k->mfx = mt_load_effect("motion-trail.effect");
	obs_enter_graphics();
	k->cur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	mt_memory_init(&k->mem);
	mt_keep_init(&k->smoke);
	smoke_update(k, settings);
	return k;
}

static void smoke_destroy(void *data)
{
	struct smoke *k = data;
	obs_enter_graphics();
	gs_effect_destroy(k->effect);
	gs_effect_destroy(k->mfx);
	gs_texrender_destroy(k->cur);
	obs_leave_graphics();
	mt_memory_free(&k->mem);
	mt_keep_free(&k->smoke);
	mt_follow_free(&k->follow);
	bfree(k);
}

static void smoke_reset(void *data)
{
	struct smoke *k = data;
	k->fresh = true;
	k->mem.fresh = true;
}

static void smoke_set(struct smoke *k, gs_texture_t *pic, gs_texture_t *moving, float dt)
{
	gs_effect_t *e = k->effect;
	uint32_t sw = (k->w + 1) / 2, sh = (k->h + 1) / 2;
	mt_settex(e, "image", pic);
	mt_settex(e, "moving", moving);
	// (the smoke is kept at half size: distances in it are halved)
	mt_setv2(e, "size", (float)sw, (float)sh);
	mt_setf(e, "dt", dt);
	mt_setf(e, "clock", k->clock);
	mt_setf(e, "rise", k->rise * 0.5f);
	mt_setf(e, "swirl", k->swirl * 0.5f);
	mt_setf(e, "swirl_size", k->swirl_size * 0.5f);
	mt_setf(e, "keep", expf(-3.0f * dt / k->fade));
	mt_setf(e, "amount", k->amount);
	mt_setf(e, "first", k->fresh ? 1.0f : 0.0f);
	mt_setf(e, "palette_id", k->palette);
	mt_setf(e, "one_colour", k->one_colour);
	mt_setv4(e, "colour", &k->colour);
	mt_setf(e, "show", k->show);
}

static void smoke_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct smoke *k = data;
	uint32_t w, h;
	if (!mt_target_size(k->ctx, &w, &h) || !k->effect || !k->mfx) {
		obs_source_skip_video_filter(k->ctx);
		return;
	}
	if (w != k->w || h != k->h) {
		k->w = w;
		k->h = h;
		k->fresh = true;
		k->mem.fresh = true;
		k->mem.have = false;
	}
	float dt = 0.0f;
	if (mt_new_frame(&k->frame, &dt) || !k->smoke.have) {
		if (mt_take_picture(k->ctx, k->cur, w, h)) {
			gs_texture_t *pic = gs_texrender_get_texture(k->cur);
			mt_memory_step(&k->mem, k->mfx, pic, w, h, dt, 0.3f, k->sensitivity);
			gs_texture_t *moving = mt_memory_texture(&k->mem);
			if (moving) {
				k->clock = fmodf(k->clock + dt, 10000.0f);
				smoke_set(k, pic, moving, dt);
				if (mt_keep_step(&k->smoke, k->effect, "Update", (w + 1) / 2, (h + 1) / 2, pic))
					k->fresh = false;
			}
		}
	}
	gs_texture_t *sm = mt_keep_texture(&k->smoke);
	gs_texture_t *moving = mt_memory_texture(&k->mem);
	if (!sm || !moving)
		return;
	gs_texture_t *pic = gs_texrender_get_texture(k->cur);
	smoke_set(k, pic, moving, 0.0f);
	mt_settex(k->effect, "state", sm);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	while (gs_effect_loop(k->effect, "Draw"))
		gs_draw_sprite(pic, 0, w, h);
	gs_blend_state_pop();
}

static bool palette_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	obs_property_set_visible(obs_properties_get(props, "colour"), obs_data_get_int(s, "palette") == 1);
	return true;
}

static obs_properties_t *smoke_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_properties_add_float_slider(props, "smoke_amount", obs_module_text("Smoke.Amount"), 0.0, 3.0, 0.01);
	obs_property_t *p = obs_properties_add_float_slider(props, "smoke_fade", obs_module_text("Smoke.Fade"), 0.2, 20.0, 0.1);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "rise", obs_module_text("Smoke.Rise"), -300.0, 600.0, 1.0);
	obs_property_float_set_suffix(p, " px / s");
	p = obs_properties_add_float_slider(props, "swirl", obs_module_text("Smoke.Swirl"), 0.0, 600.0, 1.0);
	obs_property_float_set_suffix(p, " px / s");
	p = obs_properties_add_float_slider(props, "swirl_size", obs_module_text("Smoke.SwirlSize"), 8.0, 600.0, 1.0);
	obs_property_float_set_suffix(p, " px");
	obs_properties_add_float_slider(props, "sensitivity", obs_module_text("Sensitivity"), 0.0, 1.0, 0.01);
	obs_properties_add_bool(props, "steady", obs_module_text("Steady"));
	p = obs_properties_add_list(props, "palette", obs_module_text("Palette"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Palette.Source"), 0);
	obs_property_list_add_int(p, obs_module_text("Palette.One"), 1);
	mt_add_palettes(p, 2);
	obs_property_set_modified_callback(p, palette_changed);
	obs_properties_add_color(props, "colour", obs_module_text("Colour"));
	p = obs_properties_add_list(props, "smoke_show", obs_module_text("Heat.Show"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Smoke.Show.Over"), 0);
	obs_property_list_add_int(p, obs_module_text("Smoke.Show.Only"), 1);
	mt_follow_property(props);
	return props;
}

static void smoke_defaults(obs_data_t *s)
{
	obs_data_set_default_double(s, "smoke_amount", 1.0);
	obs_data_set_default_double(s, "smoke_fade", 3.0);
	obs_data_set_default_double(s, "rise", 80.0);
	obs_data_set_default_double(s, "swirl", 120.0);
	obs_data_set_default_double(s, "swirl_size", 120.0);
	obs_data_set_default_double(s, "sensitivity", 0.5);
	obs_data_set_default_bool(s, "steady", true);
	obs_data_set_default_int(s, "palette", 0);
	obs_data_set_default_int(s, "colour", 0xFFFFFF);
	obs_data_set_default_int(s, "smoke_show", 0);
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void smoke_render(void *data, gs_effect_t *unused)
{
	struct smoke *k = data;
	if (mt_follow_begin(&k->follow, k->ctx)) {
		smoke_draw(data, unused);
		mt_follow_end(&k->follow, k->ctx, gs_texrender_get_texture(k->cur));
	} else {
		smoke_draw(data, unused);
	}
}

struct obs_source_info mt_smoke = {
	.id = "motion_trail_smoke",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = smoke_name,
	.create = smoke_create,
	.destroy = smoke_destroy,
	.update = smoke_update,
	.show = smoke_reset,
	.video_render = smoke_render,
	.get_properties = smoke_properties,
	.get_defaults = smoke_defaults,
};
