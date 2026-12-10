// Pushable Dots: the picture drawn as dots that movement pushes aside, like wading through sand or water;
// they drift back to their places afterwards.
#include "common.h"
#include <math.h>

struct push {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect; // push.effect
	gs_effect_t *mfx;    // motion-trail.effect
	gs_texrender_t *cur;
	struct mt_memory mem;
	struct mt_keep dots; // one pixel per dot
	bool fresh;
	uint32_t w, h, cols, rows;
	uint64_t frame;
	float pitch, strength, settle, sensitivity, dot_size, shape;
	bool by_bright, backdrop;
	float palette, one_colour;
	struct vec4 colour;
};

static const char *push_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Push");
}

static void push_update(void *data, obs_data_t *s)
{
	struct push *p = data;
	mt_follow_update(&p->follow, s);
	float pitch = (float)obs_data_get_int(s, "push_pitch");
	if (!(pitch >= 4.0f))
		pitch = 4.0f;
	if (pitch != p->pitch)
		p->fresh = true;
	p->pitch = pitch;
	p->strength = (float)obs_data_get_double(s, "push_strength");
	p->settle = (float)obs_data_get_double(s, "settle");
	p->sensitivity = (float)obs_data_get_double(s, "sensitivity");
	p->dot_size = (float)obs_data_get_double(s, "push_dot_size");
	p->by_bright = obs_data_get_bool(s, "by_bright");
	p->shape = (float)obs_data_get_int(s, "shape");
	p->backdrop = obs_data_get_int(s, "push_backdrop") == 1;
	p->mem.steady = obs_data_get_bool(s, "steady");
	long long pal = obs_data_get_int(s, "palette");
	p->one_colour = pal == 1 ? 1.0f : 0.0f;
	p->palette = pal >= 2 ? (float)(pal - 1) : 0.0f;
	vec4_from_rgba(&p->colour, (uint32_t)obs_data_get_int(s, "colour"));
	if (!(p->settle >= 0.2f))
		p->settle = 0.2f;
	if (!(p->sensitivity >= 0.0f))
		p->sensitivity = 0.0f;
	if (p->sensitivity > 1.0f)
		p->sensitivity = 1.0f;
}

static void *push_create(obs_data_t *settings, obs_source_t *source)
{
	struct push *p = bzalloc(sizeof(*p));
	p->ctx = source;
	p->fresh = true;
	p->effect = mt_load_effect("push.effect");
	p->mfx = mt_load_effect("motion-trail.effect");
	obs_enter_graphics();
	p->cur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	mt_memory_init(&p->mem);
	mt_keep_init(&p->dots);
	push_update(p, settings);
	return p;
}

static void push_destroy(void *data)
{
	struct push *p = data;
	obs_enter_graphics();
	gs_effect_destroy(p->effect);
	gs_effect_destroy(p->mfx);
	gs_texrender_destroy(p->cur);
	obs_leave_graphics();
	mt_memory_free(&p->mem);
	mt_keep_free(&p->dots);
	mt_follow_free(&p->follow);
	bfree(p);
}

static void push_reset(void *data)
{
	struct push *p = data;
	p->fresh = true;
	p->mem.fresh = true;
}

static void push_set(struct push *p, gs_texture_t *pic, gs_texture_t *moving, float dt)
{
	gs_effect_t *e = p->effect;
	// settle: about how long a dot takes to get home (a spring that wobbles a little)
	float k = 4.0f / p->settle;
	mt_settex(e, "image", pic);
	mt_settex(e, "moving", moving);
	mt_setv2(e, "size", (float)p->w, (float)p->h);
	mt_setv2(e, "grid", (float)p->cols, (float)p->rows);
	mt_setf(e, "pitch", p->pitch);
	mt_setf(e, "dt", dt);
	mt_setf(e, "push", p->strength * p->pitch * 400.0f);
	mt_setf(e, "spring", k * k);
	mt_setf(e, "damping", 1.2f * k);
	mt_setf(e, "first", p->fresh ? 1.0f : 0.0f);
	mt_setf(e, "dot_size", p->dot_size);
	mt_setf(e, "shape", p->shape);
	mt_setf(e, "by_bright", p->by_bright ? 1.0f : 0.0f);
	mt_setf(e, "palette_id", p->palette);
	mt_setf(e, "one_colour", p->one_colour);
	mt_setv4(e, "colour", &p->colour);
	mt_setf(e, "backdrop", p->backdrop ? 1.0f : 0.0f);
}

static void push_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct push *p = data;
	uint32_t w, h;
	if (!mt_target_size(p->ctx, &w, &h) || !p->effect || !p->mfx) {
		obs_source_skip_video_filter(p->ctx);
		return;
	}
	uint32_t cols = (uint32_t)ceilf((float)w / p->pitch), rows = (uint32_t)ceilf((float)h / p->pitch);
	if (w != p->w || h != p->h || cols != p->cols || rows != p->rows) {
		p->w = w;
		p->h = h;
		p->cols = cols;
		p->rows = rows;
		p->fresh = true;
		p->mem.fresh = true;
		p->mem.have = false;
	}
	float dt = 0.0f;
	if (mt_new_frame(&p->frame, &dt) || !p->dots.have) {
		if (mt_take_picture(p->ctx, p->cur, w, h)) {
			gs_texture_t *pic = gs_texrender_get_texture(p->cur);
			mt_memory_step(&p->mem, p->mfx, pic, w, h, dt, 0.6f, p->sensitivity);
			gs_texture_t *moving = mt_memory_texture(&p->mem);
			if (moving) {
				// (small steps keep the springs steady when frames come slowly)
				float left = dt > 0.1f ? 0.1f : dt;
				do {
					float step = left > 1.0f / 60.0f ? 1.0f / 60.0f : left;
					push_set(p, pic, moving, step);
					if (!mt_keep_step(&p->dots, p->effect, "Update", cols, rows, pic))
						break;
					p->fresh = false;
					left -= step;
				} while (left > 0.0001f);
			}
		}
	}
	gs_texture_t *dots = mt_keep_texture(&p->dots);
	gs_texture_t *moving = mt_memory_texture(&p->mem);
	if (!dots || !moving)
		return;
	gs_texture_t *pic = gs_texrender_get_texture(p->cur);
	push_set(p, pic, moving, 0.0f);
	mt_settex(p->effect, "state", dots);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	while (gs_effect_loop(p->effect, "Draw"))
		gs_draw_sprite(pic, 0, w, h);
	gs_blend_state_pop();
}

static bool palette_changed(obs_properties_t *props, obs_property_t *pr, obs_data_t *s)
{
	UNUSED_PARAMETER(pr);
	obs_property_set_visible(obs_properties_get(props, "colour"), obs_data_get_int(s, "palette") == 1);
	return true;
}

static obs_properties_t *push_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_properties_add_int_slider(props, "push_pitch", obs_module_text("Spacing"), 4, 64, 1);
	obs_properties_add_float_slider(props, "push_dot_size", obs_module_text("DotSize"), 0.2, 1.0, 0.01);
	obs_properties_add_bool(props, "by_bright", obs_module_text("ByBright"));
	mt_add_shapes(props);
	obs_properties_add_float_slider(props, "push_strength", obs_module_text("Push.Strength"), 0.0, 3.0, 0.01);
	obs_property_t *p = obs_properties_add_float_slider(props, "settle", obs_module_text("Push.Settle"), 0.2, 10.0, 0.1);
	obs_property_float_set_suffix(p, " s");
	obs_properties_add_float_slider(props, "sensitivity", obs_module_text("Sensitivity"), 0.0, 1.0, 0.01);
	obs_properties_add_bool(props, "steady", obs_module_text("Steady"));
	p = obs_properties_add_list(props, "palette", obs_module_text("Palette"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Palette.Source"), 0);
	obs_property_list_add_int(p, obs_module_text("Palette.One"), 1);
	mt_add_palettes(p, 2);
	obs_property_set_modified_callback(p, palette_changed);
	obs_properties_add_color(props, "colour", obs_module_text("Colour"));
	p = obs_properties_add_list(props, "push_backdrop", obs_module_text("Backdrop"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Backdrop.None"), 0);
	obs_property_list_add_int(p, obs_module_text("Backdrop.Black"), 1);
	mt_follow_property(props);
	return props;
}

static void push_defaults(obs_data_t *s)
{
	obs_data_set_default_int(s, "push_pitch", 14);
	obs_data_set_default_double(s, "push_dot_size", 0.9);
	obs_data_set_default_bool(s, "by_bright", true);
	obs_data_set_default_int(s, "shape", 0);
	obs_data_set_default_double(s, "push_strength", 1.0);
	obs_data_set_default_double(s, "settle", 1.5);
	obs_data_set_default_double(s, "sensitivity", 0.5);
	obs_data_set_default_bool(s, "steady", true);
	obs_data_set_default_int(s, "palette", 0);
	obs_data_set_default_int(s, "colour", 0xFFFFFF);
	obs_data_set_default_int(s, "push_backdrop", 1);
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void push_render(void *data, gs_effect_t *unused)
{
	struct push *p = data;
	if (mt_follow_begin(&p->follow, p->ctx)) {
		push_draw(data, unused);
		mt_follow_end(&p->follow, p->ctx, gs_texrender_get_texture(p->cur));
	} else {
		push_draw(data, unused);
	}
}

struct obs_source_info mt_push = {
	.id = "motion_trail_push",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = push_name,
	.create = push_create,
	.destroy = push_destroy,
	.update = push_update,
	.show = push_reset,
	.video_render = push_render,
	.get_properties = push_properties,
	.get_defaults = push_defaults,
};
