// Motion Trail: keeps only what moves (or makes it glow), with a slow fade, on the GPU.
// The still parts come out see-through, so any filter after it only works on what moved.
#include "common.h"

struct motion {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect;
	gs_texrender_t *cur; // the picture this frame
	struct mt_memory mem;
	uint32_t w, h;
	uint64_t frame; // the video frame last taken in
	float fade, sensitivity, lights;
	bool only, as_white, by_age;
	float palette, one_colour;
	struct vec4 colour;
};

static const char *motion_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("MotionTrail");
}

static void motion_update(void *data, obs_data_t *s)
{
	struct motion *m = data;
	mt_follow_update(&m->follow, s);
	m->fade = (float)obs_data_get_double(s, "fade");
	m->sensitivity = (float)obs_data_get_double(s, "sensitivity");
	m->mem.steady = obs_data_get_bool(s, "steady");
	m->mem.far_first = obs_data_get_bool(s, "far_first");
	m->lights = (float)obs_data_get_double(s, "lights");
	m->only = obs_data_get_bool(s, "only_moving");
	m->as_white = obs_data_get_int(s, "show") == 1;
	// (colour list: 0 the picture's own, 1 one colour, 2.. the shader's palettes + 1)
	long long pal = obs_data_get_int(s, "palette");
	m->one_colour = pal == 1 ? 1.0f : 0.0f;
	m->palette = pal >= 2 ? (float)(pal - 1) : 0.0f;
	vec4_from_rgba(&m->colour, (uint32_t)obs_data_get_int(s, "colour"));
	m->by_age = obs_data_get_int(s, "colour_by") == 1;
	// (settings files can be edited by hand)
	if (!(m->fade >= 0.1f))
		m->fade = 0.1f;
	if (!(m->sensitivity >= 0.0f))
		m->sensitivity = 0.0f;
	if (m->sensitivity > 1.0f)
		m->sensitivity = 1.0f;
}

static void *motion_create(obs_data_t *settings, obs_source_t *source)
{
	struct motion *m = bzalloc(sizeof(*m));
	m->ctx = source;
	m->effect = mt_load_effect("motion-trail.effect");
	obs_enter_graphics();
	m->cur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	mt_memory_init(&m->mem);
	motion_update(m, settings);
	return m;
}

static void motion_destroy(void *data)
{
	struct motion *m = data;
	obs_enter_graphics();
	gs_effect_destroy(m->effect);
	gs_texrender_destroy(m->cur);
	obs_leave_graphics();
	mt_memory_free(&m->mem);
	mt_follow_free(&m->follow);
	bfree(m);
}

// shown again (switched scenes, ticked on): what moved long ago should not flash up
static void motion_reset(void *data)
{
	struct motion *m = data;
	m->mem.fresh = true;
}

static void motion_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct motion *m = data;
	uint32_t w, h;
	if (!mt_target_size(m->ctx, &w, &h) || !m->effect) {
		obs_source_skip_video_filter(m->ctx);
		return;
	}
	if (w != m->w || h != m->h) {
		m->w = w;
		m->h = h;
		m->mem.fresh = true;
		m->mem.have = false;
	}

	// the memory moves on once a video frame; the other times the same result is drawn again
	float dt = 0.0f;
	if (mt_new_frame(&m->frame, &dt) || !m->mem.have) {
		if (mt_take_picture(m->ctx, m->cur, w, h))
			mt_memory_step(&m->mem, m->effect, gs_texrender_get_texture(m->cur), w, h, dt, m->fade, m->sensitivity);
	}
	gs_texture_t *mem = mt_memory_texture(&m->mem);
	if (!mem)
		return;

	gs_effect_t *e = m->effect;
	mt_settex(e, "image", gs_texrender_get_texture(m->cur));
	mt_settex(e, "state", mem);
	mt_setf(e, "lights", m->lights);
	mt_setf(e, "only", m->only ? 1.0f : 0.0f);
	mt_setf(e, "as_white", m->as_white ? 1.0f : 0.0f);
	mt_setf(e, "palette_id", m->palette);
	mt_setf(e, "one_colour", m->one_colour);
	mt_setf(e, "by_age", m->by_age ? 1.0f : 0.0f);
	mt_setv4(e, "colour", &m->colour);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	mt_memory_draw_values(e);
	while (gs_effect_loop(e, "Draw"))
		gs_draw_sprite(gs_texrender_get_texture(m->cur), 0, w, h);
	gs_blend_state_pop();
}

static bool palette_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	long long pal = obs_data_get_int(s, "palette");
	obs_property_set_visible(obs_properties_get(props, "colour"), pal == 1);
	obs_property_set_visible(obs_properties_get(props, "colour_by"), pal != 0);
	return true;
}

static obs_properties_t *motion_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_properties_add_bool(props, "only_moving", obs_module_text("OnlyMoving"));
	obs_property_t *p = obs_properties_add_float_slider(props, "fade", obs_module_text("Fade"), 0.1, 60.0, 0.1);
	obs_property_float_set_suffix(p, " s");
	obs_properties_add_float_slider(props, "sensitivity", obs_module_text("Sensitivity"), 0.0, 1.0, 0.01);
	obs_properties_add_bool(props, "steady", obs_module_text("Steady"));
	obs_properties_add_bool(props, "far_first", obs_module_text("FarFirst"));
	obs_properties_add_float_slider(props, "lights", obs_module_text("Lights"), 0.0, 1.0, 0.01);
	p = obs_properties_add_list(props, "show", obs_module_text("Show"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Show.Picture"), 0);
	obs_property_list_add_int(p, obs_module_text("Show.White"), 1);

	p = obs_properties_add_list(props, "palette", obs_module_text("Palette"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Palette.Source"), 0);
	obs_property_list_add_int(p, obs_module_text("Palette.One"), 1);
	mt_add_palettes(p, 2);
	obs_property_set_modified_callback(p, palette_changed);
	obs_properties_add_color(props, "colour", obs_module_text("Colour"));
	p = obs_properties_add_list(props, "colour_by", obs_module_text("ColourBy"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("ColourBy.Brightness"), 0);
	obs_property_list_add_int(p, obs_module_text("ColourBy.Age"), 1);
	mt_follow_property(props);
	return props;
}

static void motion_defaults(obs_data_t *s)
{
	obs_data_set_default_bool(s, "only_moving", true);
	obs_data_set_default_double(s, "fade", 5.0);
	obs_data_set_default_double(s, "sensitivity", 0.5);
	obs_data_set_default_bool(s, "steady", true);
	obs_data_set_default_bool(s, "far_first", false);
	obs_data_set_default_double(s, "lights", 0.3);
	obs_data_set_default_int(s, "show", 0);
	obs_data_set_default_int(s, "palette", 0);
	obs_data_set_default_int(s, "colour", 0xFFFFFF);
	obs_data_set_default_int(s, "colour_by", 1);
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void motion_render(void *data, gs_effect_t *unused)
{
	struct motion *m = data;
	if (mt_follow_begin(&m->follow, m->ctx)) {
		motion_draw(data, unused);
		mt_follow_end(&m->follow, m->ctx, gs_texrender_get_texture(m->cur));
	} else {
		motion_draw(data, unused);
	}
}

struct obs_source_info mt_motion_trail = {
	.id = "motion_trail_filter",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = motion_name,
	.create = motion_create,
	.destroy = motion_destroy,
	.update = motion_update,
	.show = motion_reset,
	.video_render = motion_render,
	.get_properties = motion_properties,
	.get_defaults = motion_defaults,
};
