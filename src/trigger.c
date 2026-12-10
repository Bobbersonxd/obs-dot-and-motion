// Trigger: sound, movement, either or both set it off. Every filter on the same source with "Follow the
// Trigger" ticked then shows its effect only as far as the Trigger is set off (and, with movement, only where
// things moved). The Trigger can also make its whole source appear that way.
#include "common.h"
#include <math.h>
#include <string.h>

enum { RULE_SOUND, RULE_MOTION, RULE_EITHER, RULE_BOTH };

struct trigger {
	obs_source_t *ctx;
	struct trigger *next; // every Trigger there is (see mt_trigger_find)
	gs_effect_t *effect;  // trigger.effect
	gs_effect_t *mfx;     // motion-trail.effect: the movement memory
	gs_texrender_t *cur;
	struct mt_memory mem;
	struct mt_ears ears;
	uint32_t w, h;
	uint64_t frame;
	int rule, style, shows;
	bool reverse, by_loudness;
	float gain, attack, hold, release, pitch, fade, sensitivity;
	float sound;     // 0..1: how far the sound has set it off
	float hold_left; // seconds the sound still counts as on
};

static pthread_mutex_t all_lock = PTHREAD_MUTEX_INITIALIZER;
static struct trigger *all;

bool mt_trigger_find(obs_source_t *parent, struct mt_trigger_out *out)
{
	bool found = false;
	if (!parent)
		return false;
	pthread_mutex_lock(&all_lock);
	for (struct trigger *t = all; t && !found; t = t->next) {
		if (obs_filter_get_parent(t->ctx) != parent || !obs_source_enabled(t->ctx))
			continue;
		out->sound = t->sound;
		out->rule = t->rule;
		out->reverse = t->reverse;
		out->style = t->style;
		out->pitch = t->pitch;
		out->motion = t->rule != RULE_SOUND && t->mem.have ? mt_memory_texture(&t->mem) : NULL;
		found = true;
	}
	pthread_mutex_unlock(&all_lock);
	return found;
}

static const char *trigger_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Trigger");
}

static void trigger_update(void *data, obs_data_t *s)
{
	struct trigger *t = data;
	t->rule = (int)obs_data_get_int(s, "rule");
	t->shows = (int)obs_data_get_int(s, "shows");
	t->style = (int)obs_data_get_int(s, "appear_style");
	t->pitch = (float)obs_data_get_double(s, "appear_pitch");
	t->reverse = obs_data_get_bool(s, "reverse");
	t->by_loudness = obs_data_get_bool(s, "by_loudness");
	t->gain = (float)obs_data_get_double(s, "gain");
	t->attack = (float)obs_data_get_double(s, "attack");
	t->hold = (float)obs_data_get_double(s, "hold");
	t->release = (float)obs_data_get_double(s, "release");
	t->fade = (float)obs_data_get_double(s, "fade");
	t->sensitivity = (float)obs_data_get_double(s, "sensitivity");
	t->mem.steady = obs_data_get_bool(s, "steady");
	if (t->rule < RULE_SOUND || t->rule > RULE_BOTH)
		t->rule = RULE_SOUND;
	if (!(t->attack >= 0.01f))
		t->attack = 0.01f;
	if (!(t->release >= 0.01f))
		t->release = 0.01f;
	if (!(t->hold >= 0.0f))
		t->hold = 0.0f;
	if (!(t->fade >= 0.1f))
		t->fade = 0.1f;
	mt_ears_update(&t->ears, s);
}

static void *trigger_create(obs_data_t *settings, obs_source_t *source)
{
	struct trigger *t = bzalloc(sizeof(*t));
	t->ctx = source;
	t->effect = mt_load_effect("trigger.effect");
	t->mfx = mt_load_effect("motion-trail.effect");
	obs_enter_graphics();
	t->cur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();
	mt_memory_init(&t->mem);
	mt_ears_init(&t->ears);
	trigger_update(t, settings);
	pthread_mutex_lock(&all_lock);
	t->next = all;
	all = t;
	pthread_mutex_unlock(&all_lock);
	return t;
}

static void trigger_destroy(void *data)
{
	struct trigger *t = data;
	// (inside the graphics context, so no filter is drawing with what it found here)
	obs_enter_graphics();
	pthread_mutex_lock(&all_lock);
	for (struct trigger **p = &all; *p; p = &(*p)->next)
		if (*p == t) {
			*p = t->next;
			break;
		}
	pthread_mutex_unlock(&all_lock);
	gs_effect_destroy(t->effect);
	gs_effect_destroy(t->mfx);
	gs_texrender_destroy(t->cur);
	obs_leave_graphics();
	mt_memory_free(&t->mem);
	mt_ears_free(&t->ears);
	bfree(t);
}

static void trigger_show(void *data)
{
	struct trigger *t = data;
	t->mem.fresh = true;
}

// the sound side: on while it is loud enough (and for `hold` after), fading in and out
static void trigger_tick(void *data, float seconds)
{
	struct trigger *t = data;
	mt_ears_tick(&t->ears, seconds);
	float loud = fminf(1.0f, mt_ears_loudness(&t->ears) * t->gain);
	if (t->by_loudness) {
		float now = loud * loud;
		t->sound = now > t->sound ? now : t->sound * expf(-3.0f * seconds / t->release);
		return;
	}
	if (loud > 0.35f)
		t->hold_left = t->hold;
	else if (t->hold_left > 0.0f)
		t->hold_left -= seconds;
	bool on = loud > 0.35f || t->hold_left > 0.0f;
	t->sound += on ? seconds / t->attack : -seconds / t->release;
	t->sound = fminf(1.0f, fmaxf(0.0f, t->sound));
}

static void trigger_render(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct trigger *t = data;
	uint32_t w, h;
	bool moves = t->rule != RULE_SOUND;
	// only listening, and showing its source as it is: nothing to draw here
	if (!mt_target_size(t->ctx, &w, &h) || !t->effect || !t->mfx || (!moves && !t->shows)) {
		obs_source_skip_video_filter(t->ctx);
		return;
	}
	if (w != t->w || h != t->h) {
		t->w = w;
		t->h = h;
		t->mem.fresh = true;
		t->mem.have = false;
	}
	float dt = 0.0f;
	if (mt_new_frame(&t->frame, &dt) || !gs_texrender_get_texture(t->cur)) {
		if (mt_take_picture(t->ctx, t->cur, w, h) && moves)
			mt_memory_step(&t->mem, t->mfx, gs_texrender_get_texture(t->cur), w, h, dt, t->fade, t->sensitivity);
	}
	gs_texture_t *pic = gs_texrender_get_texture(t->cur);
	if (!pic)
		return;
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	if (t->shows) {
		// the whole source appears by the Trigger
		struct mt_trigger_out out = {t->sound, t->rule, t->reverse, t->style, t->pitch,
					     moves && t->mem.have ? mt_memory_texture(&t->mem) : NULL};
		mt_trigger_set_values(t->effect, &out, pic, NULL, w, h);
		while (gs_effect_loop(t->effect, "Blend"))
			gs_draw_sprite(pic, 0, w, h);
	} else {
		gs_effect_t *d = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		gs_effect_set_texture(gs_effect_get_param_by_name(d, "image"), pic);
		while (gs_effect_loop(d, "Draw"))
			gs_draw_sprite(pic, 0, w, h);
	}
	gs_blend_state_pop();
}

static bool rule_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	long long rule = obs_data_get_int(s, "rule");
	bool sound = rule != RULE_MOTION, moves = rule != RULE_SOUND;
	static const char *for_sound[] = {"listen_desktop", "listen_mic", "listen_discord", "audio_source", "bass",
					  "gain", "attack", "hold", "release", "by_loudness"};
	static const char *for_moves[] = {"sensitivity", "fade", "steady"};
	for (size_t i = 0; i < sizeof(for_sound) / sizeof(*for_sound); i++) {
		obs_property_t *q = obs_properties_get(props, for_sound[i]);
		if (q)
			obs_property_set_visible(q, sound);
	}
	for (size_t i = 0; i < sizeof(for_moves) / sizeof(*for_moves); i++)
		obs_property_set_visible(obs_properties_get(props, for_moves[i]), moves);
	bool gate = sound && !obs_data_get_bool(s, "by_loudness");
	obs_property_set_visible(obs_properties_get(props, "attack"), gate);
	obs_property_set_visible(obs_properties_get(props, "hold"), gate);
	obs_property_set_visible(obs_properties_get(props, "appear_pitch"), obs_data_get_int(s, "appear_style") == 1);
	return true;
}

static obs_properties_t *trigger_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(props, "rule", obs_module_text("Trigger.Rule"), OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Trigger.Rule.Sound"), RULE_SOUND);
	obs_property_list_add_int(p, obs_module_text("Trigger.Rule.Motion"), RULE_MOTION);
	obs_property_list_add_int(p, obs_module_text("Trigger.Rule.Either"), RULE_EITHER);
	obs_property_list_add_int(p, obs_module_text("Trigger.Rule.Both"), RULE_BOTH);
	obs_property_set_modified_callback(p, rule_changed);
	p = obs_properties_add_list(props, "shows", obs_module_text("Trigger.Shows"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Trigger.Shows.Filters"), 0);
	obs_property_list_add_int(p, obs_module_text("Trigger.Shows.Source"), 1);
	p = obs_properties_add_list(props, "appear_style", obs_module_text("Trigger.Style"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Trigger.Style.Fade"), 0);
	obs_property_list_add_int(p, obs_module_text("Trigger.Style.Dots"), 1);
	obs_property_list_add_int(p, obs_module_text("Trigger.Style.Iris"), 2);
	obs_property_set_modified_callback(p, rule_changed);
	p = obs_properties_add_float_slider(props, "appear_pitch", obs_module_text("Trigger.Pitch"), 4.0, 200.0, 1.0);
	obs_property_float_set_suffix(p, " px");
	obs_properties_add_bool(props, "reverse", obs_module_text("Trigger.Reverse"));
	// sound
	mt_ears_properties(props);
	obs_properties_add_float_slider(props, "gain", obs_module_text("Trigger.Gain"), 0.1, 4.0, 0.01);
	p = obs_properties_add_bool(props, "by_loudness", obs_module_text("Trigger.ByLoudness"));
	obs_property_set_modified_callback(p, rule_changed);
	p = obs_properties_add_float_slider(props, "attack", obs_module_text("Trigger.Attack"), 0.01, 5.0, 0.01);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "hold", obs_module_text("Trigger.Hold"), 0.0, 10.0, 0.05);
	obs_property_float_set_suffix(p, " s");
	p = obs_properties_add_float_slider(props, "release", obs_module_text("Trigger.Release"), 0.01, 10.0, 0.01);
	obs_property_float_set_suffix(p, " s");
	// movement
	obs_properties_add_float_slider(props, "sensitivity", obs_module_text("Trigger.MotionSensitivity"), 0.0, 1.0, 0.01);
	p = obs_properties_add_float_slider(props, "fade", obs_module_text("Trigger.MotionFade"), 0.1, 60.0, 0.1);
	obs_property_float_set_suffix(p, " s");
	obs_properties_add_bool(props, "steady", obs_module_text("Steady"));
	return props;
}

static void trigger_defaults(obs_data_t *s)
{
	obs_data_set_default_int(s, "rule", RULE_SOUND);
	obs_data_set_default_int(s, "shows", 0);
	obs_data_set_default_int(s, "appear_style", 0);
	obs_data_set_default_double(s, "appear_pitch", 24.0);
	obs_data_set_default_bool(s, "reverse", false);
	// (out of the box it listens to the microphone: talk, and things appear)
	obs_data_set_default_bool(s, "listen_mic", true);
	obs_data_set_default_string(s, "audio_source", "");
	obs_data_set_default_bool(s, "bass", false);
	obs_data_set_default_double(s, "gain", 1.0);
	obs_data_set_default_bool(s, "by_loudness", false);
	obs_data_set_default_double(s, "attack", 0.15);
	obs_data_set_default_double(s, "hold", 0.4);
	obs_data_set_default_double(s, "release", 0.6);
	obs_data_set_default_double(s, "sensitivity", 0.5);
	obs_data_set_default_double(s, "fade", 2.0);
	obs_data_set_default_bool(s, "steady", true);
}

struct obs_source_info mt_trigger = {
	.id = "motion_trail_trigger",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = trigger_name,
	.create = trigger_create,
	.destroy = trigger_destroy,
	.update = trigger_update,
	.show = trigger_show,
	.video_tick = trigger_tick,
	.video_render = trigger_render,
	.get_properties = trigger_properties,
	.get_defaults = trigger_defaults,
};
