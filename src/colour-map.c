// Colour Map: repaints the picture with one of the palettes (Neon, Thermal...), by brightness.
// Any source gets the look, not just movement.
#include "common.h"

struct cmap {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect;
	float palette, amount, contrast;
	bool reverse;
	struct vec4 colour;
};

static const char *cmap_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("ColourMap");
}

static void cmap_update(void *data, obs_data_t *s)
{
	struct cmap *c = data;
	mt_follow_update(&c->follow, s);
	c->palette = (float)obs_data_get_int(s, "map_colours");
	c->amount = (float)obs_data_get_double(s, "amount");
	c->contrast = (float)obs_data_get_double(s, "contrast");
	c->reverse = obs_data_get_bool(s, "reverse");
	vec4_from_rgba(&c->colour, (uint32_t)obs_data_get_int(s, "map_colour"));
}

static void *cmap_create(obs_data_t *settings, obs_source_t *source)
{
	struct cmap *c = bzalloc(sizeof(*c));
	c->ctx = source;
	c->effect = mt_load_effect("colour-map.effect");
	cmap_update(c, settings);
	return c;
}

static void cmap_destroy(void *data)
{
	struct cmap *c = data;
	obs_enter_graphics();
	gs_effect_destroy(c->effect);
	obs_leave_graphics();
	mt_follow_free(&c->follow);
	bfree(c);
}

static void cmap_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct cmap *c = data;
	uint32_t w, h;
	if (!mt_target_size(c->ctx, &w, &h) || !c->effect) {
		obs_source_skip_video_filter(c->ctx);
		return;
	}
	if (!mt_filter_begin(&c->follow, c->ctx, OBS_ALLOW_DIRECT_RENDERING))
		return;
	gs_effect_t *e = c->effect;
	mt_setf(e, "palette_id", c->palette);
	mt_setf(e, "amount", c->amount);
	mt_setf(e, "contrast", c->contrast);
	mt_setf(e, "reverse", c->reverse ? 1.0f : 0.0f);
	mt_setv4(e, "colour", &c->colour);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	mt_filter_end(&c->follow, c->ctx, e, w, h, "Draw");
	gs_blend_state_pop();
}

static bool cmap_colours_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	obs_property_set_visible(obs_properties_get(props, "map_colour"), obs_data_get_int(s, "map_colours") == 0);
	return true;
}

static obs_properties_t *cmap_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(props, "map_colours", obs_module_text("Palette"), OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_INT);
	mt_add_palettes(p, 1);
	obs_property_list_add_int(p, obs_module_text("Palette.One"), 0);
	obs_property_set_modified_callback(p, cmap_colours_changed);
	obs_properties_add_color(props, "map_colour", obs_module_text("Colour"));
	obs_properties_add_float_slider(props, "amount", obs_module_text("ColourMap.Amount"), 0.0, 1.0, 0.01);
	obs_properties_add_float_slider(props, "contrast", obs_module_text("ColourMap.Contrast"), 0.25, 4.0, 0.05);
	obs_properties_add_bool(props, "reverse", obs_module_text("ColourMap.Reverse"));
	mt_follow_property(props);
	return props;
}

static void cmap_defaults(obs_data_t *s)
{
	obs_data_set_default_int(s, "map_colours", 2); // Neon
	obs_data_set_default_int(s, "map_colour", 0xFFFF40FF);
	obs_data_set_default_double(s, "amount", 1.0);
	obs_data_set_default_double(s, "contrast", 1.2);
	obs_data_set_default_bool(s, "reverse", false);
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void cmap_render(void *data, gs_effect_t *unused)
{
	struct cmap *c = data;
	if (mt_follow_begin(&c->follow, c->ctx)) {
		cmap_draw(data, unused);
		mt_follow_end(&c->follow, c->ctx, NULL);
	} else {
		cmap_draw(data, unused);
	}
}

struct obs_source_info mt_colour_map = {
	.id = "motion_trail_colour_map",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = cmap_name,
	.create = cmap_create,
	.destroy = cmap_destroy,
	.update = cmap_update,
	.video_render = cmap_render,
	.get_properties = cmap_properties,
	.get_defaults = cmap_defaults,
};
