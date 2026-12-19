// Shared by Dot and Motion's filters: loading shaders, taking the source's picture, frame timing,
// the palette list, and the motion memory (Motion Trail and Motion Reveal both notice movement the same way).
#pragma once
#include <obs-module.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <util/threading.h>

#ifndef DAM_VERSION
#define DAM_VERSION "dev"
#endif

gs_effect_t *mt_load_effect(const char *file);
void mt_setf(gs_effect_t *e, const char *name, float v);
void mt_setv2(gs_effect_t *e, const char *name, float x, float y);
void mt_setv4(gs_effect_t *e, const char *name, const struct vec4 *v);
void mt_settex(gs_effect_t *e, const char *name, gs_texture_t *t);

// the size the filter is drawn at (0 when there is nothing to draw)
bool mt_target_size(obs_source_t *ctx, uint32_t *w, uint32_t *h);
// the source as it comes (everything before this filter), into `tr`
bool mt_take_picture(obs_source_t *ctx, gs_texrender_t *tr, uint32_t w, uint32_t h);
// draws `e`'s technique over the whole of `tr` (blend: replace)
bool mt_draw_into(gs_texrender_t *tr, uint32_t w, uint32_t h, gs_effect_t *e, const char *technique, gs_texture_t *t);

// OBS may draw a source several times a frame (preview, program, projectors): true only the first time in
// each video frame, with the seconds since the last one in *dt (0 the first time, at most half a second)
bool mt_new_frame(uint64_t *last, float *dt);

// Palettes: "Colours" lists. The shader's palette ids are 1..6 (Thermal .. Amber), in mt-palettes.effect.
#define MT_PALETTES 6
void mt_add_palettes(obs_property_t *list, int first_value);
// "Dot shape" list, setting "shape": the ids of mt-shapes.effect (as Dot Image's)
void mt_add_shapes(obs_properties_t *props);

#define MT_SMALL_W 128
#define MT_SMALL_H 64
#define MT_LEVELS 8 // 128x64, 64x32 .. 1x1

// Motion memory, per pixel: r the brightness the picture had, g how much it moved (fading slowly).
struct mt_memory {
	gs_texrender_t *state[2]; // kept in turns: one read, one written
	int now;
	float age;  // seconds since the memory started
	bool fresh; // start again from the next picture
	bool have;  // a memory exists
	// how much changed and where: a halving chain from MT_SMALL_W x MT_SMALL_H down to 1x1, and the
	// smoothed heart of the movement (1x1, kept in turns)
	gs_texrender_t *small[MT_LEVELS];
	gs_texrender_t *heart[2];
	int hnow;
	bool hhave; // the heart is known
	// settings: ignore changes over most of the picture at once; fade far from the movement first
	bool steady, far_first;
};
void mt_memory_init(struct mt_memory *m);
void mt_memory_free(struct mt_memory *m);
// one step with the picture `pic`, using the effect's "Update" technique (motion-trail.effect)
void mt_memory_step(struct mt_memory *m, gs_effect_t *e, gs_texture_t *pic, uint32_t w, uint32_t h, float dt, float fade,
		    float sensitivity);
gs_texture_t *mt_memory_texture(struct mt_memory *m);
// before drawing with another technique of motion-trail.effect (OpenGL wants these set in every pass)
void mt_memory_draw_values(gs_effect_t *e);

// A picture kept from frame to frame (two buffers in turns, half floats): Strobe, Heat Map, Pushable Dots
struct mt_keep {
	gs_texrender_t *state[2];
	int now;
	bool have;
};
void mt_keep_init(struct mt_keep *k);
void mt_keep_free(struct mt_keep *k);
// the last result (NULL before the first)
gs_texture_t *mt_keep_texture(struct mt_keep *k);
// draws `technique` into the other buffer (`e`'s "state" is set to the last result, or to `start` before
// the first) and makes it the result
bool mt_keep_step(struct mt_keep *k, gs_effect_t *e, const char *technique, uint32_t w, uint32_t h, gs_texture_t *start);

// Listening to sound (listen.c). Settings: listen_desktop, listen_mic, listen_discord (Windows), audio_source
// (another source, by name) and bass (only the bass counts).
#define MT_MAX_EARS 10
struct mt_ears;
struct mt_ear { // one source being listened to
	struct mt_ears *all;
	obs_weak_source_t *src;
	float low; // the bass filter's state (audio thread)
};
struct mt_ears {
	bool want_desktop, want_mic, want_discord, bass;
	char *other;
	char *mic; // one of OBS's microphones, by name (empty: every one)
	pthread_mutex_t ears_lock; // (never taken by the audio thread)
	struct mt_ear ears[MT_MAX_EARS];
	int n_ears;
	float recheck;         // seconds until the devices are looked at again (they can change in OBS's settings)
	obs_source_t *discord; // a private Application Audio Capture of Discord (Windows only)
	pthread_mutex_t lock;
	float peak; // the loudest since last asked (from the audio thread, any source)
};
void mt_ears_init(struct mt_ears *e);
void mt_ears_free(struct mt_ears *e);
void mt_ears_update(struct mt_ears *e, obs_data_t *settings);
void mt_ears_tick(struct mt_ears *e, float seconds); // (from video_tick)
// the loudest since the last call, 0..1 on a -50 .. 0 dB scale
float mt_ears_loudness(struct mt_ears *e);
// the tick boxes, the "another source" list and "only the bass"
void mt_ears_properties(obs_properties_t *props);
// Beats: true at the moment the loudness (0..1, from mt_ears_loudness) jumps up above what it has been lately
struct mt_beat {
	float slow;  // the loudness lately
	float since; // seconds since the last beat
};
bool mt_beat_step(struct mt_beat *b, float loud, float seconds);

// The Trigger (trigger.c): what an enabled Trigger filter on a source says right now.
struct mt_trigger_out {
	float sound;          // 0..1: how far the sound has set it off
	int rule;             // 0 sound, 1 movement, 2 either, 3 both
	bool reverse;
	int style;            // 0 a fade, 1 growing dots, 2 a circle opening from the middle
	float pitch;          // dots: spacing in pixels
	gs_texture_t *motion; // its movement memory (NULL: none); only good during this draw
	int beats;            // how many beats its sound has had so far (a jump in loudness, as in Beat Pop)
};
// (graphics thread) The Trigger on `parent` called `name`, or with no such Trigger (or no name) the first one
// that is switched on. False when there is none, or the one meant is switched off.
bool mt_trigger_find(obs_source_t *parent, const char *name, struct mt_trigger_out *out);
// sets trigger.effect's values for a Blend draw (`image` is set by the caller)
void mt_trigger_set_values(gs_effect_t *e, const struct mt_trigger_out *t, gs_texture_t *image, gs_texture_t *plain,
			   uint32_t w, uint32_t h);

// Following a Trigger (settings "follow_trigger" and "follow_name", set from the Trigger's own list of filters): the filter's effect shows
// only as far as the Trigger on the same source is set off; elsewhere the picture is as it was before the
// filter. With the box unticked, or with no Trigger, nothing here does anything.
struct mt_follow {
	bool on;     // the box is ticked
	char name[256]; // which Trigger ("follow_name": set by the Trigger's own list of filters; empty: the first)
	bool active; // between mt_follow_begin and mt_follow_end
	gs_effect_t *effect;   // trigger.effect (loaded when first needed)
	gs_texrender_t *out;   // the filter's own result
	gs_texrender_t *plain; // the picture before the filter, for filters that don't keep one
	gs_texture_t *plain_tex;
	struct mt_trigger_out trigger;
	uint32_t w, h;
};
void mt_follow_free(struct mt_follow *f);
void mt_follow_update(struct mt_follow *f, obs_data_t *settings);
// Around a filter's whole drawing:
//   if (mt_follow_begin(&x->follow, x->ctx)) { draw(x); mt_follow_end(&x->follow, x->ctx, picture); } else draw(x);
// `picture` is the picture before the filter if the filter kept one (else NULL: see mt_filter_begin).
bool mt_follow_begin(struct mt_follow *f, obs_source_t *ctx);
void mt_follow_end(struct mt_follow *f, obs_source_t *ctx, gs_texture_t *picture);
// For filters that draw with obs_source_process_filter_begin/_end: the same calls when not following; when
// following, the picture is taken once (so it can also be shown where the Trigger is not set off) and the
// effect's `technique` is drawn from it.
bool mt_filter_begin(struct mt_follow *f, obs_source_t *ctx, enum obs_allow_direct_render direct);
void mt_filter_end(struct mt_follow *f, obs_source_t *ctx, gs_effect_t *e, uint32_t w, uint32_t h, const char *technique);

// the filters (one file each)
extern struct obs_source_info mt_dot_image;
extern struct obs_source_info mt_motion_trail;
extern struct obs_source_info mt_glow;
extern struct obs_source_info mt_colour_map;
extern struct obs_source_info mt_echo;
extern struct obs_source_info mt_outline;
extern struct obs_source_info mt_reveal;
extern struct obs_source_info mt_strobe;
extern struct obs_source_info mt_heat;
extern struct obs_source_info mt_push;
extern struct obs_source_info mt_fly;
extern struct obs_source_info mt_smoke;
extern struct obs_source_info mt_sparks;
extern struct obs_source_info mt_sound;
extern struct obs_source_info mt_trigger;
extern struct obs_source_info mt_pop;
extern struct obs_source_info mt_avatar;
extern struct obs_source_info mt_censor;
extern struct obs_source_info mt_dot_transition;
extern struct obs_source_info mt_spiro;
