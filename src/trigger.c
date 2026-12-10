// Trigger: sound, movement, either or both set it off. Every filter on the same source with "Follow the
// Trigger" ticked then shows its effect only as far as the Trigger is set off (and, with movement, only where
// things moved). The Trigger can also make its whole source appear that way.
#include "common.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { RULE_SOUND, RULE_MOTION, RULE_EITHER, RULE_BOTH };

struct trigger {
	obs_source_t *ctx;
	struct trigger *next; // every Trigger there is (see mt_trigger_find)
	char name[256];       // its name in the filter list (kept here: OBS may be renaming it on another thread)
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
	struct mt_beat beat;
	int beats; // beats heard so far (for Sparks' bursts)
};

static pthread_mutex_t all_lock = PTHREAD_MUTEX_INITIALIZER;
static struct trigger *all;

// (all_lock held) The Trigger on `parent` a filter means: the one called `name`; with no such Trigger, or no
// name, the first one made that is switched on. `*named` says which of the two it was.
static struct trigger *meant(obs_source_t *parent, const char *name, bool *named)
{
	struct trigger *by_name = NULL, *any = NULL;
	for (struct trigger *t = all; t; t = t->next) {
		if (obs_filter_get_parent(t->ctx) != parent)
			continue;
		if (name && *name && strcmp(t->name, name) == 0)
			by_name = t;
		if (obs_source_enabled(t->ctx))
			any = t; // (the list is newest first: this ends on the oldest)
	}
	*named = by_name != NULL;
	return by_name ? by_name : any;
}

bool mt_trigger_find(obs_source_t *parent, const char *name, struct mt_trigger_out *out)
{
	bool found = false, named = false;
	if (!parent)
		return false;
	pthread_mutex_lock(&all_lock);
	struct trigger *t = meant(parent, name, &named);
	if (t && obs_source_enabled(t->ctx)) {
		out->sound = t->sound;
		out->rule = t->rule;
		out->reverse = t->reverse;
		out->style = t->style;
		out->pitch = t->pitch;
		out->motion = t->rule != RULE_SOUND && t->mem.have ? mt_memory_texture(&t->mem) : NULL;
		out->beats = t->beats;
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
	t->shows = obs_data_get_bool(s, "whole_source") ? 1 : 0;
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

// (before 0.7.2 "the whole source" was a choice called "shows": carried over into the tick box)
static void carry_over(obs_data_t *s)
{
	if (!obs_data_has_user_value(s, "whole_source") && obs_data_get_int(s, "shows") == 1)
		obs_data_set_bool(s, "whole_source", true);
}

// ---- the list of filters, in the Trigger's settings: tick the ones that follow this Trigger.
// What is kept is each filter's own "follow_trigger" (its tick box) and "follow_name" (this Trigger's name); the
// boxes here ("follow:<filter name>") only show that, and change it.

static const char *const can_follow[] = {"dotimage_filter",     "motion_trail_filter", "motion_trail_outline",
					 "motion_trail_colour_map", "motion_trail_sound",  "motion_trail_echo",
					 "motion_trail_glow",   "motion_trail_heat",   "motion_trail_strobe",
					 "motion_trail_smoke",  "motion_trail_push",   "motion_trail_reveal",
					 "motion_trail_fly",    "motion_trail_sparks", "motion_trail_censor"};

static bool follower(obs_source_t *filter)
{
	const char *id = obs_source_get_unversioned_id(filter);
	for (size_t i = 0; id && i < sizeof(can_follow) / sizeof(*can_follow); i++)
		if (strcmp(id, can_follow[i]) == 0)
			return true;
	return false;
}

// does `filter` follow the Trigger `trig` (both on the same source)?
static bool follows(obs_source_t *trig, obs_source_t *filter)
{
	obs_data_t *s = obs_source_get_settings(filter);
	bool on = obs_data_get_bool(s, "follow_trigger"), named = false;
	pthread_mutex_lock(&all_lock);
	struct trigger *t = meant(obs_filter_get_parent(trig), obs_data_get_string(s, "follow_name"), &named);
	bool mine = on && t && t->ctx == trig;
	pthread_mutex_unlock(&all_lock);
	obs_data_release(s);
	return mine;
}

static void set_follow(obs_source_t *filter, bool on, const char *trigger_name)
{
	obs_data_t *d = obs_data_create();
	obs_data_set_bool(d, "follow_trigger", on);
	if (on)
		obs_data_set_string(d, "follow_name", trigger_name);
	obs_source_update(filter, d);
	obs_data_release(d);
}

// a box in the list was ticked or unticked (also called, changing nothing, when the settings open)
static bool link_changed(void *priv, obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(props);
	obs_source_t *trig = obs_weak_source_get_source(priv);
	if (!trig)
		return false;
	const char *key = obs_property_name(p);
	obs_source_t *parent = obs_filter_get_parent(trig);
	obs_source_t *filter = parent ? obs_source_get_filter_by_name(parent, key + strlen("follow:")) : NULL;
	if (filter) {
		bool want = obs_data_get_bool(s, key), now = follows(trig, filter);
		if (want != now)
			set_follow(filter, want, obs_source_get_name(trig));
		obs_source_release(filter);
	}
	obs_source_release(trig);
	return false;
}

struct listing {
	obs_source_t *trig;
	obs_weak_source_t *weak;
	obs_properties_t *group;
	obs_data_t *settings;
	int n;
};

static void list_filter(obs_source_t *parent, obs_source_t *filter, void *param)
{
	UNUSED_PARAMETER(parent);
	struct listing *l = param;
	if (filter == l->trig || !follower(filter))
		return;
	char key[512];
	snprintf(key, sizeof(key), "follow:%s", obs_source_get_name(filter));
	obs_data_set_bool(l->settings, key, follows(l->trig, filter));
	obs_property_t *p = obs_properties_add_bool(l->group, key, obs_source_get_name(filter));
	obs_property_set_modified_callback2(p, link_changed, l->weak);
	l->n++;
}

static void drop_weak(void *weak)
{
	obs_weak_source_release(weak);
}

// The one place that says what the Trigger controls: this whole source, and each filter on it.
static void add_filter_list(struct trigger *t, obs_properties_t *props)
{
	obs_source_t *parent = t ? obs_filter_get_parent(t->ctx) : NULL;
	obs_properties_t *group = obs_properties_create();
	obs_property_t *p = obs_properties_add_bool(group, "whole_source", obs_module_text("Trigger.Links.Source"));
	obs_property_set_long_description(p, obs_module_text("Trigger.Links.Source.Tip"));
	if (parent) {
		struct listing l = {t->ctx, obs_source_get_weak_source(t->ctx), group, obs_source_get_settings(t->ctx), 0};
		obs_properties_set_param(props, l.weak, drop_weak); // (the boxes use it; freed with the settings window)
		carry_over(l.settings);
		obs_source_enum_filters(parent, list_filter, &l);
		obs_data_release(l.settings);
		if (!l.n)
			obs_properties_add_text(group, "follow_none", obs_module_text("Trigger.Links.None"), OBS_TEXT_INFO);
	}
	obs_properties_add_group(props, "follow_list", obs_module_text("Trigger.Links"), OBS_GROUP_NORMAL, group);
}

struct renaming {
	obs_source_t *trig;
	const char *from, *to;
};

static void rename_in(obs_source_t *parent, obs_source_t *filter, void *param)
{
	UNUSED_PARAMETER(parent);
	struct renaming *r = param;
	if (filter == r->trig || !follower(filter))
		return;
	obs_data_t *s = obs_source_get_settings(filter);
	bool mine = strcmp(obs_data_get_string(s, "follow_name"), r->from) == 0;
	obs_data_release(s);
	if (mine) {
		obs_data_t *d = obs_data_create();
		obs_data_set_string(d, "follow_name", r->to);
		obs_source_update(filter, d);
		obs_data_release(d);
	}
}

// the Trigger was renamed: the filters that follow it by name go on following it
static void trigger_renamed(void *data, calldata_t *cd)
{
	struct trigger *t = data;
	const char *to = calldata_string(cd, "new_name"), *from = calldata_string(cd, "prev_name");
	if (!to)
		return;
	pthread_mutex_lock(&all_lock);
	snprintf(t->name, sizeof(t->name), "%s", to);
	pthread_mutex_unlock(&all_lock);
	obs_source_t *parent = obs_filter_get_parent(t->ctx);
	if (parent && from && *from) {
		struct renaming r = {t->ctx, from, to};
		obs_source_enum_filters(parent, rename_in, &r);
	}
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
	carry_over(settings);
	trigger_update(t, settings);
	snprintf(t->name, sizeof(t->name), "%s", obs_source_get_name(source) ? obs_source_get_name(source) : "");
	signal_handler_connect(obs_source_get_signal_handler(source), "rename", trigger_renamed, t);
	pthread_mutex_lock(&all_lock);
	t->next = all;
	all = t;
	pthread_mutex_unlock(&all_lock);
	return t;
}

static void trigger_destroy(void *data)
{
	struct trigger *t = data;
	signal_handler_disconnect(obs_source_get_signal_handler(t->ctx), "rename", trigger_renamed, t);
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
	if (mt_beat_step(&t->beat, loud, seconds))
		t->beats++;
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
	static const char *for_sound[] = {"listen_desktop", "listen_mic", "mic_which", "listen_discord", "audio_source", "bass",
					  "gain", "attack", "hold", "release", "by_loudness"};
	static const char *for_moves[] = {"sensitivity", "fade", "steady"};
	for (size_t i = 0; i < sizeof(for_sound) / sizeof(*for_sound); i++) {
		obs_property_t *q = obs_properties_get(props, for_sound[i]);
		if (q)
			obs_property_set_visible(q, sound);
	}
	for (size_t i = 0; i < sizeof(for_moves) / sizeof(*for_moves); i++)
		obs_property_set_visible(obs_properties_get(props, for_moves[i]), moves);
	obs_property_set_visible(obs_properties_get(props, "mic_which"), sound && obs_data_get_bool(s, "listen_mic"));
	bool gate = sound && !obs_data_get_bool(s, "by_loudness");
	obs_property_set_visible(obs_properties_get(props, "attack"), gate);
	obs_property_set_visible(obs_properties_get(props, "hold"), gate);
	obs_property_set_visible(obs_properties_get(props, "appear_pitch"), obs_data_get_int(s, "appear_style") == 1);
	return true;
}

static obs_properties_t *trigger_properties(void *data)
{
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(props, "rule", obs_module_text("Trigger.Rule"), OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Trigger.Rule.Sound"), RULE_SOUND);
	obs_property_list_add_int(p, obs_module_text("Trigger.Rule.Motion"), RULE_MOTION);
	obs_property_list_add_int(p, obs_module_text("Trigger.Rule.Either"), RULE_EITHER);
	obs_property_list_add_int(p, obs_module_text("Trigger.Rule.Both"), RULE_BOTH);
	obs_property_set_modified_callback(p, rule_changed);
	add_filter_list(data, props);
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
	obs_data_set_default_bool(s, "whole_source", false);
	obs_data_set_default_int(s, "appear_style", 0);
	obs_data_set_default_double(s, "appear_pitch", 24.0);
	obs_data_set_default_bool(s, "reverse", false);
	// (out of the box it listens to the microphone: talk, and things appear)
	obs_data_set_default_bool(s, "listen_mic", true);
	obs_data_set_default_string(s, "audio_source", "");
	obs_data_set_default_string(s, "mic_which", "");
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
