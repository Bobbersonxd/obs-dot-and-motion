// Motion Reveal: shows this source only where another source moves (a webcam, say). Wave a hand and a
// background, a video or a Dot Image globe shows through where the hand went, fading slowly.
#include "common.h"
#include <string.h>

struct reveal {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect;     // motion-trail.effect: its Update and Reveal techniques
	gs_texrender_t *cur;     // this source's picture
	gs_texrender_t *other;   // the moving source's picture, stretched to this one's size
	struct mt_memory mem;
	obs_weak_source_t *from; // the source whose movement is used
	char *from_name;
	bool showing;
	uint32_t w, h;
	uint64_t frame;
	float fade, sensitivity;
	bool invert;
	bool drew; // the last draw showed its own result (not just the picture as it is)
};

static const char *reveal_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("MotionReveal");
}

// the moving source has to be on and playing to give pictures (a webcam or a video in no scene would be
// off), but only while this filter is
static void hold(struct reveal *r, bool on)
{
	obs_source_t *s = r->from ? obs_weak_source_get_source(r->from) : NULL;
	if (s) {
		if (on) {
			obs_source_inc_showing(s);
			obs_source_inc_active(s);
		} else {
			obs_source_dec_active(s);
			obs_source_dec_showing(s);
		}
		obs_source_release(s);
	}
}

static void reveal_update(void *data, obs_data_t *s)
{
	struct reveal *r = data;
	mt_follow_update(&r->follow, s);
	r->fade = (float)obs_data_get_double(s, "fade");
	r->sensitivity = (float)obs_data_get_double(s, "sensitivity");
	r->mem.steady = obs_data_get_bool(s, "steady");
	r->mem.far_first = obs_data_get_bool(s, "far_first");
	r->invert = obs_data_get_bool(s, "invert");
	const char *name = obs_data_get_string(s, "source");
	if (r->from_name && strcmp(r->from_name, name) == 0)
		return;
	if (r->showing)
		hold(r, false);
	obs_weak_source_release(r->from);
	r->from = NULL;
	bfree(r->from_name);
	r->from_name = bstrdup(name);
	obs_source_t *src = *name ? obs_get_source_by_name(name) : NULL;
	if (src) {
		r->from = obs_source_get_weak_source(src);
		obs_source_release(src);
	}
	if (r->showing)
		hold(r, true);
	r->mem.fresh = true;
}

static void *reveal_create(obs_data_t *settings, obs_source_t *source)
{
	struct reveal *r = bzalloc(sizeof(*r));
	r->ctx = source;
	r->effect = mt_load_effect("motion-trail.effect");
	obs_enter_graphics();
	r->cur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	r->other = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	mt_memory_init(&r->mem);
	reveal_update(r, settings);
	return r;
}

static void reveal_destroy(void *data)
{
	struct reveal *r = data;
	if (r->showing)
		hold(r, false);
	obs_weak_source_release(r->from);
	bfree(r->from_name);
	obs_enter_graphics();
	gs_effect_destroy(r->effect);
	gs_texrender_destroy(r->cur);
	gs_texrender_destroy(r->other);
	obs_leave_graphics();
	mt_memory_free(&r->mem);
	mt_follow_free(&r->follow);
	bfree(r);
}

static void reveal_show(void *data)
{
	struct reveal *r = data;
	if (!r->showing)
		hold(r, true);
	r->showing = true;
	r->mem.fresh = true;
}

static void reveal_hide(void *data)
{
	struct reveal *r = data;
	if (r->showing)
		hold(r, false);
	r->showing = false;
}

// the moving source's picture, stretched to this source's size
static bool take_other(struct reveal *r, obs_source_t *s)
{
	uint32_t ow = obs_source_get_width(s), oh = obs_source_get_height(s);
	if (!ow || !oh)
		return false;
	gs_texrender_reset(r->other);
	if (!gs_texrender_begin(r->other, r->w, r->h))
		return false;
	struct vec4 clear = {0};
	gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
	gs_ortho(0.0f, (float)ow, 0.0f, (float)oh, -100.0f, 100.0f);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
	obs_source_video_render(s);
	gs_blend_state_pop();
	gs_texrender_end(r->other);
	return true;
}

static void reveal_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct reveal *r = data;
	uint32_t w, h;
	r->drew = false;
	obs_source_t *from = r->from ? obs_weak_source_get_source(r->from) : NULL;
	// nothing picked (or it is gone): the picture as it is
	if (!from || !mt_target_size(r->ctx, &w, &h) || !r->effect || from == obs_filter_get_parent(r->ctx)) {
		obs_source_release(from);
		obs_source_skip_video_filter(r->ctx);
		return;
	}
	if (w != r->w || h != r->h) {
		r->w = w;
		r->h = h;
		r->mem.fresh = true;
		r->mem.have = false;
	}
	// (OBS does not say "shown" to a filter added to a source already on screen: drawing means it is)
	if (!r->showing) {
		hold(r, true);
		r->showing = true;
	}
	float dt = 0.0f;
	if (mt_new_frame(&r->frame, &dt) || !r->mem.have) {
		if (take_other(r, from))
			mt_memory_step(&r->mem, r->effect, gs_texrender_get_texture(r->other), w, h, dt, r->fade, r->sensitivity);
		mt_take_picture(r->ctx, r->cur, w, h);
	}
	obs_source_release(from);
	gs_texture_t *mem = mt_memory_texture(&r->mem);
	gs_texture_t *pic = gs_texrender_get_texture(r->cur);
	if (!mem || !pic)
		return;
	gs_effect_t *e = r->effect;
	mt_settex(e, "image", pic);
	mt_settex(e, "state", mem);
	mt_setf(e, "invert", r->invert ? 1.0f : 0.0f);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	mt_memory_draw_values(e);
	while (gs_effect_loop(e, "Reveal"))
		gs_draw_sprite(pic, 0, w, h);
	gs_blend_state_pop();
	r->drew = true;
}

struct lister {
	obs_property_t *list;
	obs_source_t *skip;
};

static bool add_source(void *data, obs_source_t *s)
{
	struct lister *l = data;
	if (s != l->skip && (obs_source_get_output_flags(s) & OBS_SOURCE_VIDEO))
		obs_property_list_add_string(l->list, obs_source_get_name(s), obs_source_get_name(s));
	return true;
}

static obs_properties_t *reveal_properties(void *data)
{
	struct reveal *r = data;
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(props, "source", obs_module_text("Reveal.Source"), OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(p, obs_module_text("Reveal.Source.None"), "");
	struct lister l = {p, r ? obs_filter_get_parent(r->ctx) : NULL};
	obs_enum_sources(add_source, &l);
	obs_enum_scenes(add_source, &l);
	obs_property_t *f = obs_properties_add_float_slider(props, "fade", obs_module_text("Fade"), 0.1, 60.0, 0.1);
	obs_property_float_set_suffix(f, " s");
	obs_properties_add_float_slider(props, "sensitivity", obs_module_text("Sensitivity"), 0.0, 1.0, 0.01);
	obs_properties_add_bool(props, "steady", obs_module_text("Steady"));
	obs_properties_add_bool(props, "far_first", obs_module_text("FarFirst"));
	obs_properties_add_bool(props, "invert", obs_module_text("Reveal.Invert"));
	mt_follow_property(props);
	return props;
}

static void reveal_defaults(obs_data_t *s)
{
	obs_data_set_default_string(s, "source", "");
	obs_data_set_default_double(s, "fade", 3.0);
	obs_data_set_default_double(s, "sensitivity", 0.5);
	obs_data_set_default_bool(s, "steady", true);
	obs_data_set_default_bool(s, "far_first", false);
	obs_data_set_default_bool(s, "invert", false);
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void reveal_render(void *data, gs_effect_t *unused)
{
	struct reveal *r = data;
	if (mt_follow_begin(&r->follow, r->ctx)) {
		reveal_draw(data, unused);
		mt_follow_end(&r->follow, r->ctx, r->drew ? gs_texrender_get_texture(r->cur) : NULL);
	} else {
		reveal_draw(data, unused);
	}
}

struct obs_source_info mt_reveal = {
	.id = "motion_trail_reveal",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = reveal_name,
	.create = reveal_create,
	.destroy = reveal_destroy,
	.update = reveal_update,
	.show = reveal_show,
	.hide = reveal_hide,
	.video_render = reveal_render,
	.get_properties = reveal_properties,
	.get_defaults = reveal_defaults,
};
