// Strobe Poses: every so often what is moving is stamped in place and slowly fades, so movement leaves a fan
// of frozen poses (like an old stop-motion photograph), with the live movement on top.
#include "common.h"
#include <math.h>

struct strobe {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect; // strobe.effect
	gs_effect_t *mfx;    // motion-trail.effect (noticing movement)
	gs_texrender_t *cur;
	struct mt_memory mem;
	struct mt_keep stamps;
	bool fresh;
	uint32_t w, h;
	uint64_t frame;
	float since; // seconds since the last stamp
	float every, fade, sensitivity;
	int background;
	float palette, one_colour;
	struct vec4 colour;
};

static const char *strobe_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Strobe");
}

static void strobe_update(void *data, obs_data_t *s)
{
	struct strobe *st = data;
	mt_follow_update(&st->follow, s);
	st->every = (float)obs_data_get_double(s, "every");
	st->fade = (float)obs_data_get_double(s, "pose_fade");
	st->sensitivity = (float)obs_data_get_double(s, "sensitivity");
	st->mem.steady = obs_data_get_bool(s, "steady");
	st->background = (int)obs_data_get_int(s, "pose_background");
	long long pal = obs_data_get_int(s, "palette");
	st->one_colour = pal == 1 ? 1.0f : 0.0f;
	st->palette = pal >= 2 ? (float)(pal - 1) : 0.0f;
	vec4_from_rgba(&st->colour, (uint32_t)obs_data_get_int(s, "colour"));
	if (!(st->every >= 0.05f))
		st->every = 0.05f;
	if (!(st->fade >= 0.1f))
		st->fade = 0.1f;
	if (!(st->sensitivity >= 0.0f))
		st->sensitivity = 0.0f;
	if (st->sensitivity > 1.0f)
		st->sensitivity = 1.0f;
}

static void *strobe_create(obs_data_t *settings, obs_source_t *source)
{
	struct strobe *st = bzalloc(sizeof(*st));
	st->ctx = source;
	st->fresh = true;
	st->effect = mt_load_effect("strobe.effect");
	st->mfx = mt_load_effect("motion-trail.effect");
	obs_enter_graphics();
	st->cur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	mt_memory_init(&st->mem);
	mt_keep_init(&st->stamps);
	strobe_update(st, settings);
	return st;
}

static void strobe_destroy(void *data)
{
	struct strobe *st = data;
	obs_enter_graphics();
	gs_effect_destroy(st->effect);
	gs_effect_destroy(st->mfx);
	gs_texrender_destroy(st->cur);
	obs_leave_graphics();
	mt_memory_free(&st->mem);
	mt_keep_free(&st->stamps);
	mt_follow_free(&st->follow);
	bfree(st);
}

static void strobe_reset(void *data)
{
	struct strobe *st = data;
	st->fresh = true;
	st->mem.fresh = true;
}

static void strobe_set(struct strobe *st, gs_texture_t *pic, gs_texture_t *moving)
{
	gs_effect_t *e = st->effect;
	mt_settex(e, "image", pic);
	mt_settex(e, "moving", moving);
	mt_setf(e, "background", (float)st->background);
	mt_setf(e, "palette_id", st->palette);
	mt_setf(e, "one_colour", st->one_colour);
	mt_setv4(e, "colour", &st->colour);
}

static void strobe_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct strobe *st = data;
	uint32_t w, h;
	if (!mt_target_size(st->ctx, &w, &h) || !st->effect || !st->mfx) {
		obs_source_skip_video_filter(st->ctx);
		return;
	}
	if (w != st->w || h != st->h) {
		st->w = w;
		st->h = h;
		st->fresh = true;
		st->mem.fresh = true;
		st->mem.have = false;
	}
	float dt = 0.0f;
	if (mt_new_frame(&st->frame, &dt) || !st->stamps.have) {
		if (mt_take_picture(st->ctx, st->cur, w, h)) {
			gs_texture_t *pic = gs_texrender_get_texture(st->cur);
			// (a short memory: "moving" means moving now)
			mt_memory_step(&st->mem, st->mfx, pic, w, h, dt, 0.25f, st->sensitivity);
			gs_texture_t *moving = mt_memory_texture(&st->mem);
			if (moving) {
				st->since += dt;
				bool stamp = st->since >= st->every;
				if (stamp)
					st->since = fmodf(st->since, st->every);
				strobe_set(st, pic, moving);
				mt_setf(st->effect, "keep", expf(-3.0f * dt / st->fade));
				mt_setf(st->effect, "stamp", stamp ? 1.0f : 0.0f);
				mt_setf(st->effect, "first", st->fresh ? 1.0f : 0.0f);
				if (mt_keep_step(&st->stamps, st->effect, "Update", w, h, pic))
					st->fresh = false;
			}
		}
	}
	gs_texture_t *stamps = mt_keep_texture(&st->stamps);
	gs_texture_t *moving = mt_memory_texture(&st->mem);
	if (!stamps || !moving)
		return;
	gs_texture_t *pic = gs_texrender_get_texture(st->cur);
	strobe_set(st, pic, moving);
	mt_settex(st->effect, "state", stamps);
	mt_setf(st->effect, "keep", 1.0f);
	mt_setf(st->effect, "stamp", 0.0f);
	mt_setf(st->effect, "first", 0.0f);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	while (gs_effect_loop(st->effect, "Draw"))
		gs_draw_sprite(pic, 0, w, h);
	gs_blend_state_pop();
}

static bool palette_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	obs_property_set_visible(obs_properties_get(props, "colour"), obs_data_get_int(s, "palette") == 1);
	return true;
}

static obs_properties_t *strobe_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_float_slider(props, "every", obs_module_text("Strobe.Every"), 0.05, 3.0, 0.05);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "pose_fade", obs_module_text("Strobe.Fade"), 0.1, 30.0, 0.1);
	obs_property_float_set_suffix(p, " s");
	obs_properties_add_float_slider(props, "sensitivity", obs_module_text("Sensitivity"), 0.0, 1.0, 0.01);
	obs_properties_add_bool(props, "steady", obs_module_text("Steady"));
	p = obs_properties_add_list(props, "palette", obs_module_text("Strobe.Colours"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Palette.Source"), 0);
	obs_property_list_add_int(p, obs_module_text("Palette.One"), 1);
	mt_add_palettes(p, 2);
	obs_property_set_modified_callback(p, palette_changed);
	obs_properties_add_color(props, "colour", obs_module_text("Colour"));
	p = obs_properties_add_list(props, "pose_background", obs_module_text("Strobe.Background"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Outline.Background.Picture"), 0);
	obs_property_list_add_int(p, obs_module_text("Outline.Background.Dark"), 1);
	obs_property_list_add_int(p, obs_module_text("Outline.Background.None"), 2);
	mt_follow_property(props);
	return props;
}

static void strobe_defaults(obs_data_t *s)
{
	obs_data_set_default_double(s, "every", 0.4);
	obs_data_set_default_double(s, "pose_fade", 4.0);
	obs_data_set_default_double(s, "sensitivity", 0.5);
	obs_data_set_default_bool(s, "steady", true);
	obs_data_set_default_int(s, "palette", 0);
	obs_data_set_default_int(s, "colour", 0xFFFFFF);
	obs_data_set_default_int(s, "pose_background", 1);
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void strobe_render(void *data, gs_effect_t *unused)
{
	struct strobe *st = data;
	if (mt_follow_begin(&st->follow, st->ctx)) {
		strobe_draw(data, unused);
		mt_follow_end(&st->follow, st->ctx, gs_texrender_get_texture(st->cur));
	} else {
		strobe_draw(data, unused);
	}
}

struct obs_source_info mt_strobe = {
	.id = "motion_trail_strobe",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = strobe_name,
	.create = strobe_create,
	.destroy = strobe_destroy,
	.update = strobe_update,
	.show = strobe_reset,
	.video_render = strobe_render,
	.get_properties = strobe_properties,
	.get_defaults = strobe_defaults,
};
