// Outline: neon lines along the edges of things. After Motion Trail it outlines the trail's shape.
#include "common.h"

struct outline {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect;
	gs_texrender_t *base; // the filter without its lines (for "only the lines follow the Trigger")
	bool lines_only;
	float thickness, sensitivity, palette, background;
	struct vec4 colour;
};

static const char *outline_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Outline");
}

static void outline_update(void *data, obs_data_t *s)
{
	struct outline *o = data;
	mt_follow_update(&o->follow, s);
	o->thickness = (float)obs_data_get_double(s, "thickness");
	o->sensitivity = (float)obs_data_get_double(s, "edge_sensitivity");
	o->palette = (float)obs_data_get_int(s, "outline_colours");
	o->background = (float)obs_data_get_int(s, "background");
	o->lines_only = obs_data_get_int(s, "outline_cue") == 1;
	vec4_from_rgba(&o->colour, (uint32_t)obs_data_get_int(s, "outline_colour"));
}

static void *outline_create(obs_data_t *settings, obs_source_t *source)
{
	struct outline *o = bzalloc(sizeof(*o));
	o->ctx = source;
	o->effect = mt_load_effect("outline.effect");
	outline_update(o, settings);
	return o;
}

static void outline_destroy(void *data)
{
	struct outline *o = data;
	obs_enter_graphics();
	gs_effect_destroy(o->effect);
	gs_texrender_destroy(o->base);
	obs_leave_graphics();
	mt_follow_free(&o->follow);
	bfree(o);
}

// (OBS clears an effect's values after each draw: all of them, every time)
static void set_values(struct outline *o, uint32_t w, uint32_t h, float lines)
{
	gs_effect_t *e = o->effect;
	mt_setv2(e, "texel", 1.0f / (float)w, 1.0f / (float)h);
	mt_setf(e, "thickness", o->thickness);
	// the least sensitive needs a strong change (a hard edge), the most a faint one
	mt_setf(e, "edge", 0.6f - 0.57f * o->sensitivity);
	mt_setf(e, "palette_id", o->palette);
	mt_setf(e, "background", o->background);
	mt_setf(e, "lines", lines);
	mt_setv4(e, "colour", &o->colour);
}

static void outline_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct outline *o = data;
	uint32_t w, h;
	if (!mt_target_size(o->ctx, &w, &h) || !o->effect) {
		obs_source_skip_video_filter(o->ctx);
		return;
	}
	if (!mt_filter_begin(&o->follow, o->ctx, OBS_NO_DIRECT_RENDERING))
		return;
	gs_effect_t *e = o->effect;
	set_values(o, w, h, 1.0f);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	mt_filter_end(&o->follow, o->ctx, e, w, h, "Draw");
	gs_blend_state_pop();
}

static bool outline_colours_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	obs_property_set_visible(obs_properties_get(props, "outline_colour"), obs_data_get_int(s, "outline_colours") == 0);
	return true;
}

static bool outline_follow_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	obs_property_set_visible(obs_properties_get(props, "outline_cue"), obs_data_get_bool(s, "follow_trigger"));
	return true;
}

static obs_properties_t *outline_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_float_slider(props, "thickness", obs_module_text("Outline.Thickness"), 0.5, 8.0, 0.1);
	obs_property_float_set_suffix(p, " px");
	obs_properties_add_float_slider(props, "edge_sensitivity", obs_module_text("Outline.Sensitivity"), 0.0, 1.0, 0.01);
	p = obs_properties_add_list(props, "outline_colours", obs_module_text("Palette"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Palette.One"), 0);
	obs_property_list_add_int(p, obs_module_text("Palette.Rainbow"), 7);
	mt_add_palettes(p, 1);
	obs_property_set_modified_callback(p, outline_colours_changed);
	obs_properties_add_color(props, "outline_colour", obs_module_text("Colour"));
	p = obs_properties_add_list(props, "background", obs_module_text("Outline.Background"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Outline.Background.None"), 0);
	obs_property_list_add_int(p, obs_module_text("Outline.Background.Picture"), 1);
	obs_property_list_add_int(p, obs_module_text("Outline.Background.Dark"), 2);
	mt_follow_property(props);
	obs_property_set_modified_callback(obs_properties_get(props, "follow_trigger"), outline_follow_changed);
	p = obs_properties_add_list(props, "outline_cue", obs_module_text("Outline.Cue"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Outline.Cue.All"), 0);
	obs_property_list_add_int(p, obs_module_text("Outline.Cue.Lines"), 1);
	obs_property_set_long_description(p, obs_module_text("Outline.Cue.Tip"));
	return props;
}

static void outline_defaults(obs_data_t *s)
{
	obs_data_set_default_double(s, "thickness", 1.5);
	obs_data_set_default_double(s, "edge_sensitivity", 0.6);
	obs_data_set_default_int(s, "outline_colours", 0);
	obs_data_set_default_int(s, "outline_colour", 0xFFFFFF00); // cyan
	obs_data_set_default_int(s, "background", 2);
	obs_data_set_default_int(s, "outline_cue", 0);
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void outline_render(void *data, gs_effect_t *unused)
{
	struct outline *o = data;
	if (!mt_follow_begin(&o->follow, o->ctx)) {
		outline_draw(data, unused);
		return;
	}
	outline_draw(data, unused);
	// "only the lines": what the Trigger brings in is the lines alone, over the filter without them (what is
	// behind the lines stays as it is set, sound or no sound), not over the plain picture
	gs_texture_t *under = NULL, *pic = o->follow.plain_tex;
	if (o->lines_only && pic && o->effect) {
		if (!o->base)
			o->base = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
		set_values(o, o->follow.w, o->follow.h, 0.0f);
		mt_settex(o->effect, "image", pic);
		if (o->base && mt_draw_into(o->base, o->follow.w, o->follow.h, o->effect, "Draw", pic))
			under = gs_texrender_get_texture(o->base);
	}
	mt_follow_end(&o->follow, o->ctx, under);
}

struct obs_source_info mt_outline = {
	.id = "motion_trail_outline",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = outline_name,
	.create = outline_create,
	.destroy = outline_destroy,
	.update = outline_update,
	.video_render = outline_render,
	.get_properties = outline_properties,
	.get_defaults = outline_defaults,
};
