// Heat Map: places where things move slowly warm up and glow, and cool again when left alone, so the paths
// walked over a whole stream show up. "Clear the heat" starts it cold again.
#include "common.h"

struct heat {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect; // heat.effect
	gs_effect_t *mfx;    // motion-trail.effect
	gs_texrender_t *cur;
	struct mt_memory mem;
	struct mt_keep heat;
	bool fresh;
	uint32_t w, h;
	uint64_t frame;
	float warm_up, cool_down, sensitivity, amount;
	float palette;
	bool only;
};

static const char *heat_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Heat");
}

static void heat_update(void *data, obs_data_t *s)
{
	struct heat *h = data;
	mt_follow_update(&h->follow, s);
	h->warm_up = (float)obs_data_get_double(s, "warm_up");
	h->cool_down = (float)obs_data_get_double(s, "cool_down");
	h->sensitivity = (float)obs_data_get_double(s, "sensitivity");
	h->amount = (float)obs_data_get_double(s, "amount");
	h->mem.steady = obs_data_get_bool(s, "steady");
	long long pal = obs_data_get_int(s, "heat_colours");
	h->palette = pal >= 1 && pal <= MT_PALETTES ? (float)pal : 1.0f;
	h->only = obs_data_get_int(s, "heat_show") == 1;
	if (!(h->warm_up >= 0.5f))
		h->warm_up = 0.5f;
	if (!(h->cool_down >= 1.0f))
		h->cool_down = 1.0f;
	if (!(h->sensitivity >= 0.0f))
		h->sensitivity = 0.0f;
	if (h->sensitivity > 1.0f)
		h->sensitivity = 1.0f;
}

static void *heat_create(obs_data_t *settings, obs_source_t *source)
{
	struct heat *h = bzalloc(sizeof(*h));
	h->ctx = source;
	h->fresh = true;
	h->effect = mt_load_effect("heat.effect");
	h->mfx = mt_load_effect("motion-trail.effect");
	obs_enter_graphics();
	h->cur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	mt_memory_init(&h->mem);
	mt_keep_init(&h->heat);
	heat_update(h, settings);
	return h;
}

static void heat_destroy(void *data)
{
	struct heat *h = data;
	obs_enter_graphics();
	gs_effect_destroy(h->effect);
	gs_effect_destroy(h->mfx);
	gs_texrender_destroy(h->cur);
	obs_leave_graphics();
	mt_memory_free(&h->mem);
	mt_keep_free(&h->heat);
	mt_follow_free(&h->follow);
	bfree(h);
}

// (switching scenes away and back keeps the heat: it is a picture of the whole stream)
static void heat_show(void *data)
{
	struct heat *h = data;
	h->mem.fresh = true;
}

static void heat_set(struct heat *h, gs_texture_t *pic, gs_texture_t *moving)
{
	gs_effect_t *e = h->effect;
	mt_settex(e, "image", pic);
	mt_settex(e, "moving", moving);
	mt_setf(e, "palette_id", h->palette);
	mt_setf(e, "amount", h->amount);
	mt_setf(e, "only_heat", h->only ? 1.0f : 0.0f);
}

static void heat_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct heat *h = data;
	uint32_t w, ht;
	if (!mt_target_size(h->ctx, &w, &ht) || !h->effect || !h->mfx) {
		obs_source_skip_video_filter(h->ctx);
		return;
	}
	if (w != h->w || ht != h->h) {
		h->w = w;
		h->h = ht;
		h->fresh = true;
		h->mem.fresh = true;
		h->mem.have = false;
	}
	float dt = 0.0f;
	if (mt_new_frame(&h->frame, &dt) || !h->heat.have) {
		if (mt_take_picture(h->ctx, h->cur, w, ht)) {
			gs_texture_t *pic = gs_texrender_get_texture(h->cur);
			mt_memory_step(&h->mem, h->mfx, pic, w, ht, dt, 0.25f, h->sensitivity);
			gs_texture_t *moving = mt_memory_texture(&h->mem);
			if (moving) {
				heat_set(h, pic, moving);
				mt_setf(h->effect, "warm", dt / h->warm_up);
				mt_setf(h->effect, "cool", dt / h->cool_down);
				mt_setf(h->effect, "first", h->fresh ? 1.0f : 0.0f);
				if (mt_keep_step(&h->heat, h->effect, "Update", w, ht, pic))
					h->fresh = false;
			}
		}
	}
	gs_texture_t *heat = mt_keep_texture(&h->heat);
	gs_texture_t *moving = mt_memory_texture(&h->mem);
	if (!heat || !moving)
		return;
	gs_texture_t *pic = gs_texrender_get_texture(h->cur);
	heat_set(h, pic, moving);
	mt_settex(h->effect, "state", heat);
	mt_setf(h->effect, "warm", 0.0f);
	mt_setf(h->effect, "cool", 0.0f);
	mt_setf(h->effect, "first", 0.0f);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	while (gs_effect_loop(h->effect, "Draw"))
		gs_draw_sprite(pic, 0, w, ht);
	gs_blend_state_pop();
}

static bool clear_heat(obs_properties_t *props, obs_property_t *p, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(p);
	struct heat *h = data;
	h->fresh = true;
	return false;
}

static obs_properties_t *heat_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_float_slider(props, "warm_up", obs_module_text("Heat.WarmUp"), 0.5, 120.0, 0.5);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "cool_down", obs_module_text("Heat.CoolDown"), 1.0, 1800.0, 1.0);
	obs_property_float_set_suffix(p, " s");
	obs_properties_add_float_slider(props, "sensitivity", obs_module_text("Sensitivity"), 0.0, 1.0, 0.01);
	obs_properties_add_bool(props, "steady", obs_module_text("Steady"));
	p = obs_properties_add_list(props, "heat_colours", obs_module_text("Palette"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	mt_add_palettes(p, 1);
	obs_properties_add_float_slider(props, "amount", obs_module_text("ColourMap.Amount"), 0.0, 1.0, 0.01);
	p = obs_properties_add_list(props, "heat_show", obs_module_text("Heat.Show"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Heat.Show.Over"), 0);
	obs_property_list_add_int(p, obs_module_text("Heat.Show.Only"), 1);
	obs_properties_add_button2(props, "clear", obs_module_text("Heat.Clear"), clear_heat, data);
	mt_follow_property(props);
	return props;
}

static void heat_defaults(obs_data_t *s)
{
	obs_data_set_default_double(s, "warm_up", 10.0);
	obs_data_set_default_double(s, "cool_down", 120.0);
	obs_data_set_default_double(s, "sensitivity", 0.5);
	obs_data_set_default_bool(s, "steady", true);
	obs_data_set_default_int(s, "heat_colours", 1);
	obs_data_set_default_double(s, "amount", 0.8);
	obs_data_set_default_int(s, "heat_show", 0);
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void heat_render(void *data, gs_effect_t *unused)
{
	struct heat *h = data;
	if (mt_follow_begin(&h->follow, h->ctx)) {
		heat_draw(data, unused);
		mt_follow_end(&h->follow, h->ctx, gs_texrender_get_texture(h->cur));
	} else {
		heat_draw(data, unused);
	}
}

struct obs_source_info mt_heat = {
	.id = "motion_trail_heat",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = heat_name,
	.create = heat_create,
	.destroy = heat_destroy,
	.update = heat_update,
	.show = heat_show,
	.video_render = heat_render,
	.get_properties = heat_properties,
	.get_defaults = heat_defaults,
};
