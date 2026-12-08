// Sound Pulse: the picture pulses with the sound of another source (a microphone, music, desktop audio):
// it swells, brightens, flashes a colour and lights a ring around its edges. "Only the bass" follows the beat.
#include "common.h"
#include <math.h>
#include <string.h>
#include <util/threading.h>

struct sound {
	obs_source_t *ctx;
	gs_effect_t *effect;
	obs_weak_source_t *from; // the source listened to
	char *from_name;
	pthread_mutex_t lock;
	float peak;     // the loudest since the picture last looked (from the audio thread)
	float low;      // the bass filter's state
	float level;    // smoothed, 0..1 (graphics thread)
	uint64_t frame;
	float gain, zoom, bright, flash, ring, release;
	bool bass;
	struct vec4 tint;
};

static const char *sound_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Sound");
}

// (audio thread)
static void hear(void *param, obs_source_t *source, const struct audio_data *audio, bool muted)
{
	UNUSED_PARAMETER(source);
	struct sound *s = param;
	if (muted || !audio->data[0] || !audio->frames)
		return;
	const float *x = (const float *)audio->data[0];
	// one-pole low-pass at about 150 Hz (at 48 kHz) for "only the bass"
	const float a = 0.0194f;
	float low = s->low, sum = 0.0f;
	bool bass = s->bass;
	for (uint32_t i = 0; i < audio->frames; i++) {
		low += a * (x[i] - low);
		float v = bass ? low * 2.0f : x[i];
		sum += v * v;
	}
	float rms = sqrtf(sum / (float)audio->frames);
	pthread_mutex_lock(&s->lock);
	s->low = low;
	if (rms > s->peak)
		s->peak = rms;
	pthread_mutex_unlock(&s->lock);
}

static void listen_to(struct sound *s, const char *name)
{
	obs_source_t *old = s->from ? obs_weak_source_get_source(s->from) : NULL;
	if (old) {
		obs_source_remove_audio_capture_callback(old, hear, s);
		obs_source_release(old);
	}
	obs_weak_source_release(s->from);
	s->from = NULL;
	bfree(s->from_name);
	s->from_name = bstrdup(name);
	obs_source_t *src = *name ? obs_get_source_by_name(name) : NULL;
	if (src) {
		s->from = obs_source_get_weak_source(src);
		obs_source_add_audio_capture_callback(src, hear, s);
		obs_source_release(src);
	}
}

static void sound_update(void *data, obs_data_t *settings)
{
	struct sound *s = data;
	s->gain = (float)obs_data_get_double(settings, "gain");
	s->zoom = (float)obs_data_get_double(settings, "pulse_zoom") / 100.0f;
	s->bright = (float)obs_data_get_double(settings, "pulse_bright");
	s->flash = (float)obs_data_get_double(settings, "pulse_flash");
	s->ring = (float)obs_data_get_double(settings, "pulse_ring");
	s->release = (float)obs_data_get_double(settings, "pulse_release");
	s->bass = obs_data_get_bool(settings, "bass");
	vec4_from_rgba(&s->tint, (uint32_t)obs_data_get_int(settings, "tint"));
	if (!(s->release >= 0.02f))
		s->release = 0.02f;
	const char *name = obs_data_get_string(settings, "audio_source");
	if (!s->from_name || strcmp(s->from_name, name) != 0)
		listen_to(s, name);
}

static void *sound_create(obs_data_t *settings, obs_source_t *source)
{
	struct sound *s = bzalloc(sizeof(*s));
	s->ctx = source;
	pthread_mutex_init(&s->lock, NULL);
	s->effect = mt_load_effect("sound.effect");
	sound_update(s, settings);
	return s;
}

static void sound_destroy(void *data)
{
	struct sound *s = data;
	obs_source_t *src = s->from ? obs_weak_source_get_source(s->from) : NULL;
	if (src) {
		obs_source_remove_audio_capture_callback(src, hear, s);
		obs_source_release(src);
	}
	obs_weak_source_release(s->from);
	bfree(s->from_name);
	pthread_mutex_destroy(&s->lock);
	obs_enter_graphics();
	gs_effect_destroy(s->effect);
	obs_leave_graphics();
	bfree(s);
}

static void sound_render(void *data, gs_effect_t *unused)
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
		pthread_mutex_lock(&s->lock);
		float peak = s->peak;
		s->peak = 0.0f;
		pthread_mutex_unlock(&s->lock);
		// loudness on a -50 .. 0 dB scale, times the gain; up at once, down over `release`
		float db = peak > 0.0f ? 20.0f * log10f(peak) : -100.0f;
		float now = fminf(1.0f, fmaxf(0.0f, (db + 50.0f) / 50.0f) * s->gain);
		now = now * now; // (quiet sound barely moves it; loud sound hits)
		s->level = now > s->level ? now : s->level * expf(-3.0f * dt / s->release);
	}
	if (!obs_source_process_filter_begin(s->ctx, GS_RGBA, OBS_ALLOW_DIRECT_RENDERING))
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
	obs_source_process_filter_tech_end(s->ctx, e, w, h, "Draw");
	gs_blend_state_pop();
}

static bool add_audio(void *data, obs_source_t *src)
{
	obs_property_t *list = data;
	if (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) {
		const char *name = obs_source_get_name(src);
		// (each name once: the global audio devices can show up twice)
		size_t n = obs_property_list_item_count(list);
		for (size_t i = 0; i < n; i++)
			if (strcmp(obs_property_list_item_string(list, i), name) == 0)
				return true;
		obs_property_list_add_string(list, name, name);
	}
	return true;
}

static obs_properties_t *sound_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(props, "audio_source", obs_module_text("Sound.Source"), OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(p, obs_module_text("Reveal.Source.None"), "");
	for (uint32_t ch = 1; ch <= 6; ch++) {
		obs_source_t *g = obs_get_output_source(ch);
		if (g) {
			add_audio(p, g);
			obs_source_release(g);
		}
	}
	obs_enum_sources(add_audio, p);
	obs_properties_add_bool(props, "bass", obs_module_text("Sound.Bass"));
	obs_properties_add_float_slider(props, "gain", obs_module_text("Sound.Gain"), 0.1, 4.0, 0.01);
	p = obs_properties_add_float_slider(props, "pulse_release", obs_module_text("Sound.Release"), 0.02, 2.0, 0.01);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "pulse_zoom", obs_module_text("Sound.Zoom"), 0.0, 50.0, 0.5);
	obs_property_float_set_suffix(p, " %");
	obs_properties_add_float_slider(props, "pulse_bright", obs_module_text("Sound.Bright"), 0.0, 2.0, 0.01);
	obs_properties_add_float_slider(props, "pulse_flash", obs_module_text("Sound.Flash"), 0.0, 1.0, 0.01);
	obs_properties_add_float_slider(props, "pulse_ring", obs_module_text("Sound.Ring"), 0.0, 2.0, 0.01);
	obs_properties_add_color(props, "tint", obs_module_text("Sound.Tint"));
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

struct obs_source_info mt_sound = {
	.id = "motion_trail_sound",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = sound_name,
	.create = sound_create,
	.destroy = sound_destroy,
	.update = sound_update,
	.video_render = sound_render,
	.get_properties = sound_properties,
	.get_defaults = sound_defaults,
};
