// Talking Avatar: a source that shows one picture while it is quiet and another while there is sound (you
// talking into the microphone, say), with a little bounce. Any picture OBS can show works, animated ones too.
#include "common.h"
#include <math.h>
#include <string.h>

struct avatar {
	obs_source_t *ctx;
	gs_effect_t *effect; // pop.effect: a picture, tinted and see-through
	struct mt_ears ears;
	// the two pictures: OBS's own image sources, kept out of sight, each drawn into its buffer
	obs_source_t *pic[2];
	gs_texrender_t *tr[2];
	char *path[2];
	float gain, hold, bounce, dim, fade;
	float hold_left;
	float talking; // 0 quiet .. 1 talking (cross-fades)
	float level;   // how loud lately, 0..1 (drives the bounce)
};

static const char *avatar_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Avatar");
}

static void set_picture(struct avatar *a, int i, const char *path)
{
	if (a->path[i] && strcmp(a->path[i], path) == 0)
		return;
	if (a->pic[i]) {
		obs_source_dec_showing(a->pic[i]);
		obs_source_release(a->pic[i]);
		a->pic[i] = NULL;
	}
	bfree(a->path[i]);
	a->path[i] = bstrdup(path);
	if (!*path)
		return;
	obs_data_t *d = obs_data_create();
	obs_data_set_string(d, "file", path);
	obs_data_set_bool(d, "unload", false);
	a->pic[i] = obs_source_create_private("image_source", i ? "Talking Avatar: talking" : "Talking Avatar: quiet", d);
	obs_data_release(d);
	if (a->pic[i])
		obs_source_inc_showing(a->pic[i]);
}

static void avatar_update(void *data, obs_data_t *s)
{
	struct avatar *a = data;
	a->gain = (float)obs_data_get_double(s, "gain");
	a->hold = (float)obs_data_get_double(s, "avatar_hold");
	a->bounce = (float)obs_data_get_double(s, "avatar_bounce");
	a->dim = (float)obs_data_get_double(s, "avatar_dim");
	a->fade = (float)obs_data_get_double(s, "avatar_fade");
	if (!(a->fade >= 0.01f))
		a->fade = 0.01f;
	mt_ears_update(&a->ears, s);
	set_picture(a, 0, obs_data_get_string(s, "avatar_quiet"));
	set_picture(a, 1, obs_data_get_string(s, "avatar_talking"));
}

static void *avatar_create(obs_data_t *settings, obs_source_t *source)
{
	struct avatar *a = bzalloc(sizeof(*a));
	a->ctx = source;
	mt_ears_init(&a->ears);
	a->effect = mt_load_effect("pop.effect");
	obs_enter_graphics();
	a->tr[0] = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	a->tr[1] = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	avatar_update(a, settings);
	return a;
}

static void avatar_destroy(void *data)
{
	struct avatar *a = data;
	mt_ears_free(&a->ears);
	for (int i = 0; i < 2; i++) {
		if (a->pic[i]) {
			obs_source_dec_showing(a->pic[i]);
			obs_source_release(a->pic[i]);
		}
		bfree(a->path[i]);
	}
	obs_enter_graphics();
	gs_effect_destroy(a->effect);
	gs_texrender_destroy(a->tr[0]);
	gs_texrender_destroy(a->tr[1]);
	obs_leave_graphics();
	bfree(a);
}

// as big as the bigger of the two pictures
static uint32_t avatar_width(void *data)
{
	struct avatar *a = data;
	uint32_t w0 = a->pic[0] ? obs_source_get_width(a->pic[0]) : 0, w1 = a->pic[1] ? obs_source_get_width(a->pic[1]) : 0;
	return w0 > w1 ? w0 : w1;
}

static uint32_t avatar_height(void *data)
{
	struct avatar *a = data;
	uint32_t h0 = a->pic[0] ? obs_source_get_height(a->pic[0]) : 0, h1 = a->pic[1] ? obs_source_get_height(a->pic[1]) : 0;
	return h0 > h1 ? h0 : h1;
}

static void avatar_tick(void *data, float seconds)
{
	struct avatar *a = data;
	mt_ears_tick(&a->ears, seconds);
	float loud = fminf(1.0f, mt_ears_loudness(&a->ears) * a->gain);
	// talking while it is loud enough, and for `hold` after (so the gaps between words don't flicker)
	if (loud > 0.35f)
		a->hold_left = a->hold;
	else if (a->hold_left > 0.0f)
		a->hold_left -= seconds;
	bool on = loud > 0.35f || a->hold_left > 0.0f;
	a->talking = fminf(1.0f, fmaxf(0.0f, a->talking + (on ? seconds : -seconds) / a->fade));
	float now = loud > 0.35f ? loud : 0.0f;
	a->level = now > a->level ? now : a->level * expf(-seconds / 0.12f);
}

// one of the pictures, into its buffer (NULL: none)
static gs_texture_t *take(struct avatar *a, int i, uint32_t *w, uint32_t *h)
{
	if (!a->pic[i])
		return NULL;
	*w = obs_source_get_width(a->pic[i]);
	*h = obs_source_get_height(a->pic[i]);
	if (!*w || !*h)
		return NULL;
	gs_texrender_reset(a->tr[i]);
	if (!gs_texrender_begin(a->tr[i], *w, *h))
		return NULL;
	struct vec4 clear = {0};
	gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
	gs_ortho(0.0f, (float)*w, 0.0f, (float)*h, -100.0f, 100.0f);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	obs_source_video_render(a->pic[i]);
	gs_blend_state_pop();
	gs_texrender_end(a->tr[i]);
	return gs_texrender_get_texture(a->tr[i]);
}

static void draw(struct avatar *a, gs_texture_t *t, uint32_t w, uint32_t h, float show, float bright, float lift)
{
	if (!t || show <= 0.0f)
		return;
	// in the middle of the source's frame, standing on its bottom edge
	float x = ((float)avatar_width(a) - (float)w) * 0.5f, y = (float)avatar_height(a) - (float)h - lift;
	struct vec4 tint;
	vec4_set(&tint, bright, bright, bright, show);
	gs_effect_t *e = a->effect;
	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0.0f);
	mt_settex(e, "image", t);
	mt_setf(e, "use_image", 1.0f);
	mt_setf(e, "shape", 0.0f);
	mt_setf(e, "outline", 0.0f); // (Direct3D draws nothing unless every value is set)
	mt_setv4(e, "tint", &tint);
	while (gs_effect_loop(e, "Draw"))
		gs_draw_sprite(t, 0, w, h);
	gs_matrix_pop();
}

static void avatar_render(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct avatar *a = data;
	if (!a->effect)
		return;
	uint32_t w[2] = {0}, h[2] = {0};
	gs_texture_t *t[2] = {take(a, 0, &w[0], &h[0]), take(a, 1, &w[1], &h[1])};
	// only one picture given: it is both (quiet it is dimmed, talking it bounces)
	int quiet = t[0] ? 0 : 1, talk = t[1] ? 1 : 0;
	float k = a->talking;
	float lift = a->bounce * a->level;
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	if (quiet == talk) {
		draw(a, t[quiet], w[quiet], h[quiet], 1.0f, 1.0f - a->dim * (1.0f - k), lift * k);
	} else {
		draw(a, t[quiet], w[quiet], h[quiet], 1.0f - k, 1.0f - a->dim, 0.0f);
		draw(a, t[talk], w[talk], h[talk], k, 1.0f, lift);
	}
	gs_blend_state_pop();
}

static obs_properties_t *avatar_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	const char *filter = "Pictures (*.png *.jpg *.jpeg *.gif *.webp *.bmp *.tga);;All files (*.*)";
	obs_properties_add_path(props, "avatar_quiet", obs_module_text("Avatar.Quiet"), OBS_PATH_FILE, filter, NULL);
	obs_properties_add_path(props, "avatar_talking", obs_module_text("Avatar.Talking"), OBS_PATH_FILE, filter, NULL);
	mt_ears_properties(props);
	obs_properties_add_float_slider(props, "gain", obs_module_text("Sound.Gain"), 0.1, 4.0, 0.01);
	obs_property_t *p = obs_properties_add_float_slider(props, "avatar_hold", obs_module_text("Avatar.Hold"), 0.0, 3.0, 0.01);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "avatar_fade", obs_module_text("Avatar.Fade"), 0.01, 1.0, 0.01);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "avatar_bounce", obs_module_text("Avatar.Bounce"), 0.0, 200.0, 1.0);
	obs_property_float_set_suffix(p, " px");
	obs_properties_add_float_slider(props, "avatar_dim", obs_module_text("Avatar.Dim"), 0.0, 1.0, 0.01);
	return props;
}

static void avatar_defaults(obs_data_t *s)
{
	obs_data_set_default_string(s, "avatar_quiet", "");
	obs_data_set_default_string(s, "avatar_talking", "");
	obs_data_set_default_bool(s, "listen_mic", true);
	obs_data_set_default_string(s, "audio_source", "");
	obs_data_set_default_bool(s, "bass", false);
	obs_data_set_default_double(s, "gain", 1.0);
	obs_data_set_default_double(s, "avatar_hold", 0.25);
	obs_data_set_default_double(s, "avatar_fade", 0.06);
	obs_data_set_default_double(s, "avatar_bounce", 20.0);
	obs_data_set_default_double(s, "avatar_dim", 0.3);
}

struct obs_source_info mt_avatar = {
	.id = "dot_and_motion_avatar",
	.type = OBS_SOURCE_TYPE_INPUT,
	.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW,
	.icon_type = OBS_ICON_TYPE_IMAGE,
	.get_name = avatar_name,
	.create = avatar_create,
	.destroy = avatar_destroy,
	.update = avatar_update,
	.get_width = avatar_width,
	.get_height = avatar_height,
	.video_tick = avatar_tick,
	.video_render = avatar_render,
	.get_properties = avatar_properties,
	.get_defaults = avatar_defaults,
};
