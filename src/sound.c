// Sound Pulse: the picture pulses with the sound of another source (a microphone, music, desktop audio):
// it swells, brightens, flashes a colour and lights a ring around its edges. "Only the bass" follows the beat.
#include "common.h"
#include <math.h>
#include <string.h>
#include <util/threading.h>

struct sound {
	obs_source_t *ctx;
	struct mt_follow follow; // "Follow the Trigger"
	gs_effect_t *effect;
	struct mt_ears ears; // what it listens to
	float level;         // smoothed, 0..1 (graphics thread)
	uint64_t frame;
	float gain, zoom, bright, flash, ring, release;
	struct vec4 tint;
};

static const char *sound_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Sound");
}

static void sound_update(void *data, obs_data_t *settings)
{
	struct sound *s = data;
	mt_follow_update(&s->follow, settings);
	s->gain = (float)obs_data_get_double(settings, "gain");
	s->zoom = (float)obs_data_get_double(settings, "pulse_zoom") / 100.0f;
	s->bright = (float)obs_data_get_double(settings, "pulse_bright");
	s->flash = (float)obs_data_get_double(settings, "pulse_flash");
	s->ring = (float)obs_data_get_double(settings, "pulse_ring");
	s->release = (float)obs_data_get_double(settings, "pulse_release");
	vec4_from_rgba(&s->tint, (uint32_t)obs_data_get_int(settings, "tint"));
	if (!(s->release >= 0.02f))
		s->release = 0.02f;
	mt_ears_update(&s->ears, settings);
}

static void sound_tick(void *data, float seconds)
{
	struct sound *s = data;
	mt_ears_tick(&s->ears, seconds);
}

static void *sound_create(obs_data_t *settings, obs_source_t *source)
{
	struct sound *s = bzalloc(sizeof(*s));
	s->ctx = source;
	mt_ears_init(&s->ears);
	s->effect = mt_load_effect("sound.effect");
	sound_update(s, settings);
	return s;
}

static void sound_destroy(void *data)
{
	struct sound *s = data;
	mt_ears_free(&s->ears);
	obs_enter_graphics();
	gs_effect_destroy(s->effect);
	obs_leave_graphics();
	mt_follow_free(&s->follow);
	bfree(s);
}

static void sound_draw(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct sound *s = data;
	uint32_t w, h;
	if (!mt_target_size(s->ctx, &w, &h) || !s->effect) {
		obs_source_skip_video_filter(s->ctx);
		return;
	}
	float dt = 0.0f;
	if (mt_new_frame(&s->frame, &dt)) {
		// loudness on a -50 .. 0 dB scale, times the gain; up at once, down over `release`
		float now = fminf(1.0f, mt_ears_loudness(&s->ears) * s->gain);
		now = now * now; // (quiet sound barely moves it; loud sound hits)
		s->level = now > s->level ? now : s->level * expf(-3.0f * dt / s->release);
	}
	if (!mt_filter_begin(&s->follow, s->ctx, OBS_ALLOW_DIRECT_RENDERING))
		return;
	gs_effect_t *e = s->effect;
	mt_setf(e, "level", s->level);
	mt_setf(e, "zoom", s->zoom);
	mt_setf(e, "bright", s->bright);
	mt_setf(e, "flash", s->flash);
	mt_setf(e, "ring", s->ring);
	mt_setv4(e, "tint", &s->tint);
	mt_setf(e, "aspect", (float)w / (float)h);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	mt_filter_end(&s->follow, s->ctx, e, w, h, "Draw");
	gs_blend_state_pop();
}

static obs_properties_t *sound_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p;
	mt_ears_properties(props);
	obs_properties_add_float_slider(props, "gain", obs_module_text("Sound.Gain"), 0.1, 4.0, 0.01);
	p = obs_properties_add_float_slider(props, "pulse_release", obs_module_text("Sound.Release"), 0.02, 2.0, 0.01);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "pulse_zoom", obs_module_text("Sound.Zoom"), 0.0, 50.0, 0.5);
	obs_property_float_set_suffix(p, " %");
	obs_properties_add_float_slider(props, "pulse_bright", obs_module_text("Sound.Bright"), 0.0, 2.0, 0.01);
	obs_properties_add_float_slider(props, "pulse_flash", obs_module_text("Sound.Flash"), 0.0, 1.0, 0.01);
	obs_properties_add_float_slider(props, "pulse_ring", obs_module_text("Sound.Ring"), 0.0, 2.0, 0.01);
	obs_properties_add_color(props, "tint", obs_module_text("Sound.Tint"));
	mt_follow_property(props);
	return props;
}

static void sound_defaults(obs_data_t *s)
{
	obs_data_set_default_string(s, "audio_source", "");
	obs_data_set_default_bool(s, "bass", true);
	obs_data_set_default_double(s, "gain", 1.0);
	obs_data_set_default_double(s, "pulse_release", 0.25);
	obs_data_set_default_double(s, "pulse_zoom", 6.0);
	obs_data_set_default_double(s, "pulse_bright", 0.4);
	obs_data_set_default_double(s, "pulse_flash", 0.2);
	obs_data_set_default_double(s, "pulse_ring", 0.8);
	obs_data_set_default_int(s, "tint", 0xFFFF40C0); // (ABGR: purple)
}

// with "Follow the Trigger": the effect shows only as far as the Trigger on this source is set off
static void sound_render(void *data, gs_effect_t *unused)
{
	struct sound *s = data;
	if (mt_follow_begin(&s->follow, s->ctx)) {
		sound_draw(data, unused);
		mt_follow_end(&s->follow, s->ctx, NULL);
	} else {
		sound_draw(data, unused);
	}
}

struct obs_source_info mt_sound = {
	.id = "motion_trail_sound",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = sound_name,
	.create = sound_create,
	.destroy = sound_destroy,
	.update = sound_update,
	.video_tick = sound_tick,
	.video_render = sound_render,
	.get_properties = sound_properties,
	.get_defaults = sound_defaults,
};
