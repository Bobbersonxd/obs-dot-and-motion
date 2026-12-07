// Dot Transition: a scene transition. The old scene turns into dots, the dots change over to the new scene
// (raining in, popping, rippling out from the middle or sweeping across) and become the new scene.
#include "common.h"

struct dot_transition {
	obs_source_t *ctx;
	gs_effect_t *effect;
	float pitch, dot_size, style;
};

static const char *dt_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("DotTransition");
}

static void dt_update(void *data, obs_data_t *s)
{
	struct dot_transition *d = data;
	d->pitch = (float)obs_data_get_int(s, "pitch");
	d->dot_size = (float)obs_data_get_double(s, "dot_size");
	d->style = (float)obs_data_get_int(s, "transition_style");
	if (!(d->pitch >= 4.0f))
		d->pitch = 4.0f;
}

static void *dt_create(obs_data_t *settings, obs_source_t *source)
{
	struct dot_transition *d = bzalloc(sizeof(*d));
	d->ctx = source;
	d->effect = mt_load_effect("dot-transition.effect");
	dt_update(d, settings);
	return d;
}

static void dt_destroy(void *data)
{
	struct dot_transition *d = data;
	obs_enter_graphics();
	gs_effect_destroy(d->effect);
	obs_leave_graphics();
	bfree(d);
}

static void dt_draw(void *data, gs_texture_t *a, gs_texture_t *b, float t, uint32_t cx, uint32_t cy)
{
	struct dot_transition *d = data;
	gs_effect_t *e = d->effect;
	if (!e || !cx || !cy)
		return;
	// (an empty side is black; its texture slot still needs something)
	mt_settex(e, "tex_a", a ? a : b);
	mt_settex(e, "tex_b", b ? b : a);
	mt_setf(e, "has_a", a ? 1.0f : 0.0f);
	mt_setf(e, "has_b", b ? 1.0f : 0.0f);
	mt_setf(e, "t", t);
	mt_setv2(e, "size", (float)cx, (float)cy);
	mt_setf(e, "pitch", d->pitch);
	mt_setf(e, "dot_size", d->dot_size);
	mt_setf(e, "style", d->style);
	while (gs_effect_loop(e, "Transition"))
		gs_draw_sprite(NULL, 0, cx, cy);
}

static void dt_render(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct dot_transition *d = data;
	obs_transition_video_render(d->ctx, dt_draw);
}

static float mix_a(void *data, float t)
{
	UNUSED_PARAMETER(data);
	return 1.0f - t;
}

static float mix_b(void *data, float t)
{
	UNUSED_PARAMETER(data);
	return t;
}

static bool dt_audio(void *data, uint64_t *ts_out, struct obs_source_audio_mix *audio, uint32_t mixers, size_t channels,
		     size_t sample_rate)
{
	struct dot_transition *d = data;
	return obs_transition_audio_render(d->ctx, ts_out, audio, mixers, channels, sample_rate, mix_a, mix_b);
}

static obs_properties_t *dt_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(props, "transition_style", obs_module_text("DotTransition.Style"),
						    OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("DotTransition.Rain"), 0);
	obs_property_list_add_int(p, obs_module_text("DotTransition.Pop"), 1);
	obs_property_list_add_int(p, obs_module_text("DotTransition.Ripple"), 2);
	obs_property_list_add_int(p, obs_module_text("DotTransition.Sweep"), 3);
	obs_properties_add_int_slider(props, "pitch", obs_module_text("Spacing"), 4, 64, 1);
	obs_properties_add_float_slider(props, "dot_size", obs_module_text("DotSize"), 0.2, 1.0, 0.01);
	return props;
}

static void dt_defaults(obs_data_t *s)
{
	obs_data_set_default_int(s, "transition_style", 0);
	obs_data_set_default_int(s, "pitch", 14);
	obs_data_set_default_double(s, "dot_size", 0.9);
}

struct obs_source_info mt_dot_transition = {
	.id = "dot_and_motion_transition",
	.type = OBS_SOURCE_TYPE_TRANSITION,
	.get_name = dt_name,
	.create = dt_create,
	.destroy = dt_destroy,
	.update = dt_update,
	.video_render = dt_render,
	.audio_render = dt_audio,
	.get_properties = dt_properties,
	.get_defaults = dt_defaults,
};
