// Listening to sound, shared by Sound Pulse and the Trigger: OBS's desktop audio devices, its microphones,
// Discord on its own (Windows), and any other source, alone or mixed. The loudest one at each moment counts.
#include "common.h"
#include <math.h>
#include <string.h>

void mt_ears_init(struct mt_ears *e)
{
	memset(e, 0, sizeof(*e));
	pthread_mutex_init(&e->lock, NULL);
	pthread_mutex_init(&e->ears_lock, NULL);
}

// (audio thread)
static void hear(void *param, obs_source_t *source, const struct audio_data *audio, bool muted)
{
	UNUSED_PARAMETER(source);
	struct mt_ear *ear = param;
	struct mt_ears *e = ear->all;
	if (muted || !audio->data[0] || !audio->frames)
		return;
	const float *x = (const float *)audio->data[0];
	// one-pole low-pass at about 150 Hz (at 48 kHz) for "only the bass"
	const float a = 0.0194f;
	float low = ear->low, sum = 0.0f;
	bool bass = e->bass;
	for (uint32_t i = 0; i < audio->frames; i++) {
		low += a * (x[i] - low);
		float v = bass ? low * 2.0f : x[i];
		sum += v * v;
	}
	ear->low = low;
	float rms = sqrtf(sum / (float)audio->frames);
	pthread_mutex_lock(&e->lock);
	if (rms > e->peak)
		e->peak = rms;
	pthread_mutex_unlock(&e->lock);
}

static void stop_listening(struct mt_ears *e)
{
	for (int i = 0; i < e->n_ears; i++) {
		obs_source_t *src = obs_weak_source_get_source(e->ears[i].src);
		if (src) {
			obs_source_remove_audio_capture_callback(src, hear, &e->ears[i]);
			obs_source_release(src);
		}
		obs_weak_source_release(e->ears[i].src);
		e->ears[i].src = NULL;
	}
	e->n_ears = 0;
}

static void want(obs_source_t **list, int *n, obs_source_t *src) // (takes the reference)
{
	if (!src)
		return;
	for (int i = 0; i < *n; i++)
		if (list[i] == src) {
			obs_source_release(src);
			return;
		}
	if (*n < MT_MAX_EARS)
		list[(*n)++] = src;
	else
		obs_source_release(src);
}

#ifdef _WIN32
static void make_discord(struct mt_ears *e)
{
	if (e->want_discord && !e->discord) {
		obs_data_t *d = obs_data_create();
		// Application Audio Capture, found by Discord's program file (title:class:exe, priority 2 = by exe)
		obs_data_set_string(d, "window", "Discord:Chrome_WidgetWin_1:Discord.exe");
		obs_data_set_int(d, "priority", 2);
		e->discord = obs_source_create_private("wasapi_process_output_capture", "Dot and Motion: Discord", d);
		obs_data_release(d);
	} else if (!e->want_discord && e->discord) {
		obs_source_release(e->discord);
		e->discord = NULL;
	}
}
#endif

// Listen to what the settings ask for, if that isn't what is being listened to already.
static void sync_ears(struct mt_ears *e)
{
	pthread_mutex_lock(&e->ears_lock);
#ifdef _WIN32
	make_discord(e);
#endif
	obs_source_t *list[MT_MAX_EARS];
	int n = 0;
	// OBS's own audio devices (Settings > Audio): channels 1-2 are desktop audio, 3-6 microphones
	for (uint32_t ch = 1; ch <= 6; ch++) {
		if (!(ch <= 2 ? e->want_desktop : e->want_mic))
			continue;
		obs_source_t *dev = obs_get_output_source(ch);
		// (one microphone picked by name: only that one)
		if (dev && ch > 2 && e->mic && *e->mic && strcmp(obs_source_get_name(dev), e->mic) != 0) {
			obs_source_release(dev);
			continue;
		}
		want(list, &n, dev);
	}
	if (e->want_discord && e->discord)
		want(list, &n, obs_source_get_ref(e->discord));
	if (e->other && *e->other)
		want(list, &n, obs_get_source_by_name(e->other));
	bool same = n == e->n_ears;
	for (int i = 0; same && i < n; i++)
		same = obs_weak_source_references_source(e->ears[i].src, list[i]);
	if (!same) {
		stop_listening(e);
		for (int i = 0; i < n; i++) {
			struct mt_ear *ear = &e->ears[i];
			ear->all = e;
			ear->low = 0.0f;
			ear->src = obs_source_get_weak_source(list[i]);
			obs_source_add_audio_capture_callback(list[i], hear, ear);
		}
		e->n_ears = n;
	}
	for (int i = 0; i < n; i++)
		obs_source_release(list[i]);
	pthread_mutex_unlock(&e->ears_lock);
}

void mt_ears_update(struct mt_ears *e, obs_data_t *settings)
{
	pthread_mutex_lock(&e->ears_lock);
	e->bass = obs_data_get_bool(settings, "bass");
	e->want_desktop = obs_data_get_bool(settings, "listen_desktop");
	e->want_mic = obs_data_get_bool(settings, "listen_mic");
#ifdef _WIN32
	e->want_discord = obs_data_get_bool(settings, "listen_discord");
#endif
	bfree(e->other);
	e->other = bstrdup(obs_data_get_string(settings, "audio_source"));
	bfree(e->mic);
	e->mic = bstrdup(obs_data_get_string(settings, "mic_which"));
	pthread_mutex_unlock(&e->ears_lock);
	sync_ears(e);
}

void mt_ears_tick(struct mt_ears *e, float seconds)
{
	e->recheck -= seconds;
	if (e->recheck <= 0.0f) { // (a device changed in OBS's settings, a source added or renamed...)
		e->recheck = 1.0f;
		sync_ears(e);
	}
}

float mt_ears_loudness(struct mt_ears *e)
{
	pthread_mutex_lock(&e->lock);
	float peak = e->peak;
	e->peak = 0.0f;
	pthread_mutex_unlock(&e->lock);
	float db = peak > 0.0f ? 20.0f * log10f(peak) : -100.0f;
	return fminf(1.0f, fmaxf(0.0f, (db + 50.0f) / 50.0f));
}

void mt_ears_free(struct mt_ears *e)
{
	stop_listening(e);
	obs_source_release(e->discord);
	bfree(e->other);
	bfree(e->mic);
	pthread_mutex_destroy(&e->ears_lock);
	pthread_mutex_destroy(&e->lock);
}

static bool add_audio(void *data, obs_source_t *src)
{
	obs_property_t *list = data;
	if (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) {
		const char *name = obs_source_get_name(src);
		size_t n = obs_property_list_item_count(list);
		for (size_t i = 0; i < n; i++)
			if (strcmp(obs_property_list_item_string(list, i), name) == 0)
				return true;
		obs_property_list_add_string(list, name, name);
	}
	return true;
}

static bool mic_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(p);
	obs_property_set_visible(obs_properties_get(props, "mic_which"), obs_data_get_bool(s, "listen_mic"));
	return true;
}

void mt_ears_properties(obs_properties_t *props)
{
	// Tick any mix: each alone, or several together (the loudest at each moment counts).
	obs_properties_add_bool(props, "listen_desktop", obs_module_text("Sound.Desktop"));
	obs_property_t *m = obs_properties_add_bool(props, "listen_mic", obs_module_text("Sound.Mic"));
	obs_property_set_modified_callback(m, mic_changed);
	// which one: every microphone set up in OBS (Settings > Audio), or one of them
	m = obs_properties_add_list(props, "mic_which", obs_module_text("Sound.MicWhich"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(m, obs_module_text("Sound.MicWhich.All"), "");
	for (uint32_t ch = 3; ch <= 6; ch++) {
		obs_source_t *dev = obs_get_output_source(ch);
		if (dev) {
			obs_property_list_add_string(m, obs_source_get_name(dev), obs_source_get_name(dev));
			obs_source_release(dev);
		}
	}
	obs_property_set_long_description(m, obs_module_text("Sound.MicWhich.Tip"));
#ifdef _WIN32
	obs_properties_add_bool(props, "listen_discord", obs_module_text("Sound.Discord"));
#endif
	obs_property_t *p = obs_properties_add_list(props, "audio_source", obs_module_text("Sound.Other"), OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(p, obs_module_text("Sound.Other.None"), "");
	obs_enum_sources(add_audio, p);
	obs_properties_add_bool(props, "bass", obs_module_text("Sound.Bass"));
}

bool mt_beat_step(struct mt_beat *b, float loud, float seconds)
{
	b->since += seconds;
	bool beat = loud > 0.25f && loud > b->slow + 0.12f && b->since > 0.12f;
	b->slow += (loud - b->slow) * fminf(1.0f, seconds / 0.25f);
	if (beat) {
		b->since = 0.0f;
		b->slow = loud;
	}
	return beat;
}
